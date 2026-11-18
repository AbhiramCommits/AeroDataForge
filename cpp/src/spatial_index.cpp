#include "aerodata/spatial_index.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "aerodata/geo.hpp"
#include "aerodata/sqlite.hpp"

namespace aerodata {
namespace {

constexpr int kGeohashPrecision = 4;
constexpr double kNauticalMilesPerDegree = 60.0;
constexpr double kPi = 3.14159265358979323846;

double cos_degrees(double latitude) {
    return std::cos(latitude * kPi / 180.0);
}

struct CellSize {
    double lat_degrees;
    double lon_degrees;
};

CellSize cell_size(int precision) {
    const int total_bits = precision * 5;
    const int lon_bits = (total_bits + 1) / 2;
    const int lat_bits = total_bits / 2;
    return {180.0 / static_cast<double>(1 << lat_bits),
            360.0 / static_cast<double>(1 << lon_bits)};
}

/** Conservative lower bound in NM from the query to the next geohash ring. */
double ring_step_nm(const LatLon& query, int next_ring, int precision) {
    const CellSize size = cell_size(precision);
    const double far_latitude =
        std::min(89.9, std::fabs(query.lat) + static_cast<double>(next_ring) * size.lat_degrees);
    const double cos_far = std::max(0.05, cos_degrees(far_latitude));
    return std::min(size.lat_degrees * kNauticalMilesPerDegree,
                    size.lon_degrees * kNauticalMilesPerDegree * cos_far);
}

NearbyResult make_result(const SpatialPoint& point, const LatLon& query) {
    NearbyResult result;
    result.id = point.id;
    result.position = point.position;
    result.distance_nm = haversine_nm(query, point.position);
    result.bearing_deg = initial_bearing_deg(query, point.position);
    return result;
}

void sort_and_trim(std::vector<NearbyResult>& results, std::size_t limit) {
    std::sort(results.begin(), results.end(), [](const NearbyResult& left, const NearbyResult& right) {
        if (left.distance_nm != right.distance_nm) {
            return left.distance_nm < right.distance_nm;
        }
        return left.id < right.id;
    });
    if (results.size() > limit) {
        results.resize(limit);
    }
}

}  // namespace

const char* to_string(SpatialMethod method) {
    switch (method) {
        case SpatialMethod::Linear:
            return "linear";
        case SpatialMethod::RTree:
            return "rtree";
        case SpatialMethod::Geohash:
            return "geohash";
    }
    return "rtree";
}

SpatialMethod spatial_method_from_string(const std::string& text, SpatialMethod fallback) {
    if (text == "linear") {
        return SpatialMethod::Linear;
    }
    if (text == "rtree") {
        return SpatialMethod::RTree;
    }
    if (text == "geohash") {
        return SpatialMethod::Geohash;
    }
    return fallback;
}

struct SpatialIndex::Impl {
    std::vector<SpatialPoint> points;
    Sqlite database{":memory:"};
    std::unordered_map<int, std::size_t> by_id;
    std::unordered_map<std::string, std::vector<std::size_t>> buckets;

    explicit Impl(std::vector<SpatialPoint> input) : points(std::move(input)) {
        database.exec(
            "CREATE VIRTUAL TABLE points_rtree USING rtree(id, min_lat, max_lat, min_lon, max_lon);");
        Statement insert(database,
                         "INSERT INTO points_rtree(id, min_lat, max_lat, min_lon, max_lon) "
                         "VALUES (?, ?, ?, ?, ?)");
        database.exec("BEGIN IMMEDIATE;");
        for (std::size_t index = 0; index < points.size(); ++index) {
            const auto& point = points[index];
            by_id[point.id] = index;
            buckets[geohash_encode(point.position, kGeohashPrecision)].push_back(index);
            insert.bind(1, point.id);
            insert.bind(2, point.position.lat);
            insert.bind(3, point.position.lat);
            insert.bind(4, point.position.lon);
            insert.bind(5, point.position.lon);
            insert.step();
            insert.reset();
        }
        database.exec("COMMIT;");
    }

    [[nodiscard]] std::vector<std::size_t> bbox_candidates(double lat_min, double lat_max,
                                                           double lon_min,
                                                           double lon_max) const {
        std::vector<std::size_t> candidates;
        Statement query(database,
                        "SELECT id FROM points_rtree WHERE max_lat >= ? AND min_lat <= ? "
                        "AND max_lon >= ? AND min_lon <= ?");
        query.bind(1, lat_min);
        query.bind(2, lat_max);
        query.bind(3, lon_min);
        query.bind(4, lon_max);
        while (query.step()) {
            const int id = query.column_int(0);
            const auto found = by_id.find(id);
            if (found != by_id.end()) {
                candidates.push_back(found->second);
            }
        }
        return candidates;
    }

