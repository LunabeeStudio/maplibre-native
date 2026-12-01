#include <mln/util/tile_range.hpp>
#include <mln/util/geo.hpp>
#include <mln/map/transform.hpp>

#include <gtest/gtest.h>

#include <cmath>

using namespace mln;

TEST(TileRange, ContainsWorld) {
    auto range = util::TileRange::fromLatLngBounds(LatLngBounds::world(), 0);
    EXPECT_TRUE(range.contains(CanonicalTileID(0, 0, 0)));
    EXPECT_FALSE(range.contains(CanonicalTileID(10, 0, 0)));
}

TEST(TileRange, ContainsBoundsFromTile) {
    {
        const LatLngBounds bounds{CanonicalTileID(3, 7, 0)};
        auto range = util::TileRange::fromLatLngBounds(bounds, 3);
        EXPECT_TRUE(range.contains(CanonicalTileID(3, 7, 0)));
    }
    {
        const LatLngBounds bounds{CanonicalTileID(10, 162, 395)};
        auto range = util::TileRange::fromLatLngBounds(bounds, 10);
        EXPECT_TRUE(range.contains(CanonicalTileID(10, 162, 395)));
    }
}

TEST(TileRange, ContainsMultiZoom) {
    auto wrappedBounds = LatLngBounds::hull({37.6609, -122.5744}, {37.8271, -122.3204});
    auto range = util::TileRange::fromLatLngBounds(wrappedBounds, 5, 13);
    EXPECT_FALSE(range.contains(CanonicalTileID(0, 0, 0)));
    EXPECT_FALSE(range.contains(CanonicalTileID(5, 3, 11)));
    EXPECT_FALSE(range.contains(CanonicalTileID(6, 9, 22)));
    EXPECT_TRUE(range.contains(CanonicalTileID(5, 5, 12)));
    EXPECT_TRUE(range.contains(CanonicalTileID(6, 10, 24)));
    EXPECT_TRUE(range.contains(CanonicalTileID(13, 1310, 3166)));
}

TEST(TileRange, ContainsIntersectingTiles) {
    auto bounds = LatLngBounds::hull({37.6609, -122.5744}, {37.8271, -122.3204});
    auto range = util::TileRange::fromLatLngBounds(bounds, 13);
    EXPECT_FALSE(range.contains(CanonicalTileID(13, 1316, 3100)));
    EXPECT_TRUE(range.contains(CanonicalTileID(13, 1310, 3166)));
}

TEST(TileRange, ContainsWrappedBounds) {
    auto wrappedBounds = LatLngBounds::hull({37.6609, 237.6796}, {37.8271, 237.4256});
    auto range = util::TileRange::fromLatLngBounds(wrappedBounds, 13);
    EXPECT_FALSE(range.contains(CanonicalTileID(13, 1316, 3100)));
    EXPECT_TRUE(range.contains(CanonicalTileID(13, 1310, 3166)));
}

TEST(TileRange, ContainsBoundsCrossingAntimeridian) {
    {
        auto crossingBounds = LatLngBounds::hull({-20.9615, -214.309}, {19.477, -155.830});
        auto range = util::TileRange::fromLatLngBounds(crossingBounds, 1);
        EXPECT_TRUE(range.contains(CanonicalTileID(1, 1, 1)));
        EXPECT_TRUE(range.contains(CanonicalTileID(1, 0, 0)));
    }
    {
        auto crossingBounds = LatLngBounds::hull({-20.9615, -214.309}, {19.477, -155.830});
        auto range = util::TileRange::fromLatLngBounds(crossingBounds, 6);
        EXPECT_FALSE(range.contains(CanonicalTileID(6, 55, 34)));
        EXPECT_FALSE(range.contains(CanonicalTileID(6, 5, 28)));
        EXPECT_TRUE(range.contains(CanonicalTileID(6, 63, 28)));
    }
}

TEST(TileRange, ContainsUnwrappedWorld) {
    // The whole world, measured from the prime meridian.
    auto range = util::TileRange::fromLatLngBounds(LatLngBounds::hull({-90, 0}, {90, 360}), 2);
    for (uint32_t x = 0; x < 4; x++) {
        EXPECT_TRUE(range.contains(CanonicalTileID(2, x, 1))) << x;
    }
}

TEST(TileRange, ContainsBoundsWiderThanTheWorld) {
    auto range = util::TileRange::fromLatLngBounds(LatLngBounds::hull({10, 10}, {20, 375}), 2);
    for (uint32_t x = 0; x < 4; x++) {
        EXPECT_TRUE(range.contains(CanonicalTileID(2, x, 1))) << x;
    }
}

TEST(TileRange, ContainsBoundsReachingEveryColumn) {
    // Less than a world wide, but it starts in column 2 and ends in column 2
    // one world east, so it touches every column.
    auto range = util::TileRange::fromLatLngBounds(LatLngBounds::hull({10, 10}, {20, 365}), 2);
    for (uint32_t x = 0; x < 4; x++) {
        EXPECT_TRUE(range.contains(CanonicalTileID(2, x, 1))) << x;
    }
}

TEST(TileRange, ContainsBoundsOneWorldWest) {
    // The same column as {{10, 0}, {20, 10}}.
    auto range = util::TileRange::fromLatLngBounds(LatLngBounds::hull({10, -360}, {20, -350}), 2);
    EXPECT_TRUE(range.contains(CanonicalTileID(2, 2, 1)));
    EXPECT_FALSE(range.contains(CanonicalTileID(2, 1, 1)));
    EXPECT_FALSE(range.contains(CanonicalTileID(2, 3, 1)));
    EXPECT_FALSE(range.contains(CanonicalTileID(2, 0, 1)));
}

TEST(TileRange, ContainsBoundsWhoseWidthOverflows) {
    // Both edges are finite, but the width is not.
    auto range = util::TileRange::fromLatLngBounds(LatLngBounds::hull({10, -1e308}, {20, 1e308}), 2);
    for (uint32_t x = 0; x < 4; x++) {
        EXPECT_TRUE(range.contains(CanonicalTileID(2, x, 1))) << x;
    }
}

TEST(TileRange, ContainsHugeLongitude) {
    // A whole number of worlds east of the prime meridian, so column 4 of 8.
    // 180 more degrees round away at this magnitude.
    const double longitude = 360.0 * std::pow(2.0, 52);
    auto range = util::TileRange::fromLatLngBounds(LatLngBounds::hull({10, longitude}, {20, longitude}), 3);
    EXPECT_TRUE(range.contains(CanonicalTileID(3, 4, 3)));
    EXPECT_FALSE(range.contains(CanonicalTileID(3, 5, 3)));
}

TEST(TileRange, InvertedBoundsStayInTheWorld) {
    // Empty bounds are inverted: their east edge is west of their west edge.
    auto range = util::TileRange::fromLatLngBounds(LatLngBounds::empty(), 2);
    EXPECT_LT(range.range.max.x, 4u);
    EXPECT_FALSE(range.contains(CanonicalTileID(2, 0, 1)));
}
