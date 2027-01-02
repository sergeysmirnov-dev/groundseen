// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/hint_signs.h"

#include "models/hint_search.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace {

constexpr double kSignPx = 44;
constexpr double kTilePx = 256;
// While the map zooms, the signs come apart in steps and not at every moment.
constexpr double kZoomStep = 0.5;

// On a square map of the world whose side is 1.
struct WorldPoint {
    double x = 0;
    double y = 0;
};

WorldPoint worldPointOf(const QGeoCoordinate &coordinate)
{
    const double latitude = coordinate.latitude() * std::numbers::pi / 180;
    return {coordinate.longitude() / 360 + 0.5, 0.5 - std::asinh(std::tan(latitude)) / (2 * std::numbers::pi)};
}

double wayBetween(const WorldPoint &a, const WorldPoint &b)
{
    return std::hypot(a.x - b.x, a.y - b.y);
}

} // namespace

void HintSigns::setHints(const QList<HintItem> &hints)
{
    if (m_hints == hints)
        return;
    m_hints = hints;
    emit hintsChanged();
    update();
}

void HintSigns::setZoomLevel(double zoomLevel)
{
    if (m_zoomLevel == zoomLevel)
        return;
    m_zoomLevel = zoomLevel;
    emit zoomLevelChanged();
    const double usedZoom = std::floor(zoomLevel / kZoomStep) * kZoomStep;
    if (std::exchange(m_usedZoom, usedZoom) != usedZoom)
        update();
}

void HintSigns::update()
{
    struct Sign {
        HintSignItem item;
        WorldPoint point;
        double farthest = 0;
    };
    const double reach = kSignPx / (kTilePx * std::exp2(m_usedZoom));
    std::vector<Sign> signs;
    for (int i = 0; i < int(m_hints.size()); ++i) {
        const HintItem &hint = m_hints[i];
        if (!hint.coordinate.isValid() || hint.verdict != HintSearch::Unchecked)
            continue;
        const WorldPoint point = worldPointOf(hint.coordinate);
        const auto closest = std::ranges::min_element(signs, {}, [&](const Sign &sign) { return wayBetween(sign.point, point); });
        // A sign stays where its first hint is, so it does not move when the search finds more.
        if (closest == signs.end() || wayBetween(closest->point, point) > reach) {
            signs.push_back({.item = {.coordinate = hint.coordinate, .count = 1, .best = i, .percent = hint.percent},
                             .point = point});
            continue;
        }
        ++closest->item.count;
        closest->farthest = std::max(closest->farthest, wayBetween(closest->point, point));
        if (hint.percent > closest->item.percent) {
            closest->item.best = i;
            closest->item.percent = hint.percent;
        }
    }

    QList<HintSignItem> items;
    for (Sign &sign : signs) {
        if (sign.farthest > 0) {
            const double zoom = std::log2(kSignPx / (kTilePx * sign.farthest));
            sign.item.splitZoom = (std::floor(zoom / kZoomStep) + 1) * kZoomStep;
        }
        items.append(sign.item);
    }
    if (m_signs == items)
        return;
    m_signs = items;
    emit signsChanged();
}
