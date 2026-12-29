// Rij "Aanbevolen op tv" op de startpagina (4.25): programma's van nu en de komende dag die passen bij
// wat je kijkt (zie iptvrecommend.cpp).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QElapsedTimer>
#include <QTimer>
#include <QVariantList>

class IptvModel;

class Ratings;
class Vod;

class RecommendModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool withVod READ withVod WRITE setWithVod NOTIFY withVodChanged)   // titels van de tv-aanbieder; niet in een kinderprofiel
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)

public:
    enum Roles { NameRole = Qt::UserRole + 1, IconRole, AccentRole, PathRole };
    explicit RecommendModel(IptvModel *iptv, Ratings *ratings, Vod *vod, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_items.size()); }
    int revision() const { return m_revision; }
    bool withVod() const { return m_withVod; }
    void setWithVod(bool on);
    Q_INVOKABLE QString nameAt(int row) const;        // titel van het programma
    Q_INVOKABLE QString iconAt(int row) const;        // logo van de zender
    Q_INVOKABLE QString accentAt(int) const { return QStringLiteral("#3b2a5c"); }
    Q_INVOKABLE QString pathAt(int row) const;
    Q_INVOKABLE QString subtitleAt(int row) const;    // "Nu · NPO 1 · Je kijkt dit vaker"
    Q_INVOKABLE QString backdropAt(int row) const { return itemAt(row).value(QStringLiteral("backdrop")).toString(); }
    Q_INVOKABLE double progressAt(int row) const;
    Q_INVOKABLE QVariantMap itemAt(int row) const;
    Q_INVOKABLE bool hasCustomIcon(int) const { return false; }
    Q_INVOKABLE void move(int, int) {}
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void countChanged();
    void revisionChanged();
    void withVodChanged();

private:
    IptvModel *m_iptv;
    Ratings *m_ratings;
    Vod *m_vod;
    bool m_withVod = false;
    QElapsedTimer m_prepared;
    QVariantList m_items;
    QTimer m_timer;
    QTimer m_soon;
    int m_revision = 0;
};
