#include "aerodata/nasr_parser.hpp"

#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <sstream>
#include <stdexcept>

#include "aerodata/nasr_subscription.hpp"

namespace aerodata {
namespace {

std::string_view strip_cr(std::string_view line) {
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
        line.remove_suffix(1);
    }
    return line;
}

std::vector<std::string> read_lines(const std::string& path) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("cannot open source file: " + path);
    }
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(input, line)) {
        lines.push_back(line);
    }
    if (!input.eof()) {
        throw std::runtime_error("error while reading source file: " + path);
    }
    return lines;
}

std::optional<long long> parse_integer(const std::string& text, std::string& error) {
    if (text.empty()) {
        error = "value is blank";
        return std::nullopt;
    }
    errno = 0;
    char* end = nullptr;
    const long long value = std::strtoll(text.c_str(), &end, 10);
    if (errno != 0 || end == nullptr || *end != '\0') {
        error = "not an integer: '" + text + "'";
        return std::nullopt;
    }
    return value;
}

std::optional<double> parse_decimal(const std::string& text, std::string& error) {
    if (text.empty()) {
        error = "value is blank";
        return std::nullopt;
    }
    errno = 0;
    char* end = nullptr;
    const double value = std::strtod(text.c_str(), &end);
    if (errno != 0 || end == nullptr || *end != '\0') {
        error = "not a decimal number: '" + text + "'";
        return std::nullopt;
    }
    return value;
}

std::optional<double> parse_magnetic_variation(const std::string& text, std::string& error) {
    if (text.empty()) {
        return std::nullopt;
    }
    static const std::regex pattern(R"(^([0-9]{1,3})(?:\.([0-9]+))?([EW])$)");
    std::smatch match;
    if (!std::regex_match(text, match, pattern)) {
        error = "not a magnetic variation (DDD.DE/DDD.DW): '" + text + "'";
        return std::nullopt;
    }
    const double degrees =
        std::stod(match[1].str() + (match[2].matched ? "." + match[2].str() : ""));
    return match[3].str() == "W" ? -degrees : degrees;
}

Defect make_defect(const std::string& record_id, const std::string& field_name,
                   const std::string& rule, const std::string& detail) {
    return Defect{record_id, field_name, rule, Severity::Error, detail};
}

void check_width(std::vector<Defect>& defects, std::string_view line, std::size_t width,
                 const std::string& record_id, const char* record_type) {
    if (line.size() < width) {
        defects.push_back(make_defect(record_id, "record", "fixed_width_length",
                                      std::string(record_type) + " record is " +
                                          std::to_string(line.size()) + " chars, expected " +
                                          std::to_string(width)));
        return;
    }
    if (line.size() > width) {
        const std::string_view overflow = line.substr(width);
        if (overflow.find_first_not_of(" \t") != std::string_view::npos) {
            defects.push_back(make_defect(record_id, "record", "fixed_width_overflow",
                                          std::string(record_type) + " record has content beyond " +
                                              std::to_string(width) + " columns"));
        }
    }
}

std::string record_id_or_line(const std::string& id, std::size_t line_number) {
    return id.empty() ? "line-" + std::to_string(line_number) : id;
}

void quarantine(ParseBatch<Airport>& batch, const std::string& source, const std::string& id,
                const std::string& raw, std::vector<Defect> defects) {
    batch.quarantine.push_back(QuarantinedRecord{source, id, raw, std::move(defects)});
}

void quarantine(ParseBatch<Navaid>& batch, const std::string& source, const std::string& id,
                const std::string& raw, std::vector<Defect> defects) {
    batch.quarantine.push_back(QuarantinedRecord{source, id, raw, std::move(defects)});
}

void quarantine(ParseBatch<Airway>& batch, const std::string& source, const std::string& id,
                const std::string& raw, std::vector<Defect> defects) {
    batch.quarantine.push_back(QuarantinedRecord{source, id, raw, std::move(defects)});
}

}  // namespace

std::string trim(std::string_view text) {
    std::size_t begin = 0;
    while (begin < text.size() && (text[begin] == ' ' || text[begin] == '\t' ||
                                   text[begin] == '\r' || text[begin] == '\n')) {
        ++begin;
    }
    std::size_t end = text.size();
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r' ||
                           text[end - 1] == '\n')) {
        --end;
    }
    return std::string(text.substr(begin, end - begin));
}

std::string_view field(std::string_view line, const ColumnSpec& column) {
    const std::size_t start = column.start - 1;
    if (start >= line.size()) {
        return {};
    }
    return line.substr(start, column.length);
}

