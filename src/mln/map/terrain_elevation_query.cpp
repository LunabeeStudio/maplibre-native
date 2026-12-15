#include <mln/map/terrain_elevation_query.hpp>

#include <mln/geometry/dem_data.hpp>
#include <mln/platform/settings.hpp>
#include <mln/storage/file_source.hpp>
#include <mln/storage/file_source_manager.hpp>
#include <mln/storage/resource.hpp>
#include <mln/storage/response.hpp>
#include <mln/util/async_request.hpp>
#include <mln/util/constants.hpp>
#include <mln/util/image.hpp>
#include <mln/util/logging.hpp>
#include <mln/util/lru_cache.hpp>
#include <mln/util/thread.hpp>
#include <mln/util/timer.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <mutex>
#include <numbers>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace mln {

namespace {

struct TileKey {
    uint8_t z;
    uint32_t x;
    uint32_t y;

    bool operator==(const TileKey&) const = default;
    auto operator<=>(const TileKey&) const = default;
};

struct TileKeyHash {
    std::size_t operator()(const TileKey& tile) const noexcept {
        return std::hash<uint64_t>()((uint64_t(tile.z) << 58) ^ (uint64_t(tile.x) << 29) ^ uint64_t(tile.y));
    }
};

/// A coordinate in tile space: the tile, and where in it, as fractions of its size from its
/// north-west corner.
struct TilePosition {
    TileKey tile;
    double u;
    double v;
};

std::optional<TilePosition> locate(const LatLng& coordinate, uint8_t zoom) {
    const double latitude = coordinate.latitude();
    const double longitude = coordinate.longitude();
    const double scale = static_cast<double>(uint64_t(1) << zoom);
    const double radians = latitude * std::numbers::pi / 180.0;
    const double worldX = (longitude + 180.0) / 360.0 * scale;
    const double worldY = (1.0 - std::log(std::tan(radians) + 1.0 / std::cos(radians)) / std::numbers::pi) / 2.0 *
                          scale;
    // NaN compares false everywhere, so it is refused on its own.
    if (std::isnan(worldX) || std::isnan(worldY) || worldX < 0.0 || worldX >= scale || worldY < 0.0 ||
        worldY >= scale) {
        return std::nullopt;
    }
    const double tileX = std::floor(worldX);
    const double tileY = std::floor(worldY);
    return TilePosition{.tile = {.z = zoom, .x = static_cast<uint32_t>(tileX), .y = static_cast<uint32_t>(tileY)},
                        .u = worldX - tileX,
                        .v = worldY - tileY};
}

/// A decoded DEM tile.
class Grid {
public:
    Grid(const PremultipliedImage& image, Tileset::RasterEncoding encoding)
        : dem(image, encoding) {}

    /// Bilinear between the four nearest pixel centres, `u` and `v` fractions of the tile. The
    /// position is clamped to the outermost pixel centres, so nothing is read across the edge.
    double sample(double u, double v) const {
        const int32_t dim = dem.dim;
        const double last = static_cast<double>(dim - 1);
        const double px = std::clamp(u * dim - 0.5, 0.0, last);
        const double py = std::clamp(v * dim - 0.5, 0.0, last);
        const auto x0 = static_cast<int32_t>(std::floor(px));
        const auto y0 = static_cast<int32_t>(std::floor(py));
        const int32_t x1 = std::min(x0 + 1, dim - 1);
        const int32_t y1 = std::min(y0 + 1, dim - 1);
        const double fx = px - x0;
        const double fy = py - y0;
        const double top = dem.getElevation(x0, y0) * (1.0 - fx) + dem.getElevation(x1, y0) * fx;
        const double bottom = dem.getElevation(x0, y1) * (1.0 - fx) + dem.getElevation(x1, y1) * fx;
        return top * (1.0 - fy) + bottom * fy;
    }

private:
    DEMData dem;
};

/// What the query's thread and its callers share: the decoded tiles and the tiles that failed.
/// Every call holds the lock for a lookup only, never for a fetch or a decode.
class TileTable {
public:
    TileTable(std::size_t maxGrids_, Duration retryAfter_)
        : maxGrids(std::max<std::size_t>(maxGrids_, 1)),
          retryAfter(retryAfter_) {}

    std::shared_ptr<const Grid> grid(const TileKey& tile) {
        std::scoped_lock lock(mutex);
        const auto it = grids.find(tile);
        if (it == grids.end()) {
            return nullptr;
        }
        order.touch(tile);
        return it->second;
    }

