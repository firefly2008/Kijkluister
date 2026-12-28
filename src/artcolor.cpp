// SPDX-License-Identifier: GPL-2.0-or-later
#include "artcolor.h"

#include <QColor>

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
    return of(Qt::black, Qt::black).size() == 2 && ArtColor::of(QImage()).isEmpty()
        && ambient(green).green() > ambient(green).red() && ambient(green).green() > ambient(green).blue() && accent(green).green() > 150
        && ambient(green).lightnessF() < 0.2 && ambient(grey).hslSaturationF() < 0.1 && ambient(white).lightnessF() < 0.2;
}
