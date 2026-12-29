// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/route.h"

#include <QGeoCoordinate>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

struct RoutePointItem {
    Q_GADGET
    QML_VALUE_TYPE(routePointItem)
    Q_PROPERTY(QGeoCoordinate coordinate MEMBER coordinate)
    Q_PROPERTY(double heightM MEMBER heightM)

public:
    QGeoCoordinate coordinate;
    double heightM = 0; // above the takeoff point

    bool operator==(const RoutePointItem &) const = default;
};

// Something on the ground that the user drew or read from a file: a road, a pipeline, a border.
struct PlanLineItem {
    Q_GADGET
    QML_VALUE_TYPE(planLineItem)
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(QList<QGeoCoordinate> path MEMBER path)
    Q_PROPERTY(bool closed MEMBER closed)
    Q_PROPERTY(double lengthM READ lengthM)
    Q_PROPERTY(double areaM2 READ areaM2) // 0 for a line
    // Half way along a line, inside an area.
    Q_PROPERTY(QGeoCoordinate namePlace READ namePlace)

public:
    QString name;
    QList<QGeoCoordinate> path;
    bool closed = false; // the border of an area

    double lengthM() const;
    double areaM2() const;
    QGeoCoordinate namePlace() const;
    bool operator==(const PlanLineItem &) const = default;
};

// The next flight: a route, an area that the drone must not leave and lines on the ground. It
// does not belong to a recording. Saved after every change, so it is still there the next time.
class FlightPlan : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QList<RoutePointItem> route READ route NOTIFY routeChanged)
    Q_PROPERTY(QList<QGeoCoordinate> routePath READ routePath WRITE setRoutePath NOTIFY routeChanged)
    // Of the new points. A change sets the height of all points.
    Q_PROPERTY(double heightM READ heightM WRITE setHeightM NOTIFY routeChanged)
    // Zero leaves the speed to the autopilot.
    Q_PROPERTY(double speedMps READ speedMps WRITE setSpeedMps NOTIFY routeChanged)
    Q_PROPERTY(bool returnsHome READ returnsHome WRITE setReturnsHome NOTIFY routeChanged)
    // With the known ways to the first point and home.
    Q_PROPERTY(double lengthM READ lengthM NOTIFY waysChanged)

    // Where the drone begins and where it returns to. Not a part of the saved plan.
    Q_PROPERTY(QGeoCoordinate start READ start WRITE setStart NOTIFY waysChanged)
    Q_PROPERTY(QGeoCoordinate home READ home WRITE setHome NOTIFY waysChanged)
    // Two places each, or empty when the way is not known.
    Q_PROPERTY(QList<QGeoCoordinate> wayThere READ wayThere NOTIFY waysChanged)
    Q_PROPERTY(QList<QGeoCoordinate> wayBack READ wayBack NOTIFY waysChanged)

    // Corners, empty when there is no fence.
    Q_PROPERTY(QList<QGeoCoordinate> fence READ fence WRITE setFence NOTIFY fenceChanged)

    Q_PROPERTY(QList<PlanLineItem> lines READ lines NOTIFY linesChanged)

    Q_PROPERTY(int heightLimitM READ heightLimitM WRITE setHeightLimitM NOTIFY heightLimitMChanged)
    // What is wrong with the plan, for the user.
    Q_PROPERTY(QStringList problems READ problems NOTIFY problemsChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY errorTextChanged)

public:
    explicit FlightPlan(QObject *parent = nullptr);

    Q_INVOKABLE void movePoint(int index, const QGeoCoordinate &coordinate);
    Q_INVOKABLE void setPointHeight(int index, double heightM);
    Q_INVOKABLE void removePoint(int index);
    Q_INVOKABLE void clearRoute();
    // A line without a name gets one with a number.
    Q_INVOKABLE void addLine(const QList<QGeoCoordinate> &path, const QString &name = {}, bool closed = false);
    Q_INVOKABLE void renameLine(int index, const QString &name);
    // Makes an area out of a line.
    Q_INVOKABLE void closeLine(int index);
    Q_INVOKABLE void removeLine(int index);
    // Writes the texts again in the current language.
    Q_INVOKABLE void retranslate();

    QList<RoutePointItem> route() const { return m_route; }
    QList<QGeoCoordinate> routePath() const;
    // The points at the beginning that did not move keep their height.
    void setRoutePath(const QList<QGeoCoordinate> &path);
    double heightM() const { return m_heightM; }
    void setHeightM(double heightM);
    double speedMps() const { return m_speedMps; }
    void setSpeedMps(double speedMps);
    bool returnsHome() const { return m_returnsHome; }
    void setReturnsHome(bool returnsHome);
    double lengthM() const;
    QGeoCoordinate start() const { return m_start; }
    void setStart(const QGeoCoordinate &start);
    QGeoCoordinate home() const { return m_home; }
    void setHome(const QGeoCoordinate &home);
    QList<QGeoCoordinate> wayThere() const;
    QList<QGeoCoordinate> wayBack() const;

    QList<QGeoCoordinate> fence() const { return m_fence; }
    void setFence(const QList<QGeoCoordinate> &corners);

    QList<PlanLineItem> lines() const { return m_lines; }

    int heightLimitM() const { return m_heightLimitM; }
    void setHeightLimitM(int heightM);
    QStringList problems() const { return m_problems; }
    QString errorText() const { return m_errorText; }

    static constexpr qsizetype kMaxPoints = 500;
    // For something that is about to replace the route.
    void keepRouteAsLine();
    // Saved once, unlike the same lines added one by one.
    void addLines(const QList<PlanLineItem> &lines);
    groundseen::Route plannedRoute() const;
    void setPlannedRoute(const groundseen::Route &route);

signals:
    void routeChanged();
    void waysChanged(); // together with routeChanged and when the start or home is another place
    void fenceChanged();
    void linesChanged();
    void heightLimitMChanged();
    void problemsChanged();
    void errorTextChanged();

private:
    void load();
    void save();
    void updateProblems();
    void setErrorText(const QString &text);

    QList<RoutePointItem> m_route;
    double m_heightM = 40;
    double m_speedMps = 0;
    bool m_returnsHome = true;
    QGeoCoordinate m_start;
    QGeoCoordinate m_home;
    QList<QGeoCoordinate> m_fence;
    QList<PlanLineItem> m_lines;
    int m_heightLimitM = 120;
    QStringList m_problems;
    QString m_errorText;
};
