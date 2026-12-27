#include "aerodata/nasr_subscription.hpp"

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <stdexcept>
#include <utility>

namespace aerodata::subscription {
namespace {

using Defects = std::vector<Defect>;

std::string text_of(std::string_view line, const ColumnSpec& column) {
    return trim(field(line, column));
}

void add(Defects& defects, const std::string& id, const std::string& name, const std::string& rule,
         const std::string& detail) {
    defects.push_back(Defect{id, name, rule, Severity::Error, detail});
}

std::optional<double> to_number(const std::string& text) {
    if (text.empty()) {
        return std::nullopt;
    }
    errno = 0;
    char* end = nullptr;
    const double value = std::strtod(text.c_str(), &end);
    if (errno != 0 || *end != '\0') {
        return std::nullopt;
    }
    return value;
}

/** Total arc-seconds with a trailing hemisphere letter, e.g. "146303.7410N". */
std::optional<double> parse_total_seconds(const std::string& text) {
    if (text.size() < 2) {
        return std::nullopt;
    }
    const char hemisphere = text.back();
    const auto seconds = to_number(text.substr(0, text.size() - 1));
    if (!seconds ||
        (hemisphere != 'N' && hemisphere != 'S' && hemisphere != 'E' && hemisphere != 'W')) {
        return std::nullopt;
    }
    const double degrees = *seconds / 3600.0;
    return hemisphere == 'S' || hemisphere == 'W' ? -degrees : degrees;
}

void read_coordinate(Defects& defects, const std::string& id, std::string_view line,
                     const ColumnSpec& column, double& target) {
    const auto parsed = parse_dms(field(line, column));
    if (!parsed.value) {
        add(defects, id, column.name, "dms_parse", parsed.error);
        return;
    }
    target = *parsed.value;
}

/** NASR states each coordinate twice; both forms must agree to 0.05 arc-seconds. */
void cross_check(Defects& defects, const std::string& id, std::string_view line,
                 const ColumnSpec& column, double degrees) {
    const std::string text = text_of(line, column);
    const auto seconds = parse_total_seconds(text);
    if (!seconds) {
        add(defects, id, column.name, "seconds_parse", "not a seconds coordinate: '" + text + "'");
    } else if (std::fabs(*seconds - degrees) * 3600.0 > 0.05) {
        add(defects, id, column.name, "coordinate_forms_disagree",
            "seconds form '" + text + "' is " +
                std::to_string(std::fabs(*seconds - degrees) * 3600.0) +
                " arc-seconds from the DMS form");
    }
}

void check_width(Defects& defects, const std::string& id, std::string_view line,
                 std::size_t width) {
    if (line.size() != width) {
        add(defects, id, "record", "fixed_width_length",
            "record is " + std::to_string(line.size()) + " chars, expected " +
                std::to_string(width));
    }
}

/** MM/DD/YYYY to YYYY-MM-DD; anything else is returned unchanged. */
std::string iso_date(const std::string& text) {
    if (text.size() != 10 || text[2] != '/' || text[5] != '/') {
        return text;
    }
    return text.substr(6, 4) + "-" + text.substr(0, 2) + "-" + text.substr(3, 2);
}

std::string ownership_name(const std::string& code) {
    static const std::map<std::string, std::string> names{
        {"PU", "PUBLIC"}, {"PR", "PRIVATE"}, {"MA", "AIR FORCE"},
        {"MN", "NAVY"},   {"MR", "ARMY"},    {"CG", "COAST GUARD"},
    };
    const auto it = names.find(code);
    return it == names.end() ? code : it->second;
}

/** Runway records also describe helipads, whose identifiers start with H. */
bool is_helipad(const std::string& ident) {
    return !ident.empty() && ident.front() == 'H';
}

/** Read a file line by line; the subscription is too large to hold comfortably. */
template <typename Callback>
std::size_t for_each_line(const std::string& path, Callback callback) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("cannot open source file: " + path);
    }
    std::size_t count = 0;
    std::string line;
    while (std::getline(input, line)) {
        ++count;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        callback(line);
    }
    if (!input.eof()) {
        throw std::runtime_error("error while reading source file: " + path);
    }
    return count;
}

std::string first_line(const std::string& path) {
    std::ifstream input(path);
    std::string line;
    std::getline(input, line);
    return line;
}

template <typename Record>
void finish(ParseBatch<Record>& batch, const std::string& path, const std::string& id,
            const std::string& raw, Record record, Defects defects, const Validator& validator) {
    const ValidationResult result = validator.validate(record);
    defects.insert(defects.end(), result.defects.begin(), result.defects.end());
    if (defects.empty()) {
        batch.records.push_back(std::move(record));
    } else {
        batch.quarantine.push_back(QuarantinedRecord{path, id, raw, std::move(defects)});
    }
}

}  // namespace

bool is_subscription_file(const std::string& path) {
    const std::string line = first_line(path);
    const std::string type = line.substr(0, 4);
    return type == "NAV1" || type == "FIX1" || type == "AWY1" ||
           (type.substr(0, 3) == "APT" && line.size() >= kAptWidth);
}

