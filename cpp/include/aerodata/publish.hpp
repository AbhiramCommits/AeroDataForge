#pragma once

#include <cstddef>
#include <string>

namespace aerodata {

struct PublishRequest {
    std::string cycle_id;
    std::string effective_date;
    std::string output_path;
    std::string prior_cycle;
    std::string apt_path;
    std::string nav_path;
    std::string awy_path;
    std::string fix_path;  // optional; only the FAA subscription has one
    std::string metar_path;
    std::string taf_path;
};

struct PublishSummary {
    std::string cycle_id;
    std::string output_path;
    std::string generated_at;
    std::size_t airports = 0;
    std::size_t navaids = 0;
    std::size_t airways = 0;
    std::size_t fixes = 0;
    std::size_t airway_points = 0;
    std::size_t airway_points_without_position = 0;
    std::size_t metars = 0;
    std::size_t tafs = 0;
    std::size_t quarantine = 0;
    std::size_t records_attempted = 0;
    double quarantine_rate = 0.0;
    double parse_ms = 0.0;
    double write_ms = 0.0;
};

/** Parse, validate, index, and write a complete SQLite release database. */
PublishSummary publish_release(const PublishRequest& request);

}  // namespace aerodata
