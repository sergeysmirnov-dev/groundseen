// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sources/srt_reader.h"

#include "core/geo.h"

#include <cctype>
#include <charconv>
#include <cmath>

namespace groundseen {

namespace {

bool isDigit(char symbol)
{
    return std::isdigit(static_cast<unsigned char>(symbol)) != 0;
}

std::string_view withoutSpaces(std::string_view text)
{
    const std::size_t start = text.find_first_not_of(" \t");
    return start == std::string_view::npos ? std::string_view() : text.substr(start);
}

// Finds "name: 12.5" and "name : 12.5".
std::optional<double> valueOf(std::string_view text, std::string_view name)
{
    for (std::size_t at = text.find(name); at != std::string_view::npos; at = text.find(name, at + 1)) {
        if (at > 0 && text[at - 1] != '[' && text[at - 1] != ' ')
            continue;
        std::string_view rest = withoutSpaces(text.substr(at + name.size()));
        if (!rest.starts_with(':'))
            continue;
        rest = withoutSpaces(rest.substr(1));
        double value = 0;
        const auto [end, error] = std::from_chars(rest.data(), rest.data() + rest.size(), value);
        if (error == std::errc() && std::isfinite(value))
            return value;
    }
    return std::nullopt;
}

// True when the text begins like the pattern, where 0 stands for any digit.
bool looksLike(std::string_view text, std::string_view pattern)
{
    if (text.size() < pattern.size())
        return false;
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        if (pattern[i] == '0' ? !isDigit(text[i]) : text[i] != pattern[i])
            return false;
    }
    return true;
}

int numberAt(std::string_view text, std::size_t start, std::size_t length)
{
    int number = 0;
    for (const char digit : text.substr(start, length))
        number = number * 10 + (digit - '0');
    return number;
}

// "00:01:02,345 --> 00:01:02,378"
std::optional<std::int64_t> startOf(std::string_view line)
{
    if (line.find("-->") == std::string_view::npos || !looksLike(line, "00:00:00,000"))
        return std::nullopt;
    const std::int64_t seconds = numberAt(line, 0, 2) * 3600 + numberAt(line, 3, 2) * 60 + numberAt(line, 6, 2);
    return (seconds * 1000 + numberAt(line, 9, 3)) * 1000;
}

std::string clockIn(std::string_view line)
{
    constexpr std::string_view pattern = "0000-00-00 00:00:00";
    for (std::size_t at = 0; at + pattern.size() <= line.size(); ++at) {
        const std::string_view rest = line.substr(at);
        if (!looksLike(rest, pattern))
            continue;
        std::string clock(rest.substr(0, pattern.size()));
        const std::string_view fraction = rest.substr(pattern.size());
        const bool exact = looksLike(fraction, ".000") || looksLike(fraction, ",000");
        return clock + '.' + (exact ? std::string(fraction.substr(1, 3)) : "000");
    }
    return {};
}

std::optional<SrtEntry> entryOf(std::string_view block, std::int64_t videoTimeUs)
{
    const auto latitudeDeg = valueOf(block, "latitude");
    auto longitudeDeg = valueOf(block, "longitude");
    if (!longitudeDeg)
        longitudeDeg = valueOf(block, "longtitude"); // some models write it like this
    if (!latitudeDeg || !longitudeDeg || std::abs(*latitudeDeg) > 90 || std::abs(*longitudeDeg) > 180)
        return std::nullopt;
    // Zeros until the drone has found its satellites.
    if (*latitudeDeg == 0 && *longitudeDeg == 0)
        return std::nullopt;
    return SrtEntry{.videoTimeUs = videoTimeUs,
                    .latitudeDeg = *latitudeDeg,
                    .longitudeDeg = *longitudeDeg,
                    .heightAboveTakeoffM = valueOf(block, "rel_alt"),
                    .heightAboveSeaM = valueOf(block, "abs_alt")};
}

} // namespace

SrtContent readSrt(std::string_view text)
{
    SrtContent content;
    std::optional<std::int64_t> startUs;
    std::string block;
    const auto finishBlock = [&] {
        if (startUs) {
            const auto entry = entryOf(block, *startUs);
            const bool isNew = content.entries.empty() || content.entries.back().videoTimeUs < *startUs;
            if (entry && isNew)
                content.entries.push_back(*entry);
            if (content.clockText.empty()) {
                content.clockText = clockIn(block);
                content.clockVideoTimeUs = *startUs;
            }
        }
        block.clear();
    };
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        const std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
        if (const auto nextUs = startOf(line)) {
            finishBlock();
            startUs = nextUs;
        } else {
            block += line;
            block += ' ';
        }
    }
    finishBlock();
    return content;
}

VehicleData vehicleOf(const std::vector<SrtEntry> &entries, std::int64_t videoStartUs)
{
    // There is an entry for every picture, but the receiver measures only a few times a second.
    constexpr std::int64_t stepUs = 100'000;
    VehicleData vehicle;
    vehicle.headingIsCourse = true;
    std::vector<const SrtEntry *> used;
    for (const SrtEntry &entry : entries) {
        if (used.empty() || entry.videoTimeUs - used.back()->videoTimeUs >= stepUs || &entry == &entries.back())
            used.push_back(&entry);
    }
    for (const SrtEntry *entry : used) {
        vehicle.positions.append({.timestampUs = videoStartUs + entry->videoTimeUs,
                                  .latitudeDeg = entry->latitudeDeg,
                                  .longitudeDeg = entry->longitudeDeg});
    }
    std::optional<double> headingDeg;
    for (const SrtEntry *entry : used) {
        const std::int64_t timestampUs = videoStartUs + entry->videoTimeUs;
        const Course course = courseAt(vehicle.positions, timestampUs);
        if (entry->heightAboveTakeoffM) {
            vehicle.motion.append({.timestampUs = timestampUs,
                                   .altitudeAboveHomeM = *entry->heightAboveTakeoffM,
                                   .altitudeAboveSeaM = entry->heightAboveSeaM.value_or(NAN),
                                   .groundSpeedMps = course.speedMps});
        }
        // A hovering drone keeps its last direction.
        constexpr double minSpeedMps = 1;
        if (course.speedMps >= minSpeedMps)
            headingDeg = course.directionDeg;
        if (headingDeg)
            vehicle.attitudes.append({.timestampUs = timestampUs, .headingDeg = *headingDeg});
    }
    return vehicle;
}

} // namespace groundseen