DmsResult parse_dms(std::string_view text) {
    static const std::regex pattern(R"(^([0-9]{1,3})-([0-9]{2})-([0-9]{2}(?:\.[0-9]+)?)([NSEW])$)");
    const std::string input = trim(text);
    std::smatch match;
    if (!std::regex_match(input, match, pattern)) {
        return {std::nullopt, "not a DMS coordinate (DD-MM-SS.SSSSH): '" + input + "'"};
    }
    const int degrees = std::stoi(match[1].str());
    const int minutes = std::stoi(match[2].str());
    const double seconds = std::stod(match[3].str());
    const char hemisphere = match[4].str().front();
    if (minutes >= 60) {
        return {std::nullopt, "minutes out of range in DMS coordinate: '" + input + "'"};
    }
    if (seconds >= 60.0) {
        return {std::nullopt, "seconds out of range in DMS coordinate: '" + input + "'"};
    }
    const double magnitude = degrees + minutes / 60.0 + seconds / 3600.0;
    if (hemisphere == 'N' || hemisphere == 'S') {
        if (magnitude > 90.0) {
            return {std::nullopt, "latitude exceeds 90 degrees: '" + input + "'"};
        }
        return {hemisphere == 'S' ? -magnitude : magnitude, ""};
    }
    if (magnitude > 180.0) {
        return {std::nullopt, "longitude exceeds 180 degrees: '" + input + "'"};
    }
    return {hemisphere == 'W' ? -magnitude : magnitude, ""};
}

ParseBatch<Airport> parse_airport_file(const std::string& path, const Validator& validator) {
    if (subscription::is_subscription_file(path)) {
        return subscription::parse_airports(path, validator);
    }
    ParseBatch<Airport> batch;
    const auto lines = read_lines(path);
    std::size_t line_number = 0;
    for (const auto& raw_line : lines) {
        ++line_number;
        ++batch.lines_read;
        const std::string_view line = strip_cr(raw_line);
        if (trim(line).empty()) {
            continue;
        }
        ++batch.records_attempted;
        std::vector<Defect> defects;

        const std::string faa = trim(field(line, kAptColumns[1]));
        const std::string icao = trim(field(line, kAptColumns[2]));
        std::string id = record_id_or_line(faa, line_number);
        check_width(defects, line, kAptRecordWidth, id, "APT");
        if (trim(field(line, kAptColumns[0])) != "APT") {
            defects.push_back(make_defect(
                id, "rec_type", "record_type",
                "expected record type APT, found '" + trim(field(line, kAptColumns[0])) + "'"));
        }

        Airport airport;
        airport.faa_id = faa;
        if (!icao.empty()) {
            airport.icao_id = icao;
        }
        airport.name = trim(field(line, kAptColumns[3]));
        const auto lat = parse_dms(trim(field(line, kAptColumns[5])));
        if (!lat.value) {
            defects.push_back(make_defect(id, "lat_dms", "dms_parse", lat.error));
        } else {
            airport.position.lat = *lat.value;
        }
        const auto lon = parse_dms(trim(field(line, kAptColumns[6])));
        if (!lon.value) {
            defects.push_back(make_defect(id, "lon_dms", "dms_parse", lon.error));
        } else {
            airport.position.lon = *lon.value;
        }

        std::string coerce_error;
        const auto elevation = parse_integer(trim(field(line, kAptColumns[7])), coerce_error);
        if (!elevation) {
            defects.push_back(make_defect(id, "elev_ft", "integer_parse", coerce_error));
        } else {
            airport.elevation_ft = static_cast<int>(*elevation);
        }
        airport.ownership = trim(field(line, kAptColumns[8]));
        const std::string ctaf_text = trim(field(line, kAptColumns[9]));
        if (!ctaf_text.empty()) {
            const auto ctaf = parse_decimal(ctaf_text, coerce_error);
            if (!ctaf) {
                defects.push_back(make_defect(id, "ctaf_mhz", "decimal_parse", coerce_error));
            } else {
                airport.ctaf_mhz = *ctaf;
            }
        }
        const auto runways = parse_integer(trim(field(line, kAptColumns[10])), coerce_error);
        if (!runways) {
            defects.push_back(make_defect(id, "rwy_count", "integer_parse", coerce_error));
        } else {
            airport.runway_count = static_cast<int>(*runways);
        }
        airport.effective_date = trim(field(line, kAptColumns[11]));

        const ValidationResult validation = validator.validate(airport);
        defects.insert(defects.end(), validation.defects.begin(), validation.defects.end());
        if (defects.empty()) {
            batch.records.push_back(std::move(airport));
        } else {
            quarantine(batch, path, id, std::string(line), std::move(defects));
        }
    }
    return batch;
}

