// Rij "Opnames" op de startpagina (4.24): je opnames, nieuwste eerst, met "Nieuw" of "Gezien".
// Een opname kijken gaat via MPC-HC (verder kijken onthoudt MPC-HC zelf); "Gezien" wordt per
// opname bewaard in settings.ini zodra je hem opent.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QSet>
#include <QVariantList>

class Recorder;

class RecordingsModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)

public:
    enum Roles { NameRole = Qt::UserRole + 1, IconRole, AccentRole, PathRole };
    explicit RecordingsModel(Recorder *recorder, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_items.size()); }
    int revision() const { return m_revision; }
    Q_INVOKABLE QString nameAt(int row) const;
    Q_INVOKABLE QString iconAt(int) const { return QStringLiteral("glyph:\uE7C8"); }
    Q_INVOKABLE QString accentAt(int) const { return QStringLiteral("#5c1f2a"); }
    Q_INVOKABLE QString pathAt(int row) const;        // bestandspad
    Q_INVOKABLE QString subtitleAt(int row) const;
    Q_INVOKABLE bool watchedAt(int row) const;
    Q_INVOKABLE bool hasCustomIcon(int) const { return false; }
    Q_INVOKABLE void move(int, int) {}
    Q_INVOKABLE bool launch(int row);
    Q_INVOKABLE void setWatched(int row, bool watched);
    Q_INVOKABLE bool remove(int row);
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void countChanged();
    void revisionChanged();

private:
    void saveWatched() const;
    Recorder *m_recorder;
    QVariantList m_items;
    QSet<QString> m_watched;
    int m_revision = 0;
};
