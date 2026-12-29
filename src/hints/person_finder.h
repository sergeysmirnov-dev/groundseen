// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "hints/picture_tiles.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace groundseen {

// A picture in memory: red, green and blue, one byte each.
struct PictureData {
    const std::uint8_t *rgb = nullptr;
    int widthPx = 0;
    int heightPx = 0;
    std::ptrdiff_t bytesPerLine = 0;
};

// Finds places in a picture that look like a person. It needs an RF-DETR model in a file. Everything
// happens on this computer.
class PersonFinder
{
public:
    // Weaker findings are left out: almost all of them are false.
    static constexpr double leastConfidence = 0.2;

    // False when the program was built without ONNX Runtime.
    [[nodiscard]] static bool isAvailable();

    // What the model gets. Half the size is about four times faster. Full size finds smaller people but
    // may lose others, so a thorough search uses both.
    enum class PictureSize {
        Half,
        Full,
    };

    PersonFinder(const std::filesystem::path &model, int threadCount);
    ~PersonFinder();

    [[nodiscard]] const std::string &errorText() const { return m_errorText; } // empty on success

    // The surest first, in pixels of the picture. Takes about 0.1 s for each tile.
    [[nodiscard]] std::vector<Finding> find(const PictureData &picture, PictureSize size = PictureSize::Half);

private:
    struct Model;
    std::unique_ptr<Model> m_model;
    std::string m_errorText;
};

} // namespace groundseen
