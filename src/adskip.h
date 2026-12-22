// Reclame overslaan in opnames (4.26).
// - Na een opname zoekt ffmpeg rustig op de achtergrond naar plekken waar het beeld even zwart én het stil is.
//   Zo'n plek zit tussen twee reclamespotjes. Liggen er een paar vlak achter elkaar, met lengtes zoals spotjes die
//   hebben (10, 15, 20, 30 seconden…), dan is dat een reclameblok. Uitkomsten worden bewaard in adbreaks.json.
// - Tijdens het blok verschijnt de knop "Reclame overslaan" (qml/IntroButton.qml).
// - Geen blok gevonden (niet elke zender laat zwart beeld zien): dezelfde toets springt een minuut vooruit.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPair>
#include <QStringList>

class QProcess;

class AdSkip : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool showButton READ showButton NOTIFY changed)
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY changed)   // "button", "auto" of "off"
    Q_PROPERTY(int blockCount READ blockCount NOTIFY changed)
    Q_PROPERTY(bool playing READ playing NOTIFY changed)               // er speelt nu een opname

public:
    using Blocks = QList<QPair<double, double>>;   // begin en eind in seconden

    explicit AdSkip(const QString &dataDir, QObject *parent = nullptr);
    ~AdSkip() override;
    static AdSkip *instance();

    void setFolder(const QString &folder) { m_folder = folder; }
    bool isRecording(const QString &path) const;

    bool showButton() const { return m_show; }
    QString mode() const;
    void setMode(const QString &mode);
    int blockCount() const { return int(m_blocks.size()); }
    bool playing() const { return !m_file.isEmpty(); }
    Q_INVOKABLE double position() const { return m_position; }
    Q_INVOKABLE double blockStart(int i) const { return i >= 0 && i < m_blocks.size() ? m_blocks.at(i).first : -1; }
    Q_INVOKABLE double blockEnd(int i) const { return i >= 0 && i < m_blocks.size() ? m_blocks.at(i).second : -1; }

    Q_INVOKABLE void setFile(const QString &path);     // deze opname speelt nu (leeg = niets)
    Q_INVOKABLE void setPosition(double seconds);
    Q_INVOKABLE void skip();                           // de knop: naar het einde van het blok
    Q_INVOKABLE void jump();                           // de toets: einde van het blok, of een minuut vooruit
    Q_INVOKABLE void scan(const QString &path);        // klaarzetten om te doorzoeken

    // Van losse overgangen (zwart begin, zwart eind) naar reclameblokken
    static Blocks blocksFrom(QList<QPair<double, double>> cuts);
    Q_INVOKABLE static bool selfTest();

Q_SIGNALS:
    void changed();
    void scanned(const QString &path, int blocks);
    void seekRequested(double seconds);

private:
    void startNext();
    void readLine(const QString &line);
    Blocks quietCuts() const;   // momenten die zwart én stil zijn
    void finishScan(bool ok);
    void apply(const Blocks &blocks);
    void setShow(bool show);
    int blockAt(double seconds) const;
    static QString fileKey(const QString &path);
    static QJsonValue toJson(const Blocks &blocks);
    static Blocks fromJson(const QJsonValue &value);

    QString m_dataDir;
    QString m_folder;
    QJsonObject m_known;
    QStringList m_queue;
    QProcess *m_process = nullptr;
    QString m_scanning;
    QByteArray m_rest;
    QList<QPair<double, double>> m_black;
    QList<QPair<double, double>> m_silent;
    double m_silentFrom = -1;

    QString m_file;
    Blocks m_blocks;
    double m_position = 0;
    int m_autoDone = -1;
    bool m_show = false;
};