ParseBatch<Navaid> parse_navaid_file(const std::string& path, const Validator& validator) {
    if (subscription::is_subscription_file(path)) {
        return subscription::parse_navaids(path, validator);
    }
    ParseBatch<Navaid> batch;
    const auto lines = read_lines(path);
    std::size_t line_number = 0;
    for (const auto& raw_line : lines) {
        ++line_number;
        ++batch.lines_read;
        const std::string_view line = strip_cr(raw_line);
        if (trim(line).empty()) {
            continue;
        }
        ++batch.records_attempted;
        std::vector<Defect> defects;

        const std::string ident = trim(field(line, kNavColumns[1]));
        const std::string id = record_id_or_line(ident, line_number);
        check_width(defects, line, kNavRecordWidth, id, "NAV");
        if (trim(field(line, kNavColumns[0])) != "NAV") {
            defects.push_back(make_defect(
                id, "rec_type", "record_type",
                "expected record type NAV, found '" + trim(field(line, kNavColumns[0])) + "'"));
        }

        Navaid navaid;
        navaid.ident = ident;
        const std::string type_text = trim(field(line, kNavColumns[2]));
        const auto type = navaid_type_from_string(type_text);
        if (!type) {
            defects.push_back(make_defect(id, "nav_type", "navaid_type",
                                          "unknown navaid type '" + type_text + "'"));
        } else {
            navaid.type = *type;
        }
        const auto lat = parse_dms(trim(field(line, kNavColumns[3])));
        if (!lat.value) {
            defects.push_back(make_defect(id, "lat_dms", "dms_parse", lat.error));
        } else {
            navaid.position.lat = *lat.value;
        }
        const auto lon = parse_dms(trim(field(line, kNavColumns[4])));
        if (!lon.value) {
            defects.push_back(make_defect(id, "lon_dms", "dms_parse", lon.error));
        } else {
            navaid.position.lon = *lon.value;
        }
        std::string coerce_error;
        const auto frequency = parse_integer(trim(field(line, kNavColumns[5])), coerce_error);
        if (!frequency) {
            defects.push_back(make_defect(id, "freq_khz", "integer_parse", coerce_error));
        } else {
            navaid.frequency_khz = static_cast<int>(*frequency);
        }
        const auto variation =
            parse_magnetic_variation(trim(field(line, kNavColumns[6])), coerce_error);
        if (!coerce_error.empty()) {
            defects.push_back(make_defect(id, "mag_var", "magnetic_variation_parse", coerce_error));
        } else if (variation) {
            navaid.magnetic_variation_deg = *variation;
        }
        navaid.state = trim(field(line, kNavColumns[7]));
        navaid.name = trim(field(line, kNavColumns[8]));

        const ValidationResult validation = validator.validate(navaid);
        defects.insert(defects.end(), validation.defects.begin(), validation.defects.end());
        if (defects.empty()) {
            batch.records.push_back(std::move(navaid));
        } else {
            quarantine(batch, path, id, std::string(line), std::move(defects));
        }
    }
    return batch;
}

ParseBatch<Waypoint> parse_waypoint_file(const std::string& path, const Validator& validator) {
    if (!subscription::is_subscription_file(path)) {
        throw std::runtime_error("not a NASR subscription FIX file: " + path);
    }
    return subscription::parse_waypoints(path, validator);
}