    [[nodiscard]] std::vector<std::size_t> geohash_candidates(const LatLon& query, int rings) const {
        std::vector<std::size_t> candidates;
        if (points.empty()) {
            return candidates;
        }
        const CellSize size = cell_size(kGeohashPrecision);
        const std::string center_hash = geohash_encode(query, kGeohashPrecision);
        const auto bounds = geohash_bounds(center_hash);
        if (!bounds) {
            return candidates;
        }
        const double center_lat = (bounds->lat_min + bounds->lat_max) / 2.0;
        const double center_lon = (bounds->lon_min + bounds->lon_max) / 2.0;
        std::unordered_set<std::string> seen_hashes;
        for (int ring = 0; ring <= rings; ++ring) {
            for (int dlat = -ring; dlat <= ring; ++dlat) {
                for (int dlon = -ring; dlon <= ring; ++dlon) {
                    if (std::max(std::abs(dlat), std::abs(dlon)) != ring) {
                        continue;
                    }
                    const double lat = center_lat + static_cast<double>(dlat) * size.lat_degrees;
                    const double lon = center_lon + static_cast<double>(dlon) * size.lon_degrees;
                    if (lat < -90.0 || lat > 90.0) {
                        continue;
                    }
                    double normalized_lon = lon;
                    while (normalized_lon < -180.0) {
                        normalized_lon += 360.0;
                    }
                    while (normalized_lon >= 180.0) {
                        normalized_lon -= 360.0;
                    }
                    const std::string hash =
                        geohash_encode(LatLon{lat, normalized_lon}, kGeohashPrecision);
                    if (!seen_hashes.insert(hash).second) {
                        continue;
                    }
                    const auto bucket = buckets.find(hash);
                    if (bucket != buckets.end()) {
                        candidates.insert(candidates.end(), bucket->second.begin(),
                                          bucket->second.end());
                    }
                }
            }
        }
        return candidates;
    }

    [[nodiscard]] std::vector<NearbyResult> nearest_linear(const LatLon& query,
                                                           std::size_t k) const {
        std::vector<NearbyResult> results;
        results.reserve(points.size());
        for (const auto& point : points) {
            results.push_back(make_result(point, query));
        }
        sort_and_trim(results, k);
        return results;
    }

    [[nodiscard]] std::vector<NearbyResult> nearest_rtree(const LatLon& query,
                                                          std::size_t k) const {
        if (k == 0 || points.empty()) {
            return {};
        }
        double radius_nm = 5.0;
        std::vector<std::size_t> candidates;
        for (int iteration = 0; iteration < 40; ++iteration) {
            const double dlat = radius_nm / kNauticalMilesPerDegree;
            const double cos_lat = std::max(0.01, cos_degrees(query.lat));
            const double dlon = radius_nm / (kNauticalMilesPerDegree * cos_lat);
            candidates = bbox_candidates(std::max(-90.0, query.lat - dlat),
                                         std::min(90.0, query.lat + dlat),
                                         std::max(-180.0, query.lon - dlon),
                                         std::min(180.0, query.lon + dlon));
            if (candidates.size() >= k) {
                std::vector<NearbyResult> results;
                results.reserve(candidates.size());
                for (const std::size_t index : candidates) {
                    results.push_back(make_result(points[index], query));
                }
                sort_and_trim(results, k);
                if (results.back().distance_nm <= radius_nm) {
                    return results;
                }
            }
            radius_nm *= 2.0;
        }
        std::vector<NearbyResult> results;
        for (const std::size_t index : candidates) {
            results.push_back(make_result(points[index], query));
        }
        sort_and_trim(results, k);
        return results;
    }

