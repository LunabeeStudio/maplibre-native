#pragma once

#include <mln/storage/resource_options.hpp>
#include <mln/util/chrono.hpp>
#include <mln/util/client_options.hpp>
#include <mln/util/geo.hpp>
#include <mln/util/noncopyable.hpp>
#include <mln/util/tileset.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mln {

class FileSource;

/**
 * @brief Ground heights read straight from DEM tiles, with no map and no renderer.
 *
 * `Map::getTerrainElevation` only knows the DEM tiles the renderer loaded for the current camera,
 * so it needs a map on screen. This class fetches the raster-dem tiles under the coordinates
 * itself, through a `FileSource`, decodes them and samples them.
 *
 * ### Tiles
 *
 * All tiles are read at one zoom (`Options::zoom`), from one URL template (`Options::urlTemplate`,
 * `{z}`, `{x}`, `{y}` and the other tokens a raster-dem source accepts). A request is built with
 * `Resource::tile`, exactly as a raster-dem source builds it from the `tiles` of its TileJSON:
 * pass that same template string, and the `ResourceOptions` of the map, and the query reads and
 * writes the same HTTP cache and offline database entries as the map's relief source (the
 * database keys a tile by template, pixel ratio, x, y and z). The tile size is whatever the DEM
 * gives: any square image.
 *
 * ### Sampling
 *
 * Bilinear between the four nearest pixel centres, the position clamped to the centres of the
 * tile's outermost pixels (no read across a tile edge). Heights are in meters, decoded as
 * `DEMData` decodes them, so a terrarium "no data" pixel (RGB 0, 0, 0) reads 0 m.
 *
 * ### Threads
 *
 * The query owns one thread, with its own run loop. The file source is asked from it, the tiles are
 * decoded on it, and `elevations` callbacks run on it. Nothing needs a run loop of the caller.
 *
 * - `elevations`, `cachedElevation` and `failedRecently` are safe to call from any thread, at any
 *   time. `elevations` returns at once. `cachedElevation` and `failedRecently` read a mutex-guarded
 *   table and never wait for the network, the disk or a decode: a render thread can call them every
 *   frame.
 * - The `elevations` callback runs on the query's thread, never inside the call, after every
 *   coordinate has a height or a null. Keep it short, and hand over to another thread for
 *   anything long. It must not destroy the query.
 * - Destroying the query stops its thread, after answering the `elevations` calls still waiting with
 *   null heights, on that thread. Destroy it from any thread but its own.
 */
class TerrainElevationQuery : private util::noncopyable {
public:
    struct Options {
        /// Tile URL template, as in the `tiles` of a raster-dem TileJSON.
        std::string urlTemplate;
        Tileset::RasterEncoding encoding = Tileset::RasterEncoding::Terrarium;
        /// The tile zoom every height is read at, from 0 to `util::DEFAULT_MAX_ZOOM`.
        uint8_t zoom = 12;
        /// The pixel ratio of the map whose cache entries are shared. It only matters for a
        /// template that has a `{ratio}` token.
        float pixelRatio = 1.0f;
        /// Decoded tiles kept in memory, least recently used out first.
        std::size_t maxCachedTiles = 12;
        /// A tile that has not answered after this long counts as failed.
        Duration requestTimeout = std::chrono::seconds(10);
        /// After a tile failed, it is not asked for again for this long.
        Duration retryAfter = std::chrono::seconds(30);
    };

    /// One height in meters per coordinate, in the order asked, null where there is none: the
    /// coordinate is outside the tile set (latitude beyond the Web Mercator limit, longitude outside
    /// [-180, 180)), or its tile failed, timed out, or is not a valid DEM.
    using Heights = std::vector<std::optional<double>>;
    using Callback = std::function<void(Heights)>;

    /// Reads through `fileSource`, which is asked from the query's thread.
    /// Throws `std::invalid_argument` when `Options::zoom` is beyond `util::DEFAULT_MAX_ZOOM`.
    TerrainElevationQuery(Options, std::shared_ptr<FileSource> fileSource);

    /// Reads through the shared resource loader (`FileSourceType::ResourceLoader`) that
    /// `FileSourceManager` hands out for these options, the one a `Map` made with the same options
    /// uses: same HTTP cache, same offline database.
    TerrainElevationQuery(Options, const ResourceOptions&, const ClientOptions& = ClientOptions());

    ~TerrainElevationQuery();

    /// The ground height under each coordinate, fetching the tiles that are neither decoded in
    /// memory nor failed lately. `callback` gets the heights once, on the query's thread.
    void elevations(std::vector<LatLng> coordinates, Callback callback);

    /// The ground height under `coordinate` from a tile already decoded in memory, null when there
    /// is none. Reads no file, starts no request and waits for nothing but a short lock. Tiles come
    /// in through `elevations`.
    std::optional<double> cachedElevation(const LatLng& coordinate) const;

    /// Whether the tile under `coordinate` failed, or timed out, less than `Options::retryAfter` ago:
    /// asking for it again would only wait for nothing. False outside the tile set.
    bool failedRecently(const LatLng& coordinate) const;

private:
    class Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace mln
