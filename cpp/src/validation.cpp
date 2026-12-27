#include "aerodata/validation.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <regex>
#include <sstream>

namespace aerodata {
namespace {

std::string format_double(double value) {
    std::ostringstream out;
    out.precision(10);
    out << value;
    return out.str();
}

}  // namespace

const char* to_string(Severity severity) {
    return severity == Severity::Error ? "ERROR" : "WARNING";
}

bool ValidationResult::ok() const {
    return std::none_of(defects.begin(), defects.end(),
                        [](const Defect& defect) { return defect.severity == Severity::Error; });
}

bool ValidationResult::has_errors() const {
    return !ok();
}

std::vector<const RangeRule*> Validator::range_rules() {
    return {
        &rules::kLatitude,      &rules::kLongitude,         &rules::kElevation,
        &rules::kWindDirection, &rules::kWindSpeed,         &rules::kGustSpeed,
        &rules::kVisibility,    &rules::kAltimeter,         &rules::kTemperature,
        &rules::kDewpoint,      &rules::kCeiling,           &rules::kCtaf,
        &rules::kRunwayCount,   &rules::kMagneticVariation,
    };
}

std::vector<const PatternRule*> Validator::pattern_rules() {
    return {
        &rules::kAirportFaaId, &rules::kIcaoId,        &rules::kStation,
        &rules::kNavaidIdent,  &rules::kWaypointIdent, &rules::kAirwayDesignator,
    };
}

void Validator::add_error(ValidationResult& result, const std::string& record_id,
                          const std::string& field, const std::string& rule,
                          const std::string& detail) const {
    result.add(Defect{record_id, field, rule, Severity::Error, detail});
}

void Validator::check_range(ValidationResult& result, const std::string& record_id,
                            const RangeRule& rule, std::optional<double> value) const {
    if (!value.has_value()) {
        return;
    }
    if (!std::isfinite(*value)) {
        add_error(result, record_id, rule.field, rule.name,
                  std::string("value is not finite: ") + format_double(*value));
        return;
    }
    if (*value < rule.min || *value > rule.max) {
        std::ostringstream detail;
        detail << "value " << format_double(*value) << " outside [" << format_double(rule.min)
               << ", " << format_double(rule.max) << "]";
        add_error(result, record_id, rule.field, rule.name, detail.str());
    }
}

void Validator::check_pattern(ValidationResult& result, const std::string& record_id,
                              const PatternRule& rule, const std::string& value) const {
    if (value.empty()) {
        add_error(result, record_id, rule.field, rule.name, "required value is empty");
        return;
    }
    // Compiling a regex per record dominated the run time on the full subscription.
    static thread_local std::map<const char*, std::regex> compiled;
    const auto pattern = compiled.try_emplace(rule.pattern, rule.pattern).first;
    if (!std::regex_match(value, pattern->second)) {
        add_error(result, record_id, rule.field, rule.name,
                  "value '" + value + "' does not match " + rule.pattern);
    }
}

ValidationResult Validator::validate(const Airport& airport) const {
    ValidationResult result;
    check_pattern(result, airport.record_id(), rules::kAirportFaaId, airport.faa_id);
    if (airport.icao_id) {
        check_pattern(result, airport.record_id(), rules::kIcaoId, *airport.icao_id);
    }
    if (airport.name.empty()) {
        add_error(result, airport.record_id(), "name", "required_field", "name is empty");
    }
    check_range(result, airport.record_id(), rules::kLatitude, airport.position.lat);
    check_range(result, airport.record_id(), rules::kLongitude, airport.position.lon);
    check_range(result, airport.record_id(), rules::kElevation, airport.elevation_ft);
    check_range(result, airport.record_id(), rules::kRunwayCount, airport.runway_count);
    if (airport.ctaf_mhz &&
        !(*airport.ctaf_mhz >= rules::kCtafUhf.min && *airport.ctaf_mhz <= rules::kCtafUhf.max)) {
        check_range(result, airport.record_id(), rules::kCtaf, *airport.ctaf_mhz);
    }
    return result;
}

ValidationResult Validator::validate(const Navaid& navaid) const {
    ValidationResult result;
    check_pattern(result, navaid.record_id(), rules::kNavaidIdent, navaid.ident);
    check_range(result, navaid.record_id(), rules::kLatitude, navaid.position.lat);
    check_range(result, navaid.record_id(), rules::kLongitude, navaid.position.lon);
    // A TACAN or DME may be identified by its channel alone.
    if (navaid.frequency_khz <= 0 && navaid.channel.empty()) {
        add_error(result, navaid.record_id(), "frequency_khz", "frequency_positive",
                  "frequency must be greater than zero");
    }
    if (navaid.magnetic_variation_deg) {
        check_range(result, navaid.record_id(), rules::kMagneticVariation,
                    *navaid.magnetic_variation_deg);
    }
    return result;
}

ValidationResult Validator::validate(const Waypoint& waypoint) const {
    ValidationResult result;
    check_pattern(result, waypoint.record_id(), rules::kWaypointIdent, waypoint.ident);
    check_range(result, waypoint.record_id(), rules::kLatitude, waypoint.position.lat);
    check_range(result, waypoint.record_id(), rules::kLongitude, waypoint.position.lon);
    return result;
}

ValidationResult Validator::validate(const Airway& airway) const {
    ValidationResult result;
    check_pattern(result, airway.record_id(), rules::kAirwayDesignator, airway.designator);
    if (airway.sequence.empty()) {
        add_error(result, airway.record_id(), "sequence", "sequence_not_empty",
                  "airway has no fixes");
    }
    for (const auto& fix : airway.sequence) {
        if (fix.ident.empty()) {
            add_error(result, airway.record_id(), "fix.ident", "required_field",
                      "fix identifier is empty");
        }
        check_range(result, airway.record_id(), rules::kLatitude, fix.position.lat);
        check_range(result, airway.record_id(), rules::kLongitude, fix.position.lon);
    }
    return result;
}

ValidationResult Validator::validate(const Metar& metar) const {
    ValidationResult result;
    check_pattern(result, metar.record_id(), rules::kStation, metar.station);
    if (metar.observation_time.empty()) {
        add_error(result, metar.record_id(), "observation_time", "required_field",
                  "observation time is missing");
    }
    if (!metar.wind_variable) {
        if (metar.wind_dir_deg) {
            check_range(result, metar.record_id(), rules::kWindDirection, *metar.wind_dir_deg);
        }
    }
    if (metar.wind_kt) {
        check_range(result, metar.record_id(), rules::kWindSpeed, *metar.wind_kt);
    }
    if (metar.gust_kt) {
        check_range(result, metar.record_id(), rules::kGustSpeed, *metar.gust_kt);
        if (!metar.wind_kt) {
            add_error(result, metar.record_id(), "gust_kt", "gust_requires_wind",
                      "gust reported without a sustained wind");
        } else if (*metar.gust_kt < *metar.wind_kt) {
            add_error(result, metar.record_id(), "gust_kt", "gust_ge_wind",
                      "gust is lower than the sustained wind");
        }
    }
    if (metar.visibility_sm) {
        check_range(result, metar.record_id(), rules::kVisibility, *metar.visibility_sm);
    }
    for (const auto& layer : metar.clouds) {
        check_range(result, metar.record_id(), rules::kCeiling, layer.base_ft);
    }
    if (metar.temp_c) {
        check_range(result, metar.record_id(), rules::kTemperature, *metar.temp_c);
    }
    if (metar.dewpoint_c) {
        check_range(result, metar.record_id(), rules::kDewpoint, *metar.dewpoint_c);
    }
    if (metar.altimeter_inhg) {
        check_range(result, metar.record_id(), rules::kAltimeter, *metar.altimeter_inhg);
    }
    return result;
}

ValidationResult Validator::validate(const Taf& taf) const {
    ValidationResult result;
    check_pattern(result, taf.record_id(), rules::kStation, taf.station);
    if (taf.valid_from.empty() || taf.valid_to.empty()) {
        add_error(result, taf.record_id(), "valid_period", "required_field",
                  "TAF validity period is missing");
    } else if (taf.valid_from >= taf.valid_to) {
        add_error(result, taf.record_id(), "valid_period", "valid_period_order",
                  "valid_from is not before valid_to");
    }
    if (taf.periods.empty()) {
        add_error(result, taf.record_id(), "periods", "required_field",
                  "TAF has no forecast periods");
    }
    for (std::size_t index = 0; index < taf.periods.size(); ++index) {
        const auto& period = taf.periods[index];
        const std::string field = "periods[" + std::to_string(index) + "]";
        if (period.from.empty()) {
            add_error(result, taf.record_id(), field + ".from", "required_field",
                      "forecast start is missing");
        }
        if (period.to) {
            if (*period.to <= period.from) {
                add_error(result, taf.record_id(), field + ".to", "valid_period_order",
                          "forecast end is not after start");
            }
            if (!taf.valid_from.empty() && period.from < taf.valid_from) {
                add_error(result, taf.record_id(), field + ".from", "within_taf_validity",
                          "forecast starts before the TAF validity period");
            }
            if (!taf.valid_to.empty() && *period.to > taf.valid_to) {
                add_error(result, taf.record_id(), field + ".to", "within_taf_validity",
                          "forecast ends after the TAF validity period");
            }
        }
        if (!period.wind_variable && period.wind_dir_deg) {
            check_range(result, taf.record_id(), rules::kWindDirection, *period.wind_dir_deg);
        }
        if (period.wind_kt) {
            check_range(result, taf.record_id(), rules::kWindSpeed, *period.wind_kt);
        }
        if (period.gust_kt) {
            check_range(result, taf.record_id(), rules::kGustSpeed, *period.gust_kt);
        }
        if (period.visibility_sm) {
            check_range(result, taf.record_id(), rules::kVisibility, *period.visibility_sm);
        }
        for (const auto& layer : period.clouds) {
            check_range(result, taf.record_id(), rules::kCeiling, layer.base_ft);
        }
    }
    return result;
}

}  // namespace aerodata
