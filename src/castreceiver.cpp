// SPDX-License-Identifier: GPL-2.0-or-later
#include "castreceiver.h"

#include <QDateTime>
#include <QDebug>
#include <QFileInfo>
#include <QHostInfo>
#include <QNetworkInterface>
#include <QSettings>
#include <QTcpSocket>
#include <QUrl>
#include <QUuid>
#include <QXmlStreamReader>

#include <functional>
#include <memory>

namespace {
constexpr quint16 firstPort = 8652;
constexpr qsizetype kMostRequest = 256 * 1024;
const QHostAddress kGroup(QStringLiteral("239.255.255.250"));
const QByteArray kDevice = "urn:schemas-upnp-org:device:MediaRenderer:1";
const QByteArray kServicePrefix = "urn:schemas-upnp-org:service:";
const QList<QByteArray> kServices{"AVTransport", "RenderingControl", "ConnectionManager"};
const QByteArray kServer = "Windows/10 UPnP/1.0 Kijkluister/1.0";
const QByteArray kSink = "http-get:*:video/mp4:*,http-get:*:video/mpeg:*,http-get:*:video/x-matroska:*,http-get:*:video/webm:*,http-get:*:video/quicktime:*,"
                         "http-get:*:video/x-msvideo:*,http-get:*:video/3gpp:*,http-get:*:video/MP2T:*,http-get:*:application/vnd.apple.mpegurl:*,http-get:*:application/x-mpegURL:*,"
                         "http-get:*:audio/mpeg:*,http-get:*:audio/mp4:*,http-get:*:audio/aac:*,http-get:*:audio/flac:*,http-get:*:audio/x-flac:*,http-get:*:audio/ogg:*,"
                         "http-get:*:audio/wav:*,http-get:*:audio/x-wav:*,http-get:*:audio/x-ms-wma:*,http-get:*:image/jpeg:*,http-get:*:image/png:*,http-get:*:image/webp:*,http-get:*:image/gif:*";

QByteArray xml(const QString &s)
{
    return s.toHtmlEscaped().toUtf8();
}

// 754000 -> "0:12:34"
QByteArray clock(qint64 ms)
{
    const qint64 s = qMax<qint64>(0, ms) / 1000;
    return QStringLiteral("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0')).toUtf8();
}

qint64 fromClock(const QString &text)
{
    const QStringList p = text.trimmed().split(QLatin1Char(':'));
    if (p.size() != 3) {
        return -1;
    }
    bool h = false, m = false, s = false;
    const double ms = ((p[0].toInt(&h) * 60.0 + p[1].toInt(&m)) * 60.0 + p[2].toDouble(&s)) * 1000;
    return h && m && s && ms >= 0 && ms < 1e12 ? qint64(ms) : -1;
}

// Alle velden met hun tekst: naam zonder voorvoegsel -> waarde
QHash<QString, QString> fields(const QByteArray &document)
{
    QHash<QString, QString> found;
    QXmlStreamReader r(document);
    QString name, text;
    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement()) {
            name = r.name().toString();
            text.clear();
            if (name == QLatin1String("res")) {
                found.insert(QStringLiteral("protocolInfo"), r.attributes().value(QLatin1String("protocolInfo")).toString());
            }
        } else if (r.isCharacters()) {
            text += r.text();
        } else if (r.isEndElement() && !name.isEmpty()) {
            if (!found.contains(name)) {
                found.insert(name, text);
            }
            name.clear();
        }
    }
    return found;
}

QHostAddress plain(const QHostAddress &a)
{
    bool ok = false;
    const quint32 v4 = a.toIPv4Address(&ok);
    return ok ? QHostAddress(v4) : a;
}

bool atHome(const QHostAddress &a)
{
    return a.isLoopback() || a.isPrivateUse() || a.isLinkLocal();
}

QString kindOf(const QUrl &url, const QString &upnpClass, const QString &protocol)
{
    for (const QString &hint : {upnpClass, protocol}) {
        if (hint.contains(QLatin1String("image"), Qt::CaseInsensitive)) return QStringLiteral("image");
        if (hint.contains(QLatin1String("audio"), Qt::CaseInsensitive)) return QStringLiteral("audio");
        if (hint.contains(QLatin1String("video"), Qt::CaseInsensitive)) return QStringLiteral("video");
    }
    const QString ending = QFileInfo(url.path()).suffix().toLower();
    static const QStringList images{QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"), QStringLiteral("webp"), QStringLiteral("gif"), QStringLiteral("bmp")};
    static const QStringList audio{QStringLiteral("mp3"), QStringLiteral("m4a"), QStringLiteral("aac"), QStringLiteral("flac"), QStringLiteral("ogg"), QStringLiteral("opus"), QStringLiteral("wav"), QStringLiteral("wma")};
    return images.contains(ending) ? QStringLiteral("image") : audio.contains(ending) ? QStringLiteral("audio") : QStringLiteral("video");
}

QList<QPair<QNetworkInterface, QNetworkAddressEntry>> homeAddresses()
{
    QList<QPair<QNetworkInterface, QNetworkAddressEntry>> list;
    for (const QNetworkInterface &nif : QNetworkInterface::allInterfaces()) {
        const auto flags = nif.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning) || !(flags & QNetworkInterface::CanMulticast) || (flags & QNetworkInterface::IsLoopBack)) {
            continue;
        }
        for (const QNetworkAddressEntry &e : nif.addressEntries()) {
            if (e.ip().protocol() == QAbstractSocket::IPv4Protocol) {
                list.append({nif, e});
                break;
            }
        }
    }
    return list;
}

