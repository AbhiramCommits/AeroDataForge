#pragma once

#include <string>
#include <vector>

#include "aerodata/geo.hpp"
#include "aerodata/types.hpp"

namespace aerodata {

struct Airspace {
    std::string id;
    std::string name;
    std::string airspace_class;
    int floor_ft = 0;
    int ceiling_ft = 0;
    std::vector<LatLon> ring;
};

/** Load the outer ring of each Polygon feature from a GeoJSON FeatureCollection. */
std::vector<Airspace> load_airspaces(const std::string& path);

/** All airspaces whose outer ring contains the point. */
std::vector<Airspace> airspaces_containing(const std::vector<Airspace>& airspaces,
                                           const LatLon& point);

}  // namespace aerodata
