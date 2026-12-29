// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "coverage/camera_view.h"
#include "klv/klv_flight.h"
#include "klv/klv_packet.h"
#include "klv_writer.h"

#include <QTest>

#include <cmath>

using namespace groundseen;

namespace {

KlvContent parsed(const QByteArray &bytes)
{
    return parseKlv({reinterpret_cast<const std::uint8_t *>(bytes.constData()), std::size_t(bytes.size())});
}

bool isNear(const std::optional<double> &value, double expected, double tolerance)
{
    return value && std::abs(*value - expected) <= tolerance;
}

// Level flight to the north-east at 50 m over the ground, the camera looks forward and down.
KlvTelemetry usualTelemetry()
{
    return {.timestampUs = 1'778'581'800'000'000,
            .headingDeg = 45,
            .pitchDeg = 0,
            .rollDeg = 0,
            .latitudeDeg = -35.3633,
            .longitudeDeg = 149.1652,
            .heightM = 634,
            .horizontalFovDeg = 60,
            .cameraAzimuthDeg = 0,
            .cameraElevationDeg = -60,
            .cameraRollDeg = 0,
            .centerHeightM = 584};
}

} // namespace

class TestKlv : public QObject
{
    Q_OBJECT

private slots:
    void readsTheExamplesOfTheStandard_data();
    void readsTheExamplesOfTheStandard();
    void readsWhatWasWritten();
    void fullAnglesReplaceTheShortOnes();
    void unknownValuesStayEmpty();
    void otherItemsAreLeftOut();
    void findsAllPacketsBetweenOtherBytes();
    void damagedPacketsAreCounted();
    void everyCutIsSurvived();
    void cameraAnglesAreAddedToTheAircraft();
    void cameraLooksWhereTheAircraftTurnsIt();
    void flightHasPositionsHeightsAndSpeed();
    void heightNeedsTheGround();
};

void TestKlv::readsTheExamplesOfTheStandard_data()
{
    // Two bytes hold angles with steps of up to 0.0015 degrees, so the expected values are rounded.
    QTest::addColumn<int>("tag");
    QTest::addColumn<QByteArray>("value");
    QTest::addColumn<double>("expected");
    QTest::newRow("heading") << 5 << QByteArray("71C2") << 159.9744;
    QTest::newRow("pitch") << 6 << QByteArray("FD3D") << -0.4315317239905987;
    QTest::newRow("roll") << 7 << QByteArray("08B8") << 3.4058656575212893;
    QTest::newRow("full pitch") << 90 << QByteArray("FF62E2F2") << -0.4315251;
    QTest::newRow("full roll") << 91 << QByteArray("04D804DF") << 3.405814;
    QTest::newRow("latitude") << 13 << QByteArray("5595B66D") << 60.17682296690;
    QTest::newRow("longitude") << 14 << QByteArray("5B5360C4") << 128.42675904204;
    QTest::newRow("height") << 15 << QByteArray("C221") << 14190.72;
    QTest::newRow("view angle") << 16 << QByteArray("CD9C") << 144.5713;
    QTest::newRow("camera azimuth") << 18 << QByteArray("724A0A20") << 160.719211474396;
    QTest::newRow("camera elevation") << 19 << QByteArray("87F84B86") << -168.79232483394;
    QTest::newRow("camera roll") << 20 << QByteArray("7DC55ECE") << 176.865437690572;
    QTest::newRow("slant range") << 21 << QByteArray("03830926") << 68590.983298744;
    QTest::newRow("height in the middle") << 25 << QByteArray("34F3") << 3216.037;
}

void TestKlv::readsTheExamplesOfTheStandard()
{
    QFETCH(int, tag);
    QFETCH(QByteArray, value);
    QFETCH(double, expected);
    const QByteArray bytes = QByteArray::fromHex(value);
    const KlvContent content = parsed(klvPacketOf(char(tag) + QByteArray(1, char(bytes.size())) + bytes));
    QCOMPARE(content.packets.size(), 1U);
    const KlvTelemetry &t = content.packets.front();
    std::optional<double> found;
    int count = 0;
    for (const auto &field : {t.headingDeg, t.pitchDeg, t.rollDeg, t.latitudeDeg, t.longitudeDeg, t.heightM,
                              t.horizontalFovDeg, t.cameraAzimuthDeg, t.cameraElevationDeg, t.cameraRollDeg,
                              t.slantRangeM, t.centerHeightM}) {
        if (field) {
            found = field;
            ++count;
        }
    }
    QCOMPARE(count, 1);
    QVERIFY2(isNear(found, expected, 1e-6 * std::abs(expected)), qPrintable(QString::number(*found, 'g', 12)));
}

