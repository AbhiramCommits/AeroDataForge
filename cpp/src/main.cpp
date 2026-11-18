#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "aerodata/json_io.hpp"
#include "aerodata/nasr_parser.hpp"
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
        << "  parse-nasr    Parse a NASR fixed-width source file (apt, nav, awy)\n"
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
        << "  --type apt|nav|awy   Record type (default: auto-detect from content)\n"
        << "  --out <file>         Write JSON to a file instead of stdout\n"
        << "  --quarantine <file>  Quarantine JSONL path (default: out/quarantine.jsonl)\n";
}

void print_parse_wx_help(std::ostream& out) {
    out << "Usage: aerodata parse-wx <file>... [options]\n\n"
        << "Options:\n"
        << "  --type auto|metar|taf  Product type (default: auto per file)\n"
        << "  --effective-date <YYYY-MM-DD>  Reference date for DDHHMMZ expansion\n"
        << "  --out <file>           Write JSON to a file instead of stdout\n"
        << "  --quarantine <file>    Quarantine JSONL path (default: out/quarantine.jsonl)\n";
}

std::optional<Arguments> parse_arguments(const std::vector<std::string>& argv,
                                         std::string& error) {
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
    if (type != "apt" && type != "nav" && type != "awy") {
        std::cerr << "aerodata parse-nasr: cannot determine record type; pass --type apt|nav|awy\n";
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
    if (command == "publish" || command == "query") {
        std::cerr << "aerodata: command '" << command << "' is not wired up yet\n";
        return 3;
    }
    std::cerr << "aerodata: unknown command '" << command << "'\n\n";
    print_help(std::cerr);
    return 2;
}
