#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>

#import "MLNFoundation.h"

NS_ASSUME_NONNULL_BEGIN

/**
 How the pixels of a raster-dem tile encode a height.
 */
typedef NS_ENUM(NSUInteger, MLNTerrainElevationEncoding) {
  /** Mapbox Terrain-RGB. */
  MLNTerrainElevationEncodingMapbox,
  /** Terrarium. */
  MLNTerrainElevationEncodingTerrarium,
};

/**
 Ground heights read straight from raster-dem tiles, with no map view and no renderer.

 ``MLNMapView/terrainElevationForCoordinate:`` only knows the DEM tiles the renderer loaded for the
 current camera. An ``MLNTerrainElevationQuery`` fetches the tiles under the coordinates itself,
 decodes them and samples them bilinearly. All heights are read at one zoom level, from one tile URL
 template.

 Tiles are read through the file source of the shared ``MLNOfflineStorage``, the one map views use:
 pass the `tiles` entry of the relief source's TileJSON as is, and the tiles come from, and go to,
 the same HTTP cache and offline database as the map's relief source.

 Heights are in meters. A coordinate has no height when it is outside the tile set (beyond the Web
 Mercator latitude limit, longitude outside -180 to 180), when its tile could not be fetched (a
 network error, no answer within 10 seconds, no such tile, not a valid image), or when it is not a
 valid coordinate.

 ### Threads

 The query has a thread of its own, with its own run loop. Every method may be called from any
 thread.

 - ``elevationsForCoordinates:count:completionHandler:`` returns at once. Its completion handler
 runs on the query's thread: not the main queue and not a dispatch queue. A Swift `async` wrapper
   (`withCheckedContinuation`) resumes from there with no hop to the main thread. Keep the handler
   short, or hand over.
 - ``cachedElevationAtCoordinate:`` and ``hasFailedRecentlyAtCoordinate:`` read memory under a short
   lock and never wait for the network, so they are cheap enough to call on every frame.
 - Releasing the query stops its thread, and answers the calls still waiting with no heights first.
   That may happen from the completion handler (a handler that holds the last reference): the
   thread is stopped from a global queue, never from itself.
 */
MLN_EXPORT
@interface MLNTerrainElevationQuery : NSObject

/**
 Creates a query that reads from a tile URL template.

 @param URLTemplate The tile URL template, as in the `tiles` of a raster-dem TileJSON, for example
    `https://tiles.example.com/{z}/{x}/{y}.webp`.
 @param encoding How the tile pixels encode heights.
 @param zoomLevel The tile zoom level every height is read at, from 0 to 22.
 */
- (instancetype)initWithURLTemplate:(NSString *)URLTemplate
                           encoding:(MLNTerrainElevationEncoding)encoding
                          zoomLevel:(NSUInteger)zoomLevel NS_DESIGNATED_INITIALIZER;

- (instancetype)init NS_UNAVAILABLE;
+ (instancetype)new NS_UNAVAILABLE;

/**
 Asks for the ground height under each coordinate, fetching the tiles that are neither decoded in
 memory nor failed lately.

 @param coordinates The coordinates, as a C array of `count` elements.
 @param count How many coordinates there are.
 @param completionHandler Called once, on the query's thread, with one `NSNumber` per coordinate, in
    order: the height in meters, or `NaN` where there is none.
 */
- (void)elevationsForCoordinates:(const CLLocationCoordinate2D *)coordinates
                           count:(NSUInteger)count
               completionHandler:(void (^)(NSArray<NSNumber *> *heights))completionHandler
    NS_SWIFT_NAME(elevations(for:count:completionHandler:));

/**
 The ground height under a coordinate from a tile already decoded in memory, in meters. Returns
 `nil` when there is none. Reads no file and starts no request: tiles come in through
 ``elevationsForCoordinates:count:completionHandler:``.
 */
- (nullable NSNumber *)cachedElevationAtCoordinate:(CLLocationCoordinate2D)coordinate
    NS_SWIFT_NAME(cachedElevation(at:));

/**
 Whether the tile under a coordinate failed or timed out less than 30 seconds ago, so asking for it
 again would only wait for nothing.
 */
- (BOOL)hasFailedRecentlyAtCoordinate:(CLLocationCoordinate2D)coordinate
    NS_SWIFT_NAME(hasFailedRecently(at:));

@end

NS_ASSUME_NONNULL_END
