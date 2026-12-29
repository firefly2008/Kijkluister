// "Verder kijken": films en afleveringen die je in MPC-HC halverwege hebt gestopt.
// MPC-HC onthoudt per bestand waar je was (MediaHistory\<hash>: Filename, FilePosition in ms,
// LastOpened). Dit model leest dat uit en koppelt het aan de bibliotheek voor titel en plaatje.
// Zelfde rollen en functies als AppModel, zodat de rij op het startscherm gewoon werkt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QSettings>
#include <QTimer>
#include <QVariantMap>

class MediaLibrary;
class Vod;

class ResumeModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    // 4.29: ook films en series van de tv-aanbieder (niet in het kinderprofiel)
    Q_PROPERTY(bool withVod READ withVod WRITE setWithVod NOTIFY withVodChanged)

public:
    enum Roles { NameRole = Qt::UserRole + 1, IconRole, AccentRole, PathRole };

    ResumeModel(const QString &dataDir, MediaLibrary *library, Vod *vod, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return int(m_items.size()); }
    bool withVod() const { return m_withVod; }
    void setWithVod(bool on);
    // Een film of serie uit de eigen bibliotheek: rij in dit model, -1 = staat er niet in
    Q_INVOKABLE bool isVod(int row) const { return row >= 0 && row < m_items.size() && m_items.at(row).value(QStringLiteral("kind")) == QLatin1String("vod"); }
    Q_INVOKABLE int rowOf(const QVariantMap &item) const;
    // Verder op een andere pc: plek per bestandsnaam (de map kan daar anders heten)
    QJsonObject exportState() const;
    void mergeState(const QJsonObject &state);

    // Zelfde aanroepen als AppModel (startscherm)
    Q_INVOKABLE QString nameAt(int row) const;
    Q_INVOKABLE bool launch(int row);
    Q_INVOKABLE bool hasCustomIcon(int) const { return false; }
    // Voor het grote tekstvlak bovenaan het startscherm
    int revision() const { return m_revision; }
    Q_INVOKABLE QString iconAt(int row) const { return row >= 0 && row < m_items.size() ? m_items.at(row).value(QStringLiteral("poster")).toString() : QString(); }
    Q_INVOKABLE QString accentAt(int) const { return QStringLiteral("#3a2a30"); }
    Q_INVOKABLE void move(int, int) {}
    // Extra voor de tegel
    Q_INVOKABLE QString backdropAt(int row) const;
    Q_INVOKABLE QString subtitleAt(int row) const;
    Q_INVOKABLE double progressAt(int row) const;
    Q_INVOKABLE void remove(int row);      // uit de rij halen (tot je weer verder kijkt)
    Q_INVOKABLE void refresh();
    // Serie-detail "Hervat": bepaal welke aflevering verder gekeken moet worden.
    // episodes = lib.detail.episodes (op volgorde). Geeft {found, index, label}.
    Q_INVOKABLE QVariantMap continueFor(const QVariantList &episodes) const;

Q_SIGNALS:
    void countChanged();
    void revisionChanged();
    void withVodChanged();
    void vodRequested(const QVariantMap &item);      // titel van de aanbieder gekozen: afspelen gebeurt in QML

private:
    struct Entry {
        QString file;
        qint64 positionMs = 0;
        QString lastOpened;
        bool remote = false;     // van een andere pc
    };
    QList<Entry> merged() const;                     // eigen geschiedenis en die van andere pc's, nieuwste eerst
    QList<Entry> readHistory() const;
    void probeDuration(const QString &file);
    QVariantMap lookup(const QString &file) const;

    QString m_dataDir;
    MediaLibrary *m_library;
    Vod *m_vod;
    bool m_withVod = false;
    QHash<QString, Entry> m_remote;                  // bestandsnaam (kleine letters) -> plek op een andere pc
    QSettings m_settings;
    QList<QVariantMap> m_items;
    QHash<QString, qint64> m_durations;   // bestand -> lengte in ms (uit de bibliotheek of ffmpeg)
    QSet<QString> m_probing;
    QTimer m_refreshTimer;
    int m_revision = 0;
};
