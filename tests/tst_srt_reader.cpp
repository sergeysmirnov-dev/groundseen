// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sources/srt_reader.h"

#include <QTest>

#include <cmath>

using namespace groundseen;

namespace {

bool near(double value, double expected, double tolerance)
{
    return std::abs(value - expected) <= tolerance;
}

constexpr std::string_view kModern = R"(1
00:00:00,000 --> 00:00:00,040
<font size="28">FrameCnt: 1, DiffTime: 40ms
2026-05-12 13:14:22.911
[iso: 200] [shutter: 1/6400.0] [focal_len: 24.00] [latitude: 44.812500] [longitude: 20.461200] [rel_alt: 50.200 abs_alt: 167.300] [ct: 5500] </font>

2
00:01:02,040 --> 00:01:02,080
<font size="28">FrameCnt: 2, DiffTime: 40ms
2026-05-12 13:15:24.951
[iso: 200] [latitude: -44.812600] [longitude: -20.461200] [rel_alt: -0.500 abs_alt: 116.600] </font>
)";

} // namespace

class TestSrtReader : public QObject
{
    Q_OBJECT

private slots:
    void modernFile();
    void spacesAndSpelling();
    void placeIsUnknownWithoutSatellites();
    void otherSubtitlesHaveNoTelemetry();
    void damagedFile();
    void windowsLineEndings();
    void flightHasSpeedAndDirection();
    void hoveringDroneKeepsItsDirection();
    void unknownHeights();
};

void TestSrtReader::modernFile()
{
    const SrtContent content = readSrt(kModern);
    QCOMPARE(content.entries.size(), 2U);
    QCOMPARE(content.entries[0].videoTimeUs, 0);
    QCOMPARE(content.entries[0].latitudeDeg, 44.8125);
    QCOMPARE(content.entries[0].longitudeDeg, 20.4612);
    QCOMPARE(content.entries[0].heightAboveTakeoffM.value(), 50.2);
    QCOMPARE(content.entries[0].heightAboveSeaM.value(), 167.3);
    QCOMPARE(content.entries[1].videoTimeUs, 62'040'000);
    QCOMPARE(content.entries[1].latitudeDeg, -44.8126);
    QCOMPARE(content.entries[1].heightAboveTakeoffM.value(), -0.5);
    QCOMPARE(content.clockText, "2026-05-12 13:14:22.911");
    QCOMPARE(content.clockVideoTimeUs, 0);
}

void TestSrtReader::spacesAndSpelling()
{
    const SrtContent content = readSrt("1\n00:00:01,000 --> 00:00:02,000\n2020-01-02 03:04:05,678,901\n"
                                       "[latitude : 10.5] [longtitude : 20.25] [altitude: 114.500000]\n");
    QCOMPARE(content.entries.size(), 1U);
    QCOMPARE(content.entries[0].latitudeDeg, 10.5);
    QCOMPARE(content.entries[0].longitudeDeg, 20.25);
    // Nobody says what this height is counted from.
    QVERIFY(!content.entries[0].heightAboveTakeoffM);
    QVERIFY(!content.entries[0].heightAboveSeaM);
    QCOMPARE(content.clockText, "2020-01-02 03:04:05.678");
    QCOMPARE(content.clockVideoTimeUs, 1'000'000);
}

void TestSrtReader::placeIsUnknownWithoutSatellites()
{
    const SrtContent content = readSrt("00:00:00,000 --> 00:00:01,000\n[latitude: 0.000000] [longitude: 0.000000]\n"
                                       "00:00:01,000 --> 00:00:02,000\n[latitude: 0.5] [longitude: 0.000000]\n"
                                       "00:00:02,000 --> 00:00:03,000\n[latitude: 91] [longitude: 5]\n");
    QCOMPARE(content.entries.size(), 1U);
    QCOMPARE(content.entries[0].videoTimeUs, 1'000'000);
}

void TestSrtReader::otherSubtitlesHaveNoTelemetry()
{
    QVERIFY(readSrt("").entries.empty());
    QVERIFY(readSrt("1\n00:00:01,000 --> 00:00:02,000\nHello, this is a film.\n").entries.empty());
    QVERIFY(readSrt("1\n00:00:01,000 --> 00:00:02,000\nGPS(39.906217,116.391305,69.800) BAROMETER(91.2)\n").entries.empty());
}

