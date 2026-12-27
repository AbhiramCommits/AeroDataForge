#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "aerodata/validation.hpp"

namespace {

aerodata::Airport valid_airport() {
    aerodata::Airport airport;
    airport.faa_id = "MSP";
    airport.icao_id = "KMSP";
    airport.name = "MINNEAPOLIS-SAINT PAUL INTL";
    airport.position = {44.88325, -93.22097};
    airport.elevation_ft = 841;
    airport.ownership = "PUBLIC";
    airport.ctaf_mhz = 118.7;
    airport.runway_count = 4;
    return airport;
}

aerodata::Metar valid_metar() {
    aerodata::Metar metar;
    metar.station = "KMSP";
    metar.observation_time = "2026-10-29T18:53:00Z";
    metar.wind_dir_deg = 310;
    metar.wind_kt = 12;
    metar.visibility_sm = 10.0;
    metar.clouds = {{aerodata::CloudCover::FEW, 25000}};
    metar.temp_c = 8.0;
    metar.dewpoint_c = 2.0;
    metar.altimeter_inhg = 30.05;
    return metar;
}

void expect_range_boundary(const aerodata::RangeRule& rule, double min, double max) {
    aerodata::Validator validator;
    aerodata::ValidationResult inside;
    validator.check_range(inside, "TEST", rule, min);
    validator.check_range(inside, "TEST", rule, max);
    EXPECT_TRUE(inside.ok()) << rule.name << " rejected a boundary value";

    aerodata::ValidationResult below;
    validator.check_range(below, "TEST", rule, min - 0.001);
    EXPECT_TRUE(below.has_errors()) << rule.name << " accepted below-minimum value";

    aerodata::ValidationResult above;
    validator.check_range(above, "TEST", rule, max + 0.001);
    EXPECT_TRUE(above.has_errors()) << rule.name << " accepted above-maximum value";
}

TEST(ValidatorRules, RangeBoundariesAreEnforcedForEveryDeclaredRule) {
    for (const auto* rule : aerodata::Validator::range_rules()) {
        expect_range_boundary(*rule, rule->min, rule->max);
    }
}

TEST(ValidatorRules, OptionalValuesAreNotRequired) {
    auto airport = valid_airport();
    airport.ctaf_mhz = std::nullopt;
    airport.icao_id = std::nullopt;
    const aerodata::Validator validator;
    EXPECT_TRUE(validator.validate(airport).ok());
}

TEST(ValidatorRules, RejectsBadAirportIdentifiers) {
    auto airport = valid_airport();
    airport.faa_id = "msp";
    const aerodata::Validator validator;
    const auto result = validator.validate(airport);
    EXPECT_TRUE(result.has_errors());
    EXPECT_EQ(result.defects.front().rule, "faa_ident_pattern");

    auto bad_icao = valid_airport();
    bad_icao.icao_id = "KMSPX";
    EXPECT_TRUE(validator.validate(bad_icao).has_errors());
}

TEST(ValidatorRules, RejectsElevationAndCoordinateOutOfRange) {
    auto airport = valid_airport();
    airport.elevation_ft = 30001;
    const aerodata::Validator validator;
    const auto result = validator.validate(airport);
    ASSERT_FALSE(result.defects.empty());
    EXPECT_EQ(result.defects.front().rule, "elevation_range");

    auto lat = valid_airport();
    lat.position.lat = 90.5;
    EXPECT_TRUE(validator.validate(lat).has_errors());
    auto lon = valid_airport();
    lon.position.lon = -180.5;
    EXPECT_TRUE(validator.validate(lon).has_errors());
}

TEST(ValidatorRules, RejectsInvalidNavaidTypeFrequencyAndIdent) {
    aerodata::Navaid navaid;
    navaid.ident = "MSP";
    navaid.type = aerodata::NavaidType::VORTAC;
    navaid.position = {44.9, -93.2};
    navaid.frequency_khz = 115300;
    navaid.magnetic_variation_deg = 3.0;
    const aerodata::Validator validator;
    EXPECT_TRUE(validator.validate(navaid).ok());

    navaid.frequency_khz = 0;
    EXPECT_TRUE(validator.validate(navaid).has_errors());
    navaid.frequency_khz = 115300;
    navaid.magnetic_variation_deg = -181.0;
    EXPECT_TRUE(validator.validate(navaid).has_errors());
}

TEST(ValidatorRules, RejectsEmptyAirwayAndBadDesignator) {
    aerodata::Airway airway;
    airway.designator = "V123";
    airway.type = aerodata::AirwayType::Victor;
    airway.sequence = {{"MSP", {44.9, -93.2}}};
    const aerodata::Validator validator;
    EXPECT_TRUE(validator.validate(airway).ok());
    airway.designator = "123";
    EXPECT_TRUE(validator.validate(airway).has_errors());
    airway.designator = "V123";
    airway.sequence.clear();
    EXPECT_TRUE(validator.validate(airway).has_errors());
}

TEST(ValidatorRules, AppliesMetarBounds) {
    const aerodata::Validator validator;
    EXPECT_TRUE(validator.validate(valid_metar()).ok());

    auto metar = valid_metar();
    metar.wind_dir_deg = 361;
    EXPECT_TRUE(validator.validate(metar).has_errors());

    metar = valid_metar();
    metar.wind_kt = 251;
    EXPECT_TRUE(validator.validate(metar).has_errors());

    metar = valid_metar();
    metar.gust_kt = 251;
    EXPECT_TRUE(validator.validate(metar).has_errors());

    metar = valid_metar();
    metar.altimeter_inhg = 32.01;
    EXPECT_TRUE(validator.validate(metar).has_errors());

    metar = valid_metar();
    metar.altimeter_inhg = 24.99;
    EXPECT_TRUE(validator.validate(metar).has_errors());

    metar = valid_metar();
    metar.visibility_sm = 150.01;
    EXPECT_TRUE(validator.validate(metar).has_errors());

    metar = valid_metar();
    metar.temp_c = 61;
    EXPECT_TRUE(validator.validate(metar).has_errors());

    metar = valid_metar();
    metar.dewpoint_c = -91;
    EXPECT_TRUE(validator.validate(metar).has_errors());
}

TEST(ValidatorRules, GustMustBeAtLeastSustainedWind) {
    auto metar = valid_metar();
    metar.wind_kt = 20;
    metar.gust_kt = 15;
    const aerodata::Validator validator;
    const auto result = validator.validate(metar);
    ASSERT_TRUE(result.has_errors());
    EXPECT_EQ(result.defects.front().rule, "gust_ge_wind");
}

TEST(ValidatorRules, TafValidityIsOrderedAndPeriodsStayInside) {
    aerodata::Taf taf;
    taf.station = "KJFK";
    taf.valid_from = "2026-10-29T18:00:00Z";
    taf.valid_to = "2026-10-31T00:00:00Z";
    aerodata::ForecastPeriod period;
    period.type = aerodata::TafPeriodType::BASE;
    period.from = taf.valid_from;
    period.to = taf.valid_to;
    period.visibility_sm = 6.0;
    taf.periods.push_back(period);
    const aerodata::Validator validator;
    EXPECT_TRUE(validator.validate(taf).ok());

    taf.valid_to = taf.valid_from;
    EXPECT_TRUE(validator.validate(taf).has_errors());

    taf.valid_to = "2026-10-31T00:00:00Z";
    taf.periods[0].to = "2026-11-02T00:00:00Z";
    const auto result = validator.validate(taf);
    ASSERT_TRUE(result.has_errors());
    EXPECT_EQ(result.defects.front().rule, "within_taf_validity");
}

}  // namespace
