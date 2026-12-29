// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/site_route.h"

#include "coverage/site_route.h"

#include <QtMath>

#include <algorithm>
#include <cmath>

using namespace groundseen;

void SiteRoute::setCoverage(CoverageCheck *coverage)
{
    if (m_coverage == coverage)
        return;
    if (m_coverage)
        m_coverage->disconnect(this);
    m_coverage = coverage;
    if (m_coverage) {
        connect(m_coverage, &CoverageCheck::cameraChanged, this, &SiteRoute::update);
        connect(m_coverage, &CoverageCheck::flightChanged, this, &SiteRoute::update);
        connect(m_coverage, &CoverageCheck::requiredCmPerPixelChanged, this, &SiteRoute::changed);
        connect(m_coverage, &CoverageCheck::coverageChanged, this, [this] {
            if (m_onlyGaps)
                update();
        });
    }
    update();
}

void SiteRoute::setPlan(FlightPlan *plan)
{
    if (m_plan == plan)
        return;
    m_plan = plan;
    emit changed();
}

void SiteRoute::setArea(const QList<QGeoCoordinate> &area)
{
    if (m_area == area)
        return;
    m_area = area;
    update();
}

void SiteRoute::setLine(const QList<QGeoCoordinate> &line)
{
    if (m_line == line)
        return;
    m_line = line;
    update();
}

void SiteRoute::setOnlyGaps(bool onlyGaps)
{
    if (m_onlyGaps == onlyGaps)
        return;
    m_onlyGaps = onlyGaps;
    update();
}

void SiteRoute::setHeightM(double heightM)
{
    if (m_heightM == heightM || !(heightM > 0))
        return;
    m_heightM = heightM;
    update();
}

void SiteRoute::setOverlapPercent(int percent)
{
    percent = std::clamp(percent, 0, 90);
    if (m_overlapPercent == percent)
        return;
    m_overlapPercent = percent;
    update();
}

void SiteRoute::apply()
{
    if (!m_plan || !isPossible())
        return;
    m_plan->keepRouteAsLine();
    m_plan->clearRoute();
    m_plan->setHeightM(m_heightM);
    m_plan->setRoutePath(m_path);
}

double SiteRoute::viewAngleDeg() const
{
    return m_coverage ? m_coverage->currentFovDeg() : 0;
}

double SiteRoute::frameWidthM() const
{
    return 2 * m_heightM * std::tan(qDegreesToRadians(viewAngleDeg()) / 2);
}

double SiteRoute::cmPerPixel() const
{
    return m_coverage ? frameWidthM() * 100 / m_coverage->usedSize().width() : 0;
}

bool SiteRoute::isDetailed() const
{
    return m_coverage && cmPerPixel() <= m_coverage->requiredCmPerPixel();
}

double SiteRoute::lengthM() const
{
    return PlanLineItem{.path = m_path}.lengthM();
}

void SiteRoute::update()
{
    m_path.clear();
    m_tooLong = false;
    const double stripM = frameWidthM() * (100 - m_overlapPercent) / 100;
    if (m_onlyGaps) {
        const auto path = m_coverage ? m_coverage->routeOverGaps(stripM, FlightPlan::kMaxPoints / 2)
                                     : QList<QGeoCoordinate>();
        m_tooLong = !path;
        m_path = path.value_or(QList<QGeoCoordinate>());
    } else if (!m_line.isEmpty()) {
        m_tooLong = m_line.size() > FlightPlan::kMaxPoints;
        if (!m_tooLong)
            m_path = m_line;
    } else if (!m_area.isEmpty() && stripM > 0) {
        const LocalFrame frame({m_area.first().latitude(), m_area.first().longitude()});
        std::vector<GroundPoint> corners;
        for (const QGeoCoordinate &corner : std::as_const(m_area))
            corners.push_back(frame.toGround({corner.latitude(), corner.longitude()}));
        for (const GroundPoint &point : routeOver(corners, stripM)) {
            const GeoPoint place = frame.toGeo(point);
            m_path.append(QGeoCoordinate(place.latitudeDeg, place.longitudeDeg));
        }
        m_tooLong = m_path.size() > FlightPlan::kMaxPoints;
        if (m_tooLong)
            m_path.clear();
    }
    emit changed();
}