std::string effective_date(const std::string& path) {
    const std::string line = first_line(path);
    const std::string type = line.substr(0, 4);
    if (type == "NAV1") {
        return iso_date(text_of(line, kNavEffective));
    }
    if (type == "AWY1") {
        return iso_date(text_of(line, kAwyEffective));
    }
    if (type.substr(0, 3) == "APT" && line.size() >= kAptWidth) {
        return iso_date(text_of(line, kAptEffective));
    }
    return "";
}

ParseBatch<Airport> parse_airports(const std::string& path, const Validator& validator) {
    ParseBatch<Airport> batch;
    // The runway count needs the RWY records that follow each APT record, so an
    // airport is only finished when the next one starts.
    struct Pending {
        std::string site;
        std::string id;
        std::string raw;
        Airport airport;
        Defects defects;
    };
    std::unique_ptr<Pending> pending;
    const auto flush = [&] {
        if (pending) {
            finish(batch, path, pending->id, pending->raw, std::move(pending->airport),
                   std::move(pending->defects), validator);
            pending.reset();
        }
    };

    batch.lines_read = for_each_line(path, [&](const std::string& line) {
        const std::string type = line.substr(0, 3);
        if (type == "RWY") {
            if (pending && text_of(line, kRwySite) == pending->site &&
                !is_helipad(text_of(line, kRwyIdent))) {
                ++pending->airport.runway_count;
            }
            return;
        }
        if (type != "APT") {
            return;  // ATT, RMK and ARS records are not modelled
        }
        flush();
        ++batch.records_attempted;
        Pending next;
        next.site = text_of(line, kAptSite);
        next.raw = line;
        Airport& airport = next.airport;
        airport.faa_id = text_of(line, kAptFaaId);
        next.id = airport.faa_id.empty() ? next.site : airport.faa_id;
        check_width(next.defects, next.id, line, kAptWidth);
        const std::string icao = text_of(line, kAptIcaoId);
        if (!icao.empty()) {
            airport.icao_id = icao;
        }
        airport.name = text_of(line, kAptName);
        airport.facility_type = text_of(line, kAptFacilityType);
        airport.status = text_of(line, kAptStatus);
        airport.ownership = ownership_name(text_of(line, kAptOwnership));
        airport.effective_date = iso_date(text_of(line, kAptEffective));
        read_coordinate(next.defects, next.id, line, kAptLat, airport.position.lat);
        read_coordinate(next.defects, next.id, line, kAptLon, airport.position.lon);
        cross_check(next.defects, next.id, line, kAptLatSeconds, airport.position.lat);
        cross_check(next.defects, next.id, line, kAptLonSeconds, airport.position.lon);
        const std::string elevation_text = text_of(line, kAptElevation);
        if (const auto elevation = to_number(elevation_text)) {
            airport.elevation_ft = static_cast<int>(std::lround(*elevation));
        } else {
            add(next.defects, next.id, "elev_ft", "decimal_parse",
                "not a decimal number: '" + elevation_text + "'");
        }
        const std::string ctaf_text = text_of(line, kAptCtaf);
        if (!ctaf_text.empty()) {
            if (const auto ctaf = to_number(ctaf_text)) {
                airport.ctaf_mhz = *ctaf;
            } else {
                add(next.defects, next.id, "ctaf_mhz", "decimal_parse",
                    "not a decimal number: '" + ctaf_text + "'");
            }
        }
        pending = std::make_unique<Pending>(std::move(next));
    });
    flush();
    return batch;
}

ParseBatch<Navaid> parse_navaids(const std::string& path, const Validator& validator) {
    ParseBatch<Navaid> batch;
    batch.lines_read = for_each_line(path, [&](const std::string& line) {
        if (line.substr(0, 4) != "NAV1") {
            return;
        }
        ++batch.records_attempted;
        Defects defects;
        Navaid navaid;
        navaid.ident = text_of(line, kNavIdent);
        const std::string type_text = text_of(line, kNavType);
        const std::string id = navaid.ident + " " + type_text;
        check_width(defects, id, line, kNavWidth);
        if (const auto type = navaid_type_from_string(type_text)) {
            navaid.type = *type;
        } else {
            add(defects, id, "nav_type", "navaid_type", "unknown navaid type '" + type_text + "'");
        }
        navaid.name = text_of(line, kNavName);
        navaid.city = text_of(line, kNavCity);
        navaid.state = text_of(line, kNavState);
        navaid.status = text_of(line, kNavStatus);
        navaid.channel = text_of(line, kNavChannel);
        read_coordinate(defects, id, line, kNavLat, navaid.position.lat);
        read_coordinate(defects, id, line, kNavLon, navaid.position.lon);
        cross_check(defects, id, line, kNavLatSeconds, navaid.position.lat);
        cross_check(defects, id, line, kNavLonSeconds, navaid.position.lon);

        const std::string frequency_text = text_of(line, kNavFrequency);
        if (!frequency_text.empty()) {
            // Beacons are listed in kHz, everything else in MHz.
            const bool kilohertz = navaid.type == NavaidType::NDB ||
                                   navaid.type == NavaidType::NDB_DME ||
                                   navaid.type == NavaidType::MARINE_NDB;
            if (const auto frequency = to_number(frequency_text)) {
                navaid.frequency_khz =
                    static_cast<int>(std::lround(*frequency * (kilohertz ? 1.0 : 1000.0)));
            } else {
                add(defects, id, "frequency", "decimal_parse",
                    "not a decimal number: '" + frequency_text + "'");
            }
        } else if (navaid.type == NavaidType::FAN_MARKER) {
            navaid.frequency_khz = 75000;  // every marker beacon transmits on 75 MHz
        }
        const std::string variation_text = text_of(line, kNavMagVar);
        if (!variation_text.empty()) {
            const char hemisphere = variation_text.back();
            const auto degrees = to_number(variation_text.substr(0, variation_text.size() - 1));
            if (degrees && (hemisphere == 'E' || hemisphere == 'W')) {
                navaid.magnetic_variation_deg = hemisphere == 'W' ? -*degrees : *degrees;
            } else {
                add(defects, id, "mag_var", "magnetic_variation_parse",
                    "not a magnetic variation: '" + variation_text + "'");
            }
        }
        finish(batch, path, id, line, std::move(navaid), std::move(defects), validator);
    });
    return batch;
}