ParseBatch<Airway> parse_airway_file(const std::string& path, const Validator& validator) {
    if (subscription::is_subscription_file(path)) {
        return subscription::parse_airways(path, validator);
    }
    ParseBatch<Airway> batch;
    const auto lines = read_lines(path);
    std::size_t index = 0;
    while (index < lines.size()) {
        const std::string_view line = strip_cr(lines[index]);
        const std::size_t line_number = index + 1;
        ++index;
        ++batch.lines_read;
        if (trim(line).empty()) {
            continue;
        }
        ++batch.records_attempted;
        const std::string record_type = trim(field(line, kAwyHeaderColumns[0]));
        if (record_type != "AWY") {
            std::vector<Defect> defects;
            const std::string id =
                record_id_or_line(trim(field(line, kAwyFixColumns[1])), line_number);
            defects.push_back(make_defect(id, "rec_type", "orphan_record",
                                          "expected AWY header, found '" + record_type + "'"));
            quarantine(batch, path, id, std::string(line), std::move(defects));
            continue;
        }

        std::vector<Defect> defects;
        Airway airway;
        airway.designator = trim(field(line, kAwyHeaderColumns[1]));
        const std::string id = record_id_or_line(airway.designator, line_number);
        check_width(defects, line, kAwyHeaderWidth, id, "AWY");
        const std::string type_text = trim(field(line, kAwyHeaderColumns[2]));
        const auto type = airway_type_from_string(type_text);
        if (!type) {
            defects.push_back(make_defect(id, "awy_type", "airway_type",
                                          "unknown airway type '" + type_text + "'"));
        } else {
            airway.type = *type;
        }
        std::string coerce_error;
        const auto fix_count = parse_integer(trim(field(line, kAwyHeaderColumns[3])), coerce_error);
        if (!fix_count) {
            defects.push_back(make_defect(id, "fix_count", "integer_parse", coerce_error));
        } else if (*fix_count <= 0 || *fix_count > 64) {
            defects.push_back(
                make_defect(id, "fix_count", "fix_count_range",
                            "fix count " + std::to_string(*fix_count) + " outside [1, 64]"));
        }
        airway.effective_date = trim(field(line, kAwyHeaderColumns[4]));

        std::string raw = std::string(line);
        std::size_t consumed = 0;
        const std::size_t expected = fix_count ? static_cast<std::size_t>(*fix_count) : 0;
        for (std::size_t seq = 1; seq <= expected && index < lines.size(); ++seq) {
            const std::string_view fix_line = strip_cr(lines[index]);
            if (trim(fix_line).empty()) {
                ++index;
                ++batch.lines_read;
                --seq;
                continue;
            }
            if (trim(field(fix_line, kAwyFixColumns[0])) != "FIX") {
                break;
            }
            ++index;
            ++batch.lines_read;
            ++consumed;
            raw += "\n";
            raw += std::string(fix_line);

            const std::string fix_designator = trim(field(fix_line, kAwyFixColumns[1]));
            std::vector<Defect> fix_defects;
            check_width(fix_defects, fix_line, kAwyFixWidth, id, "FIX");
            if (fix_designator != airway.designator) {
                defects.push_back(make_defect(id, "fix.designator", "fix_parent_mismatch",
                                              "FIX belongs to '" + fix_designator +
                                                  "', header is '" + airway.designator + "'"));
            }
            const auto seq_number =
                parse_integer(trim(field(fix_line, kAwyFixColumns[2])), coerce_error);
            if (!seq_number || *seq_number != static_cast<long long>(seq)) {
                defects.push_back(make_defect(id, "fix.seq", "fix_sequence",
                                              "expected sequence " + std::to_string(seq) +
                                                  ", found '" +
                                                  trim(field(fix_line, kAwyFixColumns[2])) + "'"));
            }
            Fix fix;
            fix.ident = trim(field(fix_line, kAwyFixColumns[3]));
            if (fix.ident.empty()) {
                defects.push_back(
                    make_defect(id, "fix.ident", "required_field", "fix identifier is blank"));
            }
            const auto lat = parse_dms(trim(field(fix_line, kAwyFixColumns[4])));
            if (!lat.value) {
                defects.push_back(make_defect(id, "fix.lat_dms", "dms_parse", lat.error));
            } else {
                fix.position.lat = *lat.value;
            }
            const auto lon = parse_dms(trim(field(fix_line, kAwyFixColumns[5])));
            if (!lon.value) {
                defects.push_back(make_defect(id, "fix.lon_dms", "dms_parse", lon.error));
            } else {
                fix.position.lon = *lon.value;
            }
            defects.insert(defects.end(), fix_defects.begin(), fix_defects.end());
            airway.sequence.push_back(std::move(fix));
        }

        if (expected == 0) {
            defects.push_back(make_defect(id, "fix_count", "fix_count_present",
                                          "airway header has no usable fix count"));
        } else if (consumed != expected) {
            defects.push_back(make_defect(id, "fix_count", "fix_count_mismatch",
                                          "header declares " + std::to_string(expected) +
                                              " fixes but " + std::to_string(consumed) +
                                              " were present"));
        }

        const ValidationResult validation = validator.validate(airway);
        defects.insert(defects.end(), validation.defects.begin(), validation.defects.end());
        if (defects.empty()) {
            batch.records.push_back(std::move(airway));
        } else {
            quarantine(batch, path, id, raw, std::move(defects));
        }
    }
    return batch;
}

}  // namespace aerodata
