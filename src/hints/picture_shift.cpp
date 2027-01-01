// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hints/picture_shift.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numeric>

namespace groundseen {

namespace {

constexpr int kWidthPx = 96;
// 1 is the same picture. Neighbours a second apart usually give more than 0.8.
constexpr double kLeastLikeness = 0.5;

// How well the pictures fit when the second one is moved: from -1 to 1. A plain area fits another one.
double likeness(const SmallPicture &before, const SmallPicture &after, int rightPx, int downPx)
{
    const int fromX = std::max(0, -rightPx);
    const int toX = before.widthPx - std::max(0, rightPx);
    const int fromY = std::max(0, -downPx);
    const int toY = before.heightPx - std::max(0, downPx);
    std::int64_t sumA = 0;
    std::int64_t sumB = 0;
    std::int64_t sumAA = 0;
    std::int64_t sumBB = 0;
    std::int64_t sumAB = 0;
    for (int y = fromY; y < toY; ++y) {
        const std::uint8_t *lineA = before.gray.data() + std::ptrdiff_t(y) * before.widthPx;
        const std::uint8_t *lineB = after.gray.data() + std::ptrdiff_t(y + downPx) * after.widthPx + rightPx;
        for (int x = fromX; x < toX; ++x) {
            const int a = lineA[x];
            const int b = lineB[x];
            sumA += a;
            sumB += b;
            sumAA += a * a;
            sumBB += b * b;
            sumAB += a * b;
        }
    }
    const double count = double(toX - fromX) * double(toY - fromY);
    const double spreadA = double(sumAA) - double(sumA) * double(sumA) / count;
    const double spreadB = double(sumBB) - double(sumB) * double(sumB) / count;
    if (spreadA < count && spreadB < count)
        return 1;
    if (spreadA < count || spreadB < count)
        return 0;
    return (double(sumAB) - double(sumA) * double(sumB) / count) / std::sqrt(spreadA * spreadB);
}

// The top of a curve through three neighbours, from -0.5 to 0.5.
double topBetween(double left, double middle, double right)
{
    const double bend = left - 2 * middle + right;
    return bend < 0 ? std::clamp((left - right) / (2 * bend), -0.5, 0.5) : 0;
}

// The gray of a point is from 0 to 4 * 255.
template <typename GrayAt>
SmallPicture smallPictureOf(int widthPx, int heightPx, GrayAt grayAt)
{
    SmallPicture small;
    if (widthPx < kWidthPx || heightPx <= 0)
        return small;
    small.widthPx = kWidthPx;
    small.heightPx = std::clamp(int(std::int64_t(heightPx) * kWidthPx / widthPx), 1, heightPx);
    small.gray.reserve(std::size_t(small.widthPx) * std::size_t(small.heightPx));
    // Some points of each square are enough, a large picture has hundreds of them.
    const int stepX = std::max(widthPx / kWidthPx / 8, 1);
    const int stepY = std::max(heightPx / small.heightPx / 8, 1);
    for (int y = 0; y < small.heightPx; ++y) {
        const int top = int(std::int64_t(heightPx) * y / small.heightPx);
        const int bottom = int(std::int64_t(heightPx) * (y + 1) / small.heightPx);
        for (int x = 0; x < small.widthPx; ++x) {
            const int left = int(std::int64_t(widthPx) * x / small.widthPx);
            const int right = int(std::int64_t(widthPx) * (x + 1) / small.widthPx);
            int sum = 0;
            int count = 0;
            for (int fromY = top; fromY < bottom; fromY += stepY) {
                for (int fromX = left; fromX < right; fromX += stepX) {
                    sum += grayAt(fromX, fromY);
                    count += 4;
                }
            }
            small.gray.push_back(std::uint8_t(sum / count));
        }
    }
    return small;
}

} // namespace

SmallPicture smallPictureOf(const PictureData &picture)
{
    return smallPictureOf(picture.widthPx, picture.heightPx, [&picture](int x, int y) {
        const std::uint8_t *point = picture.rgb + y * picture.bytesPerLine + x * 3;
        return point[0] + 2 * point[1] + point[2];
    });
}

SmallPicture smallPictureOf(const std::uint8_t *gray, int widthPx, int heightPx, std::ptrdiff_t bytesPerLine)
{
    return smallPictureOf(widthPx, heightPx, [gray, bytesPerLine](int x, int y) { return 4 * gray[y * bytesPerLine + x]; });
}

bool isPlain(const SmallPicture &picture)
{
    constexpr double leastSpread = 12; // of 255 levels of gray
    const double count = std::max(double(picture.gray.size()), 1.0);
    const double mean = std::accumulate(picture.gray.begin(), picture.gray.end(), 0.0) / count;
    const double squares = std::accumulate(picture.gray.begin(), picture.gray.end(), 0.0, [mean](double sum, double gray) {
        return sum + (gray - mean) * (gray - mean);
    });
    return std::sqrt(squares / count) < leastSpread;
}

std::optional<PictureShift> shiftBetween(const SmallPicture &before, const SmallPicture &after)
{
    if (before.gray.empty() || before.widthPx != after.widthPx || before.heightPx != after.heightPx)
        return std::nullopt;
    const int farthestX = before.widthPx / 3;
    const int farthestY = before.heightPx / 3;
    int bestX = 0;
    int bestY = 0;
    // A picture that did not move wins over an equal one that did.
    double best = likeness(before, after, 0, 0);
    for (int down = -farthestY; down <= farthestY; ++down) {
        for (int right = -farthestX; right <= farthestX; ++right) {
            const double value = likeness(before, after, right, down);
            if (value > best) {
                best = value;
                bestX = right;
                bestY = down;
            }
        }
    }
    if (best < kLeastLikeness)
        return std::nullopt;
    double partX = 0;
    double partY = 0;
    if (std::abs(bestX) < farthestX && std::abs(bestY) < farthestY) {
        partX = topBetween(likeness(before, after, bestX - 1, bestY), best, likeness(before, after, bestX + 1, bestY));
        partY = topBetween(likeness(before, after, bestX, bestY - 1), best, likeness(before, after, bestX, bestY + 1));
    }
    return PictureShift{.right = (bestX + partX) / before.widthPx, .down = (bestY + partY) / before.widthPx};
}

} // namespace groundseen