void TestSrtReader::damagedFile()
{
    // Cut at every possible place.
    for (std::size_t size = 0; size < kModern.size(); ++size)
        QVERIFY(readSrt(kModern.substr(0, size)).entries.size() <= 2);
    const SrtContent content = readSrt("00:00:0x,000 --> 00:00:01,000\n[latitude: 1] [longitude: 2]\n"
                                       "00:00:05,000 --> 00:00:06,000\n[latitude: ] [longitude: 2]\n"
                                       "00:00:07,000 --> 00:00:08,000\n[latitude: 3] [longitude: 4]\n"
                                       "00:00:06,000 --> 00:00:07,000\n[latitude: 5] [longitude: 6]\n");
    QCOMPARE(content.entries.size(), 1U);
    QCOMPARE(content.entries[0].latitudeDeg, 3);
}

void TestSrtReader::windowsLineEndings()
{
    std::string text(kModern);
    for (std::size_t at = text.find('\n'); at != std::string::npos; at = text.find('\n', at + 2))
        text.insert(at, "\r");
    const SrtContent content = readSrt(text);
    QCOMPARE(content.entries.size(), 2U);
    QCOMPARE(content.entries[1].heightAboveSeaM.value(), 116.6);
}

static std::vector<SrtEntry> flightToTheEast(int seconds, double speedMps)
{
    constexpr double metresPerDegree = 6'371'000 * 3.14159265358979 / 180;
    std::vector<SrtEntry> entries;
    for (int number = 0; number <= seconds * 25; ++number) {
        entries.push_back({.videoTimeUs = number * std::int64_t(40'000),
                           .latitudeDeg = 0,
                           .longitudeDeg = 10 + number * 0.04 * speedMps / metresPerDegree,
                           .heightAboveTakeoffM = 30});
    }
    return entries;
}

void TestSrtReader::flightHasSpeedAndDirection()
{
    constexpr std::int64_t startUs = 1'700'000'000'000'000;
    const VehicleData vehicle = vehicleOf(flightToTheEast(10, 8), startUs);
    QVERIFY(vehicle.headingIsCourse);
    QCOMPARE(vehicle.positions.samples().front().timestampUs, startUs);
    QCOMPARE(vehicle.positions.samples().back().timestampUs, startUs + 10'000'000);
    // Not one for every picture.
    QVERIFY(vehicle.positions.samples().size() < 100);
    const MotionSample *motion = vehicle.motion.latestAt(startUs + 5'000'000);
    QVERIFY(motion && near(motion->groundSpeedMps, 8, 0.01));
    QCOMPARE(motion->altitudeAboveHomeM, 30);
    QVERIFY(near(vehicle.attitudes.latestAt(startUs + 5'000'000)->headingDeg, 90, 0.01));
}

void TestSrtReader::hoveringDroneKeepsItsDirection()
{
    std::vector<SrtEntry> entries = flightToTheEast(5, 8);
    const SrtEntry last = entries.back();
    for (int second = 1; second <= 5; ++second) {
        entries.push_back(last);
        entries.back().videoTimeUs += second * std::int64_t(1'000'000);
    }
    const VehicleData vehicle = vehicleOf(entries, 0);
    QVERIFY(near(vehicle.attitudes.samples().back().headingDeg, 90, 0.01));
    QCOMPARE(vehicle.motion.samples().back().groundSpeedMps, 0);

    // A drone that never moved has no direction.
    QVERIFY(vehicleOf({last, entries.back()}, 0).attitudes.samples().empty());
}

void TestSrtReader::unknownHeights()
{
    std::vector<SrtEntry> entries = flightToTheEast(1, 5);
    QVERIFY(std::isnan(vehicleOf(entries, 0).motion.samples().front().altitudeAboveSeaM));
    for (SrtEntry &entry : entries)
        entry.heightAboveTakeoffM.reset();
    const VehicleData vehicle = vehicleOf(entries, 0);
    QVERIFY(vehicle.motion.samples().empty());
    QVERIFY(!vehicle.positions.samples().empty());
    QVERIFY(vehicleOf({}, 0).positions.samples().empty());
}

QTEST_GUILESS_MAIN(TestSrtReader)
#include "tst_srt_reader.moc"
