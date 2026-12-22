// Teletekst-ondertiteling 888 bij live tv (4.25).
//
// De speler (Qt Multimedia) kan geen teletekst tonen. Kijkluister haalt de zender daarom op met ffmpeg:
// beeld en geluid gaan ongewijzigd door naar de speler (lokale doorgifte over UDP, net als StreamRelay)
// en de teletekst komt als ruwe gegevens hier binnen. TeletextDecoder leest daar pagina 888 uit; de tekst
// wordt in QML over het beeld gezet. Zo blijft het bij één verbinding met de aanbieder.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QTimer>
#include <array>
#include <functional>

class QProcess;

// EBU-teletekst (ETSI EN 300 706) uit DVB (EN 300 472): alleen wat voor ondertitels nodig is
class TeletextDecoder
{
public:
    // page: 0x888 (de cijfers als hexadecimaal getal). onPage krijgt de tekst als eenvoudige opmaak
    // (<font color>, <br>); leeg = ondertitel weg.
    TeletextDecoder(int page, std::function<void(const QString &)> onPage);
    void feed(const QByteArray &data);
    static int unham84(quint8 value);     // -1 = niet te herstellen

private:
    void packet(const quint8 *p);         // 42 bytes, bits al in gewone volgorde
    void finish();
    QString render() const;

    int m_page;
    std::function<void(const QString &)> m_onPage;
    QByteArray m_buffer;
    bool m_receiving = false;
    int m_charset = 0;
    std::array<std::array<quint8, 40>, 26> m_rows{};   // 0 = leeg
    QHash<int, QChar> m_enhanced;                       // rij * 40 + kolom -> teken met accent (X/26)
    QString m_last;
};

class TeletextSubtitles : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString text READ text NOTIFY textChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    // De speler loopt iets achter op de ontvangst: zoveel milliseconden wachten met tonen
    Q_PROPERTY(int delayMs READ delayMs WRITE setDelayMs NOTIFY delayChanged)

public:
    explicit TeletextSubtitles(QObject *parent = nullptr);
    ~TeletextSubtitles() override;

    QString text() const { return m_text; }
    bool active() const { return m_process != nullptr; }
    int delayMs() const { return m_delay; }
    void setDelayMs(int ms);

    // Zoekt eerst of de zender teletekst heeft; daarna ready(adres voor de speler) of unavailable(reden)
    Q_INVOKABLE void start(const QString &url);
    Q_INVOKABLE void stop();

Q_SIGNALS:
    void textChanged();
    void activeChanged();
    void delayChanged();
    void ready(const QString &url, const QString &relay);
    void unavailable(const QString &url, const QString &reason);   // "none" (geen teletekst) of "error"

private:
    void launch(const QString &url, int stream);
    void show(const QString &text);

    QProcess *m_process = nullptr;
    QObject *m_probe = nullptr;      // eigenaar van de lopende vraag aan ffmpeg
    QString m_text;
    QTimer m_clear;
    int m_delay = 900;
    int m_run = 0;
};