void TestKlv::readsWhatWasWritten()
{
    const KlvTelemetry written = usualTelemetry();
    const KlvContent content = parsed(klvPacketOf(written));
    QCOMPARE(content.damagedCount, 0);
    QCOMPARE(content.packets.size(), 1U);
    const KlvTelemetry &read = content.packets.front();
    QCOMPARE(read.timestampUs, written.timestampUs);
    QVERIFY(isNear(read.latitudeDeg, *written.latitudeDeg, 1e-7));
    QVERIFY(isNear(read.longitudeDeg, *written.longitudeDeg, 1e-7));
    QVERIFY(isNear(read.heightM, *written.heightM, 0.2));
    QVERIFY(isNear(read.headingDeg, *written.headingDeg, 0.01));
    QVERIFY(isNear(read.cameraElevationDeg, *written.cameraElevationDeg, 1e-6));
    QVERIFY(isNear(read.horizontalFovDeg, *written.horizontalFovDeg, 0.01));
    QVERIFY(!read.slantRangeM);
}

void TestKlv::fullAnglesReplaceTheShortOnes()
{
    KlvTelemetry steep = usualTelemetry();
    steep.pitchDeg = -35; // the short item only reaches 20 degrees
    steep.rollDeg = 10;
    const KlvContent content = parsed(klvPacketOf(steep));
    QVERIFY(isNear(content.packets.at(0).pitchDeg, -35, 1e-6));
    QVERIFY(isNear(content.packets.at(0).rollDeg, 10, 1e-6));
}

void TestKlv::unknownValuesStayEmpty()
{
    // The lowest number of latitude and pitch, and a heading of a wrong size.
    const KlvContent content = parsed(klvPacketOf(QByteArray::fromHex("0D0480000000" "06028000" "050171")));
    QCOMPARE(content.packets.size(), 1U);
    QVERIFY(!content.packets.front().latitudeDeg);
    QVERIFY(!content.packets.front().pitchDeg);
    QVERIFY(!content.packets.front().headingDeg);
}

void TestKlv::otherItemsAreLeftOut()
{
    // Tag 3 with a long name, tag 143 takes two bytes, then a heading.
    const QByteArray name(200, 'n');
    const KlvContent content =
        parsed(klvPacketOf(QByteArray::fromHex("0381C8") + name + QByteArray::fromHex("810F0101" "050271C2")));
    QCOMPARE(content.packets.size(), 1U);
    QVERIFY(isNear(content.packets.front().headingDeg, 159.9744, 1e-3));
}

void TestKlv::findsAllPacketsBetweenOtherBytes()
{
    const QByteArray packet = klvPacketOf(usualTelemetry());
    const KlvContent content = parsed("header" + packet + QByteArray(5, '\0') + packet + "end");
    QCOMPARE(content.packets.size(), 2U);
    QCOMPARE(content.damagedCount, 0);
    QCOMPARE(parsed("nothing here").packets.size(), 0U);
}

void TestKlv::damagedPacketsAreCounted()
{
    const QByteArray packet = klvPacketOf(usualTelemetry());
    // Any changed byte after the key is noticed, and the next packet is still found.
    for (qsizetype i = std::size(kKlvKey); i < packet.size(); ++i) {
        QByteArray damaged = packet;
        damaged[i] = char(damaged[i] ^ 0x10);
        const KlvContent content = parsed(damaged + packet);
        QCOMPARE(content.damagedCount, 1);
        QCOMPARE(content.packets.size(), 1U);
        QCOMPARE(content.packets.front().timestampUs, usualTelemetry().timestampUs);
    }
}

void TestKlv::everyCutIsSurvived()
{
    const QByteArray packet = klvPacketOf(usualTelemetry());
    for (qsizetype size = 0; size < packet.size(); ++size)
        QVERIFY(parsed(packet.first(size)).packets.empty());
}