    [[nodiscard]] std::vector<NearbyResult> nearest_geohash(const LatLon& query,
                                                            std::size_t k) const {
        if (k == 0 || points.empty()) {
            return {};
        }
        std::vector<std::size_t> candidates;
        std::vector<NearbyResult> best;
        // Expand in a 1,2,3,...,8,16,32,... sequence instead of one ring at a
        // time: sparse regions need tens of rings, and re-scanning every ring
        // from zero would make the fallback quadratic for no benefit.
        int ring = 1;
        while (ring <= 256) {
            candidates = geohash_candidates(query, ring);
            if (candidates.size() >= k) {
                best.clear();
                best.reserve(candidates.size());
                for (const std::size_t index : candidates) {
                    best.push_back(make_result(points[index], query));
                }
                sort_and_trim(best, k);
                const double lower_bound = ring_step_nm(query, ring + 1, kGeohashPrecision) *
                                           static_cast<double>(ring);
                if (best.back().distance_nm < lower_bound) {
                    return best;
                }
            }
            ring = ring < 8 ? ring + 1 : ring * 2;
        }
        // Sparse datasets may never reach k candidates; return everything found.
        best.clear();
        for (const std::size_t index : candidates) {
            best.push_back(make_result(points[index], query));
        }
        sort_and_trim(best, k);
        return best;
    }

    [[nodiscard]] std::vector<NearbyResult> radius_linear(const LatLon& query,
                                                          double radius_nm) const {
        std::vector<NearbyResult> results;
        for (const auto& point : points) {
            const double distance = haversine_nm(query, point.position);
            if (distance <= radius_nm) {
                results.push_back(make_result(point, query));
            }
        }
        sort_and_trim(results, results.size());
        return results;
    }

    [[nodiscard]] std::vector<NearbyResult> radius_rtree(const LatLon& query,
                                                         double radius_nm) const {
        if (points.empty() || radius_nm < 0.0) {
            return {};
        }
        const double dlat = radius_nm / kNauticalMilesPerDegree;
        const double cos_lat = std::max(0.01, cos_degrees(query.lat));
        const double dlon = radius_nm / (kNauticalMilesPerDegree * cos_lat);
        const auto candidates = bbox_candidates(std::max(-90.0, query.lat - dlat),
                                                std::min(90.0, query.lat + dlat),
                                                std::max(-180.0, query.lon - dlon),
                                                std::min(180.0, query.lon + dlon));
        std::vector<NearbyResult> results;
        for (const std::size_t index : candidates) {
            const double distance = haversine_nm(query, points[index].position);
            if (distance <= radius_nm) {
                results.push_back(make_result(points[index], query));
            }
        }
        sort_and_trim(results, results.size());
        return results;
    }

    [[nodiscard]] std::vector<NearbyResult> radius_geohash(const LatLon& query,
                                                           double radius_nm) const {
        if (points.empty() || radius_nm < 0.0) {
            return {};
        }
        // Every additional ring is at least one cell step farther away, so
        // enough rings to cover the radius are guaranteed to contain all hits.
        const double step = ring_step_nm(query, 1, kGeohashPrecision);
        const int rings = static_cast<int>(std::ceil(radius_nm / step)) + 2;
        const auto candidates = geohash_candidates(query, rings);
        std::vector<NearbyResult> results;
        for (const std::size_t index : candidates) {
            const double distance = haversine_nm(query, points[index].position);
            if (distance <= radius_nm) {
                results.push_back(make_result(points[index], query));
            }
        }
        sort_and_trim(results, results.size());
        return results;
    }
};

SpatialIndex::SpatialIndex(std::vector<SpatialPoint> points)
    : impl_(std::make_unique<Impl>(std::move(points))) {}

SpatialIndex::~SpatialIndex() = default;
SpatialIndex::SpatialIndex(SpatialIndex&&) noexcept = default;
SpatialIndex& SpatialIndex::operator=(SpatialIndex&&) noexcept = default;

std::size_t SpatialIndex::size() const {
    return impl_->points.size();
}

std::vector<NearbyResult> SpatialIndex::nearest(const LatLon& query, std::size_t k,
                                                SpatialMethod method) const {
    switch (method) {
        case SpatialMethod::Linear:
            return impl_->nearest_linear(query, k);
        case SpatialMethod::Geohash:
            return impl_->nearest_geohash(query, k);
        case SpatialMethod::RTree:
            return impl_->nearest_rtree(query, k);
    }
    return impl_->nearest_rtree(query, k);
}

std::vector<NearbyResult> SpatialIndex::within_radius(const LatLon& query, double radius_nm,
                                                      SpatialMethod method) const {
    switch (method) {
        case SpatialMethod::Linear:
            return impl_->radius_linear(query, radius_nm);
        case SpatialMethod::Geohash:
            return impl_->radius_geohash(query, radius_nm);
        case SpatialMethod::RTree:
            return impl_->radius_rtree(query, radius_nm);
    }
    return impl_->radius_rtree(query, radius_nm);
}

}  // namespace aerodata
