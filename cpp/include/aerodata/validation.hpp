#pragma once

#include <optional>
#include <string>
#include <vector>

#include "aerodata/types.hpp"

namespace aerodata {

enum class Severity { Warning, Error };

[[nodiscard]] const char* to_string(Severity severity);

/** One failed rule on one record field. */
struct Defect {
    std::string record_id;
    std::string field;
    std::string rule;
    Severity severity = Severity::Error;
    std::string detail;
};

struct ValidationResult {
    std::vector<Defect> defects;

    [[nodiscard]] bool ok() const;
    [[nodiscard]] bool has_errors() const;
    void add(Defect defect) { defects.push_back(std::move(defect)); }
};

/** A record that failed validation; raw text is retained verbatim. */
struct QuarantinedRecord {
    std::string source;
    std::string record_id;
    std::string raw_text;
    std::vector<Defect> defects;
};

struct RangeRule {
    const char* name;
    const char* field;
    double min;
    double max;
    Severity severity;
};

struct PatternRule {
    const char* name;
    const char* field;
    const char* pattern;
    Severity severity;
};

/** Declarative rule catalogue; validation and tests read the same table. */
namespace rules {
inline constexpr RangeRule kLatitude{"latitude_range", "latitude", -90.0, 90.0, Severity::Error};
inline constexpr RangeRule kLongitude{"longitude_range", "longitude", -180.0, 180.0,
                                      Severity::Error};
inline constexpr RangeRule kElevation{"elevation_range", "elevation_ft", -1500.0, 30000.0,
                                      Severity::Error};
inline constexpr RangeRule kWindDirection{"wind_direction_range", "wind_dir_deg", 0.0, 360.0,
                                          Severity::Error};
inline constexpr RangeRule kWindSpeed{"wind_speed_range", "wind_kt", 0.0, 250.0, Severity::Error};
inline constexpr RangeRule kGustSpeed{"gust_speed_range", "gust_kt", 0.0, 250.0, Severity::Error};
inline constexpr RangeRule kVisibility{"visibility_range", "visibility_sm", 0.0, 150.0,
                                       Severity::Error};
inline constexpr RangeRule kAltimeter{"altimeter_range", "altimeter_inhg", 25.00, 32.00,
                                      Severity::Error};
inline constexpr RangeRule kTemperature{"temperature_range", "temp_c", -90.0, 60.0,
                                        Severity::Error};
inline constexpr RangeRule kDewpoint{"dewpoint_range", "dewpoint_c", -90.0, 60.0, Severity::Error};
inline constexpr RangeRule kCeiling{"ceiling_range", "cloud_base_ft", 0.0, 60000.0,
                                    Severity::Error};
inline constexpr RangeRule kCtaf{"ctaf_range", "ctaf_mhz", 118.0, 144.0, Severity::Error};
// 118-137 MHz is the civil band, 138-144 MHz military VHF and 225-400 MHz military UHF.
inline constexpr RangeRule kCtafUhf{"ctaf_uhf_range", "ctaf_mhz", 225.0, 400.0, Severity::Error};
inline constexpr RangeRule kRunwayCount{"runway_count_range", "runway_count", 0.0, 20.0,
                                        Severity::Error};
inline constexpr RangeRule kMagneticVariation{"magnetic_variation_range", "magnetic_variation_deg",
                                              -180.0, 180.0, Severity::Error};

inline constexpr PatternRule kAirportFaaId{"faa_ident_pattern", "faa_id", "^[A-Z0-9]{3,4}$",
                                           Severity::Error};
inline constexpr PatternRule kIcaoId{"icao_ident_pattern", "icao_id", "^[A-Z][A-Z0-9]{3}$",
                                     Severity::Error};
inline constexpr PatternRule kStation{"station_pattern", "station", "^[A-Z][A-Z0-9]{2,5}$",
                                      Severity::Error};
inline constexpr PatternRule kNavaidIdent{"navaid_ident_pattern", "ident", "^[A-Z0-9]{1,5}$",
                                          Severity::Error};
inline constexpr PatternRule kWaypointIdent{"fix_ident_pattern", "ident", "^[A-Z0-9]{2,30}$",
                                            Severity::Error};
inline constexpr PatternRule kAirwayDesignator{"airway_designator_pattern", "designator",
                                               "^[A-Z]{1,2}[0-9]{1,3}$", Severity::Error};
}  // namespace rules

class Validator {
   public:
    /** All range rules, for documentation and table-driven tests. */
    static std::vector<const RangeRule*> range_rules();
    /** All pattern rules, for documentation and table-driven tests. */
    static std::vector<const PatternRule*> pattern_rules();

    ValidationResult validate(const Airport& airport) const;
    ValidationResult validate(const Navaid& navaid) const;
    ValidationResult validate(const Waypoint& waypoint) const;
    ValidationResult validate(const Airway& airway) const;
    ValidationResult validate(const Metar& metar) const;
    ValidationResult validate(const Taf& taf) const;

    void check_range(ValidationResult& result, const std::string& record_id, const RangeRule& rule,
                     std::optional<double> value) const;
    void check_pattern(ValidationResult& result, const std::string& record_id,
                       const PatternRule& rule, const std::string& value) const;
    void add_error(ValidationResult& result, const std::string& record_id, const std::string& field,
                   const std::string& rule, const std::string& detail) const;
};

}  // namespace aerodata
