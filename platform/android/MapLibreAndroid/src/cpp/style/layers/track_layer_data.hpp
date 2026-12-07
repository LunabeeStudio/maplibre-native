#pragma once

#include <mln/style/layers/custom_layer_host.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <vector>

namespace cumbly_track {

struct Cursor {
    bool visible = false;
    double x = 0.0;
    double y = 0.0;
    double altitude = 0.0;
    float diameter = 12.0f;
    float outlineWidth = 2.0f;
    std::array<float, 4> fill = {1.0f, 1.0f, 1.0f, 1.0f};
    std::array<float, 4> outline = {19.0f / 255.0f, 53.0f / 255.0f, 94.0f / 255.0f, 1.0f};
};

struct CurtainStyle {
    float alphaAtLine = 0.1f;
    float alphaAtGround = 0.5f;
    float sinkMeters = 30.0f;
};

// The part of the curtain that shows, on the scale of the per-point times handed to setTrack: nothing past `head`,
// nothing before `tail`, and the alpha rising from 0 to its full value over `fade` after `tail`. The default shows it
// all.
struct CurtainWindow {
    float head = std::numeric_limits<float>::max();
    float tail = std::numeric_limits<float>::lowest();
    float fade = 0.0f;
};

struct TrackData {
    std::mutex mutex;
    std::vector<float> vertices;
    // Triangle list, kCurtainFloatsPerVertex per vertex; empty until the track comes with ground heights.
    std::vector<float> curtainVertices;
    CurtainStyle curtain;
    CurtainWindow curtainWindow;
    double originX = 0.0;
    double originY = 0.0;
    float halfWidth = 1.5f;
    float altitudeScale = 1.0f;
    bool lineVisible = true;
    Cursor cursor;
    uint64_t revision = 0;
};

constexpr int kFloatsPerVertex = 11;
// Curtain vertex: x, y, z, packed colour, foot, time. A line-end vertex has foot 0 and z at the altitude; a foot vertex
// has z at the ground height and foot the height of the line above it (at least 1 m), which the shader sinks and grades
// with. The time is the point's own, which the shader cuts the window by.
constexpr int kCurtainFloatsPerVertex = 6;

std::array<float, 4> unpackColor(uint32_t argb);

// Replaces the track with `count` points: `lonLatAltitudes` holds longitude, latitude and altitude for each one, and
// `argb` its colour. `groundsMeters`, when not null, holds the ground height under each point (NaN where unknown) and
// adds the curtain: a band from each point down to its ground, left out where either end of a stretch has none.
// `times`, when not null, holds the time of each point on the scale the curtain window is set in; null gives every
// point 0.
void setTrack(TrackData& data,
              const double* lonLatAltitudes,
              const double* groundsMeters,
              const double* times,
              const uint32_t* argb,
              size_t count);

inline void setTrack(TrackData& data, const double* lonLatAltitudes, const uint32_t* argb, size_t count) {
    setTrack(data, lonLatAltitudes, nullptr, nullptr, argb, count);
}

void setCursor(TrackData& data, double longitude, double latitude, double altitude);

std::unique_ptr<mln::style::CustomLayerHost> createHost(std::shared_ptr<TrackData> data);

} // namespace cumbly_track
