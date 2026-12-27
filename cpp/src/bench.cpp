#include "aerodata/bench.hpp"

#include <chrono>
#include <cmath>
#include <random>
#include <vector>

#include "aerodata/spatial_index.hpp"

namespace aerodata {
namespace {

using Clock = std::chrono::steady_clock;

double elapsed_us(Clock::time_point start, Clock::time_point end) {
    return std::chrono::duration<double, std::micro>(end - start).count();
}

std::size_t compare_results(const std::vector<std::vector<NearbyResult>>& expected,
                            const std::vector<std::vector<NearbyResult>>& actual) {
    std::size_t mismatches = 0;
    for (std::size_t i = 0; i < expected.size(); ++i) {
        if (expected[i].size() != actual[i].size()) {
            ++mismatches;
            continue;
        }
        for (std::size_t j = 0; j < expected[i].size(); ++j) {
            if (expected[i][j].id != actual[i][j].id ||
                std::fabs(expected[i][j].distance_nm - actual[i][j].distance_nm) > 1e-6) {
                ++mismatches;
                break;
            }
        }
    }
    return mismatches;
}

}  // namespace

SpatialBenchmark run_spatial_benchmark(std::size_t points, std::size_t queries, std::size_t k,
                                       unsigned int seed) {
    std::mt19937 generator(seed);
    std::uniform_real_distribution<double> latitude(24.0, 49.5);
    std::uniform_real_distribution<double> longitude(-125.0, -66.5);

    std::vector<SpatialPoint> dataset;
    dataset.reserve(points);
    for (std::size_t i = 0; i < points; ++i) {
        dataset.push_back(SpatialPoint{static_cast<int>(i) + 1,
                                       LatLon{latitude(generator), longitude(generator)}});
    }
    std::vector<LatLon> query_points;
    query_points.reserve(queries);
    for (std::size_t i = 0; i < queries; ++i) {
        query_points.push_back(LatLon{latitude(generator), longitude(generator)});
    }

    SpatialBenchmark report = run_spatial_benchmark(std::move(dataset), query_points, k);
    report.seed = seed;
    return report;
}

SpatialBenchmark run_spatial_benchmark(std::vector<SpatialPoint> dataset,
                                       const std::vector<LatLon>& query_points, std::size_t k) {
    const std::size_t queries = query_points.size();
    SpatialBenchmark report;
    report.points = dataset.size();
    report.queries = queries;
    report.k = k;

    const auto build_start = Clock::now();
    SpatialIndex index(std::move(dataset));
    report.build_ms = std::chrono::duration<double, std::milli>(Clock::now() - build_start).count();

    // Warm up each code path so page-cache and branch-predictor effects do not
    // dominate the smallest measurements.
    for (std::size_t i = 0; i < std::min<std::size_t>(100, queries); ++i) {
        (void)index.nearest(query_points[i], k, SpatialMethod::Linear);
        (void)index.nearest(query_points[i], k, SpatialMethod::RTree);
        (void)index.nearest(query_points[i], k, SpatialMethod::Geohash);
    }

    auto run_method = [&](SpatialMethod method, MethodMeasurement& measurement,
                          std::vector<std::vector<NearbyResult>>& captured) {
        captured.resize(queries);
        double checksum = 0.0;
        const auto start = Clock::now();
        for (std::size_t i = 0; i < queries; ++i) {
            captured[i] = index.nearest(query_points[i], k, method);
            for (const auto& result : captured[i]) {
                checksum += result.id + result.distance_nm;
            }
        }
        measurement.total_us = elapsed_us(start, Clock::now());
        measurement.us_per_query = queries == 0 ? 0.0 : measurement.total_us / queries;
        measurement.checksum = checksum;
    };

    std::vector<std::vector<NearbyResult>> linear_results;
    std::vector<std::vector<NearbyResult>> rtree_results;
    std::vector<std::vector<NearbyResult>> geohash_results;
    run_method(SpatialMethod::Linear, report.linear, linear_results);
    run_method(SpatialMethod::RTree, report.rtree, rtree_results);
    run_method(SpatialMethod::Geohash, report.geohash, geohash_results);

    report.rtree.mismatches = compare_results(linear_results, rtree_results);
    report.geohash.mismatches = compare_results(linear_results, geohash_results);
    return report;
}

}  // namespace aerodata
