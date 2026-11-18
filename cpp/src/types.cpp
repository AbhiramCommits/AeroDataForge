#include "aerodata/types.hpp"

#include <algorithm>
#include <array>
#include <limits>

namespace aerodata {
namespace {

template <typename Enum, std::size_t N>
std::optional<Enum> lookup(const std::array<std::pair<const char*, Enum>, N>& table,
                           const std::string& text) {
    for (const auto& entry : table) {
        if (text == entry.first) {
            return entry.second;
        }
    }
    return std::nullopt;
}

constexpr std::array<std::pair<const char*, NavaidType>, 5> kNavaidTypes{{
    {"VOR", NavaidType::VOR},
    {"VORTAC", NavaidType::VORTAC},
    {"NDB", NavaidType::NDB},
    {"DME", NavaidType::DME},
    {"TACAN", NavaidType::TACAN},
}};

constexpr std::array<std::pair<const char*, AirwayType>, 3> kAirwayTypes{{
    {"VICTOR", AirwayType::Victor},
    {"JET", AirwayType::Jet},
    {"RNAV", AirwayType::Rnav},
}};

constexpr std::array<std::pair<const char*, CloudCover>, 5> kCloudCovers{{
    {"FEW", CloudCover::FEW},
    {"SCT", CloudCover::SCT},
    {"BKN", CloudCover::BKN},
    {"OVC", CloudCover::OVC},
    {"VV", CloudCover::VV},
}};

constexpr std::array<std::pair<const char*, FlightCategory>, 4> kCategories{{
    {"VFR", FlightCategory::VFR},
    {"MVFR", FlightCategory::MVFR},
    {"IFR", FlightCategory::IFR},
    {"LIFR", FlightCategory::LIFR},
}};

}  // namespace

const char* to_string(NavaidType type) {
    switch (type) {
        case NavaidType::VOR:
            return "VOR";
        case NavaidType::VORTAC:
            return "VORTAC";
        case NavaidType::NDB:
            return "NDB";
        case NavaidType::DME:
            return "DME";
        case NavaidType::TACAN:
            return "TACAN";
    }
    return "VOR";
}

std::optional<NavaidType> navaid_type_from_string(const std::string& text) {
    return lookup(kNavaidTypes, text);
}

const char* to_string(AirwayType type) {
    switch (type) {
        case AirwayType::Victor:
            return "VICTOR";
        case AirwayType::Jet:
            return "JET";
        case AirwayType::Rnav:
            return "RNAV";
    }
    return "VICTOR";
}

std::optional<AirwayType> airway_type_from_string(const std::string& text) {
    return lookup(kAirwayTypes, text);
}

const char* to_string(CloudCover cover) {
    switch (cover) {
        case CloudCover::FEW:
            return "FEW";
        case CloudCover::SCT:
            return "SCT";
        case CloudCover::BKN:
            return "BKN";
        case CloudCover::OVC:
            return "OVC";
        case CloudCover::VV:
            return "VV";
    }
    return "FEW";
}

std::optional<CloudCover> cloud_cover_from_string(const std::string& text) {
    return lookup(kCloudCovers, text);
}

const char* to_string(FlightCategory category) {
    switch (category) {
        case FlightCategory::VFR:
            return "VFR";
        case FlightCategory::MVFR:
            return "MVFR";
        case FlightCategory::IFR:
            return "IFR";
        case FlightCategory::LIFR:
            return "LIFR";
    }
    return "VFR";
}

std::optional<FlightCategory> flight_category_from_string(const std::string& text) {
    return lookup(kCategories, text);
}

const char* to_string(TafPeriodType type) {
    switch (type) {
        case TafPeriodType::BASE:
            return "BASE";
        case TafPeriodType::FM:
            return "FM";
        case TafPeriodType::TEMPO:
            return "TEMPO";
        case TafPeriodType::BECMG:
            return "BECMG";
    }
    return "BASE";
}

FlightCategory derive_flight_category(const std::optional<double>& visibility_sm,
                                      const std::vector<CloudLayer>& clouds) {
    // A ceiling is the lowest broken/overcast layer or vertical visibility.
    std::optional<int> ceiling_ft;
    for (const auto& layer : clouds) {
        if (layer.cover == CloudCover::BKN || layer.cover == CloudCover::OVC ||
            layer.cover == CloudCover::VV) {
            if (!ceiling_ft || layer.base_ft < *ceiling_ft) {
                ceiling_ft = layer.base_ft;
            }
        }
    }

    const bool low_vis_lifr = visibility_sm && *visibility_sm < 1.0;
    const bool low_vis_ifr = visibility_sm && *visibility_sm < 3.0;
    const bool low_vis_mvfr = visibility_sm && *visibility_sm <= 5.0;
    const bool low_ceiling_lifr = ceiling_ft && *ceiling_ft < 500;
    const bool low_ceiling_ifr = ceiling_ft && *ceiling_ft < 1000;
    const bool low_ceiling_mvfr = ceiling_ft && *ceiling_ft <= 3000;

    if (low_vis_lifr || low_ceiling_lifr) {
        return FlightCategory::LIFR;
    }
    if (low_vis_ifr || low_ceiling_ifr) {
        return FlightCategory::IFR;
    }
    if (low_vis_mvfr || low_ceiling_mvfr) {
        return FlightCategory::MVFR;
    }
    return FlightCategory::VFR;
}

}  // namespace aerodata
