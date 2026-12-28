// Zenders testen: opent elke zender kort met ffmpeg en kijkt of er beeld of geluid uitkomt, en hoe scherp dat beeld is.
// Nooit meer dan één zender tegelijk per aanbieder (veel abonnementen staan maar één verbinding toe), en
// tijdens kijken of opnemen staat de test stil (held). Wat mislukt, wordt aan het eind nog een keer geprobeerd.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "iptvmodel.h"

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>

class QProcess;

class ChannelTest : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(bool held READ held WRITE setHeld NOTIFY changed)
    Q_PROPERTY(bool finished READ finished NOTIFY changed)      // de laatste test is helemaal afgemaakt
    Q_PROPERTY(bool retrying READ retrying NOTIFY changed)
    Q_PROPERTY(bool unavailable READ unavailable NOTIFY changed)   // ffmpeg ontbreekt en kon niet worden opgehaald
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(int done READ done NOTIFY changed)
    Q_PROPERTY(int working READ working NOTIFY changed)
    Q_PROPERTY(int dead READ dead NOTIFY changed)
    Q_PROPERTY(int refused READ refused NOTIFY changed)
    Q_PROPERTY(int silentProviders READ silentProviders NOTIFY changed)   // aanbieders waarvan niets antwoordde
    Q_PROPERTY(int minutesLeft READ minutesLeft NOTIFY changed)
    Q_PROPERTY(QString current READ current NOTIFY changed)

public:
    explicit ChannelTest(IptvModel *iptv, QObject *parent = nullptr);
    ~ChannelTest() override;

    bool running() const { return m_running; }
    bool held() const { return m_held; }
    void setHeld(bool held);
    bool finished() const { return m_finished; }
    bool retrying() const { return m_running && m_first >= m_total; }
    bool unavailable() const { return m_unavailable; }
    int total() const { return m_total; }
    int done() const { return m_first; }
    int working() const { return m_working; }
    int dead() const { return m_dead; }
    int refused() const { return m_refused; }
    int silentProviders() const { return m_silent; }
    int minutesLeft() const;
    QString current() const { return m_current; }

    // Zie IptvModel::testItems voor scope en group
    Q_INVOKABLE int countFor(const QString &scope, const QString &group = {}) const;
    Q_INVOKABLE void start(const QString &scope, const QString &group = {});
    Q_INVOKABLE void stop();

    struct Result {
        IptvModel::State state = IptvModel::Dead;
        int height = 0;
    };
    static Result judge(const QString &ffmpegOutput);
    Q_INVOKABLE static bool selfTest();

Q_SIGNALS:
    void changed();
    void completed();

private:
    struct Item {
        QString url;
        QString name;
        bool again = false;      // tweede poging
    };
    struct Host {
        QList<Item> queue;
        QList<Item> failed;      // na de eerste poging, voor de tweede ronde
        QHash<QString, IptvModel::State> verdicts;   // na de tweede poging
        int tested = 0;
        int answered = 0;
        QProcess *process = nullptr;
        Item item;
        qint64 readyAt = 0;      // even rust tussen twee zenders, zodat de aanbieder de vorige loslaat
    };
    void launch();
    void next();
    void probe(Host &host);
    void done(const QString &hostName, const QString &output);
    void finish();
    void killAll(bool requeue);

    IptvModel *m_iptv;
    QHash<QString, Host> m_hosts;
    QTimer m_tick;
    bool m_running = false;
    bool m_held = false;
    bool m_finished = false;
    bool m_unavailable = false;
    bool m_wakeOff = false;      // uitgezette zenders opnieuw testen: wat werkt, gaat weer aan
    int m_run = 0;
    int m_total = 0;
    int m_first = 0;
    int m_working = 0;
    int m_dead = 0;
    int m_refused = 0;
    int m_silent = 0;
    qint64 m_activeMs = 0;
    qint64 m_since = 0;
    QString m_current;
    QStringList m_awake;
};
