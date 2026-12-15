#import "MLNTerrainElevationQuery.h"

#import "MLNGeometry_Private.h"
#import "MLNOfflineStorage_Private.h"

#include <mln/map/terrain_elevation_query.hpp>

#include <cmath>
#include <memory>
#include <vector>

static const NSUInteger MLNTerrainElevationMaxZoomLevel = 22;

// The core coordinate type throws for what a caller may hand over, a latitude beyond the poles or a
// NaN, so those never reach it.
static BOOL MLNTerrainElevationIsQueryable(CLLocationCoordinate2D coordinate) {
  return std::isfinite(coordinate.latitude) && std::isfinite(coordinate.longitude) &&
         std::abs(coordinate.latitude) <= 90.0;
}

@implementation MLNTerrainElevationQuery {
  std::unique_ptr<mln::TerrainElevationQuery> _query;
}

- (instancetype)initWithURLTemplate:(NSString *)URLTemplate
                           encoding:(MLNTerrainElevationEncoding)encoding
                          zoomLevel:(NSUInteger)zoomLevel {
  NSAssert(zoomLevel <= MLNTerrainElevationMaxZoomLevel, @"The zoom level must be at most 22.");
  if (self = [super init]) {
    mln::TerrainElevationQuery::Options options;
    options.urlTemplate = URLTemplate.UTF8String;
    options.encoding = encoding == MLNTerrainElevationEncodingMapbox
                           ? mln::Tileset::RasterEncoding::Mapbox
                           : mln::Tileset::RasterEncoding::Terrarium;
    options.zoom = static_cast<uint8_t>(MIN(zoomLevel, MLNTerrainElevationMaxZoomLevel));
    _query = std::make_unique<mln::TerrainElevationQuery>(
        std::move(options), [MLNOfflineStorage sharedOfflineStorage].mbglFileSource);
  }
  return self;
}

- (void)dealloc {
  // The last reference can be dropped by a completion handler, on the query's own thread, which
  // cannot stop itself: stop it from elsewhere.
  std::shared_ptr<mln::TerrainElevationQuery> query = std::move(_query);
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
    (void)query;
  });
}

- (void)elevationsForCoordinates:(const CLLocationCoordinate2D *)coordinates
                           count:(NSUInteger)count
               completionHandler:(void (^)(NSArray<NSNumber *> *heights))completionHandler {
  // Only the coordinates the core can hold go to the query; `slots` says where their heights go
  // back.
  std::vector<mln::LatLng> valid;
  std::vector<NSUInteger> slots;
  for (NSUInteger index = 0; index < count; index++) {
    if (MLNTerrainElevationIsQueryable(coordinates[index])) {
      valid.push_back(MLNLatLngFromLocationCoordinate2D(coordinates[index]));
      slots.push_back(index);
    }
  }

  void (^handler)(NSArray<NSNumber *> *) = [completionHandler copy];
  _query->elevations(std::move(valid), [handler, slots = std::move(slots),
                                        count](mln::TerrainElevationQuery::Heights heights) {
    NSMutableArray<NSNumber *> *result = [NSMutableArray arrayWithCapacity:count];
    for (NSUInteger index = 0; index < count; index++) {
      [result addObject:@(std::nan(""))];
    }
    for (NSUInteger index = 0; index < slots.size(); index++) {
      if (heights[index]) {
        result[slots[index]] = @(*heights[index]);
      }
    }
    handler(result);
  });
}

- (nullable NSNumber *)cachedElevationAtCoordinate:(CLLocationCoordinate2D)coordinate {
  if (!MLNTerrainElevationIsQueryable(coordinate)) {
    return nil;
  }
  std::optional<double> elevation =
      _query->cachedElevation(MLNLatLngFromLocationCoordinate2D(coordinate));
  return elevation ? @(*elevation) : nil;
}

- (BOOL)hasFailedRecentlyAtCoordinate:(CLLocationCoordinate2D)coordinate {
  return MLNTerrainElevationIsQueryable(coordinate) &&
         _query->failedRecently(MLNLatLngFromLocationCoordinate2D(coordinate));
}

@end
