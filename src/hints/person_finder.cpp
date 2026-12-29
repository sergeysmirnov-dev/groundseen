// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hints/person_finder.h"

// Windows has its own old copy of the library. With this the version is checked before the first use.
#define ORT_API_MANUAL_INIT
#include <onnxruntime_cxx_api.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <span>
#include <stdexcept>

namespace groundseen {

namespace {

constexpr int kInputPx = 384;
constexpr int kOverlapPx = 64; // of the input, more than most people from the air
constexpr std::size_t kPersonClass = 1;

constexpr const char *kInputs[]{"pixel_values"};
constexpr const char *kOutputs[]{"pred_boxes", "logits"};

// What the model was trained with.
constexpr std::array kMean{0.485f, 0.456f, 0.406f};
constexpr std::array kDeviation{0.229f, 0.224f, 0.225f};

void loadLibrary()
{
    const OrtApi *api = OrtGetApiBase()->GetApi(ORT_API_VERSION);
    if (!api)
        throw std::runtime_error(std::string("wrong version of ONNX Runtime: ") + OrtGetApiBase()->GetVersionString());
    Ort::InitApi(api);
    // The library may report to its authors how it is used. This program sends nothing.
#ifdef _WIN32
    _putenv_s("ORT_DISABLE_TELEMETRY", "1");
#else
    setenv("ORT_DISABLE_TELEMETRY", "1", 1);
#endif
}

Ort::SessionOptions optionsFor(int threadCount)
{
    Ort::SessionOptions options;
    options.SetIntraOpNumThreads(threadCount);
    options.SetLogSeverityLevel(ORT_LOGGING_LEVEL_ERROR);
    return options;
}

// Red, green and blue planes, one after another. Everything outside the picture is black.
void fillInput(const PictureData &picture, const PictureBox &tile, int shrink, std::vector<float> &input)
{
    const int left = int(tile.left);
    const int top = int(tile.top);
    std::size_t to = 0;
    for (std::size_t color = 0; color < 3; ++color) {
        for (int y = 0; y < kInputPx; ++y) {
            for (int x = 0; x < kInputPx; ++x) {
                int sum = 0;
                for (int fromY = top + y * shrink; fromY < top + (y + 1) * shrink; ++fromY) {
                    for (int fromX = left + x * shrink; fromX < left + (x + 1) * shrink; ++fromX) {
                        if (fromX < picture.widthPx && fromY < picture.heightPx)
                            sum += picture.rgb[fromY * picture.bytesPerLine + fromX * 3 + std::ptrdiff_t(color)];
                    }
                }
                const float value = float(sum) / float(shrink * shrink * 255);
                input[to++] = (value - kMean[color]) / kDeviation[color];
            }
        }
    }
}

} // namespace

struct PersonFinder::Model {
    Ort::Env env{nullptr};
    Ort::Session session{nullptr};
};

bool PersonFinder::isAvailable()
{
    return true;
}

PersonFinder::PersonFinder(const std::filesystem::path &model, int threadCount)
{
    try {
        loadLibrary();
        auto loaded = std::make_unique<Model>();
        loaded->env = Ort::Env(ORT_LOGGING_LEVEL_ERROR, "groundseen");
        loaded->env.DisableTelemetryEvents();
        loaded->session = Ort::Session(loaded->env, model.c_str(), optionsFor(threadCount));
        const std::vector<std::string> outputs = loaded->session.GetOutputNames();
        const auto isThere = [&outputs](const char *name) { return std::ranges::find(outputs, name) != outputs.end(); };
        if (loaded->session.GetInputNames() != std::vector<std::string>{kInputs[0]}
            || !std::ranges::all_of(kOutputs, isThere)) {
            throw std::runtime_error("not an RF-DETR model");
        }
        m_model = std::move(loaded);
    } catch (const std::exception &error) {
        m_errorText = error.what();
    }
}

PersonFinder::~PersonFinder() = default;

std::vector<Finding> PersonFinder::find(const PictureData &picture, PictureSize size)
{
    std::vector<Finding> findings;
    if (!m_model)
        return findings;
    const int shrink = size == PictureSize::Half ? 2 : 1;
    const int tilePx = kInputPx * shrink;
    const std::array<std::int64_t, 4> inputShape{1, 3, kInputPx, kInputPx};
    std::vector<float> input(3 * kInputPx * kInputPx);
    const auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    try {
        for (const PictureBox &tile : tilesOf(picture.widthPx, picture.heightPx, tilePx, kOverlapPx * shrink)) {
            fillInput(picture, tile, shrink, input);
            const Ort::Value value = Ort::Value::CreateTensor<float>(memory, input.data(), input.size(),
                                                                     inputShape.data(), inputShape.size());
            const std::vector<Ort::Value> results =
                m_model->session.Run(Ort::RunOptions{nullptr}, kInputs, &value, 1, kOutputs, 2);
            // One row for each guess: the center and the size as parts of the tile, and a number for
            // each kind of thing.
            const std::vector<std::int64_t> shape = results[1].GetTensorTypeAndShapeInfo().GetShape();
            if (shape.size() != 3 || shape[2] <= std::int64_t(kPersonClass)
                || results[0].GetTensorTypeAndShapeInfo().GetElementCount() != std::size_t(shape[1]) * 4) {
                throw std::runtime_error("the model gives something unexpected");
            }
            const float *boxes = results[0].GetTensorData<float>();
            const float *kinds = results[1].GetTensorData<float>();
            for (std::int64_t i = 0; i < shape[1]; ++i) {
                const double confidence = 1 / (1 + std::exp(-double(kinds[i * shape[2] + std::int64_t(kPersonClass)])));
                if (!(confidence >= leastConfidence))
                    continue;
                const std::span<const float, 4> box(boxes + i * 4, 4);
                const double centerX = tile.left + double(box[0]) * tilePx;
                const double centerY = tile.top + double(box[1]) * tilePx;
                const double halfWidth = double(box[2]) * tilePx / 2;
                const double halfHeight = double(box[3]) * tilePx / 2;
                const PictureBox place{std::max(centerX - halfWidth, 0.0), std::max(centerY - halfHeight, 0.0),
                                       std::min(centerX + halfWidth, double(picture.widthPx)),
                                       std::min(centerY + halfHeight, double(picture.heightPx))};
                if (!isStripAtSeam(place, tile, picture.widthPx, picture.heightPx))
                    findings.push_back({.box = place, .confidence = confidence});
            }
        }
    } catch (const std::exception &error) {
        m_errorText = error.what();
        return {};
    }
    return withoutRepeats(std::move(findings));
}

} // namespace groundseen
