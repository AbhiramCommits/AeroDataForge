#include <gtest/gtest.h>

#include <algorithm>
#include <random>
#include <string>
#include <vector>

#include "aerodata/nasr_parser.hpp"
#include "aerodata/spatial_index.hpp"

namespace {

using aerodata::LatLon;
using aerodata::NearbyResult;
using aerodata::SpatialIndex;
using aerodata::SpatialMethod;
using aerodata::SpatialPoint;

std::vector<aerodata::Airport> airports() {
    const aerodata::Validator validator;
    const std::string path = std::string(AERODATA_FIXTURES_DIR) + "/nasr_apt.txt";
    return aerodata::parse_airport_file(path, validator).records;
}

SpatialIndex make_index(const std::vector<aerodata::Airport>& source) {
    std::vector<SpatialPoint> points;
    for (std::size_t i = 0; i < source.size(); ++i) {
        points.push_back(SpatialPoint{static_cast<int>(i) + 1, source[i].position});
    }
    return SpatialIndex(std::move(points));
}

void expect_same(const std::vector<NearbyResult>& expected,
                 const std::vector<NearbyResult>& actual) {
    ASSERT_EQ(expected.size(), actual.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(expected[i].id, actual[i].id) << "at index " << i;
        EXPECT_NEAR(expected[i].distance_nm, actual[i].distance_nm, 1e-6);
    }
}

TEST(SpatialIndex, NearestFromMspStartsWithMsp) {
    const auto catalog = airports();
    auto index = make_index(catalog);
    EXPECT_EQ(index.size(), 40u);
    const auto results = index.nearest({44.86, -93.22}, 5, SpatialMethod::RTree);
    ASSERT_EQ(results.size(), 5u);
    // MSP is id 1 in the fixture (index 0).
    EXPECT_EQ(results.front().id, 1);
    EXPECT_LT(results.front().distance_nm, 2.0);
    for (std::size_t i = 1; i < results.size(); ++i) {
        EXPECT_LE(results[i - 1].distance_nm, results[i].distance_nm);
    }
    const auto geohash = index.nearest({44.86, -93.22}, 5, SpatialMethod::Geohash);
    const auto linear = index.nearest({44.86, -93.22}, 5, SpatialMethod::Linear);
    expect_same(linear, results);
    expect_same(linear, geohash);
}

TEST(SpatialIndex, RadiusQueryFiltersAndOrders) {
    const auto catalog = airports();
    auto index = make_index(catalog);
    const auto results = index.within_radius({44.86, -93.22}, 50.0, SpatialMethod::RTree);
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results.front().id, 1);
    EXPECT_LT(results.front().distance_nm, 50.0);

    const auto wide = index.within_radius({44.86, -93.22}, 300.0, SpatialMethod::RTree);
    EXPECT_GE(wide.size(), 2u);
    for (std::size_t i = 0; i < wide.size(); ++i) {
        EXPECT_LE(wide[i].distance_nm, 300.0);
        if (i > 0) {
            EXPECT_LE(wide[i - 1].distance_nm, wide[i].distance_nm);
        }
    }
    expect_same(wide, index.within_radius({44.86, -93.22}, 300.0, SpatialMethod::Linear));
    expect_same(wide, index.within_radius({44.86, -93.22}, 300.0, SpatialMethod::Geohash));
}

TEST(SpatialIndex, AllMethodsAgreeOverManySeededQueries) {
    const auto catalog = airports();
    auto index = make_index(catalog);
    std::mt19937 generator(20261117);
    std::uniform_real_distribution<double> latitude(24.0, 49.5);
    std::uniform_real_distribution<double> longitude(-125.0, -66.5);
    for (int trial = 0; trial < 200; ++trial) {
        const LatLon query{latitude(generator), longitude(generator)};
        const auto linear = index.nearest(query, 7, SpatialMethod::Linear);
        expect_same(linear, index.nearest(query, 7, SpatialMethod::RTree));
        expect_same(linear, index.nearest(query, 7, SpatialMethod::Geohash));

        const auto radius_linear = index.within_radius(query, 150.0, SpatialMethod::Linear);
        expect_same(radius_linear, index.within_radius(query, 150.0, SpatialMethod::RTree));
        expect_same(radius_linear, index.within_radius(query, 150.0, SpatialMethod::Geohash));
    }
}

TEST(SpatialIndex, HandlesEmptyAndSmallInputs) {
    SpatialIndex empty({});
    EXPECT_EQ(empty.size(), 0u);
    EXPECT_TRUE(empty.nearest({0.0, 0.0}, 3, SpatialMethod::RTree).empty());
    EXPECT_TRUE(empty.within_radius({0.0, 0.0}, 100.0, SpatialMethod::Geohash).empty());

    std::vector<SpatialPoint> one{{7, {0.0, 0.0}}};
    SpatialIndex single(std::move(one));
    for (const auto method :
         {SpatialMethod::Linear, SpatialMethod::RTree, SpatialMethod::Geohash}) {
        const auto results = single.nearest({0.5, 0.5}, 5, method);
        ASSERT_EQ(results.size(), 1u);
        EXPECT_EQ(results.front().id, 7);
        EXPECT_NEAR(results.front().distance_nm, 41.5, 2.0);
    }
}

TEST(SpatialIndex, KBeyondDatasetReturnsEverything) {
    std::vector<SpatialPoint> points{{1, {0.0, 0.0}}, {2, {0.0, 1.0}}, {3, {1.0, 0.0}}};
    SpatialIndex index(std::move(points));
    for (const auto method :
         {SpatialMethod::Linear, SpatialMethod::RTree, SpatialMethod::Geohash}) {
        const auto results = index.nearest({0.0, 0.0}, 10, method);
        EXPECT_EQ(results.size(), 3u);
        EXPECT_EQ(results.front().id, 1);
    }
}

}  // namespace

TEST(SpatialIndex, AgreesAcrossManySeedsAndRadiusQueries) {
    const auto catalog = airports();
    auto index = make_index(catalog);
    for (unsigned int seed = 1; seed <= 10; ++seed) {
        std::mt19937 generator(seed);
        std::uniform_real_distribution<double> latitude(24.0, 49.5);
        std::uniform_real_distribution<double> longitude(-125.0, -66.5);
        for (int trial = 0; trial < 50; ++trial) {
            const LatLon query{latitude(generator), longitude(generator)};
            const auto reference = index.nearest(query, 5, SpatialMethod::Linear);
            expect_same(reference, index.nearest(query, 5, SpatialMethod::RTree));
            expect_same(reference, index.nearest(query, 5, SpatialMethod::Geohash));
            const auto radius_reference = index.within_radius(query, 100.0, SpatialMethod::Linear);
            expect_same(radius_reference,
                        index.within_radius(query, 100.0, SpatialMethod::RTree));
            expect_same(radius_reference,
                        index.within_radius(query, 100.0, SpatialMethod::Geohash));
        }
    }
}
