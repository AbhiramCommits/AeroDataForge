#pragma once

#include <cstddef>
#include <vector>

#include "aerodata/spatial_index.hpp"

namespace aerodata {

struct MethodMeasurement {
    double total_us = 0.0;
    double us_per_query = 0.0;
    std::size_t mismatches = 0;
    double checksum = 0.0;
};

struct SpatialBenchmark {
    std::size_t points = 0;
    std::size_t queries = 0;
    std::size_t k = 0;
    unsigned int seed = 0;
    double build_ms = 0.0;
    double index_ms = 0.0;
    MethodMeasurement linear;
    MethodMeasurement rtree;
    MethodMeasurement geohash;
};

/**
 * Generate `points` deterministic synthetic positions over the continental US,
 * run `queries` nearest-k searches with each method, and verify that the R-tree
 * and geohash results agree with the linear reference.
 */
SpatialBenchmark run_spatial_benchmark(std::size_t points, std::size_t queries, std::size_t k,
                                       unsigned int seed);

/** The same benchmark over given points, with query positions chosen by the caller. */
SpatialBenchmark run_spatial_benchmark(std::vector<SpatialPoint> dataset,
                                       const std::vector<LatLon>& query_points, std::size_t k);

}  // namespace aerodata
