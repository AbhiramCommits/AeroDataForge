#include "aerodata/geo.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace aerodata {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr const char* kBase32 = "0123456789bcdefghjkmnpqrstuvwxyz";

double to_radians(double degrees) {
    return degrees * kPi / 180.0;
}

double to_degrees(double radians) {
    return radians * 180.0 / kPi;
}

std::optional<std::size_t> base32_index(char character) {
    const char* found = std::strchr(kBase32, character);
    if (found == nullptr) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(found - kBase32);
}

}  // namespace

double haversine_nm(const LatLon& from, const LatLon& to) {
    const double lat1 = to_radians(from.lat);
    const double lat2 = to_radians(to.lat);
    const double dlat = lat2 - lat1;
    const double dlon = to_radians(to.lon - from.lon);
    const double a = std::sin(dlat / 2.0) * std::sin(dlat / 2.0) +
                     std::cos(lat1) * std::cos(lat2) * std::sin(dlon / 2.0) *
                         std::sin(dlon / 2.0);
    const double clamped = std::clamp(a, 0.0, 1.0);
    return 2.0 * kEarthRadiusNm * std::asin(std::sqrt(clamped));
}

double initial_bearing_deg(const LatLon& from, const LatLon& to) {
    const double lat1 = to_radians(from.lat);
    const double lat2 = to_radians(to.lat);
    const double dlon = to_radians(to.lon - from.lon);
    const double x = std::sin(dlon) * std::cos(lat2);
    const double y = std::cos(lat1) * std::sin(lat2) -
                     std::sin(lat1) * std::cos(lat2) * std::cos(dlon);
    double bearing = to_degrees(std::atan2(x, y));
    bearing = std::fmod(bearing + 360.0, 360.0);
    return bearing < 0.0 ? bearing + 360.0 : bearing;
}

std::string geohash_encode(const LatLon& position, int precision) {
    if (precision <= 0) {
        return {};
    }
    double lat_min = -90.0;
    double lat_max = 90.0;
    double lon_min = -180.0;
    double lon_max = 180.0;
    std::string hash;
    hash.reserve(static_cast<std::size_t>(precision));
    int bit = 0;
    int value = 0;
    bool longitude_bit = true;
    while (static_cast<int>(hash.size()) < precision) {
        if (longitude_bit) {
            const double mid = (lon_min + lon_max) / 2.0;
            if (position.lon >= mid) {
                value = (value << 1) | 1;
                lon_min = mid;
            } else {
                value <<= 1;
                lon_max = mid;
            }
        } else {
            const double mid = (lat_min + lat_max) / 2.0;
            if (position.lat >= mid) {
                value = (value << 1) | 1;
                lat_min = mid;
            } else {
                value <<= 1;
                lat_max = mid;
            }
        }
        longitude_bit = !longitude_bit;
        ++bit;
        if (bit == 5) {
            hash.push_back(kBase32[value]);
            bit = 0;
            value = 0;
        }
    }
    return hash;
}

std::optional<GeoBounds> geohash_bounds(const std::string& hash) {
    if (hash.empty()) {
        return std::nullopt;
    }
    double lat_min = -90.0;
    double lat_max = 90.0;
    double lon_min = -180.0;
    double lon_max = 180.0;
    bool longitude_bit = true;
    for (const char character : hash) {
        const auto index = base32_index(character);
        if (!index) {
            return std::nullopt;
        }
        for (int mask = 16; mask > 0; mask >>= 1) {
            const bool set = (static_cast<int>(*index) & mask) != 0;
            if (longitude_bit) {
                const double mid = (lon_min + lon_max) / 2.0;
                if (set) {
                    lon_min = mid;
                } else {
                    lon_max = mid;
                }
            } else {
                const double mid = (lat_min + lat_max) / 2.0;
                if (set) {
                    lat_min = mid;
                } else {
                    lat_max = mid;
                }
            }
            longitude_bit = !longitude_bit;
        }
    }
    return GeoBounds{lat_min, lat_max, lon_min, lon_max};
}

bool point_in_polygon(const LatLon& point, const std::vector<LatLon>& ring) {
    if (ring.size() < 3) {
        return false;
    }
    // Unwrap the ring longitudes so that an antimeridian crossing becomes a
    // continuous interval (e.g. 179.5 -> 180.5 rather than 179.5 -> -179.5).
    std::vector<double> longitudes;
    longitudes.reserve(ring.size());
    longitudes.push_back(ring.front().lon);
    for (std::size_t i = 1; i < ring.size(); ++i) {
        double value = ring[i].lon;
        while (value - longitudes.back() > 180.0) {
            value -= 360.0;
        }
        while (value - longitudes.back() < -180.0) {
            value += 360.0;
        }
        longitudes.push_back(value);
    }
    double lon_min = longitudes.front();
    double lon_max = longitudes.front();
    for (const double value : longitudes) {
        lon_min = std::min(lon_min, value);
        lon_max = std::max(lon_max, value);
    }
    const double center = (lon_min + lon_max) / 2.0;
    double point_lon = point.lon;
    while (point_lon < center - 180.0) {
        point_lon += 360.0;
    }
    while (point_lon > center + 180.0) {
        point_lon -= 360.0;
    }

    bool inside = false;
    const std::size_t count = ring.size();
    for (std::size_t i = 0, j = count - 1; i < count; j = i++) {
        const double lat_i = ring[i].lat;
        const double lat_j = ring[j].lat;
        const double lon_i = longitudes[i];
        const double lon_j = longitudes[j];
        const bool straddles = (lat_i > point.lat) != (lat_j > point.lat);
        if (!straddles) {
            continue;
        }
        const double denominator = lat_j - lat_i;
        if (denominator == 0.0) {
            continue;
        }
        const double crossing = (point.lat - lat_i) * (lon_j - lon_i) / denominator + lon_i;
        if (point_lon < crossing) {
            inside = !inside;
        }
    }
    return inside;
}

}  // namespace aerodata
