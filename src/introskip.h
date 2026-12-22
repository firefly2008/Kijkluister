// Intro overslaan bij series (4.25).
// - Waar de intro zit: eerst de hoofdstukken in het bestand ("Intro", "Opening"), anders vergelijkt Kijkluister
//   het geluid van de eerste tien minuten met een aflevering ernaast (chromaprint, via ffmpeg). Het langste
//   stuk dat in beide zit is de intro. Uitkomsten worden bewaard in intros.json.
// - MpcPlayer meldt welk bestand speelt en waar; tijdens de intro verschijnt de knop (qml/IntroButton.qml).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QStringList>

#include <functional>

class IntroSkip : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool showButton READ showButton NOTIFY changed)
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY changed)   // "button", "auto" of "off"
    Q_PROPERTY(double introStart READ introStart NOTIFY changed)      // seconden; -1 = onbekend of geen intro
    Q_PROPERTY(double introEnd READ introEnd NOTIFY changed)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)

public:
    struct Range {
        double start = -1;
        double end = -1;
        bool valid() const { return start >= 0 && end > start; }
    };

    explicit IntroSkip(const QString &dataDir, QObject *parent = nullptr);
    static IntroSkip *instance();

    bool showButton() const { return m_show; }
    QString mode() const;
    void setMode(const QString &mode);
    double introStart() const { return m_range.start; }
    double introEnd() const { return m_range.end; }
    double position() const { return m_position; }

    Q_INVOKABLE void setFile(const QString &path);     // dit bestand speelt nu (leeg = niets)
    Q_INVOKABLE void setPosition(double seconds);
    Q_INVOKABLE void skip();                           // de knop

    // Vergelijken van twee geluidsafdrukken: het langste gezamenlijke stuk, per afdruk
    static bool compare(const QList<quint32> &a, const QList<quint32> &b, Range &inA, Range &inB);
    static Range fromChapters(const QString &ffmpegOutput);

Q_SIGNALS:
    void changed();
    void positionChanged();
    void found();                      // zoeken klaar (met of zonder intro)
    void seekRequested(double seconds);

private:
    void setShow(bool show);
    void apply(const QString &path);
    void readChapters(const QString &path);
    void compareNext(const QString &path, QStringList neighbours);
    void fingerprint(const QString &path, std::function<void(const QList<quint32> &)> done);
    void remember(const QString &path, const Range &range);
    void rememberNone(const QString &path);
    void save() const;
    static QString fileKey(const QString &path);
    static QStringList neighbours(const QString &path);

    QString m_dataDir;
    QJsonObject m_known;
    QHash<QString, QList<quint32>> m_prints;
    QObject *m_job = nullptr;          // eigenaar van lopend werk; weg = afgebroken
    QString m_file;
    Range m_range;
    double m_position = 0;
    bool m_show = false;
    bool m_skipped = false;            // automatisch: één keer per aflevering
};
