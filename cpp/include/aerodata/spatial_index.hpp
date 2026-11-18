#pragma once

#include <cstddef>
#include <memory>
#include <vector>

#include "aerodata/types.hpp"

namespace aerodata {

enum class SpatialMethod { Linear, RTree, Geohash };

[[nodiscard]] const char* to_string(SpatialMethod method);
[[nodiscard]] SpatialMethod spatial_method_from_string(const std::string& text,
                                                       SpatialMethod fallback = SpatialMethod::RTree);

struct SpatialPoint {
    int id = 0;
    LatLon position;
};

struct NearbyResult {
    int id = 0;
    LatLon position;
    double distance_nm = 0.0;
    double bearing_deg = 0.0;
};

/**
 * Spatial index over points. The SQLite R-tree is the primary accelerator;
 * geohash prefix buckets are the in-memory fallback; a linear scan is kept so
 * tests and benchmarks can prove all three agree.
 */
class SpatialIndex {
   public:
    explicit SpatialIndex(std::vector<SpatialPoint> points);
    ~SpatialIndex();

    SpatialIndex(const SpatialIndex&) = delete;
    SpatialIndex& operator=(const SpatialIndex&) = delete;
    SpatialIndex(SpatialIndex&&) noexcept;
    SpatialIndex& operator=(SpatialIndex&&) noexcept;

    [[nodiscard]] std::size_t size() const;

    /** k nearest points, ordered by distance then id. */
    [[nodiscard]] std::vector<NearbyResult> nearest(const LatLon& query, std::size_t k,
                                                    SpatialMethod method = SpatialMethod::RTree) const;

    /** All points within radius_nm, ordered by distance then id. */
    [[nodiscard]] std::vector<NearbyResult> within_radius(
        const LatLon& query, double radius_nm,
        SpatialMethod method = SpatialMethod::RTree) const;

   private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace aerodata
