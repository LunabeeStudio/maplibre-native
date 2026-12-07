#include "track_layer_data.hpp"

#include "custom_layer_common.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace cumbly_track {

namespace {

constexpr double kMinCurtainSpanMeters = 1.0;
constexpr uint32_t kOpaque = 0xFF000000u;

void put(std::vector<float>& out, double x, double y, double z) {
    out.push_back(static_cast<float>(x));
    out.push_back(static_cast<float>(y));
    out.push_back(static_cast<float>(z));
}

void putCurtainVertex(
    std::vector<float>& out, double x, double y, double z, float packedColor, float foot, float time) {
    put(out, x, y, z);
    out.push_back(packedColor);
    out.push_back(foot);
    out.push_back(time);
}

float packColor(uint32_t argb) {
    const std::array<uint8_t, 4> rgba = {static_cast<uint8_t>((argb >> 16) & 0xFF),
                                         static_cast<uint8_t>((argb >> 8) & 0xFF),
                                         static_cast<uint8_t>(argb & 0xFF),
                                         static_cast<uint8_t>((argb >> 24) & 0xFF)};
    float packed = 0.0f;
    static_assert(sizeof(packed) == sizeof(rgba));
    std::memcpy(&packed, rgba.data(), sizeof(packed));
    return packed;
}

} // namespace

std::array<float, 4> unpackColor(uint32_t argb) {
    return {static_cast<float>((argb >> 16) & 0xFF) / 255.0f,
            static_cast<float>((argb >> 8) & 0xFF) / 255.0f,
            static_cast<float>(argb & 0xFF) / 255.0f,
            static_cast<float>((argb >> 24) & 0xFF) / 255.0f};
}

void setTrack(TrackData& data,
              const double* lonLatAltitudes,
              const double* groundsMeters,
              const double* times,
              const uint32_t* argb,
              size_t count) {
    std::vector<double> xs(count);
    std::vector<double> ys(count);
    for (size_t i = 0; i < count; ++i) {
        xs[i] = cumbly_common::mercatorX(lonLatAltitudes[i * 3]);
        ys[i] = cumbly_common::mercatorY(lonLatAltitudes[i * 3 + 1]);
    }
    const double originX = count > 0 ? xs[0] : 0.0;
    const double originY = count > 0 ? ys[0] : 0.0;

    std::vector<float> vertices;
    vertices.reserve(count * 2 * kFloatsPerVertex);
    for (size_t i = 0; i < count; ++i) {
        const size_t previous = i > 0 ? i - 1 : i;
        const size_t next = i + 1 < count ? i + 1 : i;
        const uint32_t color = argb[i];
        const float packedColor = packColor(color);
        for (const float side : {-1.0f, 1.0f}) {
            put(vertices, xs[i] - originX, ys[i] - originY, lonLatAltitudes[i * 3 + 2]);
            put(vertices, xs[previous] - originX, ys[previous] - originY, lonLatAltitudes[previous * 3 + 2]);
            put(vertices, xs[next] - originX, ys[next] - originY, lonLatAltitudes[next * 3 + 2]);
            vertices.push_back(side);
            vertices.push_back(packedColor);
        }
    }

    std::vector<float> curtainVertices;
    if (groundsMeters != nullptr && count > 1) {
        curtainVertices.reserve((count - 1) * 6 * kCurtainFloatsPerVertex);
        const auto timeAt = [&](size_t k) {
            return times != nullptr ? static_cast<float>(times[k]) : 0.0f;
        };
        const auto top = [&](size_t k) {
            putCurtainVertex(curtainVertices,
                             xs[k] - originX,
                             ys[k] - originY,
                             lonLatAltitudes[k * 3 + 2],
                             packColor(argb[k] | kOpaque),
                             0.0f,
                             timeAt(k));
        };
        const auto foot = [&](size_t k) {
            const double span = std::max(lonLatAltitudes[k * 3 + 2] - groundsMeters[k], kMinCurtainSpanMeters);
            putCurtainVertex(curtainVertices,
                             xs[k] - originX,
                             ys[k] - originY,
                             groundsMeters[k],
                             packColor(argb[k] | kOpaque),
                             static_cast<float>(span),
                             timeAt(k));
        };
        for (size_t i = 0; i + 1 < count; ++i) {
            const size_t j = i + 1;
            if (!std::isfinite(groundsMeters[i]) || !std::isfinite(groundsMeters[j])) continue;
            top(i);
            foot(i);
            top(j);
            top(j);
            foot(i);
            foot(j);
        }
    }

    std::lock_guard<std::mutex> lock(data.mutex);
    data.vertices = std::move(vertices);
    data.curtainVertices = std::move(curtainVertices);
    data.originX = originX;
    data.originY = originY;
    data.revision++;
}

void setCursor(TrackData& data, double longitude, double latitude, double altitude) {
    const double x = cumbly_common::mercatorX(longitude);
    const double y = cumbly_common::mercatorY(latitude);
    std::lock_guard<std::mutex> lock(data.mutex);
    data.cursor.visible = true;
    data.cursor.x = x;
    data.cursor.y = y;
    data.cursor.altitude = altitude;
}

} // namespace cumbly_track
