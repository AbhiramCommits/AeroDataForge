#include "aerodata/publish.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <sstream>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "aerodata/json_io.hpp"
#include "aerodata/nasr_parser.hpp"
#include "aerodata/nasr_subscription.hpp"
#include "aerodata/sha256.hpp"
#include "aerodata/sqlite.hpp"
#include "aerodata/validation.hpp"
#include "aerodata/version.hpp"
#include "aerodata/wx_decoder.hpp"

namespace aerodata {
namespace {

using nlohmann::json;

std::string now_utc() {
    const std::time_t now = std::time(nullptr);
    std::tm utc{};
#if defined(_WIN32)
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &utc);
    return buffer;
}

std::string basename_of(const std::string& path) {
    return std::filesystem::path(path).filename().string();
}

RefDate reference_from_effective_date(const std::string& effective_date) {
    if (effective_date.size() != 10 || effective_date[4] != '-' || effective_date[7] != '-') {
        throw std::runtime_error("effective date must be YYYY-MM-DD: '" + effective_date + "'");
    }
    try {
        return RefDate{std::stoi(effective_date.substr(0, 4)),
                       std::stoi(effective_date.substr(5, 2)),
                       std::stoi(effective_date.substr(8, 2))};
    } catch (const std::exception&) {
        throw std::runtime_error("invalid effective date: '" + effective_date + "'");
    }
}

const char* kSchema = R"sql(
CREATE TABLE airports (
    id INTEGER PRIMARY KEY,
    faa_id TEXT NOT NULL,
    icao_id TEXT,
    name TEXT NOT NULL,
    lat REAL NOT NULL,
    lon REAL NOT NULL,
    elevation_ft INTEGER,
    ownership TEXT,
    ctaf_mhz REAL,
    runway_count INTEGER,
    facility_type TEXT,
    status TEXT
);
CREATE TABLE navaids (
    id INTEGER PRIMARY KEY,
    ident TEXT NOT NULL,
    type TEXT NOT NULL,
    lat REAL NOT NULL,
    lon REAL NOT NULL,
    frequency_khz INTEGER,
    magnetic_variation_deg REAL,
    name TEXT,
    city TEXT,
    channel TEXT,
    status TEXT
);
CREATE TABLE fixes (
    id INTEGER PRIMARY KEY,
    ident TEXT NOT NULL,
    state TEXT,
    icao_region TEXT,
    use TEXT,
    lat REAL NOT NULL,
    lon REAL NOT NULL
);
CREATE TABLE airways (
    id INTEGER PRIMARY KEY,
    designator TEXT NOT NULL,
    fix_count INTEGER NOT NULL,
    region TEXT
);
CREATE TABLE airway_fixes (
    id INTEGER PRIMARY KEY,
    airway_id INTEGER NOT NULL,
    seq INTEGER NOT NULL,
    ident TEXT NOT NULL,
    lat REAL NOT NULL,
    lon REAL NOT NULL
);
CREATE TABLE metars (
    id INTEGER PRIMARY KEY,
    station TEXT NOT NULL,
    observation_time TEXT NOT NULL,
    wind_dir_deg INTEGER,
    wind_kt INTEGER,
    gust_kt INTEGER,
    visibility_sm REAL,
    clouds_json TEXT NOT NULL,
    temp_c REAL,
    dewpoint_c REAL,
    altimeter_inhg REAL,
    flight_category TEXT NOT NULL,
    raw_text TEXT NOT NULL
);
CREATE TABLE tafs (
    id INTEGER PRIMARY KEY,
    station TEXT NOT NULL,
    valid_from TEXT NOT NULL,
    valid_to TEXT NOT NULL,
    periods_json TEXT NOT NULL,
    raw_text TEXT NOT NULL
);
CREATE TABLE quarantine (
    id INTEGER PRIMARY KEY,
    source TEXT NOT NULL,
    record_id TEXT NOT NULL,
    raw_text TEXT NOT NULL,
    defects_json TEXT NOT NULL
);
CREATE TABLE release_meta (
    key TEXT PRIMARY KEY,
    value TEXT NOT NULL
);
CREATE TABLE release_diff (
    id INTEGER PRIMARY KEY,
    from_cycle TEXT NOT NULL,
    to_cycle TEXT NOT NULL,
    generated_at TEXT NOT NULL,
    json TEXT NOT NULL
);
CREATE INDEX idx_airports_faa_id ON airports(faa_id);
CREATE INDEX idx_airports_icao_id ON airports(icao_id);
CREATE INDEX idx_navaids_ident ON navaids(ident);
CREATE INDEX idx_fixes_ident ON fixes(ident);
CREATE INDEX idx_airways_designator ON airways(designator);
CREATE INDEX idx_metars_station ON metars(station);
CREATE INDEX idx_tafs_station ON tafs(station);
CREATE VIRTUAL TABLE airports_rtree USING rtree(id, min_lat, max_lat, min_lon, max_lon);
CREATE VIRTUAL TABLE navaids_rtree USING rtree(id, min_lat, max_lat, min_lon, max_lon);
CREATE VIRTUAL TABLE fixes_rtree USING rtree(id, min_lat, max_lat, min_lon, max_lon);
)sql";

