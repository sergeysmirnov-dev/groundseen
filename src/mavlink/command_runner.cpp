// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mavlink/command_runner.h"

namespace groundseen {

namespace {

constexpr std::int64_t kAnswerTimeoutUs = 1'500'000;
// The autopilot has the command and is still busy with it.
constexpr std::int64_t kProgressTimeoutUs = 20'000'000;
constexpr int kMaxAttempts = 3;

} // namespace

void CommandRunner::start(std::vector<Command> steps)
{
    *this = {};
    m_steps = std::move(steps);
    m_state = m_steps.empty() ? CommandState::Idle : CommandState::Waiting;
}

void CommandRunner::cancel()
{
    *this = {};
}

std::optional<CommandRunner::Sending> CommandRunner::takeDue(std::int64_t nowUs)
{
    if (m_state != CommandState::Waiting || (m_deadlineUs && nowUs < *m_deadlineUs))
        return std::nullopt;
    if (m_inProgress || m_attempt >= kMaxAttempts) {
        m_state = CommandState::NoAnswer;
        return std::nullopt;
    }
    m_deadlineUs = nowUs + kAnswerTimeoutUs;
    return Sending{m_steps[m_current], m_attempt++};
}

void CommandRunner::onAnswer(const mavlink_command_ack_t &answer, std::int64_t nowUs)
{
    // An answer to something that was not sent yet belongs to an older command.
    if (m_state != CommandState::Waiting || m_attempt == 0 || answer.command != m_steps[m_current].id)
        return;
    if (answer.result == MAV_RESULT_IN_PROGRESS) {
        m_inProgress = true;
        m_deadlineUs = nowUs + kProgressTimeoutUs;
        return;
    }
    if (answer.result != MAV_RESULT_ACCEPTED) {
        m_state = CommandState::Rejected;
        m_result = answer.result;
        return;
    }
    m_attempt = 0;
    m_inProgress = false;
    m_deadlineUs.reset();
    if (++m_current == m_steps.size())
        m_state = CommandState::Accepted;
}

} // namespace groundseen
