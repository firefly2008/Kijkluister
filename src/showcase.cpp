// SPDX-License-Identifier: GPL-2.0-or-later
#include "showcase.h"

#include "securestore.h"
#include "streamsearch.h"
#include "vod.h"

#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>

namespace {
constexpr int kShown = 8;
constexpr int kCandidates = 24;                   // niet elke titel heeft een breed beeld
constexpr int kEvery = 3 * 3600 * 1000;           // de lijst zelf ververst vod.cpp om de twaalf uur
constexpr int kRetry = 10 * 60 * 1000;

bool hasPicture(const QVariant &item)
{
    return !item.toMap().value(QStringLiteral("backdrop")).toString().isEmpty();
}
}

Showcase::Showcase(const QString &dataDir, Vod *vod, StreamSearch *streams, QObject *parent)
    : QObject(parent)
    , m_dataDir(dataDir)
    , m_vod(vod)
    , m_streams(streams)
{
    connect(&m_refresh, &QTimer::timeout, this, &Showcase::refresh);
    connect(m_vod, &Vod::loaded, this, [this] {
        // Zodra ook de andere soort binnen is
        QTimer::singleShot(0, this, [this] {
            if (m_active && !m_vod->busy()) {
                choose();
            }
        });
    });
    connect(m_vod, &Vod::availableChanged, this, [this] {
        m_queue.clear();
        m_found.clear();
        const auto gone = [this](const QVariant &v) { return !m_vod->hasAccount(v.toMap().value(QStringLiteral("account")).toString()); };
        if (m_items.removeIf(gone) > 0) {
            save();
            Q_EMIT changed();
        }
        if (m_active) {
            QTimer::singleShot(3000, this, &Showcase::refresh);
        }
    });
    // Beeld en tekst van TMDB, in de gekozen taal
    connect(m_streams, &StreamSearch::infoFound, this, [this](const QString &key, const QVariantMap &info) {
        const auto merge = [&](QVariantList &list) {
            for (QVariant &v : list) {
                QVariantMap item = v.toMap();
                if (item.value(QStringLiteral("key")).toString() != key) {
                    continue;
                }
                const QVariantMap before = item;
                for (const QString &name : {QStringLiteral("overview"), QStringLiteral("genres")}) {
                    if (info.contains(name)) {
                        item.insert(name, info.value(name));
                    }
                }
                if (!hasPicture(item) && info.contains(QStringLiteral("backdrop"))) {
                    item.insert(QStringLiteral("backdrop"), info.value(QStringLiteral("backdrop")));
                }
                v = item;
                return item != before;
            }
            return false;
        };
        merge(m_found);
        if (merge(m_items)) {
            save();
            Q_EMIT changed();
        }
    });
}

void Showcase::setActive(bool on)
{
    if (on == m_active) {
        return;
    }
    m_active = on;
    Q_EMIT activeChanged();
    if (!on) {
        m_refresh.stop();
        m_queue.clear();
        return;
    }
    if (!m_loaded) {
        load();
    }
    m_refresh.start(kEvery);
    // De startpagina eerst rustig laten opkomen
    QTimer::singleShot(m_items.isEmpty() ? 500 : 6000, this, &Showcase::refresh);
}

void Showcase::load()
{
    m_loaded = true;
    const QJsonArray saved = QJsonDocument::fromJson(SecureStore::readFile(file())).array();
    for (const QJsonValue &v : saved) {
        const QVariantMap item = v.toObject().toVariantMap();
        if (m_vod->hasAccount(item.value(QStringLiteral("account")).toString())) {
            m_items.append(item);
        }
    }
    if (!m_items.isEmpty()) {
        Q_EMIT changed();
    }
}

void Showcase::save() const
{
    SecureStore::writeFile(file(), QJsonDocument(QJsonArray::fromVariantList(m_items)).toJson(QJsonDocument::Compact));
}

void Showcase::refresh()
{
    if (!m_active || m_running || !m_vod->available()) {
        return;
    }
    m_vod->prepare();
    if (!m_vod->busy()) {
        choose();      // stond nog in het geheugen of op schijf
    }
}

void Showcase::choose()
{
    if (m_running) {
        return;
    }
    m_queue = m_vod->newest(kCandidates);
    m_found.clear();
    m_refresh.start(m_queue.isEmpty() ? kRetry : kEvery);
    if (!m_queue.isEmpty()) {
        m_running = true;
        next();
    }
}

void Showcase::next()
{
    if (!m_active || m_queue.isEmpty() || std::count_if(m_found.cbegin(), m_found.cend(), hasPicture) >= kShown) {
        m_queue.clear();
        m_running = false;
        if (m_active && !m_found.isEmpty()) {
            publish();
            qInfo() << "Showcase:" << m_items.size() << "titles, with picture" << std::count_if(m_items.cbegin(), m_items.cend(), hasPicture);
        }
        return;
    }
    const QVariantMap item = m_queue.takeFirst().toMap();
    const QString key = item.value(QStringLiteral("key")).toString();
    const auto known = std::find_if(m_items.cbegin(), m_items.cend(), [&key](const QVariant &v) { return v.toMap().value(QStringLiteral("key")).toString() == key; });
    if (known != m_items.cend() && hasPicture(*known)) {
        m_found.append(*known);
        next();
        return;
    }
    // Eén titel tegelijk, met een pauze: niet drammen bij de aanbieder
    m_vod->details(item, [this, name = item.value(QStringLiteral("name"))](const QVariantMap &found) {
        QVariantMap out = found;
        out.insert(QStringLiteral("name"), name);
        out.remove(QStringLiteral("episodes"));
        out.remove(QStringLiteral("failed"));
        if (m_vod->hasAccount(out.value(QStringLiteral("account")).toString())) {
            m_found.append(out);
            if (m_streams->ready()) {
                m_streams->info(out);
            }
        }
        QTimer::singleShot(m_streams->ready() ? 900 : 400, this, [this] {
            // De eerste keer meteen laten zien wat er is
            if (m_active && m_items.size() < kShown && std::any_of(m_found.cbegin(), m_found.cend(), hasPicture)) {
                publish();
            }
            next();
        });
    });
}

// Titels met een breed beeld eerst; alleen als er te weinig zijn, vullen posters aan
void Showcase::publish()
{
    QVariantList list = m_found;
    std::stable_partition(list.begin(), list.end(), hasPicture);
    const bool enough = std::count_if(list.cbegin(), list.cend(), hasPicture) >= 3 || !m_queue.isEmpty();
    list.removeIf([enough](const QVariant &v) { return !hasPicture(v) && (enough || v.toMap().value(QStringLiteral("poster")).toString().isEmpty()); });
    list = list.mid(0, kShown);
    if (!list.isEmpty() && list != m_items) {
        m_items = list;
        save();
        Q_EMIT changed();
    }
}
