#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "aerodata/types.hpp"
#include "aerodata/validation.hpp"

namespace aerodata {

nlohmann::json to_json(const LatLon& position);
nlohmann::json to_json(const Airport& airport);
nlohmann::json to_json(const Navaid& navaid);
nlohmann::json to_json(const Waypoint& waypoint);
nlohmann::json to_json(const Airway& airway);
nlohmann::json to_json(const CloudLayer& layer);
nlohmann::json to_json(const Metar& metar);
nlohmann::json to_json(const ForecastPeriod& period);
nlohmann::json to_json(const Taf& taf);
nlohmann::json to_json(const Defect& defect);
nlohmann::json to_json(const QuarantinedRecord& record);

/** Write one JSON object per line, creating parent directories as needed. */
void write_jsonl(const std::string& path, const std::vector<QuarantinedRecord>& records);

/** Write a JSON document, creating parent directories as needed. */
void write_json_file(const std::string& path, const nlohmann::json& document);

/** Create all parent directories of a file path. */
void ensure_parent_directory(const std::string& path);

}  // namespace aerodata
