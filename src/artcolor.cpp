// SPDX-License-Identifier: GPL-2.0-or-later
#include "artcolor.h"

#include <QColor>
#include <QFileInfo>
#include <QDateTime>
#include <QHash>
#include <QUrl>

#include <algorithm>
#include <array>

QVariantMap ArtColor::of(const QImage &image)
{
    if (image.isNull()) {
        return {};
    }
    const QImage img = image.width() * image.height() > 64 * 64 ? image.scaled(64, 64) : image;
    // De tint die het meest voorkomt, waarbij felle punten zwaarder tellen dan grijze en donkere
    constexpr int kBins = 24;
    std::array<double, kBins> bins{};
    double colour = 0;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            const QColor c = img.pixelColor(x, y);
            const double weight = c.hsvSaturationF() * c.valueF() * c.alphaF();
            if (c.hsvHueF() >= 0) {
                bins[std::min(kBins - 1, int(c.hsvHueF() * kBins))] += weight;
            }
            colour += weight;
        }
    }
    const auto around = [&bins](int i) { return bins[(i + kBins - 1) % kBins] / 2 + bins[i] + bins[(i + 1) % kBins] / 2; };
    int best = 0;
    for (int i = 1; i < kBins; ++i) {
        if (around(i) > around(best)) {
            best = i;
        }
    }
    const float hue = float((best + 0.5) / kBins);
    const double strength = colour / (img.width() * img.height());   // 0 = zwart-wit
    const bool grey = strength < 0.04;
    return {{QStringLiteral("ambient"), QColor::fromHslF(hue, grey ? 0.05f : float(std::clamp(strength * 1.1, 0.14, 0.45)), 0.13f)},
            {QStringLiteral("accent"), grey ? QColor(0xd5, 0xd8, 0xde) : QColor::fromHslF(hue, float(std::clamp(strength * 2, 0.55, 0.9)), 0.70f)}};
}

QString ArtColor::plate(const QImage &image)
{
    if (image.width() < 16 || image.height() < 16) {
        return {};
    }
    // Het midden van elke zijde: de hoeken zijn vaak afgerond en dus doorzichtig
    QList<QColor> edge;
    for (int n = 3; n <= 5; ++n) {
        const int x = image.width() * n / 8, y = image.height() * n / 8, d = 1 + image.width() / 64;
        edge << image.pixelColor(x, d) << image.pixelColor(x, image.height() - 1 - d) << image.pixelColor(d, y) << image.pixelColor(image.width() - 1 - d, y);
    }
    int r = 0, g = 0, b = 0;
    for (const QColor &c : std::as_const(edge)) {
        if (c.alpha() < 240 || std::abs(c.red() - edge.first().red()) > 20 || std::abs(c.green() - edge.first().green()) > 20 || std::abs(c.blue() - edge.first().blue()) > 20) {
            return {};
        }
        r += c.red();
        g += c.green();
        b += c.blue();
    }
    const int n = int(edge.size());
    return QColor(r / n, g / n, b / n).name();
}

QString ArtColor::plateOf(const QString &source)
{
    static QHash<QString, QString> known;
    const QUrl url(source);
    const QString path = url.scheme() == QLatin1String("qrc") ? QLatin1Char(':') + url.path() : url.isLocalFile() ? url.toLocalFile() : QString();
    if (path.isEmpty()) {
        return {};
    }
    const QString key = path + QString::number(QFileInfo(path).lastModified().toMSecsSinceEpoch());
    if (!known.contains(key)) {
        known.insert(key, plate(QImage(path)));
    }
    return known.value(key);
}

bool ArtColor::selfTest()
{
    const auto of = [](const QColor &a, const QColor &b) {
        QImage img(20, 20, QImage::Format_RGB32);
        img.fill(a);
        for (int y = 0; y < 6; ++y) {
            for (int x = 0; x < 20; ++x) {
                img.setPixelColor(x, y, b);
            }
        }
        return ArtColor::of(img);
    };
    const auto ambient = [](const QVariantMap &m) { return m.value(QStringLiteral("ambient")).value<QColor>(); };
    const auto accent = [](const QVariantMap &m) { return m.value(QStringLiteral("accent")).value<QColor>(); };
    const QVariantMap green = of(QColor(20, 120, 40), QColor(90, 90, 90));
    const QVariantMap grey = of(QColor(128, 128, 128), Qt::black);
    const QVariantMap white = of(Qt::white, Qt::white);
    QImage logo(64, 64, QImage::Format_ARGB32);
    logo.fill(QColor(200, 10, 20));
    logo.setPixelColor(0, 0, Qt::transparent);
    const bool plates = plate(logo) == QLatin1String("#c80a14") && (logo.fill(Qt::transparent), plate(logo).isEmpty());
    return plates && of(Qt::black, Qt::black).size() == 2 && ArtColor::of(QImage()).isEmpty()
        && ambient(green).green() > ambient(green).red() && ambient(green).green() > ambient(green).blue() && accent(green).green() > 150
        && ambient(green).lightnessF() < 0.2 && ambient(grey).hslSaturationF() < 0.1 && ambient(white).lightnessF() < 0.2;
}
