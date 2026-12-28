// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "mavlink/commands.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace groundseen {

enum class CommandState {
    Idle,
    Waiting,
    Accepted, // every step
    Rejected,
    NoAnswer,
};

// Sends commands one after another and waits for the answer to each. The next step starts
// only when the autopilot has accepted the previous one.
class CommandRunner
{
public:
    struct Sending {
        Command command;
        int attempt = 0;
    };

    // Replaces everything that is still waiting: the last wish of the operator counts.
    void start(std::vector<Command> steps);
    void cancel();

    // What has to be sent now, if anything. Call it regularly.
    [[nodiscard]] std::optional<Sending> takeDue(std::int64_t nowUs);
    void onAnswer(const mavlink_command_ack_t &answer, std::int64_t nowUs);

    [[nodiscard]] CommandState state() const { return m_state; }
    // Of the step that was rejected, a MAV_RESULT.
    [[nodiscard]] int result() const { return m_result; }

private:
    std::vector<Command> m_steps;
    std::size_t m_current = 0;
    int m_attempt = 0;
    bool m_inProgress = false;
    std::optional<std::int64_t> m_deadlineUs; // empty before the first attempt
    CommandState m_state = CommandState::Idle;
    int m_result = MAV_RESULT_ACCEPTED;
};

} // namespace groundseen