void TestKlv::cameraAnglesAreAddedToTheAircraft()
{
    KlvTelemetry telemetry = usualTelemetry();
    auto angle = cameraAngleOf(telemetry);
    QVERIFY(angle && angle->yawFromNorth);
    QVERIFY(isNear(angle->yawDeg, 45, 1e-9));
    QVERIFY(isNear(angle->pitchDeg, -60, 1e-9));
    QVERIFY(isNear(angle->rollDeg, 0, 1e-9));

    telemetry.cameraAzimuthDeg = 350;
    telemetry.pitchDeg = 0;
    QVERIFY(isNear(cameraAngleOf(telemetry)->yawDeg, 35, 1e-9));

    // Straight down: the top of the picture points where the aircraft flies.
    telemetry.cameraAzimuthDeg = 0;
    telemetry.cameraElevationDeg = -90;
    angle = cameraAngleOf(telemetry);
    QVERIFY(isNear(angle->pitchDeg, -90, 1e-6));
    QVERIFY(isNear(angle->yawDeg, 45, 1e-6));
    QVERIFY(isNear(angle->rollDeg, 0, 1e-6));

    telemetry.headingDeg.reset();
    QVERIFY(!cameraAngleOf(telemetry));
}

void TestKlv::cameraLooksWhereTheAircraftTurnsIt()
{
    // A camera that is fixed to the aircraft follows every movement of it.
    KlvTelemetry telemetry = usualTelemetry();
    telemetry.headingDeg = 0;
    telemetry.cameraElevationDeg = 0;
    telemetry.pitchDeg = 15;
    QVERIFY(isNear(cameraAngleOf(telemetry)->pitchDeg, 15, 1e-9));

    // It looks down and the right wing goes down by 20 degrees: the view moves to the left, west.
    telemetry.pitchDeg = 0;
    telemetry.rollDeg = 20;
    telemetry.cameraElevationDeg = -90;
    const auto angle = cameraAngleOf(telemetry);
    const CameraAxes axes = axesOf(angle->yawDeg, angle->pitchDeg, angle->rollDeg);
    QVERIFY(isNear(axes.forward.east, -std::sin(20 * 3.14159265358979 / 180), 1e-6));
    QVERIFY(isNear(axes.forward.north, 0, 1e-6));
    // The top of the picture still points north.
    QVERIFY(isNear(-axes.down.north, 1, 1e-6));
}

void TestKlv::flightHasPositionsHeightsAndSpeed()
{
    // 10 m to the north every second, and one packet without a time.
    std::vector<KlvTelemetry> telemetry;
    for (int second = 0; second < 60; ++second) {
        KlvTelemetry packet = usualTelemetry();
        *packet.timestampUs += second * 1'000'000LL;
        *packet.latitudeDeg += second * 10 / 111'320.0;
        telemetry.push_back(packet);
    }
    telemetry[30].timestampUs.reset();

    const VehicleData vehicle = vehicleOf(telemetry);
    QCOMPARE(vehicle.positions.samples().size(), 59U);
    QCOMPARE(vehicle.cameraAngles.samples().size(), 59U);
    QCOMPARE(vehicle.cameraFovs.samples().size(), 59U);
    QCOMPARE(vehicle.attitudes.samples().size(), 59U);
    QCOMPARE(vehicle.motion.samples().size(), 59U);
    for (const MotionSample &sample : vehicle.motion.samples()) {
        QVERIFY(isNear(sample.altitudeAboveHomeM, 50, 1e-9));
        QVERIFY(isNear(sample.altitudeAboveSeaM, 634, 1e-9));
        QVERIFY(isNear(sample.groundSpeedMps, 10, 0.1));
    }
    const auto range = vehicle.timeRange();
    QVERIFY(range);
    QCOMPARE(range->startUs, *usualTelemetry().timestampUs);
    QCOMPARE(range->endUs - range->startUs, 59'000'000);
}

void TestKlv::heightNeedsTheGround()
{
    KlvTelemetry telemetry = usualTelemetry();
    telemetry.centerHeightM.reset();
    QVERIFY(vehicleOf(std::vector{telemetry}).motion.samples().empty());

    // The way to the ground along the view tells the same.
    telemetry.slantRangeM = 50 / std::sin(60 * 3.14159265358979 / 180);
    const VehicleData vehicle = vehicleOf(std::vector{telemetry});
    QCOMPARE(vehicle.motion.samples().size(), 1U);
    QVERIFY(isNear(vehicle.motion.samples().front().altitudeAboveHomeM, 50, 1e-6));
}

QTEST_APPLESS_MAIN(TestKlv)
#include "tst_klv.moc"