json defects_json(const std::vector<Defect>& defects) {
    json array = json::array();
    for (const auto& defect : defects) {
        array.push_back(to_json(defect));
    }
    return array;
}

json clouds_json(const std::vector<CloudLayer>& clouds) {
    json array = json::array();
    for (const auto& layer : clouds) {
        array.push_back(to_json(layer));
    }
    return array;
}

std::string quarantine_rate_string(std::size_t quarantined, std::size_t attempted) {
    if (attempted == 0) {
        return "0";
    }
    const double rate = static_cast<double>(quarantined) / static_cast<double>(attempted);
    std::ostringstream out;
    out.precision(12);
    out << rate;
    return out.str();
}

}  // namespace

PublishSummary publish_release(const PublishRequest& request) {
    if (request.cycle_id.empty() || request.effective_date.empty()) {
        throw std::runtime_error("publish requires --cycle-id and --effective-date");
    }
    const RefDate reference = reference_from_effective_date(request.effective_date);
    const Validator validator;

    // A subscription states its own effective date; refuse to file it under another cycle.
    for (const auto& path : {request.apt_path, request.nav_path, request.awy_path}) {
        const std::string stated = subscription::effective_date(path);
        if (!stated.empty() && stated != request.effective_date) {
            throw std::runtime_error(basename_of(path) + " is effective " + stated + ", not " +
                                     request.effective_date);
        }
    }

    const auto started = std::chrono::steady_clock::now();
    auto airports = parse_airport_file(request.apt_path, validator);
    auto navaids = parse_navaid_file(request.nav_path, validator);
    auto airways = parse_airway_file(request.awy_path, validator);
    auto fixes = request.fix_path.empty() ? ParseBatch<Waypoint>{}
                                          : parse_waypoint_file(request.fix_path, validator);
    auto metars = parse_metar_file(request.metar_path, reference, validator);
    auto tafs = parse_taf_file(request.taf_path, reference, validator);

    const auto parsed = std::chrono::steady_clock::now();

    std::vector<QuarantinedRecord> quarantine;
    auto append = [&quarantine](const std::vector<QuarantinedRecord>& source) {
        quarantine.insert(quarantine.end(), source.begin(), source.end());
    };
    append(airports.quarantine);
    append(navaids.quarantine);
    append(airways.quarantine);
    append(fixes.quarantine);
    append(metars.quarantine);
    append(tafs.quarantine);

    const std::size_t attempted = airports.records_attempted + navaids.records_attempted +
                                  airways.records_attempted + fixes.records_attempted +
                                  metars.records_attempted + tafs.records_attempted;
    const double rate =
        attempted == 0 ? 0.0
                       : static_cast<double>(quarantine.size()) / static_cast<double>(attempted);

    const std::string output_path = request.output_path;
    const std::filesystem::path target(output_path);
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path());
    }
    std::error_code ignored;
    std::filesystem::remove(output_path, ignored);
    std::filesystem::remove(output_path + "-wal", ignored);
    std::filesystem::remove(output_path + "-shm", ignored);

    json checksums;
    checksums[basename_of(request.apt_path)] = sha256_file(request.apt_path);
    checksums[basename_of(request.nav_path)] = sha256_file(request.nav_path);
    checksums[basename_of(request.awy_path)] = sha256_file(request.awy_path);
    if (!request.fix_path.empty()) {
        checksums[basename_of(request.fix_path)] = sha256_file(request.fix_path);
    }
    checksums[basename_of(request.metar_path)] = sha256_file(request.metar_path);
    checksums[basename_of(request.taf_path)] = sha256_file(request.taf_path);

    json counts = {{"airports", airports.records.size()}, {"navaids", navaids.records.size()},
                   {"airways", airways.records.size()},   {"metars", metars.records.size()},
                   {"tafs", tafs.records.size()},         {"quarantine", quarantine.size()}};
    if (!request.fix_path.empty()) {
        counts["fixes"] = fixes.records.size();
    }
    const std::string generated_at = now_utc();

    Sqlite database(output_path);
    database.set_pragmas();
    database.exec(kSchema);
    database.exec("BEGIN IMMEDIATE;");

    {
        Statement insert(database,
                         "INSERT INTO airports(id, faa_id, icao_id, name, lat, lon, elevation_ft, "
                         "ownership, ctaf_mhz, runway_count, facility_type, status) "
                         "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
        for (std::size_t i = 0; i < airports.records.size(); ++i) {
            const auto& airport = airports.records[i];
            insert.bind(1, static_cast<int>(i + 1));
            insert.bind(2, airport.faa_id);
            if (airport.icao_id) {
                insert.bind(3, *airport.icao_id);
            } else {
                insert.bind_null(3);
            }
            insert.bind(4, airport.name);
            insert.bind(5, airport.position.lat);
            insert.bind(6, airport.position.lon);
            insert.bind(7, airport.elevation_ft);
            insert.bind(8, airport.ownership);
            if (airport.ctaf_mhz) {
                insert.bind(9, *airport.ctaf_mhz);
            } else {
                insert.bind_null(9);
            }
            insert.bind(10, airport.runway_count);
            insert.bind(11, airport.facility_type);
            insert.bind(12, airport.status);
            insert.step();
            insert.reset();
        }
    }
    {
        Statement insert(database,
                         "INSERT INTO navaids(id, ident, type, lat, lon, frequency_khz, "
                         "magnetic_variation_deg, name, city, channel, status) "
                         "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
        for (std::size_t i = 0; i < navaids.records.size(); ++i) {
            const auto& navaid = navaids.records[i];
            insert.bind(1, static_cast<int>(i + 1));
            insert.bind(2, navaid.ident);
            insert.bind(3, to_string(navaid.type));
            insert.bind(4, navaid.position.lat);
            insert.bind(5, navaid.position.lon);
            insert.bind(6, navaid.frequency_khz);
            if (navaid.magnetic_variation_deg) {
                insert.bind(7, *navaid.magnetic_variation_deg);
            } else {
                insert.bind_null(7);
            }
            insert.bind(8, navaid.name);
            insert.bind(9, navaid.city);
            insert.bind(10, navaid.channel);
            insert.bind(11, navaid.status);
            insert.step();
            insert.reset();
        }
    }
    {
        Statement insert_airway(database,
                                "INSERT INTO airways(id, designator, fix_count, region) "
                                "VALUES (?, ?, ?, ?)");
        Statement insert_fix(database,
                             "INSERT INTO airway_fixes(id, airway_id, seq, ident, lat, lon) "
                             "VALUES (?, ?, ?, ?, ?, ?)");
        int fix_id = 1;
        for (std::size_t i = 0; i < airways.records.size(); ++i) {
            const auto& airway = airways.records[i];
            const int airway_id = static_cast<int>(i + 1);
            insert_airway.bind(1, airway_id);
            insert_airway.bind(2, airway.designator);
            insert_airway.bind(3, static_cast<int>(airway.sequence.size()));
            insert_airway.bind(4, airway.region);
            insert_airway.step();
            insert_airway.reset();
            for (std::size_t seq = 0; seq < airway.sequence.size(); ++seq) {
                const auto& fix = airway.sequence[seq];
                insert_fix.bind(1, fix_id++);
                insert_fix.bind(2, airway_id);
                insert_fix.bind(3, static_cast<int>(seq + 1));
                insert_fix.bind(4, fix.ident);
                insert_fix.bind(5, fix.position.lat);
                insert_fix.bind(6, fix.position.lon);
                insert_fix.step();
                insert_fix.reset();
            }
        }
    }
    {
        Statement insert(database,
                         "INSERT INTO fixes(id, ident, state, icao_region, use, lat, lon) "
                         "VALUES (?, ?, ?, ?, ?, ?, ?)");
        for (std::size_t i = 0; i < fixes.records.size(); ++i) {
            const auto& fix = fixes.records[i];
            insert.bind(1, static_cast<int>(i + 1));
            insert.bind(2, fix.ident);
            insert.bind(3, fix.state);
            insert.bind(4, fix.icao_region);
            insert.bind(5, fix.use);
            insert.bind(6, fix.position.lat);
            insert.bind(7, fix.position.lon);
            insert.step();
            insert.reset();
        }
    }
    {
        Statement insert(database,
                         "INSERT INTO metars(id, station, observation_time, wind_dir_deg, wind_kt, "
                         "gust_kt, visibility_sm, clouds_json, temp_c, dewpoint_c, altimeter_inhg, "
                         "flight_category, raw_text) "
                         "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
        for (std::size_t i = 0; i < metars.records.size(); ++i) {
            const auto& metar = metars.records[i];
            insert.bind(1, static_cast<int>(i + 1));
            insert.bind(2, metar.station);
            insert.bind(3, metar.observation_time);
            if (metar.wind_dir_deg) {
                insert.bind(4, *metar.wind_dir_deg);
            } else {
                insert.bind_null(4);
            }
            if (metar.wind_kt) {
                insert.bind(5, *metar.wind_kt);
            } else {
                insert.bind_null(5);
            }
            if (metar.gust_kt) {
                insert.bind(6, *metar.gust_kt);
            } else {
                insert.bind_null(6);
            }
            if (metar.visibility_sm) {
                insert.bind(7, *metar.visibility_sm);
            } else {
                insert.bind_null(7);
            }
            insert.bind(8, clouds_json(metar.clouds).dump());
            if (metar.temp_c) {
                insert.bind(9, *metar.temp_c);
            } else {
                insert.bind_null(9);
            }
            if (metar.dewpoint_c) {
                insert.bind(10, *metar.dewpoint_c);
            } else {
                insert.bind_null(10);
            }
            if (metar.altimeter_inhg) {
                insert.bind(11, *metar.altimeter_inhg);
            } else {
                insert.bind_null(11);
            }
            insert.bind(12, to_string(metar.flight_category));
            insert.bind(13, metar.raw_text);
            insert.step();
            insert.reset();
        }
    }
    {
        Statement insert(database,
                         "INSERT INTO tafs(id, station, valid_from, valid_to, periods_json, "
                         "raw_text) VALUES (?, ?, ?, ?, ?, ?)");
        for (std::size_t i = 0; i < tafs.records.size(); ++i) {
            const auto& taf = tafs.records[i];
            json periods = json::array();
            for (const auto& period : taf.periods) {
                periods.push_back(to_json(period));
            }
            insert.bind(1, static_cast<int>(i + 1));
            insert.bind(2, taf.station);
            insert.bind(3, taf.valid_from);
            insert.bind(4, taf.valid_to);
            insert.bind(5, periods.dump());
            insert.bind(6, taf.raw_text);
            insert.step();
            insert.reset();
        }
    }
    {
        Statement insert(database,
                         "INSERT INTO quarantine(id, source, record_id, raw_text, defects_json) "
                         "VALUES (?, ?, ?, ?, ?)");
        for (std::size_t i = 0; i < quarantine.size(); ++i) {
            const auto& record = quarantine[i];
            insert.bind(1, static_cast<int>(i + 1));
            insert.bind(2, record.source);
            insert.bind(3, record.record_id);
            insert.bind(4, record.raw_text);
            insert.bind(5, defects_json(record.defects).dump());
            insert.step();
            insert.reset();
        }
    }
    {
        Statement insert(database, "INSERT INTO release_meta(key, value) VALUES (?, ?)");
        const auto put = [&insert](const std::string& key, const std::string& value) {
            insert.bind(1, key);
            insert.bind(2, value);
            insert.step();
            insert.reset();
        };
        put("schema_version", kSchemaVersion);
        put("cycle_id", request.cycle_id);
        put("effective_date", request.effective_date);
        put("generated_at", generated_at);
        put("source_checksums", checksums.dump());
        put("counts", counts.dump());
        put("records_attempted", std::to_string(attempted));
        put("quarantine_count", std::to_string(quarantine.size()));
        put("quarantine_rate", quarantine_rate_string(quarantine.size(), attempted));
        put("prior_cycle", request.prior_cycle);
    }

    // Closed airports and decommissioned navaids stay in their tables but out of the
    // spatial indexes, so nearest and bounding-box queries never return them.
    database.exec(
        "INSERT INTO airports_rtree(id, min_lat, max_lat, min_lon, max_lon) "
        "SELECT id, lat, lat, lon, lon FROM airports WHERE status NOT IN ('CI', 'CP');");
    database.exec(
        "INSERT INTO navaids_rtree(id, min_lat, max_lat, min_lon, max_lon) "
        "SELECT id, lat, lat, lon, lon FROM navaids WHERE status <> 'DECOMMISSIONED';");
    database.exec(
        "INSERT INTO fixes_rtree(id, min_lat, max_lat, min_lon, max_lon) "
        "SELECT id, lat, lat, lon, lon FROM fixes;");
    database.exec("COMMIT;");

    {
        Statement check(database, "PRAGMA integrity_check;");
        if (!check.step() || check.column_text(0) != "ok") {
            throw std::runtime_error("release database failed PRAGMA integrity_check");
        }
    }

    PublishSummary summary;
    summary.cycle_id = request.cycle_id;
    summary.output_path = output_path;
    summary.generated_at = generated_at;
    summary.airports = airports.records.size();
    summary.navaids = navaids.records.size();
    summary.airways = airways.records.size();
    summary.fixes = fixes.records.size();
    for (const auto& airway : airways.records) {
        summary.airway_points += airway.sequence.size();
    }
    summary.airway_points_without_position = airways.points_without_position;
    summary.metars = metars.records.size();
    summary.tafs = tafs.records.size();
    summary.quarantine = quarantine.size();
    summary.records_attempted = attempted;
    summary.quarantine_rate = rate;
    const auto milliseconds = [](auto from, auto to) {
        return std::chrono::duration<double, std::milli>(to - from).count();
    };
    summary.parse_ms = milliseconds(started, parsed);
    summary.write_ms = milliseconds(parsed, std::chrono::steady_clock::now());
    return summary;
}

}  // namespace aerodata
