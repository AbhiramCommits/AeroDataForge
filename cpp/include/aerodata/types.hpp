#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace aerodata {

/** WGS-84 position in decimal degrees. */
struct LatLon {
    double lat = 0.0;
    double lon = 0.0;

    bool operator==(const LatLon& other) const {
        return lat == other.lat && lon == other.lon;
    }
};

struct Airport {
    std::string faa_id;
    std::optional<std::string> icao_id;
    std::string name;
    LatLon position;
    int elevation_ft = 0;
    std::string ownership;
    std::optional<double> ctaf_mhz;
    int runway_count = 0;
    std::string effective_date;

    [[nodiscard]] std::string record_id() const { return faa_id; }
};

enum class NavaidType { VOR, VORTAC, NDB, DME, TACAN };

[[nodiscard]] const char* to_string(NavaidType type);
[[nodiscard]] std::optional<NavaidType> navaid_type_from_string(const std::string& text);

struct Navaid {
    std::string ident;
    NavaidType type = NavaidType::VOR;
    LatLon position;
    int frequency_khz = 0;
    std::optional<double> magnetic_variation_deg;
    std::string state;
    std::string name;

    [[nodiscard]] std::string record_id() const { return ident; }
};

struct Fix {
    std::string ident;
    LatLon position;
};

enum class AirwayType { Victor, Jet, Rnav };

[[nodiscard]] const char* to_string(AirwayType type);
[[nodiscard]] std::optional<AirwayType> airway_type_from_string(const std::string& text);

struct Airway {
    std::string designator;
    AirwayType type = AirwayType::Victor;
    std::vector<Fix> sequence;
    std::string effective_date;

    [[nodiscard]] std::string record_id() const { return designator; }
};

enum class CloudCover { FEW, SCT, BKN, OVC, VV };

[[nodiscard]] const char* to_string(CloudCover cover);
[[nodiscard]] std::optional<CloudCover> cloud_cover_from_string(const std::string& text);

struct CloudLayer {
    CloudCover cover = CloudCover::FEW;
    int base_ft = 0;
};

enum class FlightCategory { VFR, MVFR, IFR, LIFR };

[[nodiscard]] const char* to_string(FlightCategory category);
[[nodiscard]] std::optional<FlightCategory> flight_category_from_string(const std::string& text);

struct Metar {
    std::string station;
    std::string observation_time;  // ISO-8601 UTC
    std::optional<int> wind_dir_deg;  // empty for VRB / calm direction unknown
    bool wind_variable = false;       // VRB
    std::optional<int> wind_kt;
    std::optional<int> gust_kt;
    std::optional<double> visibility_sm;
    std::vector<CloudLayer> clouds;
    bool sky_clear = false;
    std::optional<double> temp_c;
    std::optional<double> dewpoint_c;
    std::optional<double> altimeter_inhg;
    FlightCategory flight_category = FlightCategory::VFR;
    bool is_cavok = false;
    bool is_auto = false;
    std::string raw_text;

    [[nodiscard]] std::string record_id() const { return station; }
};

enum class TafPeriodType { BASE, FM, TEMPO, BECMG };

[[nodiscard]] const char* to_string(TafPeriodType type);

struct ForecastPeriod {
    TafPeriodType type = TafPeriodType::BASE;
    std::string from;                // ISO-8601 UTC
    std::optional<std::string> to;   // ISO-8601 UTC; FM periods inherit the TAF end
    std::optional<int> wind_dir_deg;  // empty for VRB
    bool wind_variable = false;
    std::optional<int> wind_kt;
    std::optional<int> gust_kt;
    std::optional<double> visibility_sm;
    std::vector<CloudLayer> clouds;
    bool sky_clear = false;
};

struct Taf {
    std::string station;
    std::string issue_time;   // ISO-8601 UTC
    std::string valid_from;   // ISO-8601 UTC
    std::string valid_to;     // ISO-8601 UTC
    std::vector<ForecastPeriod> periods;
    std::string raw_text;

    [[nodiscard]] std::string record_id() const { return station; }
};

/** Derive the standard VFR/MVFR/IFR/LIFR category from ceiling and visibility. */
FlightCategory derive_flight_category(const std::optional<double>& visibility_sm,
                                      const std::vector<CloudLayer>& clouds);

}  // namespace aerodata
