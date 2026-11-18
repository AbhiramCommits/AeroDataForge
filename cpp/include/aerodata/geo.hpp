#pragma once

#include <optional>
#include <string>
#include <vector>

#include "aerodata/types.hpp"

namespace aerodata {

inline constexpr double kEarthRadiusNm = 3440.065;  // mean Earth radius

/** Great-circle distance in nautical miles. */
double haversine_nm(const LatLon& from, const LatLon& to);

/** Initial great-circle bearing in degrees true, normalised to [0, 360). */
double initial_bearing_deg(const LatLon& from, const LatLon& to);

/** Base32 geohash (standard alphabet), precision 1..12. */
std::string geohash_encode(const LatLon& position, int precision);

struct GeoBounds {
    double lat_min = 0.0;
    double lat_max = 0.0;
    double lon_min = 0.0;
    double lon_max = 0.0;
};

/** Bounding box of a geohash cell, or nullopt for an invalid hash. */
std::optional<GeoBounds> geohash_bounds(const std::string& hash);

/**
 * Ray-casting point-in-polygon test against the outer ring.
 * Longitudes are re-centred on the query longitude, so polygons that cross the
 * antimeridian (e.g. 179.5 to -179.5) are handled without splitting the ring.
 */
bool point_in_polygon(const LatLon& point, const std::vector<LatLon>& ring);

}  // namespace aerodata