// Beschrijving van een dienst: per opdracht de velden (< = van de telefoon, > = antwoord) met hun variabele
struct Action { const char *name, *arguments; };
QByteArray description(const QList<Action> &actions, const QList<QPair<QByteArray, QByteArray>> &variables)
{
    QByteArray d = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<scpd xmlns=\"urn:schemas-upnp-org:service-1-0\"><specVersion><major>1</major><minor>0</minor></specVersion><actionList>";
    for (const Action &a : actions) {
        d += QByteArray("<action><name>") + a.name + "</name><argumentList>";
        for (const QByteArray &argument : QByteArray(a.arguments).split(' ')) {
            const qsizetype eq = argument.indexOf('=');
            if (eq > 1) {
                d += "<argument><name>" + argument.mid(1, eq - 1) + "</name><direction>" + (argument.startsWith('<') ? "in" : "out") + "</direction><relatedStateVariable>"
                     + argument.mid(eq + 1) + "</relatedStateVariable></argument>";
            }
        }
        d += "</argumentList></action>";
    }
    d += "</actionList><serviceStateTable>";
    for (const auto &[name, type] : variables) {
        const bool event = name == "LastChange" || name == "SourceProtocolInfo" || name == "SinkProtocolInfo" || name == "CurrentConnectionIDs";
        d += QByteArray("<stateVariable sendEvents=\"") + (event ? "yes" : "no") + "\"><name>" + name + "</name><dataType>" + type + "</dataType>"
             + (name == "Volume" ? "<allowedValueRange><minimum>0</minimum><maximum>100</maximum><step>1</step></allowedValueRange>" : "") + "</stateVariable>";
    }
    return d + "</serviceStateTable></scpd>";
}

QByteArray scpd(const QByteArray &service)
{
    if (service == "AVTransport") {
        return description({{"SetAVTransportURI", "<InstanceID=A_ARG_TYPE_InstanceID <CurrentURI=AVTransportURI <CurrentURIMetaData=AVTransportURIMetaData"},
                            {"GetMediaInfo", "<InstanceID=A_ARG_TYPE_InstanceID >NrTracks=NumberOfTracks >MediaDuration=CurrentMediaDuration >CurrentURI=AVTransportURI >CurrentURIMetaData=AVTransportURIMetaData "
                                             ">NextURI=NextAVTransportURI >NextURIMetaData=NextAVTransportURIMetaData >PlayMedium=PlaybackStorageMedium >RecordMedium=RecordStorageMedium >WriteStatus=RecordMediumWriteStatus"},
                            {"GetTransportInfo", "<InstanceID=A_ARG_TYPE_InstanceID >CurrentTransportState=TransportState >CurrentTransportStatus=TransportStatus >CurrentSpeed=TransportPlaySpeed"},
                            {"GetPositionInfo", "<InstanceID=A_ARG_TYPE_InstanceID >Track=CurrentTrack >TrackDuration=CurrentTrackDuration >TrackMetaData=CurrentTrackMetaData >TrackURI=CurrentTrackURI "
                                                ">RelTime=RelativeTimePosition >AbsTime=AbsoluteTimePosition >RelCount=RelativeCounterPosition >AbsCount=AbsoluteCounterPosition"},
                            {"GetDeviceCapabilities", "<InstanceID=A_ARG_TYPE_InstanceID >PlayMedia=PossiblePlaybackStorageMedia >RecMedia=PossibleRecordStorageMedia >RecQualityModes=PossibleRecordQualityModes"},
                            {"GetTransportSettings", "<InstanceID=A_ARG_TYPE_InstanceID >PlayMode=CurrentPlayMode >RecQualityMode=CurrentRecordQualityMode"},
                            {"GetCurrentTransportActions", "<InstanceID=A_ARG_TYPE_InstanceID >Actions=CurrentTransportActions"},
                            {"Stop", "<InstanceID=A_ARG_TYPE_InstanceID"}, {"Play", "<InstanceID=A_ARG_TYPE_InstanceID <Speed=TransportPlaySpeed"}, {"Pause", "<InstanceID=A_ARG_TYPE_InstanceID"},
                            {"Seek", "<InstanceID=A_ARG_TYPE_InstanceID <Unit=A_ARG_TYPE_SeekMode <Target=A_ARG_TYPE_SeekTarget"},
                            {"Next", "<InstanceID=A_ARG_TYPE_InstanceID"}, {"Previous", "<InstanceID=A_ARG_TYPE_InstanceID"}},
                           {{"TransportState", "string"}, {"TransportStatus", "string"}, {"PlaybackStorageMedium", "string"}, {"RecordStorageMedium", "string"}, {"PossiblePlaybackStorageMedia", "string"},
                            {"PossibleRecordStorageMedia", "string"}, {"CurrentPlayMode", "string"}, {"TransportPlaySpeed", "string"}, {"RecordMediumWriteStatus", "string"}, {"CurrentRecordQualityMode", "string"},
                            {"PossibleRecordQualityModes", "string"}, {"NumberOfTracks", "ui4"}, {"CurrentTrack", "ui4"}, {"CurrentTrackDuration", "string"}, {"CurrentMediaDuration", "string"},
                            {"CurrentTrackMetaData", "string"}, {"CurrentTrackURI", "string"}, {"AVTransportURI", "string"}, {"AVTransportURIMetaData", "string"}, {"NextAVTransportURI", "string"},
                            {"NextAVTransportURIMetaData", "string"}, {"RelativeTimePosition", "string"}, {"AbsoluteTimePosition", "string"}, {"RelativeCounterPosition", "i4"}, {"AbsoluteCounterPosition", "i4"},
                            {"CurrentTransportActions", "string"}, {"LastChange", "string"}, {"A_ARG_TYPE_SeekMode", "string"}, {"A_ARG_TYPE_SeekTarget", "string"}, {"A_ARG_TYPE_InstanceID", "ui4"}});
    }
    if (service == "RenderingControl") {
        return description({{"ListPresets", "<InstanceID=A_ARG_TYPE_InstanceID >CurrentPresetNameList=PresetNameList"}, {"SelectPreset", "<InstanceID=A_ARG_TYPE_InstanceID <PresetName=A_ARG_TYPE_PresetName"},
                            {"GetMute", "<InstanceID=A_ARG_TYPE_InstanceID <Channel=A_ARG_TYPE_Channel >CurrentMute=Mute"}, {"SetMute", "<InstanceID=A_ARG_TYPE_InstanceID <Channel=A_ARG_TYPE_Channel <DesiredMute=Mute"},
                            {"GetVolume", "<InstanceID=A_ARG_TYPE_InstanceID <Channel=A_ARG_TYPE_Channel >CurrentVolume=Volume"}, {"SetVolume", "<InstanceID=A_ARG_TYPE_InstanceID <Channel=A_ARG_TYPE_Channel <DesiredVolume=Volume"}},
                           {{"PresetNameList", "string"}, {"LastChange", "string"}, {"Mute", "boolean"}, {"Volume", "ui2"}, {"A_ARG_TYPE_Channel", "string"}, {"A_ARG_TYPE_InstanceID", "ui4"}, {"A_ARG_TYPE_PresetName", "string"}});
    }
    return description({{"GetProtocolInfo", ">Source=SourceProtocolInfo >Sink=SinkProtocolInfo"}, {"GetCurrentConnectionIDs", ">ConnectionIDs=CurrentConnectionIDs"},
                        {"GetCurrentConnectionInfo", "<ConnectionID=A_ARG_TYPE_ConnectionID >RcsID=A_ARG_TYPE_RcsID >AVTransportID=A_ARG_TYPE_AVTransportID >ProtocolInfo=A_ARG_TYPE_ProtocolInfo "
                                                     ">PeerConnectionManager=A_ARG_TYPE_ConnectionManager >PeerConnectionID=A_ARG_TYPE_ConnectionID >Direction=A_ARG_TYPE_Direction >Status=A_ARG_TYPE_ConnectionStatus"}},
                       {{"SourceProtocolInfo", "string"}, {"SinkProtocolInfo", "string"}, {"CurrentConnectionIDs", "string"}, {"A_ARG_TYPE_ConnectionStatus", "string"}, {"A_ARG_TYPE_ConnectionManager", "string"},
                        {"A_ARG_TYPE_Direction", "string"}, {"A_ARG_TYPE_ProtocolInfo", "string"}, {"A_ARG_TYPE_ConnectionID", "i4"}, {"A_ARG_TYPE_AVTransportID", "i4"}, {"A_ARG_TYPE_RcsID", "i4"}});
}
}

