#include <iostream>
#include <string>

#include "aerodata/version.hpp"

namespace {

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
    if (command == "parse-nasr" || command == "parse-wx" || command == "publish" ||
        command == "query") {
        std::cerr << "aerodata: command '" << command << "' is not wired up yet\n";
        return 3;
    }
    std::cerr << "aerodata: unknown command '" << command << "'\n\n";
    print_help(std::cerr);
    return 2;
}