    void put(const TileKey& tile, std::shared_ptr<const Grid> grid) {
        std::scoped_lock lock(mutex);
        failures.erase(tile);
        grids[tile] = std::move(grid);
        order.touch(tile);
        while (order.size() > maxGrids) {
            grids.erase(order.evict());
        }
    }

    void fail(const TileKey& tile) {
        std::scoped_lock lock(mutex);
        const auto now = Clock::now();
        std::erase_if(failures, [&](const auto& entry) { return now - entry.second >= retryAfter; });
        failures[tile] = now;
    }

    bool failedRecently(const TileKey& tile) const {
        std::scoped_lock lock(mutex);
        const auto it = failures.find(tile);
        return it != failures.end() && Clock::now() - it->second < retryAfter;
    }

private:
    mutable std::mutex mutex;
    const std::size_t maxGrids;
    const Duration retryAfter;
    LRU<TileKey, TileKeyHash> order;
    std::unordered_map<TileKey, std::shared_ptr<const Grid>, TileKeyHash> grids;
    std::unordered_map<TileKey, Clock::time_point, TileKeyHash> failures;
};

/// One `elevations` call: its coordinates, and the heights found so far.
struct Job {
    std::vector<LatLng> coordinates;
    std::vector<std::optional<TilePosition>> positions;
    TerrainElevationQuery::Heights heights;
    TerrainElevationQuery::Callback callback;
    // The tiles still to come, plus one held while the job is being set up.
    std::size_t pending = 1;
};

/// Lives on the query's thread, with its run loop: the file source answers there.
class Worker {
public:
    Worker(std::shared_ptr<TileTable> table_,
           std::shared_ptr<FileSource> fileSource_,
           TerrainElevationQuery::Options options_)
        : table(std::move(table_)),
          fileSource(std::move(fileSource_)),
          options(std::move(options_)) {}

    ~Worker() {
        auto abandoned = std::move(inFlight);
        inFlight.clear();
        for (auto& [tile, fetch] : abandoned) {
            fetch->request.reset();
            fetch->timer.stop();
            for (const auto& job : fetch->jobs) {
                finish(job);
            }
        }
    }

    void elevations(std::vector<LatLng> coordinates, TerrainElevationQuery::Callback callback) {
        auto job = std::make_shared<Job>();
        job->heights.assign(coordinates.size(), std::nullopt);
        job->coordinates = std::move(coordinates);
        job->callback = std::move(callback);

        std::set<TileKey> missing;
        for (std::size_t index = 0; index < job->coordinates.size(); ++index) {
            const auto position = locate(job->coordinates[index], options.zoom);
            job->positions.push_back(position);
            if (!position) {
                continue;
            }
            if (const auto grid = table->grid(position->tile)) {
                job->heights[index] = grid->sample(position->u, position->v);
            } else if (!table->failedRecently(position->tile)) {
                missing.insert(position->tile);
            }
        }

        for (const auto& tile : missing) {
            ++job->pending;
            const auto it = inFlight.find(tile);
            if (it != inFlight.end()) {
                it->second->jobs.push_back(job);
            } else {
                inFlight[tile] = std::make_unique<Fetch>();
                inFlight[tile]->jobs.push_back(job);
                start(tile);
            }
        }
        // Holds the job open until every tile of the loop above is queued: a tile answered at once
        // must not complete it early.
        finish(job);
    }

private:
    struct Fetch {
        std::unique_ptr<AsyncRequest> request;
        util::Timer timer;
        std::vector<std::shared_ptr<Job>> jobs;
    };

    void start(const TileKey& tile) {
        if (!fileSource) {
            resolve(tile, nullptr);
            return;
        }
        inFlight[tile]->timer.start(options.requestTimeout, Duration::zero(), [this, tile] {
            Log::Debug(Event::General, "terrain elevation tile timed out");
            resolve(tile, nullptr);
        });
        auto request = fileSource->request(Resource::tile(options.urlTemplate,
                                                          options.pixelRatio,
                                                          static_cast<int32_t>(tile.x),
                                                          static_cast<int32_t>(tile.y),
                                                          static_cast<int8_t>(tile.z),
                                                          Tileset::Scheme::XYZ,
                                                          Resource::LoadingMethod::All),
                                           [this, tile](const Response& response) { onResponse(tile, response); });
        // The answer can come before the request call returns, and with it the entry is gone.
        if (const auto it = inFlight.find(tile); it != inFlight.end()) {
            it->second->request = std::move(request);
        }
    }