CastReceiver::CastReceiver(const QString &settingsFile, QObject *parent)
    : QObject(parent)
    , m_settingsFile(settingsFile)
    , m_name(QStringLiteral("Kijkluister (%1)").arg(QHostInfo::localHostName()))
{
    QSettings settings(settingsFile, QSettings::IniFormat);
    m_uuid = settings.value(QStringLiteral("cast/uuid")).toByteArray();
    if (m_uuid.isEmpty()) {
        m_uuid = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
        settings.setValue(QStringLiteral("cast/uuid"), m_uuid);
    }
    connect(&m_server, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket *socket = m_server.nextPendingConnection()) {
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            if (!atHome(plain(socket->peerAddress()))) {
                qInfo() << "Cast: refused, not on the home network";
                socket->abort();
                continue;
            }
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
            QTimer::singleShot(30000, socket, [socket] { socket->abort(); });
        }
    });
    connect(&m_ssdp, &QUdpSocket::readyRead, this, &CastReceiver::searched);
    m_alive.setInterval(10 * 60 * 1000);
    connect(&m_alive, &QTimer::timeout, this, [this] { announce(true); });
    // Wijzigingen kort na elkaar in één bericht
    m_events.setSingleShot(true);
    m_events.setInterval(150);
    connect(&m_events, &QTimer::timeout, this, [this] {
        for (const QByteArray &sid : m_subscribers.keys()) {
            notify(sid);
        }
    });
    m_enabled = settings.value(QStringLiteral("cast/enabled"), false).toBool();
    if (m_enabled) {
        start();
    }
}

CastReceiver::~CastReceiver()
{
    if (m_server.isListening()) {
        announce(false);
    }
}

void CastReceiver::setEnabled(bool on)
{
    if (m_enabled == on) {
        return;
    }
    m_enabled = on;
    QSettings(m_settingsFile, QSettings::IniFormat).setValue(QStringLiteral("cast/enabled"), on);
    if (on) {
        start();
    } else {
        close();
    }
    Q_EMIT changed();
}

