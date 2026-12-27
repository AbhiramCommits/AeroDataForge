#pragma once

#include <string>

#include "aerodata/nasr_parser.hpp"

namespace aerodata {

/**
 * Column positions of the FAA 28-day NASR subscription (APT, RWY, NAV1, FIX1
 * and AWY2 records), copied from the Layout_Data files inside the subscription.
 * Positions are 1-based, as in those files.
 */
namespace subscription {

inline constexpr std::size_t kAptWidth = 1531;
inline constexpr std::size_t kNavWidth = 805;
inline constexpr std::size_t kFixWidth = 466;
inline constexpr std::size_t kAwyWidth = 315;

inline constexpr ColumnSpec kAptSite{"site_number", 4, 11};
inline constexpr ColumnSpec kAptFacilityType{"facility_type", 15, 13};
inline constexpr ColumnSpec kAptFaaId{"faa_id", 28, 4};
inline constexpr ColumnSpec kAptEffective{"effective", 32, 10};
inline constexpr ColumnSpec kAptName{"name", 134, 50};
inline constexpr ColumnSpec kAptOwnership{"ownership", 184, 2};
inline constexpr ColumnSpec kAptLat{"lat_dms", 524, 15};
inline constexpr ColumnSpec kAptLatSeconds{"lat_seconds", 539, 12};
inline constexpr ColumnSpec kAptLon{"lon_dms", 551, 15};
inline constexpr ColumnSpec kAptLonSeconds{"lon_seconds", 566, 12};
inline constexpr ColumnSpec kAptElevation{"elev_ft", 579, 7};
inline constexpr ColumnSpec kAptStatus{"status", 841, 2};
inline constexpr ColumnSpec kAptCtaf{"ctaf_mhz", 989, 7};
inline constexpr ColumnSpec kAptIcaoId{"icao_id", 1211, 7};
inline constexpr ColumnSpec kRwySite{"site_number", 4, 11};
inline constexpr ColumnSpec kRwyIdent{"runway_ident", 17, 7};

inline constexpr ColumnSpec kNavIdent{"ident", 5, 4};
inline constexpr ColumnSpec kNavType{"nav_type", 9, 20};
inline constexpr ColumnSpec kNavEffective{"effective", 33, 10};
inline constexpr ColumnSpec kNavName{"name", 43, 30};
inline constexpr ColumnSpec kNavCity{"city", 73, 40};
inline constexpr ColumnSpec kNavState{"state", 143, 2};
inline constexpr ColumnSpec kNavLat{"lat_dms", 372, 14};
inline constexpr ColumnSpec kNavLatSeconds{"lat_seconds", 386, 11};
inline constexpr ColumnSpec kNavLon{"lon_dms", 397, 14};
inline constexpr ColumnSpec kNavLonSeconds{"lon_seconds", 411, 11};
inline constexpr ColumnSpec kNavMagVar{"mag_var", 480, 5};
inline constexpr ColumnSpec kNavChannel{"channel", 530, 4};
inline constexpr ColumnSpec kNavFrequency{"frequency", 534, 6};
inline constexpr ColumnSpec kNavStatus{"status", 770, 30};

inline constexpr ColumnSpec kFixIdent{"ident", 5, 30};
inline constexpr ColumnSpec kFixState{"state", 35, 30};
inline constexpr ColumnSpec kFixRegion{"icao_region", 65, 2};
inline constexpr ColumnSpec kFixLat{"lat_dms", 67, 14};
inline constexpr ColumnSpec kFixLon{"lon_dms", 81, 14};
inline constexpr ColumnSpec kFixUse{"use", 214, 15};

inline constexpr ColumnSpec kAwyDesignator{"designator", 5, 5};
inline constexpr ColumnSpec kAwyRegion{"region", 10, 1};
inline constexpr ColumnSpec kAwySequence{"seq", 11, 5};
inline constexpr ColumnSpec kAwyEffective{"effective", 16, 10};
inline constexpr ColumnSpec kAwyPointName{"point_name", 16, 30};
inline constexpr ColumnSpec kAwyPointType{"point_type", 46, 19};
inline constexpr ColumnSpec kAwyLat{"lat_dms", 84, 14};
inline constexpr ColumnSpec kAwyLon{"lon_dms", 98, 14};
inline constexpr ColumnSpec kAwyNavaidIdent{"navaid_ident", 117, 4};

/** True when the first record is laid out like the FAA subscription, not the fixtures. */
bool is_subscription_file(const std::string& path);

/** Effective date of the first record as YYYY-MM-DD, or empty for the fixture layout. */
std::string effective_date(const std::string& path);

ParseBatch<Airport> parse_airports(const std::string& path, const Validator& validator);
ParseBatch<Navaid> parse_navaids(const std::string& path, const Validator& validator);
ParseBatch<Waypoint> parse_waypoints(const std::string& path, const Validator& validator);
ParseBatch<Airway> parse_airways(const std::string& path, const Validator& validator);

}  // namespace subscription
}  // namespace aerodata
