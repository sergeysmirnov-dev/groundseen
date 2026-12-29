// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mavlink/command_runner.h"

#include <QTest>

#include <cmath>

using namespace groundseen;

namespace {

constexpr std::int64_t kSecondUs = 1'000'000;

mavlink_command_ack_t answerTo(const Command &command, int result = MAV_RESULT_ACCEPTED)
{
    mavlink_command_ack_t answer{};
    answer.command = command.id;
    answer.result = std::uint8_t(result);
    return answer;
}

} // namespace

class TestCommands : public QObject
{
    Q_OBJECT

private slots:
    void placeKeepsItsPrecision();
    void repeatedCommandIsMarked();
    void safetyChecksAreNotSkipped();
    void stepsFollowTheAnswers();
    void rejectedStepStopsTheRest();
    void silenceIsReported();
    void slowCommandIsNotRepeated();
    void otherAnswersAreIgnored();
    void newCommandReplacesTheOldOne();
    void speedsKeepTheirAxes();
};

void TestCommands::placeKeepsItsPrecision()
{
    const mavlink_message_t message = packCommand(flyToCommand(-35.3633001, 149.1652003, 42.5), 7, 0, 255, 190);
    QCOMPARE(message.msgid, std::uint32_t(MAVLINK_MSG_ID_COMMAND_INT));
    QCOMPARE(message.sysid, 255);
    mavlink_command_int_t data;
    mavlink_msg_command_int_decode(&message, &data);
    QCOMPARE(data.target_system, 7);
    QCOMPARE(data.target_component, MAV_COMP_ID_AUTOPILOT1);
    QCOMPARE(data.command, MAV_CMD_DO_REPOSITION);
    QCOMPARE(data.frame, MAV_FRAME_GLOBAL_RELATIVE_ALT);
    QCOMPARE(data.x, -353633001);
    QCOMPARE(data.y, 1491652003);
    QCOMPARE(data.z, 42.5F);
    QCOMPARE(data.param1, -1.0F);
    QCOMPARE(data.param2, 1.0F);
    QVERIFY(std::isnan(data.param4));
}

void TestCommands::repeatedCommandIsMarked()
{
    const mavlink_message_t message = packCommand(takeOffCommand(15), 1, 2, 255, 190);
    QCOMPARE(message.msgid, std::uint32_t(MAVLINK_MSG_ID_COMMAND_LONG));
    mavlink_command_long_t data;
    mavlink_msg_command_long_decode(&message, &data);
    QCOMPARE(data.command, MAV_CMD_NAV_TAKEOFF);
    QCOMPARE(data.param7, 15.0F);
    QCOMPARE(data.confirmation, 2);
}

void TestCommands::safetyChecksAreNotSkipped()
{
    QCOMPARE(armCommand().params[0], 1.0);
    QCOMPARE(armCommand().params[1], 0.0);
}

void TestCommands::stepsFollowTheAnswers()
{
    CommandRunner runner;
    QVERIFY(!runner.takeDue(0));
    runner.start({setModeCommand(4), armCommand()});
    const auto first = runner.takeDue(0);
    QVERIFY(first);
    QCOMPARE(first->command.id, MAV_CMD_DO_SET_MODE);
    QVERIFY(!runner.takeDue(kSecondUs));
    runner.onAnswer(answerTo(first->command), kSecondUs);
    QCOMPARE(runner.state(), CommandState::Waiting);

    const auto second = runner.takeDue(kSecondUs);
    QVERIFY(second);
    QCOMPARE(second->command.id, MAV_CMD_COMPONENT_ARM_DISARM);
    QCOMPARE(second->attempt, 0);
    runner.onAnswer(answerTo(second->command), kSecondUs);
    QCOMPARE(runner.state(), CommandState::Accepted);
    QVERIFY(!runner.takeDue(100 * kSecondUs));
}

void TestCommands::rejectedStepStopsTheRest()
{
    CommandRunner runner;
    runner.start({armCommand(), takeOffCommand(10)});
    QVERIFY(runner.takeDue(0));
    runner.onAnswer(answerTo(armCommand(), MAV_RESULT_FAILED), 0);
    QCOMPARE(runner.state(), CommandState::Rejected);
    QCOMPARE(runner.result(), int(MAV_RESULT_FAILED));
    QVERIFY(!runner.takeDue(100 * kSecondUs));
}

void TestCommands::silenceIsReported()
{
    CommandRunner runner;
    runner.start({armCommand()});
    int attempts = 0;
    for (std::int64_t timeUs = 0; timeUs < 10 * kSecondUs; timeUs += kSecondUs / 10) {
        if (const auto sending = runner.takeDue(timeUs))
            QCOMPARE(sending->attempt, attempts++);
    }
    QCOMPARE(attempts, 3);
    QCOMPARE(runner.state(), CommandState::NoAnswer);
}

void TestCommands::slowCommandIsNotRepeated()
{
    CommandRunner runner;
    runner.start({takeOffCommand(10)});
    QVERIFY(runner.takeDue(0));
    runner.onAnswer(answerTo(takeOffCommand(10), MAV_RESULT_IN_PROGRESS), kSecondUs);
    QVERIFY(!runner.takeDue(10 * kSecondUs));
    QCOMPARE(runner.state(), CommandState::Waiting);
    runner.onAnswer(answerTo(takeOffCommand(10)), 11 * kSecondUs);
    QCOMPARE(runner.state(), CommandState::Accepted);
}

void TestCommands::otherAnswersAreIgnored()
{
    CommandRunner runner;
    runner.start({armCommand()});
    runner.onAnswer(answerTo(armCommand()), 0); // nothing was sent yet
    QCOMPARE(runner.state(), CommandState::Waiting);
    QVERIFY(runner.takeDue(0));
    runner.onAnswer(answerTo(messageIntervalCommand(33, 0.2)), 0);
    QCOMPARE(runner.state(), CommandState::Waiting);
}

void TestCommands::newCommandReplacesTheOldOne()
{
    CommandRunner runner;
    runner.start({setModeCommand(4), armCommand(), takeOffCommand(10)});
    QVERIFY(runner.takeDue(0));
    runner.start({setModeCommand(6)});
    const auto sending = runner.takeDue(1);
    QVERIFY(sending);
    QCOMPARE(sending->command.params[1], 6.0);
    runner.onAnswer(answerTo(sending->command), 2);
    QCOMPARE(runner.state(), CommandState::Accepted);
}

void TestCommands::speedsKeepTheirAxes()
{
    const mavlink_message_t message = packSpeeds({.forwardMps = 3, .rightMps = -2, .upMps = 1, .turnDegPerS = 90}, 7,
                                                 255, 190);
    QCOMPARE(int(message.msgid), MAVLINK_MSG_ID_SET_POSITION_TARGET_LOCAL_NED);
    mavlink_set_position_target_local_ned_t data;
    mavlink_msg_set_position_target_local_ned_decode(&message, &data);
    QCOMPARE(int(data.target_system), 7);
    QCOMPARE(int(data.coordinate_frame), 9);
    QCOMPARE(int(data.type_mask), 1479); // the number from the documentation of ArduPilot
    QCOMPARE(data.vx, 3.0F);
    QCOMPARE(data.vy, -2.0F);
    QCOMPARE(data.vz, -1.0F); // down is positive there
    QCOMPARE(data.yaw_rate, 1.5707964F);
}

QTEST_GUILESS_MAIN(TestCommands)
#include "tst_commands.moc"
