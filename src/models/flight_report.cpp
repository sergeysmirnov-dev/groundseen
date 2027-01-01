// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/flight_report.h"

#include "core/geo.h"
#include "models/flight_notes.h"
#include "models/number_text.h"

#include <QCoreApplication>
#include <QLineF>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>

#include <algorithm>
#include <cmath>

using namespace groundseen;

namespace {

constexpr int kDotsPerInch = 300;
constexpr double kMarginMm = 15;
constexpr double kFooterMm = 10;
constexpr qsizetype kMaxGaps = 10;

const QColor kTextColor(0x20, 0x24, 0x2a);
const QColor kMutedColor(0x68, 0x70, 0x7a);
const QColor kLineColor(0xc8, 0xcd, 0xd3);
const QColor kTrackColor(0x17, 0x69, 0xc4);
const QColor kWarningColor(0xc4, 0x62, 0x00);
const QColor kFoundColor(0x5b, 0x8c, 0x00); // people and clues from the videos

struct ReportText {
    Q_DECLARE_TR_FUNCTIONS(FlightReport)
};

constexpr double mm(double value)
{
    return value * kDotsPerInch / 25.4;
}

constexpr double kMarkRadius = mm(2.2);

QString clockText(double seconds)
{
    const auto whole = qint64(seconds);
    const QString minutesAndSeconds = QStringLiteral("%1:%2")
        .arg(whole / 60 % 60, whole >= 3600 ? 2 : 1, 10, QLatin1Char('0'))
        .arg(whole % 60, 2, 10, QLatin1Char('0'));
    return whole >= 3600 ? QStringLiteral("%1:%2").arg(whole / 3600).arg(minutesAndSeconds)
                         : minutesAndSeconds;
}

QString distanceText(double meters)
{
    return meters < 1000 ? ReportText::tr("%1 m").arg(numberText(meters, 0))
                         : ReportText::tr("%1 km").arg(numberText(meters / 1000, 1));
}

QString areaText(double squareMeters)
{
    return squareMeters < 10'000 ? ReportText::tr("%1 m²").arg(numberText(squareMeters, 0))
                                 : ReportText::tr("%1 ha").arg(numberText(squareMeters / 10'000, 1));
}

// Places the given coordinates into a frame on the page, north is up.
class PageMap
{
public:
    PageMap(const QList<QGeoCoordinate> &places, const QRectF &frame)
        : m_frame({places.first().latitude(), places.first().longitude()})
    {
        QPolygonF points;
        for (const QGeoCoordinate &place : places)
            points.append(metersOf(place));
        const QRectF bounds = points.boundingRect();
        // The lower margin is wider: the scale bar is there.
        const QRectF inside = frame.adjusted(mm(6), mm(6), -mm(6), -mm(12));
        m_scale = std::min(inside.width() / std::max(bounds.width(), 10.0),
                           inside.height() / std::max(bounds.height(), 10.0));
        m_offset = inside.center() - bounds.center() * m_scale;
    }

    QPointF toPage(const QGeoCoordinate &place) const { return metersOf(place) * m_scale + m_offset; }
    double dotsPerMeter() const { return m_scale; }

private:
    QPointF metersOf(const QGeoCoordinate &place) const
    {
        const GroundPoint point = m_frame.toGround({place.latitude(), place.longitude()});
        return {point.eastM, -point.northM};
    }

    LocalFrame m_frame;
    double m_scale = 1;
    QPointF m_offset;
};

// Draws from top to bottom and starts a new page when the next part does not fit.
class ReportPainter
{
    Q_DECLARE_TR_FUNCTIONS(FlightReport)

public:
    ReportPainter(QPdfWriter &writer, const FlightReport &report)
        : m_writer(writer), m_report(report), m_painter(&writer)
    {
    }

    bool isActive() const { return m_painter.isActive(); }

    bool draw()
    {
        drawFooter();
        drawHeading();
        drawFacts();
        drawTrack();
        drawAltitude();
        drawCoverage();
        drawEvents();
        drawMarkers();
        drawNote();
        return m_painter.end();
    }

private:
    double pageWidth() const { return m_writer.width(); }
    double pageBottom() const { return m_writer.height() - mm(kFooterMm); }

    void setFont(double points, const QColor &color, bool bold = false)
    {
        QFont font = m_painter.font();
        font.setPointSizeF(points);
        font.setBold(bold);
        m_painter.setFont(font);
        m_painter.setPen(color);
    }

    double textHeight(const QString &text, double width) const
    {
        return m_painter.boundingRect(QRectF(0, 0, width, mm(200)), Qt::TextWordWrap, text).height();
    }

    void ensureSpace(double height)
    {
        if (m_y + height <= pageBottom())
            return;
        m_writer.newPage();
        ++m_page;
        m_y = 0;
        drawFooter();
    }

    void drawFooter()
    {
        setFont(8, kMutedColor);
        const QRectF area(0, m_writer.height() - mm(6), pageWidth(), mm(6));
        m_painter.drawText(area, Qt::AlignLeft | Qt::AlignBottom,
                           tr("%1 %2, from %3").arg(QCoreApplication::applicationName(),
                                                    QCoreApplication::applicationVersion(),
                                                    m_report.logName));
        m_painter.drawText(area, Qt::AlignRight | Qt::AlignBottom, tr("Page %1").arg(m_page));
    }

    void drawSectionTitle(const QString &title, double spaceForContent)
    {
        ensureSpace(mm(14) + spaceForContent);
        m_y += mm(6);
        setFont(12, kTextColor, true);
        m_painter.drawText(QRectF(0, m_y, pageWidth(), mm(7)), Qt::AlignLeft | Qt::AlignVCenter, title);
        m_y += mm(8);
    }

    void drawHeading()
    {
        setFont(20, kTextColor, true);
        m_painter.drawText(QRectF(0, m_y, pageWidth(), mm(10)), Qt::AlignLeft | Qt::AlignVCenter,
                           tr("Flight report"));
        m_y += mm(11);
        setFont(12, kMutedColor);
        m_painter.drawText(QRectF(0, m_y, pageWidth(), mm(6)), Qt::AlignLeft | Qt::AlignVCenter,
                           m_report.title);
        m_y += mm(10);
    }

    void drawFacts()
    {
        const FlightSummary &summary = m_report.summary;
        const QString unknown = QStringLiteral("–");
        const auto warnings = std::ranges::count_if(m_report.events, &EventItem::warning);
        const QList<std::pair<QString, QString>> facts{
            {tr("Duration"), clockText(m_report.durationS)},
            {tr("Distance"), distanceText(summary.distanceM)},
            {tr("Highest above takeoff point"),
             summary.maxAltitudeAboveHomeM ? tr("%1 m").arg(*summary.maxAltitudeAboveHomeM, 0, 'f', 0) : unknown},
            {tr("Highest speed"),
             summary.maxGroundSpeedMps ? tr("%1 m/s").arg(numberText(*summary.maxGroundSpeedMps, 1)) : unknown},
            {tr("Battery"), summary.batteryStartPercent && summary.batteryEndPercent
                 ? tr("%1% to %2%").arg(*summary.batteryStartPercent).arg(*summary.batteryEndPercent)
                 : unknown},
            {tr("Warnings"), QString::number(warnings)},
            // For a flight register, filled in by hand.
            {tr("Operator"), QString()},
            {tr("Aircraft"), QString()},
        };

        const double columnWidth = pageWidth() / 2;
        const double rowHeight = mm(7);
        for (qsizetype i = 0; i < facts.size(); ++i) {
            const double x = i % 2 == 0 ? 0 : columnWidth;
            const double y = m_y + double(i / 2) * rowHeight;
            const QRectF nameArea(x, y, mm(48), rowHeight);
            const QRectF valueArea(x + mm(50), y, columnWidth - mm(55), rowHeight);
            setFont(10, kMutedColor);
            m_painter.drawText(nameArea, Qt::AlignLeft | Qt::AlignVCenter, facts[i].first);
            if (facts[i].second.isEmpty()) {
                m_painter.setPen(QPen(kLineColor, mm(0.2)));
                m_painter.drawLine(valueArea.bottomLeft() - QPointF(0, mm(1.5)),
                                   valueArea.bottomRight() - QPointF(0, mm(1.5)));
            } else {
                setFont(10, kTextColor, true);
                m_painter.drawText(valueArea, Qt::AlignLeft | Qt::AlignVCenter, facts[i].second);
            }
        }
        m_y += double((facts.size() + 1) / 2) * rowHeight;

        if (m_report.skippedBytes > 0) {
            setFont(9, kWarningColor);
            m_painter.drawText(QRectF(0, m_y, pageWidth(), rowHeight), Qt::AlignLeft | Qt::AlignVCenter,
                               tr("Part of the log was damaged and skipped: %1 KB. Events may be missing.")
                                   .arg(std::ceil(m_report.skippedBytes / 1024)));
            m_y += rowHeight;
        }
    }

    void drawMark(const QPointF &center, qsizetype number, bool warning)
    {
        const double radius = kMarkRadius;
        m_painter.setPen(QPen(Qt::white, mm(0.3)));
        m_painter.setBrush(warning ? kWarningColor : kMutedColor);
        m_painter.drawEllipse(center, radius, radius);
        m_painter.setBrush(Qt::NoBrush);
        setFont(7, Qt::white, true);
        m_painter.drawText(QRectF(center.x() - radius, center.y() - radius, 2 * radius, 2 * radius),
                           Qt::AlignCenter, QString::number(number));
    }

    void drawMarkerSign(const QPointF &center, qsizetype number, int kind)
    {
        const double radius = kMarkRadius;
        const QRectF area(center.x() - radius, center.y() - radius, 2 * radius, 2 * radius);
        m_painter.setPen(QPen(Qt::white, mm(0.3)));
        m_painter.setBrush(kind == FlightNotes::Place ? kTrackColor : kFoundColor);
        m_painter.drawRect(area);
        m_painter.setBrush(Qt::NoBrush);
        setFont(7, Qt::white, true);
        m_painter.drawText(area, Qt::AlignCenter, QString::number(number));
    }

    void drawTrack()
    {
        const double height = mm(75);
        drawSectionTitle(tr("Track, north is up"), height);
        const QRectF frame(0, m_y, pageWidth(), height);
        m_painter.setPen(QPen(kLineColor, mm(0.2)));
        m_painter.drawRect(frame);
        m_y += height;
        if (m_report.track.isEmpty()) {
            setFont(10, kMutedColor);
            m_painter.drawText(frame, Qt::AlignCenter, tr("The log has no positions."));
            return;
        }

        // Both lists together: a marker may lie away from the track.
        QList<QGeoCoordinate> places = m_report.track;
        for (const MarkerItem &marker : m_report.markers)
            places.append(marker.coordinate);
        const PageMap map(places, frame);
        QPolygonF line;
        for (const QGeoCoordinate &coordinate : m_report.track)
            line.append(map.toPage(coordinate));
        m_painter.setPen(QPen(kTrackColor, mm(0.5), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        m_painter.drawPolyline(line);

        QList<QPointF> marks;
        for (qsizetype i = 0; i < m_report.events.size(); ++i) {
            const EventItem &event = m_report.events[i];
            if (!event.coordinate.isValid())
                continue;
            QPointF center = map.toPage(event.coordinate);
            // Marks at the same place stand side by side, as far as the frame allows.
            const auto isTaken = [&](const QPointF &mark) {
                return QLineF(mark, center).length() < 1.9 * kMarkRadius;
            };
            while (std::ranges::any_of(marks, isTaken) && center.x() < frame.right() - 3 * kMarkRadius)
                center.rx() += kMarkRadius / 2;
            marks.append(center);
            drawMark(center, i + 1, event.warning);
        }
        for (qsizetype i = 0; i < m_report.markers.size(); ++i)
            drawMarkerSign(map.toPage(m_report.markers[i].coordinate), i + 1, m_report.markers[i].kind);
        drawScaleBar(frame, map.dotsPerMeter());
    }

    void drawScaleBar(const QRectF &frame, double dotsPerMeter)
    {
        const double wantedM = frame.width() / 5 / dotsPerMeter;
        const double power = std::pow(10, std::floor(std::log10(wantedM)));
        const double lengthM = wantedM >= 5 * power ? 5 * power : wantedM >= 2 * power ? 2 * power : power;
        const QPointF start(frame.left() + mm(4), frame.bottom() - mm(3));
        const QPointF end = start + QPointF(lengthM * dotsPerMeter, 0);
        m_painter.setPen(QPen(kTextColor, mm(0.4)));
        m_painter.drawLine(start, end);
        m_painter.drawLine(start, start - QPointF(0, mm(1.5)));
        m_painter.drawLine(end, end - QPointF(0, mm(1.5)));
        setFont(8, kTextColor);
        m_painter.drawText(QRectF(end.x() + mm(2), end.y() - mm(4), mm(30), mm(5)),
                           Qt::AlignLeft | Qt::AlignVCenter, distanceText(lengthM));
    }

    void drawAltitude()
    {
        const ChartData &chart = m_report.altitudeChart;
        if (chart.segments.isEmpty() || m_report.durationS <= 0)
            return;
        const double height = mm(35);
        drawSectionTitle(tr("Height above takeoff point, m"), height + mm(5));
        const QRectF frame(mm(10), m_y, pageWidth() - mm(10), height);
        m_painter.setPen(QPen(kLineColor, mm(0.2)));
        m_painter.drawRect(frame);

        const double range = chart.maximum - chart.minimum;
        const auto toPage = [&](const QPointF &point) {
            return QPointF(frame.left() + point.x() / m_report.durationS * frame.width(),
                           frame.top() + (chart.maximum - point.y()) / range * frame.height());
        };
        for (const EventItem &event : m_report.events) {
            const double x = toPage({event.timeS, 0}).x();
            m_painter.setPen(QPen(event.warning ? kWarningColor : kMutedColor, mm(0.2), Qt::DashLine));
            m_painter.drawLine(QPointF(x, frame.top()), QPointF(x, frame.bottom()));
        }
        m_painter.setPen(QPen(kTrackColor, mm(0.4)));
        for (const QList<QPointF> &segment : chart.segments) {
            QPolygonF line;
            for (const QPointF &point : segment)
                line.append(toPage(point));
            m_painter.drawPolyline(line);
        }

        setFont(8, kMutedColor);
        const QRectF label(0, 0, mm(9), mm(4));
        m_painter.drawText(label.translated(0, frame.top()), Qt::AlignRight | Qt::AlignTop,
                           QString::number(chart.maximum));
        m_painter.drawText(label.translated(0, frame.bottom() - mm(4)), Qt::AlignRight | Qt::AlignBottom,
                           QString::number(std::round(chart.minimum)));
        const QRectF times(frame.left(), frame.bottom() + mm(0.5), frame.width(), mm(4));
        m_painter.drawText(times, Qt::AlignLeft | Qt::AlignVCenter, clockText(0));
        m_painter.drawText(times, Qt::AlignRight | Qt::AlignVCenter, clockText(m_report.durationS));
        m_y += height + mm(5);
    }

    void drawEvents()
    {
        drawSectionTitle(tr("Events"), mm(14));
        if (m_report.events.isEmpty()) {
            setFont(10, kMutedColor);
            m_painter.drawText(QRectF(0, m_y, pageWidth(), mm(6)), Qt::AlignLeft, tr("Nothing unusual found."));
            m_y += mm(6);
        }
        for (qsizetype i = 0; i < m_report.events.size(); ++i) {
            const EventItem &event = m_report.events[i];
            drawRow(event.timeS, event.title, event.detail,
                    [&](const QPointF &center) { drawMark(center, i + 1, event.warning); });
        }
    }

    void drawParagraph(const QString &text)
    {
        setFont(9, kMutedColor);
        const double height = textHeight(text, pageWidth());
        ensureSpace(height + mm(2));
        setFont(9, kMutedColor); // a new page has drawn its footer with another font
        m_painter.drawText(QRectF(0, m_y, pageWidth(), height), Qt::TextWordWrap, text);
        m_y += height + mm(2);
    }

    void drawCoverage()
    {
        const CoverageReport &coverage = m_report.coverage;
        if (coverage.site.isEmpty())
            return;
        const double height = mm(75);
        drawSectionTitle(tr("Coverage of the survey area"), height + mm(30));
        const QRectF frame(0, m_y, pageWidth(), height);
        const PageMap map(coverage.site, frame);
        const QPointF corner = map.toPage(coverage.image.northWest);
        const QGeoCoordinate east(coverage.image.northWest.latitude(),
                                  coverage.image.northWest.longitude() + coverage.image.longitudeSpanDeg);
        const QSizeF cells = coverage.image.image.size();
        const double width = map.toPage(east).x() - corner.x();
        m_painter.drawImage(QRectF(corner, QSizeF(width, width * cells.height() / cells.width())),
                            coverage.image.image);
        QPolygonF outline;
        for (const QGeoCoordinate &place : coverage.site)
            outline.append(map.toPage(place));
        m_painter.setPen(QPen(kTextColor, mm(0.3)));
        m_painter.drawPolygon(outline);
        m_painter.setPen(QPen(kLineColor, mm(0.2)));
        m_painter.drawRect(frame);
        for (qsizetype i = 0; i < std::min(coverage.gaps.size(), kMaxGaps); ++i) {
            setFont(9, kTextColor, true);
            const QPointF center = map.toPage(coverage.gaps[i].coordinate);
            const QRectF label(center.x() - mm(4), center.y() - mm(2.5), mm(8), mm(5));
            m_painter.fillRect(label, Qt::white);
            m_painter.drawText(label, Qt::AlignCenter, QString::number(i + 1));
        }
        drawScaleBar(frame, map.dotsPerMeter());
        m_y += height + mm(3);

        const double siteM2 = coverage.detailedM2 + coverage.coarseM2 + coverage.missedM2;
        const auto drawPart = [&](const QColor &color, const QString &name, double areaM2) {
            m_painter.fillRect(QRectF(0, m_y + mm(1), mm(3), mm(3)), color);
            setFont(10, kTextColor);
            m_painter.drawText(QRectF(mm(5), m_y, mm(95), mm(5)), Qt::AlignLeft | Qt::AlignVCenter, name);
            m_painter.drawText(QRectF(mm(100), m_y, mm(50), mm(5)), Qt::AlignLeft | Qt::AlignVCenter,
                               tr("%1%, %2").arg(QString::number(100 * areaM2 / std::max(siteM2, 1.0), 'f', 0),
                                                 areaText(areaM2)));
            m_y += mm(6);
        };
        const QString detail =
            tr("Filmed with %1 cm per pixel or finer").arg(numberText(coverage.requiredCmPerPixel));
        drawPart(CoverageColors::detailed, detail, coverage.detailedM2);
        drawPart(CoverageColors::coarse, tr("Filmed with less detail"), coverage.coarseM2);
        drawPart(CoverageColors::missed, coverage.onlyWatched ? tr("Not filmed or not watched") : tr("Never in the frame"),
                 coverage.missedM2);
        m_y += mm(2);

        if (!coverage.gaps.isEmpty()) {
            QStringList gaps;
            for (qsizetype i = 0; i < std::min(coverage.gaps.size(), kMaxGaps); ++i)
                gaps.append(tr("%1: %2").arg(QString::number(i + 1), areaText(coverage.gaps[i].areaM2)));
            QString text = tr("Gaps in the required detail: %1.").arg(gaps.join(QStringLiteral(", ")));
            if (coverage.gaps.size() > kMaxGaps)
                text += QLatin1Char(' ') + tr("Smaller ones: %1.").arg(coverage.gaps.size() - kMaxGaps);
            drawParagraph(text);
        }
        QString conditions = coverage.cameraText;
        if (coverage.withoutPositionS >= 1) {
            conditions += QLatin1Char(' ')
                + tr("%1 s without coordinates are not counted.").arg(std::round(coverage.withoutPositionS));
        }
        if (coverage.withoutAngleS >= 1) {
            conditions += QLatin1Char(' ')
                + tr("%1 s without a camera angle are not counted.").arg(std::round(coverage.withoutAngleS));
        }
        drawParagraph(conditions);
        drawParagraph((coverage.groundKnown
                           ? tr("Calculated from telemetry with the heights of the ground.")
                           : tr("Calculated from telemetry for flat ground: on slopes the error can be large."))
                      + QLatin1Char(' ')
                      + tr("Trees, shadows and blur are not known."));
    }

    void drawMarkers()
    {
        if (m_report.markers.isEmpty())
            return;
        drawSectionTitle(tr("Markers"), mm(14));
        for (qsizetype i = 0; i < m_report.markers.size(); ++i) {
            const MarkerItem &marker = m_report.markers[i];
            const QString name = marker.name.isEmpty() ? tr("Marker") : marker.name;
            QString detail = tr("%1, %2").arg(marker.coordinate.latitude(), 0, 'f', 6)
                                 .arg(marker.coordinate.longitude(), 0, 'f', 6);
            if (!marker.note.isEmpty())
                detail += QLatin1Char('\n') + marker.note;
            drawRow(marker.timeS, name, detail,
                    [&](const QPointF &center) { drawMarkerSign(center, i + 1, marker.kind); });
        }
    }

    // A line of a list: sign, time, title and details below it.
    template <typename DrawSign>
    void drawRow(double timeS, const QString &title, const QString &detail, DrawSign drawSign)
    {
        const double textX = mm(26);
        const double textWidth = pageWidth() - textX;
        setFont(10, kTextColor, true);
        const double titleHeight = textHeight(title, textWidth);
        setFont(9, kMutedColor);
        // A long note may continue on the next page, but its first line stays with the title.
        const QStringList lines = detail.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        const double firstLineHeight = lines.isEmpty() ? 0 : textHeight(lines.first(), textWidth);
        ensureSpace(titleHeight + firstLineHeight);

        drawSign(QPointF(mm(3), m_y + titleHeight / 2));
        setFont(10, kMutedColor);
        m_painter.drawText(QRectF(mm(8), m_y, mm(17), titleHeight), Qt::AlignLeft | Qt::AlignTop,
                           clockText(timeS));
        setFont(10, kTextColor, true);
        m_painter.drawText(QRectF(textX, m_y, textWidth, titleHeight), Qt::TextWordWrap, title);
        m_y += titleHeight;
        for (const QString &line : lines) {
            setFont(9, kMutedColor);
            const double height = textHeight(line, textWidth);
            ensureSpace(height);
            setFont(9, kMutedColor); // a new page has drawn its footer with another font
            m_painter.drawText(QRectF(textX, m_y, textWidth, height), Qt::TextWordWrap, line);
            m_y += height;
        }
        m_y += mm(3);
    }

    void drawNote()
    {
        const QString note = tr("Times are counted from the start of the log. Heights are above the takeoff point, "
                                "not above the ground below. Found automatically in the telemetry log: check "
                                "important conclusions against the original data.");
        setFont(8, kMutedColor);
        const double noteHeight = textHeight(note, pageWidth());
        ensureSpace(noteHeight + mm(4));
        setFont(8, kMutedColor);
        m_painter.drawText(QRectF(0, m_y + mm(4), pageWidth(), noteHeight), Qt::TextWordWrap, note);
    }

    QPdfWriter &m_writer;
    const FlightReport &m_report;
    mutable QPainter m_painter;
    double m_y = 0;
    int m_page = 1;
};

} // namespace

QString writePdf(const FlightReport &report, const QString &path)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return file.errorString();

    QPdfWriter writer(&file);
    writer.setResolution(kDotsPerInch);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageMargins(QMarginsF(kMarginMm, kMarginMm, kMarginMm, kMarginMm), QPageLayout::Millimeter);
    writer.setTitle(ReportText::tr("Flight report, %1").arg(report.title));

    ReportPainter painter(writer, report);
    if (!painter.isActive() || !painter.draw() || !file.commit())
        return file.error() != QFileDevice::NoError ? file.errorString()
                                                    : ReportText::tr("The PDF could not be written.");
    return {};
}
