#include <gtest/gtest.h>

#include <cmath>
#include <string>
#include <vector>

#include "aerodata/airspace.hpp"
#include "aerodata/geo.hpp"

namespace {

aerodata::LatLon msp() {
    return {44.88325, -93.220972};
}
aerodata::LatLon jfk() {
    return {40.639722, -73.778889};
}
aerodata::LatLon sfo() {
    return {37.618889, -122.375389};
}
aerodata::LatLon sea() {
    return {47.448972, -122.309333};
}

TEST(Geodesy, HaversineMatchesKnownAirportPairs) {
    EXPECT_NEAR(aerodata::haversine_nm(msp(), jfk()), 891.597, 0.05);
    EXPECT_NEAR(aerodata::haversine_nm(jfk(), aerodata::LatLon{33.942528, -118.408056}),
                2145.901, 0.05);
    EXPECT_NEAR(aerodata::haversine_nm(sfo(), sea()), 590.213, 0.05);
    EXPECT_NEAR(aerodata::haversine_nm(aerodata::LatLon{39.861667, -104.673056},
                                       aerodata::LatLon{25.795306, -80.294583}),
                1483.931, 0.05);
    EXPECT_NEAR(aerodata::haversine_nm(msp(), msp()), 0.0, 1e-9);
}

TEST(Geodesy, InitialBearingMatchesKnownValues) {
    EXPECT_NEAR(aerodata::initial_bearing_deg(msp(), jfk()), 99.764, 0.05);
    EXPECT_NEAR(aerodata::initial_bearing_deg(sfo(), sea()), 0.262, 0.05);
    EXPECT_NEAR(aerodata::initial_bearing_deg(msp(), aerodata::LatLon{41.978611, -87.904722}),
                125.106, 0.05);
}

TEST(Geodesy, BearingIsNormalisedToZeroTo360) {
    const double bearing = aerodata::initial_bearing_deg(msp(), aerodata::LatLon{45.88325, -93.220972});
    EXPECT_GE(bearing, 0.0);
    EXPECT_LT(bearing, 360.0);
    EXPECT_NEAR(bearing, 0.0, 1e-6);
}

TEST(Geohash, EncodesTheReferenceExample) {
    EXPECT_EQ(aerodata::geohash_encode(aerodata::LatLon{57.64911, 10.40744}, 11), "u4pruydqqvj");
    EXPECT_EQ(aerodata::geohash_encode(aerodata::LatLon{0.0, 0.0}, 1), "s");
    EXPECT_EQ(aerodata::geohash_encode(aerodata::LatLon{44.88325, -93.220972}, 4).size(), 4u);
}

TEST(Geohash, BoundsContainTheEncodedPoint) {
    const aerodata::LatLon point{44.88325, -93.220972};
    for (int precision = 1; precision <= 8; ++precision) {
        const auto bounds = aerodata::geohash_bounds(
            aerodata::geohash_encode(point, precision));
        ASSERT_TRUE(bounds.has_value());
        EXPECT_LE(bounds->lat_min, point.lat);
        EXPECT_GE(bounds->lat_max, point.lat);
        EXPECT_LE(bounds->lon_min, point.lon);
        EXPECT_GE(bounds->lon_max, point.lon);
    }
}

TEST(Geohash, RejectsInvalidCharacters) {
    EXPECT_FALSE(aerodata::geohash_bounds("abc!").has_value());
    EXPECT_FALSE(aerodata::geohash_bounds("").has_value());
}

TEST(Polygon, RayCastingHandlesSimpleRing) {
    const std::vector<aerodata::LatLon> square{{-1.0, -1.0}, {-1.0, 1.0}, {1.0, 1.0}, {1.0, -1.0}};
    EXPECT_TRUE(aerodata::point_in_polygon({0.0, 0.0}, square));
    EXPECT_FALSE(aerodata::point_in_polygon({2.0, 0.0}, square));
    EXPECT_FALSE(aerodata::point_in_polygon({0.0, -2.0}, square));
    EXPECT_TRUE(aerodata::point_in_polygon({0.5, -0.5}, square));
}

TEST(Polygon, HandlesAntimeridianCrossing) {
    const std::vector<aerodata::LatLon> ring{{-1.0, 179.5}, {-1.0, -179.5},
                                             {1.0, -179.5},  {1.0, 179.5}};
    EXPECT_TRUE(aerodata::point_in_polygon({0.0, 179.9}, ring));
    EXPECT_TRUE(aerodata::point_in_polygon({0.0, -179.9}, ring));
    EXPECT_TRUE(aerodata::point_in_polygon({0.0, 180.0}, ring));
    EXPECT_FALSE(aerodata::point_in_polygon({0.0, 178.0}, ring));
    EXPECT_FALSE(aerodata::point_in_polygon({0.0, -178.0}, ring));
    EXPECT_FALSE(aerodata::point_in_polygon({2.0, 179.9}, ring));
}

TEST(Airspaces, LoadsSampleGeoJsonAndMatchesPoints) {
    const std::string path = std::string(AERODATA_FIXTURES_DIR) + "/airspaces.geojson";
    const auto airspaces = aerodata::load_airspaces(path);
    ASSERT_EQ(airspaces.size(), 4u);
    EXPECT_EQ(airspaces.front().id, "MSP-C");
    const auto msp_matches = aerodata::airspaces_containing(airspaces, msp());
    ASSERT_EQ(msp_matches.size(), 1u);
    EXPECT_EQ(msp_matches.front().id, "MSP-C");
    const auto den_matches =
        aerodata::airspaces_containing(airspaces, aerodata::LatLon{39.861667, -104.673056});
    ASSERT_EQ(den_matches.size(), 1u);
    EXPECT_EQ(den_matches.front().id, "DEN-B");
    const auto dateline = aerodata::airspaces_containing(airspaces, {0.0, -179.9});
    ASSERT_EQ(dateline.size(), 1u);
    EXPECT_EQ(dateline.front().id, "DATELINE-TEST");
    EXPECT_TRUE(aerodata::airspaces_containing(airspaces, {0.0, 0.0}).empty());
}

}  // namespace
