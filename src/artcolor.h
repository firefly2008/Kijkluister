// Kleur uit een poster of achtergrond (Films en Series): een donkere tint voor het hele scherm en een
// lichte accentkleur voor knoppen. MediaBackdrop.qml levert een heel klein plaatje aan (grabToImage).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QImage>
#include <QObject>
#include <QVariantMap>

class ArtColor : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    // { ambient, accent }: op ambient is witte tekst altijd leesbaar, op accent donkere tekst.
    // Leeg bij een onbruikbaar plaatje
    Q_INVOKABLE static QVariantMap of(const QImage &image);
    // Kleur van de rand van een logo dat zijn eigen effen vlak heeft; leeg bij een doorzichtig logo.
    // Een tegel in die kleur loopt naadloos over in het logo (thema's Google TV en Apple TV)
    Q_INVOKABLE static QString plateOf(const QString &source);
    static QString plate(const QImage &image);
    Q_INVOKABLE static bool selfTest();
};
