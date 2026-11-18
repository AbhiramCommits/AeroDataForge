#include "aerodata/airspace.hpp"

#include <fstream>
#include <stdexcept>

#include <nlohmann/json.hpp>

namespace aerodata {

std::vector<Airspace> load_airspaces(const std::string& path) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("cannot open airspace file: " + path);
    }
    nlohmann::json document;
    try {
        input >> document;
    } catch (const std::exception& error) {
        throw std::runtime_error("invalid airspace JSON in " + path + ": " + error.what());
    }
    if (!document.contains("features") || !document["features"].is_array()) {
        throw std::runtime_error("airspace file has no features array: " + path);
    }
    std::vector<Airspace> airspaces;
    for (const auto& feature : document["features"]) {
        if (!feature.contains("geometry") || !feature["geometry"].contains("coordinates")) {
            continue;
        }
        const auto& geometry = feature["geometry"];
        if (!geometry.contains("type") || geometry["type"] != "Polygon") {
            continue;
        }
        const auto& coordinates = geometry["coordinates"];
        if (!coordinates.is_array() || coordinates.empty() || !coordinates[0].is_array()) {
            continue;
        }
        Airspace airspace;
        if (feature.contains("properties")) {
            const auto& properties = feature["properties"];
            airspace.id = properties.value("id", "");
            airspace.name = properties.value("name", "");
            airspace.airspace_class = properties.value("class", "");
            airspace.floor_ft = properties.value("floor_ft", 0);
            airspace.ceiling_ft = properties.value("ceiling_ft", 0);
        }
        for (const auto& coordinate : coordinates[0]) {
            if (!coordinate.is_array() || coordinate.size() < 2) {
                continue;
            }
            // GeoJSON order is [longitude, latitude].
            airspace.ring.push_back(LatLon{coordinate[1].get<double>(),
                                           coordinate[0].get<double>()});
        }
        if (airspace.ring.size() >= 3) {
            airspaces.push_back(std::move(airspace));
        }
    }
    return airspaces;
}

std::vector<Airspace> airspaces_containing(const std::vector<Airspace>& airspaces,
                                           const LatLon& point) {
    std::vector<Airspace> matches;
    for (const auto& airspace : airspaces) {
        if (point_in_polygon(point, airspace.ring)) {
            matches.push_back(airspace);
        }
    }
    return matches;
}

}  // namespace aerodata