ParseBatch<Waypoint> parse_waypoints(const std::string& path, const Validator& validator) {
    ParseBatch<Waypoint> batch;
    batch.lines_read = for_each_line(path, [&](const std::string& line) {
        if (line.substr(0, 4) != "FIX1") {
            return;
        }
        ++batch.records_attempted;
        Defects defects;
        Waypoint waypoint;
        waypoint.ident = text_of(line, kFixIdent);
        waypoint.state = text_of(line, kFixState);
        waypoint.icao_region = text_of(line, kFixRegion);
        waypoint.use = text_of(line, kFixUse);
        check_width(defects, waypoint.ident, line, kFixWidth);
        read_coordinate(defects, waypoint.ident, line, kFixLat, waypoint.position.lat);
        read_coordinate(defects, waypoint.ident, line, kFixLon, waypoint.position.lon);
        const std::string id = waypoint.ident;
        finish(batch, path, id, line, std::move(waypoint), std::move(defects), validator);
    });
    return batch;
}

ParseBatch<Airway> parse_airways(const std::string& path, const Validator& validator) {
    ParseBatch<Airway> batch;
    struct Pending {
        std::string id;
        std::string raw;
        Airway airway;
        Defects defects;
        long previous_sequence = 0;
    };
    std::unique_ptr<Pending> pending;
    std::string effective;
    const auto flush = [&] {
        if (pending) {
            finish(batch, path, pending->id, pending->raw, std::move(pending->airway),
                   std::move(pending->defects), validator);
            pending.reset();
        }
    };

    batch.lines_read = for_each_line(path, [&](const std::string& line) {
        const std::string type = line.substr(0, 4);
        if (type == "AWY1") {
            effective = iso_date(text_of(line, kAwyEffective));
            return;
        }
        if (type != "AWY2") {
            return;
        }
        const std::string designator = text_of(line, kAwyDesignator);
        const std::string region = text_of(line, kAwyRegion);
        if (!pending || pending->airway.designator != designator ||
            pending->airway.region != region) {
            flush();
            ++batch.records_attempted;
            pending = std::make_unique<Pending>();
            pending->airway.designator = designator;
            pending->airway.region = region;
            pending->airway.effective_date = effective;
            pending->id = pending->airway.record_id();
            const std::string letters =
                designator.substr(0, designator.find_first_of("0123456789"));
            if (const auto awy_type = airway_type_from_prefix(letters)) {
                pending->airway.type = *awy_type;
            } else {
                add(pending->defects, pending->id, "designator", "airway_type",
                    "unknown airway prefix '" + letters + "'");
            }
        }
        Pending& current = *pending;
        current.raw += current.raw.empty() ? line : "\n" + line;
        check_width(current.defects, current.id, line, kAwyWidth);
        const std::string sequence_text = text_of(line, kAwySequence);
        const auto sequence = to_number(sequence_text);
        if (!sequence || static_cast<long>(*sequence) <= current.previous_sequence) {
            add(current.defects, current.id, "seq", "fix_sequence",
                "sequence '" + sequence_text + "' does not follow " +
                    std::to_string(current.previous_sequence));
        } else {
            current.previous_sequence = static_cast<long>(*sequence);
        }
        // Border crossings carry a name but no point type and no coordinates.
        if (text_of(line, kAwyPointType).empty() && text_of(line, kAwyLat).empty() &&
            text_of(line, kAwyLon).empty()) {
            ++batch.points_without_position;
            return;
        }
        Fix fix;
        fix.ident = text_of(line, kAwyNavaidIdent);
        if (fix.ident.empty()) {
            fix.ident = text_of(line, kAwyPointName);
        }
        read_coordinate(current.defects, current.id, line, kAwyLat, fix.position.lat);
        read_coordinate(current.defects, current.id, line, kAwyLon, fix.position.lon);
        current.airway.sequence.push_back(std::move(fix));
    });
    flush();
    return batch;
}

}  // namespace aerodata::subscription