void CastReceiver::start()
{
    for (quint16 port = firstPort; port < firstPort + 10 && !m_server.isListening(); ++port) {
        m_server.listen(QHostAddress::AnyIPv4, port);
    }
    // Windows zelf luistert ook op 1900 (SSDP): delen
    const bool found = m_ssdp.bind(QHostAddress::AnyIPv4, 1900, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
    m_ssdp.setSocketOption(QAbstractSocket::MulticastTtlOption, 4);
    qInfo() << "Cast: listening" << m_server.isListening() << m_server.serverPort() << "discovery" << found;
    announce(true);
    // De eerste melding gaat soms verloren
    QTimer::singleShot(2000, this, [this] { announce(true); });
    m_alive.start();
}

void CastReceiver::close()
{
    announce(false);
    m_alive.stop();
    m_subscribers.clear();
    m_ssdp.close();
    m_server.close();
    if (m_loaded) {
        Q_EMIT stop();
    }
    qInfo() << "Cast: off";
}

QList<QByteArray> CastReceiver::targets() const
{
    QList<QByteArray> list{"upnp:rootdevice", "uuid:" + m_uuid, kDevice};
    for (const QByteArray &s : kServices) {
        list << kServicePrefix + s + ":1";
    }
    return list;
}

QByteArray CastReceiver::location(const QHostAddress &to) const
{
    QHostAddress mine(QHostAddress::LocalHost);
    if (!to.isLoopback()) {
        for (const auto &[nif, entry] : homeAddresses()) {
            if (mine.isLoopback() || to.isInSubnet(entry.ip(), entry.prefixLength())) {
                mine = entry.ip();
            }
        }
    }
    return "http://" + mine.toString().toLatin1() + ':' + QByteArray::number(m_server.serverPort()) + "/device.xml";
}

void CastReceiver::announce(bool alive)
{
    if (m_ssdp.state() != QAbstractSocket::BoundState || !m_server.isListening()) {
        return;
    }
    for (const auto &[nif, entry] : homeAddresses()) {
        m_ssdp.joinMulticastGroup(kGroup, nif);   // ook na slaapstand of een ander netwerk
        m_ssdp.setMulticastInterface(nif);
        for (const QByteArray &target : targets()) {
            const QByteArray usn = target.startsWith("uuid:") ? target : "uuid:" + m_uuid + "::" + target;
            QByteArray message = "NOTIFY * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nNT: " + target + "\r\nNTS: " + (alive ? "ssdp:alive" : "ssdp:byebye") + "\r\nUSN: " + usn + "\r\n";
            if (alive) {
                message += "CACHE-CONTROL: max-age=1800\r\nSERVER: " + kServer + "\r\nLOCATION: " + location(entry.ip()) + "\r\n";
            }
            m_ssdp.writeDatagram(message + "\r\n", kGroup, 1900);
        }
    }
}

void CastReceiver::searched()
{
    while (m_ssdp.hasPendingDatagrams()) {
        QByteArray data(qMax<qint64>(0, m_ssdp.pendingDatagramSize()), Qt::Uninitialized);
        QHostAddress from;
        quint16 port = 0;
        m_ssdp.readDatagram(data.data(), data.size(), &from, &port);
        from = plain(from);
        if (!data.startsWith("M-SEARCH") || !data.toLower().contains("ssdp:discover") || !atHome(from)) {
            continue;
        }
        QByteArray wanted;
        for (const QByteArray &line : data.split('\n')) {
            if (line.left(3).toUpper() == "ST:") {
                wanted = line.mid(3).trimmed();
            }
        }
        for (const QByteArray &target : targets()) {
            if (wanted != "ssdp:all" && wanted != target) {
                continue;
            }
            const QByteArray usn = target.startsWith("uuid:") ? target : "uuid:" + m_uuid + "::" + target;
            m_ssdp.writeDatagram("HTTP/1.1 200 OK\r\nCACHE-CONTROL: max-age=1800\r\nEXT:\r\nLOCATION: " + location(from) + "\r\nSERVER: " + kServer + "\r\nST: " + target + "\r\nUSN: " + usn + "\r\n\r\n",
                                 from, port);
        }
    }
}

void CastReceiver::read(QTcpSocket *socket)
{
    QByteArray data = socket->property("buffer").toByteArray() + socket->readAll();
    const qsizetype end = data.indexOf("\r\n\r\n");
    if (data.size() > kMostRequest) {
        socket->abort();
        return;
    }
    if (end < 0) {
        socket->setProperty("buffer", data);
        return;
    }
    Request request;
    const QList<QByteArray> lines = data.left(end).split('\n');
    const QList<QByteArray> first = lines.first().trimmed().split(' ');
    request.method = first.value(0).toUpper();
    request.path = first.value(1);
    for (const QByteArray &line : lines.mid(1)) {
        const qsizetype colon = line.indexOf(':');
        if (colon > 0) {
            request.headers.insert(line.left(colon).trimmed().toLower(), line.mid(colon + 1).trimmed());
        }
    }
    QByteArray body = data.mid(end + 4);
    if (request.headers.value("transfer-encoding").toLower() == "chunked") {
        QByteArray whole;
        bool complete = false;
        for (qsizetype at = 0;;) {
            const qsizetype line = body.indexOf("\r\n", at);
            if (line < 0) {
                break;
            }
            bool ok = false;
            const qsizetype length = body.mid(at, line - at).split(';').first().trimmed().toLongLong(&ok, 16);
            if (!ok || length < 0 || length > kMostRequest) {
                socket->abort();
                return;
            }
            if (length == 0) {
                complete = true;
                break;
            }
            if (body.size() < line + 2 + length + 2) {
                break;
            }
            whole += body.mid(line + 2, length);
            at = line + 2 + length + 2;
        }
        if (!complete) {
            socket->setProperty("buffer", data);
            return;
        }
        body = whole;
    } else {
        const qint64 length = request.headers.value("content-length", "0").toLongLong();
        if (length < 0 || length > kMostRequest) {
            socket->abort();
            return;
        }
        if (body.size() < length) {
            socket->setProperty("buffer", data);
            if (request.headers.value("expect").toLower() == "100-continue" && !socket->property("continued").toBool()) {
                socket->setProperty("continued", true);
                socket->write("HTTP/1.1 100 Continue\r\n\r\n");
            }
            return;
        }
        body.truncate(length);
    }
    request.body = body;
    socket->setProperty("buffer", QByteArray());
    disconnect(socket, &QTcpSocket::readyRead, this, nullptr);
    handle(socket, request);
}

void CastReceiver::answer(QTcpSocket *socket, int status, const QByteArray &body, const QByteArray &extra, const QByteArray &type)
{
    const QByteArray reason = status == 200 ? "OK" : status == 403 ? "Forbidden" : status == 404 ? "Not Found" : status == 412 ? "Precondition Failed" : status == 500 ? "Internal Server Error" : "Bad Request";
    socket->write("HTTP/1.1 " + QByteArray::number(status) + ' ' + reason + "\r\nSERVER: " + kServer + "\r\nEXT:\r\n" + (body.isEmpty() ? QByteArray() : "CONTENT-TYPE: " + type + "\r\n")
                  + "CONTENT-LENGTH: " + QByteArray::number(body.size()) + "\r\nCONNECTION: close\r\n" + extra + "\r\n" + body);
    socket->disconnectFromHost();
}

void CastReceiver::handle(QTcpSocket *socket, const Request &request)
{
    // Een website in een browser stuurt altijd een Origin mee; een telefoon-app niet
    if (request.headers.contains("origin")) {
        answer(socket, 403);
        return;
    }
    if (request.method == "GET" && request.path == "/device.xml") {
        QByteArray d = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<root xmlns=\"urn:schemas-upnp-org:device-1-0\"><specVersion><major>1</major><minor>0</minor></specVersion><device><deviceType>" + kDevice
                       + "</deviceType><friendlyName>" + xml(m_name) + "</friendlyName><manufacturer>Kijkluister</manufacturer><modelName>Kijkluister</modelName><UDN>uuid:" + m_uuid
                       + "</UDN><dlna:X_DLNADOC xmlns:dlna=\"urn:schemas-dlna-org:device-1-0\">DMR-1.50</dlna:X_DLNADOC><serviceList>";
        for (const QByteArray &s : kServices) {
            d += "<service><serviceType>" + kServicePrefix + s + ":1</serviceType><serviceId>urn:upnp-org:serviceId:" + s + "</serviceId><SCPDURL>/" + s + ".xml</SCPDURL><controlURL>/" + s
                 + "/control</controlURL><eventSubURL>/" + s + "/event</eventSubURL></service>";
        }
        answer(socket, 200, d + "</serviceList></device></root>");
        return;
    }
    for (const QByteArray &s : kServices) {
        if (request.method == "GET" && request.path == '/' + s + ".xml") {
            answer(socket, 200, scpd(s));
            return;
        }
        if (request.method == "POST" && request.path == '/' + s + "/control") {
            soap(socket, request, s);
            return;
        }
        if (request.path == '/' + s + "/event" && (request.method == "SUBSCRIBE" || request.method == "UNSUBSCRIBE")) {
            subscribe(socket, request, s, request.method == "UNSUBSCRIBE");
            return;
        }
    }
    answer(socket, 404);
}

qint64 CastReceiver::now() const
{
    const qint64 at = m_position + (m_state == "PLAYING" && m_since.isValid() ? qMin<qint64>(m_since.elapsed(), 2000) : 0);
    return m_duration > 0 ? qMin(at, m_duration) : at;
}

QByteArray CastReceiver::actions() const
{
    if (m_state == "PLAYING" || m_state == "TRANSITIONING") {
        return "Pause,Stop,Seek";
    }
    return m_state == "PAUSED_PLAYBACK" ? "Play,Stop,Seek" : m_state == "STOPPED" ? "Play" : "";
}

void CastReceiver::begin()
{
    m_loaded = true;
    m_error = false;
    m_position = m_duration = 0;
    m_since.invalidate();
    setState(m_kind == QLatin1String("image") ? "PLAYING" : "TRANSITIONING");
    qInfo() << "Cast: play" << m_kind;
    Q_EMIT load(m_uri, m_kind, m_title);
    Q_EMIT volume(m_mute ? 0 : m_volume / 100.0);
}

void CastReceiver::soap(QTcpSocket *socket, const Request &request, const QByteArray &service)
{
    const QByteArray action = QByteArray(request.headers.value("soapaction")).replace('"', "").split('#').value(1);
    const QHash<QString, QString> in = fields(request.body);
    const auto fault = [&](int code, const QByteArray &text) {
        qInfo() << "Cast: refused" << action << code;
        answer(socket, 500, "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><s:Fault>"
                            "<faultcode>s:Client</faultcode><faultstring>UPnPError</faultstring><detail><UPnPError xmlns=\"urn:schemas-upnp-org:control-1-0\"><errorCode>"
                            + QByteArray::number(code) + "</errorCode><errorDescription>" + text + "</errorDescription></UPnPError></detail></s:Fault></s:Body></s:Envelope>");
    };
    const auto ok = [&](const QList<QPair<QByteArray, QByteArray>> &out = {}) {
        QByteArray d = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" + action
                       + "Response xmlns:u=\"" + kServicePrefix + service + ":1\">";
        for (const auto &[name, value] : out) {
            d += '<' + name + '>' + value + "</" + name + '>';
        }
        answer(socket, 200, d + "</u:" + action + "Response></s:Body></s:Envelope>");
    };

    if (service == "ConnectionManager") {
        if (action == "GetProtocolInfo") return ok({{"Source", ""}, {"Sink", kSink}});
        if (action == "GetCurrentConnectionIDs") return ok({{"ConnectionIDs", "0"}});
        if (action == "GetCurrentConnectionInfo") {
            return ok({{"RcsID", "0"}, {"AVTransportID", "0"}, {"ProtocolInfo", ""}, {"PeerConnectionManager", ""}, {"PeerConnectionID", "-1"}, {"Direction", "Input"}, {"Status", "OK"}});
        }
        return fault(401, "Invalid Action");
    }
    if (service == "RenderingControl") {
        if (action == "GetVolume") return ok({{"CurrentVolume", QByteArray::number(m_volume)}});
        if (action == "GetMute") return ok({{"CurrentMute", m_mute ? "1" : "0"}});
        if (action == "ListPresets") return ok({{"CurrentPresetNameList", "FactoryDefaults"}});
        if (action == "SelectPreset") return ok();
        if (action == "SetVolume" || action == "SetMute") {
            if (action == "SetVolume") {
                m_volume = qBound(0, in.value(QStringLiteral("DesiredVolume")).toInt(), 100);
            } else {
                const QString wanted = in.value(QStringLiteral("DesiredMute")).toLower();
                m_mute = wanted == QLatin1String("1") || wanted == QLatin1String("true") || wanted == QLatin1String("yes");
            }
            Q_EMIT volume(m_mute ? 0 : m_volume / 100.0);
            m_events.start();
            return ok();
        }
        return fault(401, "Invalid Action");
    }

    if (action == "SetAVTransportURI") {
        const QString address = in.value(QStringLiteral("CurrentURI")).trimmed();
        const QUrl url(address);
        if (address.isEmpty()) {
            if (m_loaded) {
                Q_EMIT stop();
            }
            m_loaded = false;
            m_uri.clear();
            setState("NO_MEDIA_PRESENT");
            return ok();
        }
        // Alleen van het netwerk, nooit een bestand op deze pc of een dienst die alleen hier draait
        const QHostAddress host(url.host());
        const bool here = url.host().compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0 || host.isLoopback() || host == QHostAddress(QHostAddress::AnyIPv4);
        if (!url.isValid() || url.host().isEmpty() || (url.scheme() != QLatin1String("http") && url.scheme() != QLatin1String("https")) || (here && !m_test)) {
            return fault(716, "Resource not found");
        }
        const bool again = m_loaded && (m_state == "PLAYING" || m_state == "TRANSITIONING");
        m_uri = address;
        m_meta = in.value(QStringLiteral("CurrentURIMetaData"));
        const QHash<QString, QString> about = fields(m_meta.toUtf8());
        m_title = about.value(QStringLiteral("title")).simplified().left(200);
        m_kind = kindOf(url, about.value(QStringLiteral("class")), about.value(QStringLiteral("protocolInfo")));
        m_loaded = false;
        m_position = m_duration = 0;
        ok();
        if (again) {
            begin();   // een speler die loopt gaat meteen door met het volgende
        } else {
            setState("STOPPED");
        }
        return;
    }
    if (action == "Play") {
        if (m_uri.isEmpty()) return fault(701, "Transition not available");
        ok();
        if (!m_loaded) {
            begin();
        } else {
            Q_EMIT play();
        }
        return;
    }
    if (action == "Pause" || action == "Seek") {
        if (!m_loaded) return fault(701, "Transition not available");
        if (action == "Pause") {
            ok();
            Q_EMIT pause();
            return;
        }
        const QString unit = in.value(QStringLiteral("Unit"));
        if (unit == QLatin1String("TRACK_NR")) return ok();
        const qint64 to = fromClock(in.value(QStringLiteral("Target")));
        if (unit != QLatin1String("REL_TIME") && unit != QLatin1String("ABS_TIME")) return fault(710, "Seek mode not supported");
        if (to < 0) return fault(711, "Illegal seek target");
        ok();
        m_position = to;
        m_since.restart();
        Q_EMIT seek(double(to));
        return;
    }
    if (action == "Stop") {
        ok();
        if (m_loaded) {
            m_loaded = false;
            Q_EMIT stop();
        }
        setState(m_uri.isEmpty() ? "NO_MEDIA_PRESENT" : "STOPPED");
        return;
    }
    if (action == "Next" || action == "Previous") return fault(711, "Illegal seek target");
    if (action == "GetTransportInfo") return ok({{"CurrentTransportState", m_state}, {"CurrentTransportStatus", m_error ? "ERROR_OCCURRED" : "OK"}, {"CurrentSpeed", "1"}});
    if (action == "GetPositionInfo") {
        const QByteArray at = clock(now());
        return ok({{"Track", m_uri.isEmpty() ? "0" : "1"}, {"TrackDuration", clock(m_duration)}, {"TrackMetaData", xml(m_meta)}, {"TrackURI", xml(m_uri)}, {"RelTime", at}, {"AbsTime", at},
                   {"RelCount", "2147483647"}, {"AbsCount", "2147483647"}});
    }
    if (action == "GetMediaInfo") {
        return ok({{"NrTracks", m_uri.isEmpty() ? "0" : "1"}, {"MediaDuration", clock(m_duration)}, {"CurrentURI", xml(m_uri)}, {"CurrentURIMetaData", xml(m_meta)}, {"NextURI", ""}, {"NextURIMetaData", ""},
                   {"PlayMedium", "NETWORK"}, {"RecordMedium", "NOT_IMPLEMENTED"}, {"WriteStatus", "NOT_IMPLEMENTED"}});
    }
    if (action == "GetDeviceCapabilities") return ok({{"PlayMedia", "NETWORK"}, {"RecMedia", "NOT_IMPLEMENTED"}, {"RecQualityModes", "NOT_IMPLEMENTED"}});
    if (action == "GetTransportSettings") return ok({{"PlayMode", "NORMAL"}, {"RecQualityMode", "NOT_IMPLEMENTED"}});
    if (action == "GetCurrentTransportActions") return ok({{"Actions", actions()}});
    fault(401, "Invalid Action");
}

void CastReceiver::subscribe(QTcpSocket *socket, const Request &request, const QByteArray &service, bool leave)
{
    const qint64 clockNow = QDateTime::currentSecsSinceEpoch();
    m_subscribers.removeIf([clockNow](const auto &it) { return it.value().until < clockNow; });
    QByteArray sid = request.headers.value("sid");
    if (leave) {
        answer(socket, m_subscribers.remove(sid) ? 200 : 412);
        return;
    }
    bool ok = false;
    int seconds = request.headers.value("timeout").toLower().replace("second-", "").toInt(&ok);
    seconds = ok ? qBound(60, seconds, 1800) : 1800;
    const bool renew = !sid.isEmpty();
    if (renew) {
        if (!m_subscribers.contains(sid)) {
            answer(socket, 412);
            return;
        }
        m_subscribers[sid].until = clockNow + seconds;
    } else {
        // Berichten alleen terug naar het apparaat dat erom vraagt: anders is dit te misbruiken om anderen te bestoken
        const QByteArray callback = request.headers.value("callback");
        const qsizetype open = callback.indexOf('<'), shut = callback.indexOf('>', open);
        const QUrl url(QString::fromUtf8(callback.mid(open + 1, shut - open - 1)));
        if (open < 0 || shut < 0 || url.scheme() != QLatin1String("http") || QHostAddress(url.host()) != plain(socket->peerAddress()) || m_subscribers.size() >= 40) {
            answer(socket, 412);
            return;
        }
        sid = "uuid:" + QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
        m_subscribers.insert(sid, {url, service, 0, clockNow + seconds});
    }
    answer(socket, 200, {}, "SID: " + sid + "\r\nTIMEOUT: Second-" + QByteArray::number(seconds) + "\r\n");
    if (!renew) {
        QTimer::singleShot(100, this, [this, sid] { notify(sid); });
    }
}

QByteArray CastReceiver::lastChange(const QByteArray &service) const
{
    if (service == "RenderingControl") {
        return "<Event xmlns=\"urn:schemas-upnp-org:metadata-1-0/RCS/\"><InstanceID val=\"0\"><Volume channel=\"Master\" val=\"" + QByteArray::number(m_volume) + "\"/><Mute channel=\"Master\" val=\"" + (m_mute ? "1" : "0")
               + "\"/></InstanceID></Event>";
    }
    return "<Event xmlns=\"urn:schemas-upnp-org:metadata-1-0/AVT/\"><InstanceID val=\"0\"><TransportState val=\"" + m_state + "\"/><TransportStatus val=\"" + (m_error ? "ERROR_OCCURRED" : "OK")
           + "\"/><CurrentPlayMode val=\"NORMAL\"/><TransportPlaySpeed val=\"1\"/><NumberOfTracks val=\"" + (m_uri.isEmpty() ? "0" : "1") + "\"/><CurrentTrack val=\"" + (m_uri.isEmpty() ? "0" : "1")
           + "\"/><CurrentTrackDuration val=\"" + clock(m_duration) + "\"/><CurrentMediaDuration val=\"" + clock(m_duration) + "\"/><CurrentTrackURI val=\"" + xml(m_uri) + "\"/><AVTransportURI val=\"" + xml(m_uri)
           + "\"/><CurrentTransportActions val=\"" + actions() + "\"/></InstanceID></Event>";
}

void CastReceiver::notify(const QByteArray &sid)
{
    const auto it = m_subscribers.find(sid);
    if (it == m_subscribers.end() || it->until < QDateTime::currentSecsSinceEpoch()) {
        m_subscribers.remove(sid);
        return;
    }
    QByteArray body = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<e:propertyset xmlns:e=\"urn:schemas-upnp-org:event-1-0\">";
    if (it->service == "ConnectionManager") {
        if (it->sequence > 0) {
            return;   // verandert nooit
        }
        body += "<e:property><SourceProtocolInfo></SourceProtocolInfo></e:property><e:property><SinkProtocolInfo>" + kSink + "</SinkProtocolInfo></e:property><e:property><CurrentConnectionIDs>0</CurrentConnectionIDs></e:property>";
    } else {
        body += "<e:property><LastChange>" + xml(QString::fromUtf8(lastChange(it->service))) + "</LastChange></e:property>";
    }
    body += "</e:propertyset>";
    const QUrl url = it->callback;
    const quint16 port = quint16(url.port(80));
    const QByteArray message = "NOTIFY " + (url.path(QUrl::FullyEncoded).isEmpty() ? QByteArray("/") : url.path(QUrl::FullyEncoded).toLatin1()) + (url.hasQuery() ? '?' + url.query(QUrl::FullyEncoded).toLatin1() : QByteArray())
                               + " HTTP/1.1\r\nHOST: " + url.host().toLatin1() + ':' + QByteArray::number(port) + "\r\nCONTENT-TYPE: text/xml; charset=\"utf-8\"\r\nNT: upnp:event\r\nNTS: upnp:propchange\r\nSID: " + sid + "\r\nSEQ: "
                               + QByteArray::number(it->sequence++) + "\r\nCONTENT-LENGTH: " + QByteArray::number(body.size()) + "\r\nCONNECTION: close\r\n\r\n" + body;
    auto *socket = new QTcpSocket(this);
    connect(socket, &QTcpSocket::connected, socket, [socket, message] { socket->write(message); });
    connect(socket, &QTcpSocket::readyRead, socket, [socket] { socket->disconnectFromHost(); });
    connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    QTimer::singleShot(5000, socket, [socket] { socket->deleteLater(); });
    socket->connectToHost(url.host(), port);
}

void CastReceiver::setState(const QByteArray &state)
{
    if (m_state != state) {
        m_state = state;
        m_events.start();
    }
}

void CastReceiver::report(const QString &state, double position, double duration)
{
    if (!m_loaded) {
        return;
    }
    m_position = qint64(position);
    m_since.restart();
    if (m_duration != qint64(duration)) {
        m_duration = qint64(duration);
        m_events.start();
    }
    if (state == QLatin1String("stopped")) {
        m_loaded = false;
        m_position = 0;
    }
    setState(state == QLatin1String("playing") ? "PLAYING" : state == QLatin1String("paused") ? "PAUSED_PLAYBACK" : state == QLatin1String("loading") ? "TRANSITIONING" : "STOPPED");
}

void CastReceiver::failed()
{
    if (!m_loaded) {
        return;
    }
    m_error = true;
    m_loaded = false;
    setState("STOPPED");
    m_events.start();
}

void CastReceiver::selfTest(const QString &mediaUrl)
{
    m_test = true;
    if (!m_server.isListening()) {
        start();
    }
    struct Test { int notified = 0, seconds = 0; bool described = false, refused = false, foreign = false, playing = false, paused = false, sought = false, found = false; QByteArray last; };
    auto t = std::make_shared<Test>();
    const quint16 port = m_server.serverPort();
    const auto ask = [this, port](const QByteArray &message, const std::function<void(const QByteArray &)> &done) {
        auto *socket = new QTcpSocket(this);
        connect(socket, &QTcpSocket::connected, socket, [socket, message] { socket->write(message); });
        connect(socket, &QTcpSocket::disconnected, this, [socket, done] { done(socket->readAll()); socket->deleteLater(); });
        socket->connectToHost(QHostAddress::LocalHost, port);
    };
    const auto call = [ask](const QByteArray &action, const QByteArray &arguments, const std::function<void(const QByteArray &)> &done) {
        const QByteArray body = "<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"><s:Body><u:" + action + " xmlns:u=\"" + kServicePrefix
                                + "AVTransport:1\"><InstanceID>0</InstanceID>" + arguments + "</u:" + action + "></s:Body></s:Envelope>";
        ask("POST /AVTransport/control HTTP/1.1\r\nHost: x\r\nSOAPACTION: \"" + kServicePrefix + "AVTransport:1#" + action + "\"\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body, done);
    };
    auto *listener = new QTcpServer(this);
    listener->listen(QHostAddress::LocalHost);
    connect(listener, &QTcpServer::newConnection, this, [listener, t] {
        while (QTcpSocket *s = listener->nextPendingConnection()) {
            connect(s, &QTcpSocket::readyRead, s, [s, t] {
                s->setProperty("d", s->property("d").toByteArray() + s->readAll());
                const QByteArray d = s->property("d").toByteArray();
                if (d.contains("</e:propertyset>")) {
                    ++t->notified;
                    t->last = d;
                    s->write("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n");
                }
            });
            connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
        }
    });
    // Vinden zoals een telefoon het doet
    auto *phone = new QUdpSocket(this);
    phone->bind(QHostAddress::AnyIPv4, 0);
    connect(phone, &QUdpSocket::readyRead, this, [phone, t] {
        while (phone->hasPendingDatagrams()) {
            QByteArray d(phone->pendingDatagramSize(), Qt::Uninitialized);
            phone->readDatagram(d.data(), d.size());
            t->found = t->found || (d.contains("MediaRenderer:1") && d.contains("/device.xml"));
        }
    });
    phone->writeDatagram("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: " + kDevice + "\r\n\r\n", QHostAddress::LocalHost, 1900);

    ask("GET /device.xml HTTP/1.1\r\nHost: x\r\n\r\n", [t](const QByteArray &d) { t->described = d.contains("MediaRenderer:1") && d.contains("/AVTransport/control"); });
    ask("SUBSCRIBE /AVTransport/event HTTP/1.1\r\nHost: x\r\nCALLBACK: <http://127.0.0.1:" + QByteArray::number(listener->serverPort()) + "/e>\r\nNT: upnp:event\r\nTIMEOUT: Second-300\r\n\r\n", [](const QByteArray &) {});
    ask("SUBSCRIBE /AVTransport/event HTTP/1.1\r\nHost: x\r\nCALLBACK: <http://192.0.2.7/e>\r\nNT: upnp:event\r\n\r\n", [t](const QByteArray &d) { t->foreign = d.startsWith("HTTP/1.1 412"); });
    const QByteArray meta = QByteArrayLiteral("<DIDL-Lite xmlns=\"urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\" xmlns:upnp=\"urn:schemas-upnp-org:metadata-1-0/upnp/\"><item id=\"1\">"
                                              "<dc:title>Vakantie &amp; meer</dc:title><upnp:class>object.item.videoItem</upnp:class></item></DIDL-Lite>");
    call("SetAVTransportURI", "<CurrentURI>file:///C:/Windows/win.ini</CurrentURI><CurrentURIMetaData></CurrentURIMetaData>", [=, this](const QByteArray &d) {
        t->refused = d.contains("<errorCode>716");
        call("SetAVTransportURI", "<CurrentURI>" + xml(mediaUrl) + "</CurrentURI><CurrentURIMetaData>" + xml(QString::fromUtf8(meta)) + "</CurrentURIMetaData>", [=, this](const QByteArray &) {
            call("Play", "<Speed>1</Speed>", [](const QByteArray &) {});
            // Elke seconde kijken hoe ver hij is, zoals een telefoon
            auto *poll = new QTimer(this);
            connect(poll, &QTimer::timeout, this, [=, this] {
                ++t->seconds;
                call("GetPositionInfo", "", [=, this](const QByteArray &d) {
                    const qint64 at = fromClock(fields(d.mid(d.indexOf("<?xml"))).value(QStringLiteral("RelTime")));
                    if (!t->playing && m_state == "PLAYING" && at >= 1000) {
                        t->playing = true;
                        call("Seek", "<Unit>REL_TIME</Unit><Target>0:00:08</Target>", [](const QByteArray &) {});
                    } else if (t->playing && !t->sought && at >= 8000) {
                        t->sought = true;
                        call("Pause", "", [](const QByteArray &) {});
                    } else if (t->sought && m_state == "PAUSED_PLAYBACK") {
                        t->paused = true;
                    }
                });
                if ((t->paused && t->last.contains("PAUSED_PLAYBACK")) || t->seconds > 25) {
                    poll->stop();
                    poll->deleteLater();
                    phone->deleteLater();
                    call("Stop", "", [=, this](const QByteArray &) {
                        const bool good = t->described && t->refused && t->foreign && t->playing && t->sought && t->paused && t->notified >= 3 && m_title == QLatin1String("Vakantie & meer") && m_state == "STOPPED";
                        qInfo() << "Cast ok" << good << "found" << t->found << "described" << t->described << "file refused" << t->refused << "foreign callback refused" << t->foreign << "played" << t->playing << "seek" << t->sought
                                << "paused" << t->paused << "events" << t->notified << m_title;
                        listener->deleteLater();
                        m_test = false;
                    });
                }
            });
            poll->start(1000);
        });
    });
}
