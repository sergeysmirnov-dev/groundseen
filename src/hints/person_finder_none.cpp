// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hints/person_finder.h"

// Stands in when the program is built without ONNX Runtime.

namespace groundseen {

struct PersonFinder::Model {
};

bool PersonFinder::isAvailable()
{
    return false;
}

PersonFinder::PersonFinder(const std::filesystem::path &, int) : m_errorText("built without ONNX Runtime") {}

PersonFinder::~PersonFinder() = default;

std::vector<Finding> PersonFinder::find(const PictureData &, PictureSize)
{
    return {};
}

} // namespace groundseen