    void onResponse(TileKey tile, const Response& response) {
        if (!inFlight.contains(tile)) {
            return;
        }
        // A 304 only follows data this request already got.
        if (response.notModified && !response.error) {
            return;
        }
        if (response.error || response.noContent || !response.data) {
            resolve(tile, nullptr);
            return;
        }
        try {
            resolve(tile, std::make_shared<const Grid>(decodeImage(*response.data), options.encoding));
        } catch (const std::exception& error) {
            Log::Warning(Event::General, std::string("terrain elevation tile: ") + error.what());
            resolve(tile, nullptr);
        }
    }

    /// The tile is decoded, or has failed (`grid` null): answer every call that waits for it.
    // `tile` is a copy: the one a caller holds can live in the callback of the timer or the request,
    // which this call lets go of.
    void resolve(TileKey tile, const std::shared_ptr<const Grid>& grid) {
        const auto it = inFlight.find(tile);
        if (it == inFlight.end()) {
            return;
        }
        auto done = std::move(it->second);
        inFlight.erase(it);
        done->timer.stop();
        if (grid) {
            table->put(tile, grid);
        } else {
            table->fail(tile);
        }
        // The request may be the one calling: let go of it after this call is over.
        auto request = std::move(done->request);
        for (const auto& job : done->jobs) {
            if (grid) {
                for (std::size_t index = 0; index < job->positions.size(); ++index) {
                    const auto& position = job->positions[index];
                    if (position && position->tile == tile) {
                        job->heights[index] = grid->sample(position->u, position->v);
                    }
                }
            }
            finish(job);
        }
    }

    /// One of the tiles the job waits for is settled, or its set-up is over.
    static void finish(const std::shared_ptr<Job>& job) {
        if (job->pending == 0) {
            return;
        }
        --job->pending;
        if (job->pending == 0) {
            auto callback = std::move(job->callback);
            callback(std::move(job->heights));
        }
    }

    std::shared_ptr<TileTable> table;
    std::shared_ptr<FileSource> fileSource;
    const TerrainElevationQuery::Options options;
    std::map<TileKey, std::unique_ptr<Fetch>> inFlight;
};

} // namespace

class TerrainElevationQuery::Impl {
public:
    Impl(Options options_, std::shared_ptr<FileSource> fileSource)
        : options(std::move(options_)),
          table(std::make_shared<TileTable>(options.maxCachedTiles, options.retryAfter)),
          thread("TerrainElevation", table, std::move(fileSource), options) {}

    const Options options;
    const std::shared_ptr<TileTable> table;
    util::Thread<Worker> thread;
};

namespace {

TerrainElevationQuery::Options validated(TerrainElevationQuery::Options options) {
    if (options.zoom > util::DEFAULT_MAX_ZOOM) {
        throw std::invalid_argument("TerrainElevationQuery zoom must be at most " +
                                    std::to_string(util::DEFAULT_MAX_ZOOM));
    }
    return options;
}

} // namespace

TerrainElevationQuery::TerrainElevationQuery(Options options, std::shared_ptr<FileSource> fileSource)
    : impl(std::make_unique<Impl>(validated(std::move(options)), std::move(fileSource))) {}

TerrainElevationQuery::TerrainElevationQuery(Options options,
                                             const ResourceOptions& resourceOptions,
                                             const ClientOptions& clientOptions)
    : TerrainElevationQuery(
          std::move(options),
          FileSourceManager::get()->getFileSource(FileSourceType::ResourceLoader, resourceOptions, clientOptions)) {}

TerrainElevationQuery::~TerrainElevationQuery() = default;

void TerrainElevationQuery::elevations(std::vector<LatLng> coordinates, Callback callback) {
    impl->thread.actor().invoke(&Worker::elevations, std::move(coordinates), std::move(callback));
}

std::optional<double> TerrainElevationQuery::cachedElevation(const LatLng& coordinate) const {
    const auto position = locate(coordinate, impl->options.zoom);
    if (!position) {
        return std::nullopt;
    }
    if (const auto grid = impl->table->grid(position->tile)) {
        return grid->sample(position->u, position->v);
    }
    return std::nullopt;
}

bool TerrainElevationQuery::failedRecently(const LatLng& coordinate) const {
    const auto position = locate(coordinate, impl->options.zoom);
    return position && impl->table->failedRecently(position->tile);
}

} // namespace mln
