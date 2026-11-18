#pragma once

#include <optional>
#include <string>
#include <vector>

#include "aerodata/parse.hpp"
#include "aerodata/types.hpp"
#include "aerodata/validation.hpp"

namespace aerodata {

/** Decode one METAR line. Decoder defects are appended to `defects`. */
std::optional<Metar> decode_metar(const std::string& raw_text, const RefDate& reference,
                                  std::vector<Defect>& defects);

/** Decode one TAF line. Decoder defects are appended to `defects`. */
std::optional<Taf> decode_taf(const std::string& raw_text, const RefDate& reference,
                              std::vector<Defect>& defects);

ParseBatch<Metar> parse_metar_file(const std::string& path, const RefDate& reference,
                                   const Validator& validator);
ParseBatch<Taf> parse_taf_file(const std::string& path, const RefDate& reference,
                               const Validator& validator);

/** True when a line carries a TAF validity period (DDHH/DDHH). */
bool looks_like_taf(const std::string& line);

/** Reference date used for DDHHMMZ expansion; defaults to today UTC. */
RefDate today_utc();

}  // namespace aerodata
