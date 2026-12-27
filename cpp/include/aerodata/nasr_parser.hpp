#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "aerodata/parse.hpp"
#include "aerodata/types.hpp"
#include "aerodata/validation.hpp"

namespace aerodata {

/** Declarative fixed-width column table entry (1-based start, inclusive). */
struct ColumnSpec {
    const char* name;
    std::size_t start;
    std::size_t length;
};

inline constexpr std::size_t kAptRecordWidth = 135;
inline constexpr std::size_t kNavRecordWidth = 90;
inline constexpr std::size_t kAwyHeaderWidth = 25;
inline constexpr std::size_t kAwyFixWidth = 46;

inline constexpr ColumnSpec kAptColumns[] = {
    {"rec_type", 1, 3},     {"site_id", 4, 4},    {"icao_id", 8, 4},     {"facility_name", 12, 52},
    {"state", 64, 2},       {"lat_dms", 66, 14},  {"lon_dms", 80, 15},   {"elev_ft", 95, 7},
    {"ownership", 102, 16}, {"ctaf_mhz", 118, 7}, {"rwy_count", 125, 3}, {"effective", 128, 8},
};

inline constexpr ColumnSpec kNavColumns[] = {
    {"rec_type", 1, 3},  {"ident", 4, 4},     {"nav_type", 8, 6},
    {"lat_dms", 14, 14}, {"lon_dms", 28, 15}, {"freq_khz", 43, 8},
    {"mag_var", 51, 7},  {"state", 58, 4},    {"name", 62, 29},
};

inline constexpr ColumnSpec kAwyHeaderColumns[] = {
    {"rec_type", 1, 3},   {"designator", 4, 5}, {"awy_type", 9, 6},
    {"fix_count", 15, 3}, {"effective", 18, 8},
};

inline constexpr ColumnSpec kAwyFixColumns[] = {
    {"rec_type", 1, 3},   {"designator", 4, 5}, {"seq", 9, 3},
    {"fix_ident", 12, 6}, {"lat_dms", 18, 14},  {"lon_dms", 32, 15},
};

struct DmsResult {
    std::optional<double> value;
    std::string error;
};

/** Parse a NASR DMS coordinate such as "45-04-26.2000N". */
DmsResult parse_dms(std::string_view text);

/** These accept both the fixture layout and the FAA subscription layout. */
ParseBatch<Airport> parse_airport_file(const std::string& path, const Validator& validator);
ParseBatch<Navaid> parse_navaid_file(const std::string& path, const Validator& validator);
/** FIX records exist only in the FAA subscription layout. */
ParseBatch<Waypoint> parse_waypoint_file(const std::string& path, const Validator& validator);
ParseBatch<Airway> parse_airway_file(const std::string& path, const Validator& validator);

/** Fetch a fixed-width field; returns empty when the line is too short. */
std::string_view field(std::string_view line, const ColumnSpec& column);
/** Trim leading/trailing ASCII whitespace. */
std::string trim(std::string_view text);

}  // namespace aerodata
