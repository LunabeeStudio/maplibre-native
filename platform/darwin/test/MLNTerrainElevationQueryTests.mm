#import <MapLibre.h>

#import <XCTest/XCTest.h>

@interface MLNTerrainElevationQueryTests : XCTestCase
@end

@implementation MLNTerrainElevationQueryTests

- (MLNTerrainElevationQuery *)query {
  return [[MLNTerrainElevationQuery alloc]
      initWithURLTemplate:@"https://example.invalid/{z}/{x}/{y}.png"
                 encoding:MLNTerrainElevationEncodingTerrarium
                zoomLevel:12];
}

- (void)testNothingIsCachedBeforeAnyRequest {
  MLNTerrainElevationQuery *query = [self query];
  CLLocationCoordinate2D coordinate = CLLocationCoordinate2DMake(45.8326, 6.8652);

  XCTAssertNil([query cachedElevationAtCoordinate:coordinate]);
  XCTAssertFalse([query hasFailedRecentlyAtCoordinate:coordinate]);
}

- (void)testCoordinatesThatAreNotCoordinatesHaveNoHeightAndNeverThrow {
  MLNTerrainElevationQuery *query = [self query];
  CLLocationCoordinate2D invalid[] = {
      CLLocationCoordinate2DMake(NAN, 6.0),
      CLLocationCoordinate2DMake(91.0, 6.0),
      CLLocationCoordinate2DMake(45.0, INFINITY),
  };

  XCTAssertNil([query cachedElevationAtCoordinate:invalid[0]]);
  XCTAssertNil([query cachedElevationAtCoordinate:invalid[1]]);
  XCTAssertFalse([query hasFailedRecentlyAtCoordinate:invalid[2]]);

  XCTestExpectation *answered = [self expectationWithDescription:@"completion handler"];
  [query elevationsForCoordinates:invalid
                            count:3
                completionHandler:^(NSArray<NSNumber *> *heights) {
                  XCTAssertEqual(heights.count, 3u);
                  for (NSNumber *height in heights) {
                    XCTAssertTrue(isnan(height.doubleValue));
                  }
                  [answered fulfill];
                }];
  [self waitForExpectations:@[ answered ] timeout:5];
}

- (void)testEmptyListAnswersWithNothing {
  MLNTerrainElevationQuery *query = [self query];
  XCTestExpectation *answered = [self expectationWithDescription:@"completion handler"];
  CLLocationCoordinate2D none[1];
  [query elevationsForCoordinates:none
                            count:0
                completionHandler:^(NSArray<NSNumber *> *heights) {
                  XCTAssertEqual(heights.count, 0u);
                  [answered fulfill];
                }];
  [self waitForExpectations:@[ answered ] timeout:5];
}

@end
