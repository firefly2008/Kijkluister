// Rij "Kijklijst" op de startpagina (4.25): films, series en tv-programma's die je bewaart voor later.
// Per profiel en versleuteld opgeslagen (watchlist*.json), want een zenderadres kan inloggegevens bevatten.
// Bij een tv-programma zoekt Kijkluister zelf de uitzending op: nu, straks of terug te kijken.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QTimer>
#include <QVariantList>

class IptvModel;
class MediaLibrary;

class WatchlistModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    Q_PROPERTY(bool hideAdult READ hideAdult WRITE setHideAdult NOTIFY revisionChanged)   // kinderslot dicht

public:
    enum Roles { NameRole = Qt::UserRole + 1, IconRole, AccentRole, PathRole };
    WatchlistModel(const QString &dataDir, IptvModel *iptv, MediaLibrary *library, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_items.size()); }
    int revision() const { return m_revision; }
    bool hideAdult() const { return m_hideAdult; }
    void setHideAdult(bool hide) { if (hide != m_hideAdult) { m_hideAdult = hide; refresh(); } }
    Q_INVOKABLE QString nameAt(int row) const;
    Q_INVOKABLE QString iconAt(int row) const;        // poster of zenderlogo
    Q_INVOKABLE QString accentAt(int) const { return QStringLiteral("#1f4a44"); }
    Q_INVOKABLE QString pathAt(int row) const;
    Q_INVOKABLE QString backdropAt(int row) const;
    Q_INVOKABLE QString subtitleAt(int row) const;    // "Film · 1999", "Morgen 20:30 · NPO 1"
    Q_INVOKABLE double progressAt(int row) const;    // -1 bij films en series: geen balkje
    // kind: movie, show, vod (titel van de aanbieder, zie item) of tv; bij tv met de uitzending: url, startSecs, stopSecs, isNow, canReplay
    Q_INVOKABLE QVariantMap itemAt(int row) const;
    Q_INVOKABLE bool hasCustomIcon(int) const { return false; }
    Q_INVOKABLE void move(int, int) {}
    Q_INVOKABLE void refresh();

    Q_INVOKABLE bool hasTitle(const QString &path) const;                    // film of serie (pad in de bibliotheek, of vod:sleutel)
    Q_INVOKABLE bool toggleTitle(const QVariantMap &item);                   // true = staat er nu op
    Q_INVOKABLE bool hasProgramme(const QString &title) const;
    Q_INVOKABLE bool toggleProgramme(const QString &title, const QString &channel, const QString &url, const QString &logo);
    Q_INVOKABLE void remove(int row);

Q_SIGNALS:
    void countChanged();
    void revisionChanged();

private:
    QString file() const;
    void load();
    void store(const QVariantList &saved);
    qsizetype find(const QString &key) const;
    bool toggle(const QVariantMap &item);

    QString m_dataDir;
    IptvModel *m_iptv;
    MediaLibrary *m_library;
    QVariantList m_saved;    // zoals opgeslagen, nieuwste eerst
    QVariantList m_items;    // aangevuld met bibliotheek en tv-gids
    QTimer m_timer;
    QTimer m_soon;
    int m_revision = 0;
    bool m_hideAdult = false;
};
