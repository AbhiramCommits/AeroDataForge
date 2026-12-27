#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "aerodata/airspace.hpp"
#include "aerodata/bench.hpp"
#include "aerodata/geo.hpp"
#include "aerodata/json_io.hpp"
#include "aerodata/nasr_parser.hpp"
#include "aerodata/publish.hpp"
#include "aerodata/spatial_index.hpp"
#include "aerodata/sqlite.hpp"
#include "aerodata/version.hpp"
#include "aerodata/wx_decoder.hpp"

namespace {

struct Arguments {
    std::vector<std::string> positional;
    std::map<std::string, std::string> options;
    std::set<std::string> flags;
};

void print_help(std::ostream& out) {
    out << "aerodata " << aerodata::version() << " - aeronautical data forge\n\n"
        << "Usage: aerodata <command> [options]\n\n"
        << "Commands:\n"
        << "  parse-nasr    Parse a NASR fixed-width source file (apt, nav, awy, fix)\n"
        << "  parse-wx      Decode METAR/TAF text products\n"
        << "  publish       Build a versioned SQLite release database\n"
        << "  query         Spatial queries against airports and airspaces\n"
        << "  version       Print the AeroDataForge version\n"
        << "  help          Print this help\n\n"
        << "Run 'aerodata <command> --help' for command-specific options.\n";
}

void print_parse_nasr_help(std::ostream& out) {
    out << "Usage: aerodata parse-nasr <file> [options]\n\n"
        << "Options:\n"
        << "  --type apt|nav|awy|fix  Record type (default: auto-detect from content)\n"
        << "  --out <file>         Write JSON to a file instead of stdout\n"
        << "  --quarantine <file>  Quarantine JSONL path (default: out/quarantine.jsonl)\n";
}

void print_query_help(std::ostream& out) {
    out << "Usage: aerodata query <nearest|radius|airspace|bench> [options]\n\n"
        << "  nearest   --lat <deg> --lon <deg> --k <n> [--method rtree|geohash|linear]\n"
        << "            [--apt <nasr_apt.txt>]\n"
        << "  radius    --lat <deg> --lon <deg> --radius <nm> [--method ...] [--apt ...]\n"
        << "  airspace  --lat <deg> --lon <deg> [--airspaces <airspaces.geojson>]\n"
        << "  bench     [--points 25000] [--queries 10000] [--k 5] [--seed 20261117]\n"
        << "            [--json <file>]\n"
        << "            [--db <aerodata.db>]  use the airports, navaids and fixes of a release\n";
}

void print_parse_wx_help(std::ostream& out) {
    out << "Usage: aerodata parse-wx <file>... [options]\n\n"
        << "Options:\n"
        << "  --type auto|metar|taf  Product type (default: auto per file)\n"
        << "  --effective-date <YYYY-MM-DD>  Reference date for DDHHMMZ expansion\n"
        << "  --out <file>           Write JSON to a file instead of stdout\n"
        << "  --quarantine <file>    Quarantine JSONL path (default: out/quarantine.jsonl)\n";
}

std::optional<Arguments> parse_arguments(const std::vector<std::string>& argv, std::string& error) {
    Arguments arguments;
    for (std::size_t i = 0; i < argv.size(); ++i) {
        const std::string& token = argv[i];
        if (token.rfind("--", 0) != 0) {
            arguments.positional.push_back(token);
            continue;
        }
        const std::size_t equals = token.find('=');
        if (equals != std::string::npos) {
            arguments.options[token.substr(2, equals - 2)] = token.substr(equals + 1);
            continue;
        }
        const std::string key = token.substr(2);
        if (key == "help" || key == "allow-removals" || key == "verbose") {
            arguments.flags.insert(key);
            continue;
        }
        if (i + 1 >= argv.size()) {
            error = "option --" + key + " requires a value";
            return std::nullopt;
        }
        arguments.options[key] = argv[++i];
    }
    return arguments;
}

bool has_flag(const Arguments& arguments, const std::string& name) {
    return arguments.flags.count(name) > 0;
}

std::optional<std::string> option(const Arguments& arguments, const std::string& name) {
    const auto it = arguments.options.find(name);
    if (it == arguments.options.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<aerodata::RefDate> parse_iso_date(const std::string& text) {
    if (text.size() != 10 || text[4] != '-' || text[7] != '-') {
        return std::nullopt;
    }
    try {
        return aerodata::RefDate{std::stoi(text.substr(0, 4)), std::stoi(text.substr(5, 2)),
                                 std::stoi(text.substr(8, 2))};
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

std::string detect_nasr_type(const std::string& path) {
    std::ifstream input(path);
    std::string line;
    while (std::getline(input, line)) {
        if (line.size() >= 3) {
            const std::string prefix = line.substr(0, 3);
            if (prefix == "APT") {
                return "apt";
            }
            if (prefix == "NAV") {
                return "nav";
            }
            if (line.substr(0, 4) == "FIX1") {
                return "fix";
            }
            if (prefix == "AWY" || prefix == "FIX") {
                return "awy";
            }
        }
    }
    return "";
}

std::vector<aerodata::QuarantinedRecord> combine_quarantine(
    const std::vector<aerodata::QuarantinedRecord>& first,
    const std::vector<aerodata::QuarantinedRecord>& second) {
    std::vector<aerodata::QuarantinedRecord> result = first;
    result.insert(result.end(), second.begin(), second.end());
    return result;
}

int run_parse_nasr(const std::vector<std::string>& argv) {
    std::string error;
    const auto parsed = parse_arguments(argv, error);
    if (!parsed) {
        std::cerr << "aerodata parse-nasr: " << error << "\n";
        return 2;
    }
    const Arguments& arguments = *parsed;
    if (has_flag(arguments, "help")) {
        print_parse_nasr_help(std::cout);
        return 0;
    }
    if (arguments.positional.size() != 1) {
        std::cerr << "aerodata parse-nasr: expected exactly one source file\n";
        print_parse_nasr_help(std::cerr);
        return 2;
    }
    const std::string path = arguments.positional.front();
    std::string type = option(arguments, "type").value_or("auto");
    if (type == "auto") {
        type = detect_nasr_type(path);
    }
    if (type != "apt" && type != "nav" && type != "awy" && type != "fix") {
        std::cerr << "aerodata parse-nasr: cannot determine record type; "
                     "pass --type apt|nav|awy|fix\n";
        return 2;
    }

    const aerodata::Validator validator;
    nlohmann::json document;
    document["type"] = type;
    document["source"] = path;
    std::size_t lines = 0;
    std::size_t attempted = 0;
    std::size_t parsed_count = 0;
    std::vector<aerodata::QuarantinedRecord> quarantine;
    std::size_t fixes = 0;

    try {
        if (type == "apt") {
            auto batch = aerodata::parse_airport_file(path, validator);
            lines = batch.lines_read;
            attempted = batch.records_attempted;
            parsed_count = batch.records.size();
            quarantine = batch.quarantine;
            document["records"] = nlohmann::json::array();
            for (const auto& record : batch.records) {
                document["records"].push_back(aerodata::to_json(record));
            }
        } else if (type == "nav") {
            auto batch = aerodata::parse_navaid_file(path, validator);
            lines = batch.lines_read;
            attempted = batch.records_attempted;
            parsed_count = batch.records.size();
            quarantine = batch.quarantine;
            document["records"] = nlohmann::json::array();
            for (const auto& record : batch.records) {
                document["records"].push_back(aerodata::to_json(record));
            }
        } else if (type == "fix") {
            auto batch = aerodata::parse_waypoint_file(path, validator);
            lines = batch.lines_read;
            attempted = batch.records_attempted;
            parsed_count = batch.records.size();
            quarantine = batch.quarantine;
            document["records"] = nlohmann::json::array();
            for (const auto& record : batch.records) {
                document["records"].push_back(aerodata::to_json(record));
            }
        } else {
            auto batch = aerodata::parse_airway_file(path, validator);
            lines = batch.lines_read;
            attempted = batch.records_attempted;
            parsed_count = batch.records.size();
            quarantine = batch.quarantine;
            document["records"] = nlohmann::json::array();
            for (const auto& record : batch.records) {
                fixes += record.sequence.size();
                document["records"].push_back(aerodata::to_json(record));
            }
        }
    } catch (const std::exception& exception) {
        std::cerr << "aerodata parse-nasr: " << exception.what() << "\n";
        return 1;
    }

    document["counts"] = {{"lines", lines},
                          {"records_attempted", attempted},
                          {"parsed", parsed_count},
                          {"quarantined", quarantine.size()},
                          {"fixes", fixes}};
    try {
        const std::string quarantine_path =
            option(arguments, "quarantine").value_or("out/quarantine.jsonl");
        aerodata::write_jsonl(quarantine_path, quarantine);
        if (const auto out = option(arguments, "out")) {
            aerodata::write_json_file(*out, document);
        } else {
            std::cout << document.dump(2) << '\n';
        }
    } catch (const std::exception& exception) {
        std::cerr << "aerodata parse-nasr: " << exception.what() << "\n";
        return 1;
    }

    std::cerr << "parse-nasr: source=" << path << " type=" << type << " lines=" << lines
              << " records=" << attempted << " parsed=" << parsed_count
              << " quarantined=" << quarantine.size() << " fixes=" << fixes << "\n";
    return 0;
}

int run_parse_wx(const std::vector<std::string>& argv) {
    std::string error;
    const auto parsed = parse_arguments(argv, error);
    if (!parsed) {
        std::cerr << "aerodata parse-wx: " << error << "\n";
        return 2;
    }
    const Arguments& arguments = *parsed;
    if (has_flag(arguments, "help")) {
        print_parse_wx_help(std::cout);
        return 0;
    }
    if (arguments.positional.empty()) {
        std::cerr << "aerodata parse-wx: expected at least one source file\n";
        print_parse_wx_help(std::cerr);
        return 2;
    }
    aerodata::RefDate reference = aerodata::today_utc();
    if (const auto date_text = option(arguments, "effective-date")) {
        const auto date = parse_iso_date(*date_text);
        if (!date) {
            std::cerr << "aerodata parse-wx: invalid --effective-date '" << *date_text
                      << "' (expected YYYY-MM-DD)\n";
            return 2;
        }
        reference = *date;
    }
    std::string type = option(arguments, "type").value_or("auto");
    if (type != "auto" && type != "metar" && type != "taf") {
        std::cerr << "aerodata parse-wx: --type must be auto, metar or taf\n";
        return 2;
    }

    const aerodata::Validator validator;
    nlohmann::json metars = nlohmann::json::array();
    nlohmann::json tafs = nlohmann::json::array();
    std::vector<aerodata::QuarantinedRecord> quarantine;
    std::size_t lines = 0;
    std::size_t attempted = 0;
    std::size_t metar_count = 0;
    std::size_t taf_count = 0;

    try {
        for (const auto& path : arguments.positional) {
            std::string file_type = type;
            if (file_type == "auto") {
                std::ifstream input(path);
                if (!input) {
                    throw std::runtime_error("cannot open source file: " + path);
                }
                std::string line;
                file_type = "metar";
                while (std::getline(input, line)) {
                    if (line.find_first_not_of(" \t\r") == std::string::npos) {
                        continue;
                    }
                    file_type = aerodata::looks_like_taf(line) ? "taf" : "metar";
                    break;
                }
            }
            if (file_type == "taf") {
                auto batch = aerodata::parse_taf_file(path, reference, validator);
                lines += batch.lines_read;
                attempted += batch.records_attempted;
                taf_count += batch.records.size();
                quarantine = combine_quarantine(quarantine, batch.quarantine);
                for (const auto& record : batch.records) {
                    tafs.push_back(aerodata::to_json(record));
                }
            } else {
                auto batch = aerodata::parse_metar_file(path, reference, validator);
                lines += batch.lines_read;
                attempted += batch.records_attempted;
                metar_count += batch.records.size();
                quarantine = combine_quarantine(quarantine, batch.quarantine);
                for (const auto& record : batch.records) {
                    metars.push_back(aerodata::to_json(record));
                }
            }
        }
    } catch (const std::exception& exception) {
        std::cerr << "aerodata parse-wx: " << exception.what() << "\n";
        return 1;
    }

    nlohmann::json document;
    document["metars"] = metars;
    document["tafs"] = tafs;
    document["counts"] = {{"lines", lines},
                          {"records_attempted", attempted},
                          {"metars", metar_count},
                          {"tafs", taf_count},
                          {"parsed", metar_count + taf_count},
                          {"quarantined", quarantine.size()}};
    try {
        const std::string quarantine_path =
            option(arguments, "quarantine").value_or("out/quarantine.jsonl");
        aerodata::write_jsonl(quarantine_path, quarantine);
        if (const auto out = option(arguments, "out")) {
            aerodata::write_json_file(*out, document);
        } else {
            std::cout << document.dump(2) << '\n';
        }
    } catch (const std::exception& exception) {
        std::cerr << "aerodata parse-wx: " << exception.what() << "\n";
        return 1;
    }

    std::cerr << "parse-wx: files=" << arguments.positional.size() << " lines=" << lines
              << " records=" << attempted << " metars=" << metar_count << " tafs=" << taf_count
              << " parsed=" << metar_count + taf_count << " quarantined=" << quarantine.size()
              << "\n";
    return 0;
}

std::optional<double> parse_double_option(const Arguments& arguments, const std::string& name,
                                          std::string& error) {
    const auto text = option(arguments, name);
    if (!text) {
        error = "missing --" + name;
        return std::nullopt;
    }
    try {
        std::size_t consumed = 0;
        const double value = std::stod(*text, &consumed);
        if (consumed != text->size()) {
            error = "--" + name + " is not a number: '" + *text + "'";
            return std::nullopt;
        }
        return value;
    } catch (const std::exception&) {
        error = "--" + name + " is not a number: '" + *text + "'";
        return std::nullopt;
    }
}

std::size_t parse_size_option(const Arguments& arguments, const std::string& name,
                              std::size_t fallback, std::string& error) {
    const auto text = option(arguments, name);
    if (!text) {
        return fallback;
    }
    try {
        std::size_t consumed = 0;
        const long long value = std::stoll(*text, &consumed);
        if (consumed != text->size() || value < 0) {
            error = "--" + name + " must be a non-negative integer";
            return fallback;
        }
        return static_cast<std::size_t>(value);
    } catch (const std::exception&) {
        error = "--" + name + " must be a non-negative integer";
        return fallback;
    }
}

struct AirportCatalog {
    std::vector<aerodata::Airport> airports;
    aerodata::SpatialIndex index;
};

AirportCatalog load_airport_catalog(const std::string& path) {
    const aerodata::Validator validator;
    auto batch = aerodata::parse_airport_file(path, validator);
    if (batch.records.empty()) {
        throw std::runtime_error("no valid airports loaded from " + path);
    }
    std::vector<aerodata::SpatialPoint> points;
    points.reserve(batch.records.size());
    for (std::size_t i = 0; i < batch.records.size(); ++i) {
        points.push_back(
            aerodata::SpatialPoint{static_cast<int>(i) + 1, batch.records[i].position});
    }
    return AirportCatalog{std::move(batch.records), aerodata::SpatialIndex(std::move(points))};
}

nlohmann::json nearby_json(const aerodata::NearbyResult& result, const aerodata::Airport& airport) {
    return {
        {"faa_id", airport.faa_id},
        {"icao_id", airport.icao_id ? nlohmann::json(*airport.icao_id) : nlohmann::json(nullptr)},
        {"name", airport.name},
        {"lat", result.position.lat},
        {"lon", result.position.lon},
        {"distance_nm", result.distance_nm},
        {"bearing_deg", result.bearing_deg}};
}

/**
 * Nearest-k over every indexed airport, navaid and fix in a release. Queries are
 * real positions moved by up to half a degree, so they follow real point density.
 */
aerodata::SpatialBenchmark run_release_benchmark(const std::string& path, std::size_t queries,
                                                 std::size_t k, unsigned int seed,
                                                 nlohmann::json& by_table) {
    if (!std::ifstream(path)) {
        throw std::runtime_error("release database not found: " + path);
    }
    aerodata::Sqlite database(path);
    std::vector<aerodata::SpatialPoint> points;
    for (const std::string table : {"airports", "navaids", "fixes"}) {
        const std::size_t before = points.size();
        aerodata::Statement select(database, "SELECT t.lat, t.lon FROM " + table + " t JOIN " +
                                                 table + "_rtree r ON r.id = t.id ORDER BY t.id");
        while (select.step()) {
            points.push_back(aerodata::SpatialPoint{
                static_cast<int>(points.size()) + 1,
                aerodata::LatLon{select.column_double(0), select.column_double(1)}});
        }
        by_table[table] = points.size() - before;
    }
    if (points.empty()) {
        throw std::runtime_error("release has no indexed points: " + path);
    }
    std::mt19937 generator(seed);
    std::uniform_int_distribution<std::size_t> pick(0, points.size() - 1);
    std::uniform_real_distribution<double> offset(-0.5, 0.5);
    std::vector<aerodata::LatLon> positions;
    positions.reserve(queries);
    while (positions.size() < queries) {
        const aerodata::LatLon base = points[pick(generator)].position;
        const aerodata::LatLon moved{base.lat + offset(generator), base.lon + offset(generator)};
        if (moved.lat >= -90.0 && moved.lat <= 90.0 && moved.lon >= -180.0 && moved.lon <= 180.0) {
            positions.push_back(moved);
        }
    }
    auto report = aerodata::run_spatial_benchmark(std::move(points), positions, k);
    report.seed = seed;
    return report;
}

int run_query(const std::vector<std::string>& argv) {
    std::string error;
    const auto parsed = parse_arguments(argv, error);
    if (!parsed) {
        std::cerr << "aerodata query: " << error << "\n";
        return 2;
    }
    const Arguments& arguments = *parsed;
    if (has_flag(arguments, "help") || arguments.positional.empty()) {
        print_query_help(arguments.positional.empty() ? std::cerr : std::cout);
        return arguments.positional.empty() ? 2 : 0;
    }
    const std::string subcommand = arguments.positional.front();
    if (subcommand == "bench") {
        std::size_t points = parse_size_option(arguments, "points", 25000, error);
        std::size_t queries = parse_size_option(arguments, "queries", 10000, error);
        std::size_t k = parse_size_option(arguments, "k", 5, error);
        std::size_t seed = parse_size_option(arguments, "seed", 20261117, error);
        if (!error.empty()) {
            std::cerr << "aerodata query bench: " << error << "\n";
            return 2;
        }
        if (points == 0 || queries == 0 || k == 0) {
            std::cerr << "aerodata query bench: points, queries and k must be positive\n";
            return 2;
        }
        const auto db_path = option(arguments, "db");
        aerodata::SpatialBenchmark report;
        nlohmann::json by_table = nlohmann::json::object();
        try {
            report = db_path ? run_release_benchmark(*db_path, queries, k,
                                                     static_cast<unsigned int>(seed), by_table)
                             : aerodata::run_spatial_benchmark(points, queries, k,
                                                               static_cast<unsigned int>(seed));
        } catch (const std::exception& exception) {
            std::cerr << "aerodata query bench: " << exception.what() << "\n";
            return 1;
        }
        nlohmann::json document;
        document["dataset"] = {{"source", db_path ? "release" : "synthetic"},
                               {"points", report.points},
                               {"seed", report.seed}};
        if (db_path) {
            document["dataset"]["by_table"] = by_table;
        }
        document["queries"] = report.queries;
        document["k"] = report.k;
        document["build_ms"] = report.build_ms;
        document["methods"] = {{"linear",
                                {{"total_us", report.linear.total_us},
                                 {"us_per_query", report.linear.us_per_query},
                                 {"mismatches", report.linear.mismatches}}},
                               {"rtree",
                                {{"total_us", report.rtree.total_us},
                                 {"us_per_query", report.rtree.us_per_query},
                                 {"mismatches", report.rtree.mismatches}}},
                               {"geohash",
                                {{"total_us", report.geohash.total_us},
                                 {"us_per_query", report.geohash.us_per_query},
                                 {"mismatches", report.geohash.mismatches}}}};
        document["speedup_vs_linear"] = {
            {"rtree", report.rtree.us_per_query == 0.0
                          ? 0.0
                          : report.linear.us_per_query / report.rtree.us_per_query},
            {"geohash", report.geohash.us_per_query == 0.0
                            ? 0.0
                            : report.linear.us_per_query / report.geohash.us_per_query}};
        try {
            if (const auto json_path = option(arguments, "json")) {
                aerodata::write_json_file(*json_path, document);
            } else {
                std::cout << document.dump(2) << '\n';
            }
        } catch (const std::exception& exception) {
            std::cerr << "aerodata query bench: " << exception.what() << "\n";
            return 1;
        }
        std::cerr << "query-bench: points=" << report.points << " queries=" << report.queries
                  << " k=" << report.k << " linear=" << report.linear.us_per_query
                  << "us/q rtree=" << report.rtree.us_per_query
                  << "us/q geohash=" << report.geohash.us_per_query
                  << "us/q rtree_mismatches=" << report.rtree.mismatches
                  << " geohash_mismatches=" << report.geohash.mismatches << "\n";
        return report.rtree.mismatches == 0 && report.geohash.mismatches == 0 ? 0 : 1;
    }

    const double lat = parse_double_option(arguments, "lat", error).value_or(0.0);
    if (!error.empty()) {
        std::cerr << "aerodata query " << subcommand << ": " << error << "\n";
        return 2;
    }
    const double lon = parse_double_option(arguments, "lon", error).value_or(0.0);
    if (!error.empty()) {
        std::cerr << "aerodata query " << subcommand << ": " << error << "\n";
        return 2;
    }
    const aerodata::LatLon query{lat, lon};

    if (subcommand == "airspace") {
        const std::string path =
            option(arguments, "airspaces").value_or("data/fixtures/airspaces.geojson");
        try {
            const auto airspaces = aerodata::load_airspaces(path);
            const auto matches = aerodata::airspaces_containing(airspaces, query);
            nlohmann::json features = nlohmann::json::array();
            for (const auto& airspace : matches) {
                features.push_back({{"id", airspace.id},
                                    {"name", airspace.name},
                                    {"class", airspace.airspace_class},
                                    {"floor_ft", airspace.floor_ft},
                                    {"ceiling_ft", airspace.ceiling_ft}});
            }
            std::cout << nlohmann::json(
                             {{"query", aerodata::to_json(query)}, {"airspaces", features}})
                             .dump(2)
                      << '\n';
        } catch (const std::exception& exception) {
            std::cerr << "aerodata query airspace: " << exception.what() << "\n";
            return 1;
        }
        return 0;
    }

    if (subcommand != "nearest" && subcommand != "radius") {
        std::cerr << "aerodata query: unknown subcommand '" << subcommand << "'\n";
        print_query_help(std::cerr);
        return 2;
    }
    std::string method_text = option(arguments, "method").value_or("rtree");
    if (method_text != "rtree" && method_text != "geohash" && method_text != "linear") {
        std::cerr << "aerodata query: --method must be rtree, geohash or linear\n";
        return 2;
    }
    const aerodata::SpatialMethod method = aerodata::spatial_method_from_string(method_text);
    const std::string apt_path = option(arguments, "apt").value_or("data/fixtures/nasr_apt.txt");
    AirportCatalog catalog = load_airport_catalog(apt_path);

    nlohmann::json results = nlohmann::json::array();
    if (subcommand == "nearest") {
        const std::size_t k = parse_size_option(arguments, "k", 5, error);
        if (!error.empty() || k == 0) {
            std::cerr << "aerodata query nearest: "
                      << (error.empty() ? "--k must be positive" : error) << "\n";
            return 2;
        }
        for (const auto& result : catalog.index.nearest(query, k, method)) {
            results.push_back(nearby_json(result, catalog.airports[result.id - 1]));
        }
    } else {
        const double radius = parse_double_option(arguments, "radius", error).value_or(-1.0);
        if (!error.empty() || radius < 0.0) {
            std::cerr << "aerodata query radius: "
                      << (error.empty() ? "--radius must be non-negative" : error) << "\n";
            return 2;
        }
        for (const auto& result : catalog.index.within_radius(query, radius, method)) {
            results.push_back(nearby_json(result, catalog.airports[result.id - 1]));
        }
    }
    std::cout << nlohmann::json({{"query", aerodata::to_json(query)},
                                 {"method", method_text},
                                 {"results", results}})
                     .dump(2)
              << '\n';
    return 0;
}

void print_publish_help(std::ostream& out) {
    out << "Usage: aerodata publish [options]\n\n"
        << "Required:\n"
        << "  --cycle-id <id>         AIRAC-style cycle identifier, e.g. 2026-CYCLE-11\n"
        << "  --effective-date <date> Effective date, YYYY-MM-DD\n"
        << "  --apt <file> --nav <file> --awy <file> --metar <file> --taf <file>\n"
        << "  --out <file>            SQLite release path (out/releases/<id>/aerodata.db)\n\n"
        << "Optional:\n"
        << "  --fix <file>            FAA subscription FIX file\n"
        << "  --prior-cycle <id>      Prior cycle recorded in release_meta\n";
}

int run_publish(const std::vector<std::string>& argv) {
    std::string error;
    const auto parsed = parse_arguments(argv, error);
    if (!parsed) {
        std::cerr << "aerodata publish: " << error << "\n";
        return 2;
    }
    const Arguments& arguments = *parsed;
    if (has_flag(arguments, "help")) {
        print_publish_help(std::cout);
        return 0;
    }
    const auto required = [&arguments](const std::string& name) -> std::optional<std::string> {
        return option(arguments, name);
    };
    const auto cycle_id = required("cycle-id");
    const auto effective_date = required("effective-date");
    const auto apt = required("apt");
    const auto nav = required("nav");
    const auto awy = required("awy");
    const auto metar = required("metar");
    const auto taf = required("taf");
    const auto out = required("out");
    if (!cycle_id || !effective_date || !apt || !nav || !awy || !metar || !taf || !out) {
        std::cerr << "aerodata publish: --cycle-id, --effective-date, --apt, --nav, --awy, "
                     "--metar, --taf and --out are required\n";
        print_publish_help(std::cerr);
        return 2;
    }
    aerodata::PublishRequest request;
    request.cycle_id = *cycle_id;
    request.effective_date = *effective_date;
    request.output_path = *out;
    request.prior_cycle = option(arguments, "prior-cycle").value_or("");
    request.apt_path = *apt;
    request.nav_path = *nav;
    request.awy_path = *awy;
    request.fix_path = option(arguments, "fix").value_or("");
    request.metar_path = *metar;
    request.taf_path = *taf;
    try {
        const auto summary = aerodata::publish_release(request);
        nlohmann::json document = {
            {"cycle_id", summary.cycle_id},
            {"output", summary.output_path},
            {"generated_at", summary.generated_at},
            {"counts",
             {{"airports", summary.airports},
              {"navaids", summary.navaids},
              {"airways", summary.airways},
              {"fixes", summary.fixes},
              {"airway_points", summary.airway_points},
              {"metars", summary.metars},
              {"tafs", summary.tafs},
              {"quarantine", summary.quarantine}}},
            {"airway_points_without_position", summary.airway_points_without_position},
            {"parse_ms", summary.parse_ms},
            {"write_ms", summary.write_ms},
            {"records_attempted", summary.records_attempted},
            {"quarantine_rate", summary.quarantine_rate}};
        std::cout << document.dump(2) << '\n';
        std::cerr << "publish: cycle=" << summary.cycle_id << " airports=" << summary.airports
                  << " navaids=" << summary.navaids << " airways=" << summary.airways
                  << " metars=" << summary.metars << " tafs=" << summary.tafs
                  << " quarantine=" << summary.quarantine
                  << " attempted=" << summary.records_attempted << " db=" << summary.output_path
                  << "\n";
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "aerodata publish: " << exception.what() << "\n";
        return 1;
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        print_help(std::cerr);
        return 2;
    }
    const std::string command = argv[1];
    if (command == "--help" || command == "-h" || command == "help") {
        print_help(std::cout);
        return 0;
    }
    if (command == "version" || command == "--version") {
        std::cout << aerodata::version() << "\n";
        return 0;
    }
    const std::vector<std::string> rest(argv + 2, argv + argc);
    if (command == "parse-nasr") {
        return run_parse_nasr(rest);
    }
    if (command == "parse-wx") {
        return run_parse_wx(rest);
    }
    if (command == "query") {
        return run_query(rest);
    }
    if (command == "publish") {
        return run_publish(rest);
    }
    std::cerr << "aerodata: unknown command '" << command << "'\n\n";
    print_help(std::cerr);
    return 2;
}
