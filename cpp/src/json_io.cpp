#include "aerodata/json_io.hpp"

#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace aerodata {
namespace {

nlohmann::json optional_to_json(const std::optional<std::string>& value) {
    return value ? nlohmann::json(*value) : nlohmann::json(nullptr);
}

nlohmann::json optional_to_json(const std::optional<double>& value) {
    return value ? nlohmann::json(*value) : nlohmann::json(nullptr);
}

nlohmann::json optional_to_json(const std::optional<int>& value) {
    return value ? nlohmann::json(*value) : nlohmann::json(nullptr);
}

}  // namespace

nlohmann::json to_json(const LatLon& position) {
    return {{"lat", position.lat}, {"lon", position.lon}};
}

nlohmann::json to_json(const Airport& airport) {
    return {
        {"faa_id", airport.faa_id},
        {"icao_id", optional_to_json(airport.icao_id)},
        {"name", airport.name},
        {"position", to_json(airport.position)},
        {"elevation_ft", airport.elevation_ft},
        {"ownership", airport.ownership},
        {"ctaf_mhz", optional_to_json(airport.ctaf_mhz)},
        {"runway_count", airport.runway_count},
        {"facility_type", airport.facility_type},
        {"status", airport.status},
        {"effective_date", airport.effective_date},
    };
}

nlohmann::json to_json(const Navaid& navaid) {
    return {
        {"ident", navaid.ident},
        {"type", to_string(navaid.type)},
        {"position", to_json(navaid.position)},
        {"frequency_khz", navaid.frequency_khz},
        {"magnetic_variation_deg", optional_to_json(navaid.magnetic_variation_deg)},
        {"state", navaid.state},
        {"name", navaid.name},
        {"city", navaid.city},
        {"channel", navaid.channel},
        {"status", navaid.status},
    };
}

nlohmann::json to_json(const Waypoint& waypoint) {
    return {
        {"ident", waypoint.ident},
        {"state", waypoint.state},
        {"icao_region", waypoint.icao_region},
        {"use", waypoint.use},
        {"position", to_json(waypoint.position)},
    };
}

nlohmann::json to_json(const Airway& airway) {
    nlohmann::json fixes = nlohmann::json::array();
    for (const auto& fix : airway.sequence) {
        fixes.push_back({{"ident", fix.ident}, {"position", to_json(fix.position)}});
    }
    return {
        {"designator", airway.designator},
        {"region", airway.region},
        {"type", to_string(airway.type)},
        {"effective_date", airway.effective_date},
        {"fixes", fixes},
    };
}

nlohmann::json to_json(const CloudLayer& layer) {
    return {{"cover", to_string(layer.cover)}, {"base_ft", layer.base_ft}};
}

nlohmann::json to_json(const Metar& metar) {
    nlohmann::json clouds = nlohmann::json::array();
    for (const auto& layer : metar.clouds) {
        clouds.push_back(to_json(layer));
    }
    return {
        {"station", metar.station},
        {"observation_time", metar.observation_time},
        {"wind_dir_deg", optional_to_json(metar.wind_dir_deg)},
        {"wind_variable", metar.wind_variable},
        {"wind_kt", optional_to_json(metar.wind_kt)},
        {"gust_kt", optional_to_json(metar.gust_kt)},
        {"visibility_sm", optional_to_json(metar.visibility_sm)},
        {"clouds", clouds},
        {"sky_clear", metar.sky_clear},
        {"temp_c", optional_to_json(metar.temp_c)},
        {"dewpoint_c", optional_to_json(metar.dewpoint_c)},
        {"altimeter_inhg", optional_to_json(metar.altimeter_inhg)},
        {"flight_category", to_string(metar.flight_category)},
        {"cavok", metar.is_cavok},
        {"auto", metar.is_auto},
        {"raw_text", metar.raw_text},
    };
}

nlohmann::json to_json(const ForecastPeriod& period) {
    nlohmann::json clouds = nlohmann::json::array();
    for (const auto& layer : period.clouds) {
        clouds.push_back(to_json(layer));
    }
    return {
        {"type", to_string(period.type)},
        {"from", period.from},
        {"to", optional_to_json(period.to)},
        {"wind_dir_deg", optional_to_json(period.wind_dir_deg)},
        {"wind_variable", period.wind_variable},
        {"wind_kt", optional_to_json(period.wind_kt)},
        {"gust_kt", optional_to_json(period.gust_kt)},
        {"visibility_sm", optional_to_json(period.visibility_sm)},
        {"clouds", clouds},
        {"sky_clear", period.sky_clear},
    };
}

nlohmann::json to_json(const Taf& taf) {
    nlohmann::json periods = nlohmann::json::array();
    for (const auto& period : taf.periods) {
        periods.push_back(to_json(period));
    }
    return {
        {"station", taf.station},   {"issue_time", taf.issue_time}, {"valid_from", taf.valid_from},
        {"valid_to", taf.valid_to}, {"periods", periods},           {"raw_text", taf.raw_text},
    };
}

nlohmann::json to_json(const Defect& defect) {
    return {
        {"record_id", defect.record_id},          {"field", defect.field},   {"rule", defect.rule},
        {"severity", to_string(defect.severity)}, {"detail", defect.detail},
    };
}

nlohmann::json to_json(const QuarantinedRecord& record) {
    nlohmann::json defects = nlohmann::json::array();
    for (const auto& defect : record.defects) {
        defects.push_back(to_json(defect));
    }
    return {
        {"source", record.source},
        {"record_id", record.record_id},
        {"raw_text", record.raw_text},
        {"defects", defects},
    };
}

void ensure_parent_directory(const std::string& path) {
    const std::filesystem::path target(path);
    if (target.has_parent_path() && !target.parent_path().empty()) {
        std::filesystem::create_directories(target.parent_path());
    }
}

void write_jsonl(const std::string& path, const std::vector<QuarantinedRecord>& records) {
    ensure_parent_directory(path);
    std::ofstream output(path, std::ios::trunc);
    if (!output) {
        throw std::runtime_error("cannot write quarantine file: " + path);
    }
    for (const auto& record : records) {
        output << to_json(record).dump() << '\n';
    }
}

void write_json_file(const std::string& path, const nlohmann::json& document) {
    ensure_parent_directory(path);
    std::ofstream output(path, std::ios::trunc);
    if (!output) {
        throw std::runtime_error("cannot write JSON file: " + path);
    }
    output << document.dump(2) << '\n';
}

}  // namespace aerodata
