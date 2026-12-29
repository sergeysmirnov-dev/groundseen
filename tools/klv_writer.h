// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "klv/klv_packet.h"

#include <QByteArray>

// A MISB ST 0601 packet with everything that is known.
[[nodiscard]] QByteArray klvPacketOf(const groundseen::KlvTelemetry &telemetry);

// The same from ready items, for packets that a test makes by hand.
[[nodiscard]] QByteArray klvPacketOf(const QByteArray &items);
