#pragma once

#include <mln/tile/tile_id.hpp>
#include <mln/util/range.hpp>
#include <mln/util/geo.hpp>
#include <mln/util/projection.hpp>

#include <algorithm>
#include <cmath>

namespace mln {
namespace util {

class TileRange {
public:
    Range<Point<uint32_t>> range;
    Range<uint8_t> zoomRange;

    // Compute the range of tiles covered by the bounds at maxZoom.
    static TileRange fromLatLngBounds(const LatLngBounds& bounds, uint8_t minZoom, uint8_t maxZoom) noexcept {
        if (minZoom > maxZoom) {
            std::swap(minZoom, maxZoom);
        }

        // Wrap the west edge into the world and keep the bounds' width, so
        // unwrapped longitudes name the same columns as wrapped ones. fmod()
        // is exact, so it goes first, before any rounding: a huge longitude
        // still lands on its own meridian. The width of bounds with huge
        // longitudes can overflow to infinity, which covers the world. An
        // inverted interval counts as its west edge.
        const double west = util::wrap(
            std::fmod(bounds.west(), util::DEGREES_MAX), -util::LONGITUDE_MAX, util::LONGITUDE_MAX);
        const double width = std::max(bounds.east() - bounds.west(), 0.0);
        const bool coversWorld = !(width < util::DEGREES_MAX);
        auto swProj = Projection::project(LatLng(bounds.south(), west), maxZoom);
        auto neProj = Projection::project(LatLng(bounds.north(), coversWorld ? west : west + width), maxZoom);

        const auto maxTile = std::pow(2.0, maxZoom);
        const double westColumn = std::floor(swProj.x);
        const double eastColumn = std::floor(neProj.x);
        uint32_t minX = 0;
        uint32_t maxX = static_cast<uint32_t>(maxTile - 1);
        // Bounds that reach every column cover the world. Otherwise, bounds
        // that cross the antimeridian end east of the last column, and wrap.
        if (!coversWorld && eastColumn - westColumn + 1 < maxTile) {
            minX = static_cast<uint32_t>(westColumn);
            maxX = static_cast<uint32_t>(eastColumn < maxTile ? eastColumn : eastColumn - maxTile);
        }
        const auto minY = static_cast<uint32_t>(util::clamp(std::floor(neProj.y), 0.0, maxTile));
        const auto maxY = static_cast<uint32_t>(util::clamp(std::floor(swProj.y), 0.0, maxTile));

        return {{{minX, minY}, {maxX, maxY}}, {minZoom, maxZoom}};
    }

    // Compute the range of tiles covered by the bounds.
    static TileRange fromLatLngBounds(const LatLngBounds& bounds, uint8_t z) noexcept {
        return fromLatLngBounds(bounds, z, z);
    }

    bool contains(const CanonicalTileID& tileID) const noexcept {
        if (tileID.z <= zoomRange.max && tileID.z >= zoomRange.min) {
            if (tileID.z == 0) {
                return true;
            }
            uint8_t dz = (zoomRange.max - tileID.z);
            auto x0 = range.min.x >> dz;
            auto x1 = range.max.x >> dz;
            auto y0 = range.min.y >> dz;
            auto y1 = range.max.y >> dz;
            return (range.min.x > range.max.x ? // For wrapped bounds
                        tileID.x >= x0 || tileID.x <= x1
                                              : tileID.x <= x1 && tileID.x >= x0) &&
                   tileID.y <= y1 && tileID.y >= y0;
        }
        return false;
    }

private:
    TileRange(Range<Point<uint32_t>> range_, Range<uint8_t> z_)
        : range(range_),
          zoomRange(z_) {}
};

} // namespace util
} // namespace mln
