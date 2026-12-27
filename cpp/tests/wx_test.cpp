#include <gtest/gtest.h>

#include <cmath>
#include <string>

#include "aerodata/wx_decoder.hpp"

namespace {

using aerodata::RefDate;

std::string fixture(const std::string& name) {
    return std::string(AERODATA_FIXTURES_DIR) + "/" + name;
}

const RefDate kCycle1{2026, 10, 29};
const RefDate kCycle2{2026, 11, 26};

aerodata::Metar decode_one(const std::string& line, const RefDate& reference = kCycle1) {
    std::vector<aerodata::Defect> defects;
    auto metar = aerodata::decode_metar(line, reference, defects);
    EXPECT_TRUE(defects.empty()) << (defects.empty() ? "" : defects.front().detail);
    EXPECT_TRUE(metar.has_value());
    return metar.value_or(aerodata::Metar{});
}

TEST(MetarDecoder, DecodesGustsAndBasicGroups) {
    const auto metar = decode_one("KMSP 291853Z 31012G18KT 10SM FEW250 08/02 A3005 RMK AO2");
    EXPECT_EQ(metar.station, "KMSP");
    EXPECT_EQ(metar.observation_time, "2026-10-29T18:53:00Z");
    ASSERT_TRUE(metar.wind_dir_deg.has_value());
    EXPECT_EQ(*metar.wind_dir_deg, 310);
    ASSERT_TRUE(metar.wind_kt.has_value());
    EXPECT_EQ(*metar.wind_kt, 12);
    ASSERT_TRUE(metar.gust_kt.has_value());
    EXPECT_EQ(*metar.gust_kt, 18);
    ASSERT_TRUE(metar.visibility_sm.has_value());
    EXPECT_DOUBLE_EQ(*metar.visibility_sm, 10.0);
    ASSERT_EQ(metar.clouds.size(), 1u);
    EXPECT_EQ(metar.clouds[0].cover, aerodata::CloudCover::FEW);
    EXPECT_EQ(metar.clouds[0].base_ft, 25000);
    ASSERT_TRUE(metar.altimeter_inhg.has_value());
    EXPECT_DOUBLE_EQ(*metar.altimeter_inhg, 30.05);
    EXPECT_EQ(metar.flight_category, aerodata::FlightCategory::VFR);
}

TEST(MetarDecoder, DecodesVariableWind) {
    const auto metar = decode_one("KLAS 291856Z VRB04KT 10SM CLR 30/04 A2985");
    EXPECT_TRUE(metar.wind_variable);
    EXPECT_FALSE(metar.wind_dir_deg.has_value());
    ASSERT_TRUE(metar.wind_kt.has_value());
    EXPECT_EQ(*metar.wind_kt, 4);
    EXPECT_TRUE(metar.sky_clear);
}

TEST(MetarDecoder, DecodesFractionalVisibility) {
    const auto metar = decode_one("KSEA 291853Z 18006KT 1 1/2SM BR BKN008 12/11 A3005");
    ASSERT_TRUE(metar.visibility_sm.has_value());
    EXPECT_DOUBLE_EQ(*metar.visibility_sm, 1.5);
    EXPECT_EQ(metar.flight_category, aerodata::FlightCategory::IFR);
}

TEST(MetarDecoder, DecodesSubMileFractionAndVerticalVisibility) {
    const auto metar = decode_one("KMSY 291853Z 09012KT 1/2SM FG VV002 21/20 A2990");
    ASSERT_TRUE(metar.visibility_sm.has_value());
    EXPECT_DOUBLE_EQ(*metar.visibility_sm, 0.5);
    ASSERT_EQ(metar.clouds.size(), 1u);
    EXPECT_EQ(metar.clouds[0].cover, aerodata::CloudCover::VV);
    EXPECT_EQ(metar.clouds[0].base_ft, 200);
    EXPECT_EQ(metar.flight_category, aerodata::FlightCategory::LIFR);
}

TEST(MetarDecoder, DecodesCavok) {
    const auto metar = decode_one("KSEA 291853Z 18006KT CAVOK 12/08 A3012");
    EXPECT_TRUE(metar.is_cavok);
    ASSERT_TRUE(metar.visibility_sm.has_value());
    EXPECT_NEAR(*metar.visibility_sm, 6.2, 1e-9);
    EXPECT_TRUE(metar.clouds.empty());
    EXPECT_EQ(metar.flight_category, aerodata::FlightCategory::VFR);
}

TEST(MetarDecoder, DecodesMinusTemperatures) {
    const auto metar = decode_one("KDEN 291853Z 02008KT 10SM SCT120 22/M05 A3012 RMK AO2");
    ASSERT_TRUE(metar.temp_c.has_value());
    EXPECT_DOUBLE_EQ(*metar.temp_c, 22.0);
    ASSERT_TRUE(metar.dewpoint_c.has_value());
    EXPECT_DOUBLE_EQ(*metar.dewpoint_c, -5.0);
}

TEST(MetarDecoder, MissingAltimeterIsOptional) {
    const auto metar = decode_one("KELP 291851Z 26010KT 10SM CLR 24/03 RMK AO2");
    EXPECT_FALSE(metar.altimeter_inhg.has_value());
}

TEST(MetarDecoder, RemarkBodyIsIgnored) {
    const auto metar = decode_one("KMSP 291853Z 31012KT 10SM FEW250 08/02 RMK A2999");
    EXPECT_FALSE(metar.altimeter_inhg.has_value());
}

TEST(MetarDecoder, DecodesAltimeterQGroup) {
    const auto metar = decode_one("KBOS 291854Z 24008KT 10SM FEW045 15/07 Q1018");
    ASSERT_TRUE(metar.altimeter_inhg.has_value());
    EXPECT_NEAR(*metar.altimeter_inhg, 30.06, 0.02);
}

TEST(MetarDecoder, RejectsMissingObservationTime) {
    std::vector<aerodata::Defect> defects;
    const auto metar =
        aerodata::decode_metar("KMSP 31012KT 10SM CLR 08/02 A3005", kCycle1, defects);
    EXPECT_FALSE(metar.has_value());
    ASSERT_FALSE(defects.empty());
    EXPECT_EQ(defects.front().rule, "required_group");
}

TEST(FlightCategory, AppliesVisibilityAndCeilingBoundaries) {
    using aerodata::CloudCover;
    using aerodata::CloudLayer;
    using aerodata::derive_flight_category;
    using aerodata::FlightCategory;
    const std::vector<CloudLayer> no_clouds{};
    const std::vector<CloudLayer> bkn_400{{CloudCover::BKN, 400}};
    const std::vector<CloudLayer> bkn_500{{CloudCover::BKN, 500}};
    const std::vector<CloudLayer> bkn_900{{CloudCover::BKN, 900}};
    const std::vector<CloudLayer> bkn_1000{{CloudCover::BKN, 1000}};
    const std::vector<CloudLayer> bkn_3000{{CloudCover::BKN, 3000}};
    const std::vector<CloudLayer> bkn_3100{{CloudCover::BKN, 3100}};
    const std::vector<CloudLayer> few_100{{CloudCover::FEW, 100}};

    EXPECT_EQ(derive_flight_category(10.0, no_clouds), FlightCategory::VFR);
    EXPECT_EQ(derive_flight_category(5.0, no_clouds), FlightCategory::MVFR);
    EXPECT_EQ(derive_flight_category(5.1, no_clouds), FlightCategory::VFR);
    EXPECT_EQ(derive_flight_category(3.0, no_clouds), FlightCategory::MVFR);
    EXPECT_EQ(derive_flight_category(2.9, no_clouds), FlightCategory::IFR);
    EXPECT_EQ(derive_flight_category(1.0, no_clouds), FlightCategory::IFR);
    EXPECT_EQ(derive_flight_category(0.9, no_clouds), FlightCategory::LIFR);
    EXPECT_EQ(derive_flight_category(10.0, bkn_400), FlightCategory::LIFR);
    EXPECT_EQ(derive_flight_category(10.0, bkn_500), FlightCategory::IFR);
    EXPECT_EQ(derive_flight_category(10.0, bkn_900), FlightCategory::IFR);
    EXPECT_EQ(derive_flight_category(10.0, bkn_1000), FlightCategory::MVFR);
    EXPECT_EQ(derive_flight_category(10.0, bkn_3000), FlightCategory::MVFR);
    EXPECT_EQ(derive_flight_category(10.0, bkn_3100), FlightCategory::VFR);
    // FEW layers are not ceilings.
    EXPECT_EQ(derive_flight_category(10.0, few_100), FlightCategory::VFR);
}

TEST(TafDecoder, SplitsFmPeriodsAndAssignsEnds) {
    const std::string line =
        "KJFK 291720Z 2918/3024 27014G22KT P6SM FEW050 SCT250 FM292300 29010KT P6SM SKC "
        "FM300600 31008KT P6SM SCT250";
    std::vector<aerodata::Defect> defects;
    const auto taf = aerodata::decode_taf(line, kCycle1, defects);
    ASSERT_TRUE(taf.has_value()) << (defects.empty() ? "" : defects.front().detail);
    ASSERT_EQ(taf->periods.size(), 3u);
    EXPECT_EQ(taf->valid_from, "2026-10-29T18:00:00Z");
    EXPECT_EQ(taf->valid_to, "2026-10-31T00:00:00Z");
    EXPECT_EQ(taf->periods[0].type, aerodata::TafPeriodType::BASE);
    EXPECT_EQ(taf->periods[0].to.value_or(""), "2026-10-29T23:00:00Z");
    EXPECT_EQ(taf->periods[1].type, aerodata::TafPeriodType::FM);
    EXPECT_EQ(taf->periods[1].from, "2026-10-29T23:00:00Z");
    EXPECT_EQ(taf->periods[1].to.value_or(""), "2026-10-30T06:00:00Z");
    EXPECT_EQ(taf->periods[2].from, "2026-10-30T06:00:00Z");
    EXPECT_EQ(taf->periods[2].to.value_or(""), "2026-10-31T00:00:00Z");
    ASSERT_TRUE(taf->periods[0].visibility_sm.has_value());
    EXPECT_DOUBLE_EQ(*taf->periods[0].visibility_sm, 6.0);
}

TEST(TafDecoder, SplitsTempoPeriod) {
    const std::string line =
        "KMIA 291720Z 2918/3024 09012KT P6SM SCT025 BKN060 TEMPO 2920/2924 4SM SHRA BKN020";
    std::vector<aerodata::Defect> defects;
    const auto taf = aerodata::decode_taf(line, kCycle1, defects);
    ASSERT_TRUE(taf.has_value());
    ASSERT_EQ(taf->periods.size(), 2u);
    EXPECT_EQ(taf->periods[1].type, aerodata::TafPeriodType::TEMPO);
    EXPECT_EQ(taf->periods[1].from, "2026-10-29T20:00:00Z");
    EXPECT_EQ(taf->periods[1].to.value_or(""), "2026-10-30T00:00:00Z");
    ASSERT_TRUE(taf->periods[1].visibility_sm.has_value());
    EXPECT_DOUBLE_EQ(*taf->periods[1].visibility_sm, 4.0);
    ASSERT_EQ(taf->periods[1].clouds.size(), 1u);
    EXPECT_EQ(taf->periods[1].clouds[0].base_ft, 2000);
}

TEST(TafDecoder, SplitsBecmgPeriod) {
    const std::string line =
        "KMIA 261720Z 2618/2724 10010KT P6SM SCT030 BKN055 BECMG 2622/2624 09012KT P6SM SCT030";
    std::vector<aerodata::Defect> defects;
    const auto taf = aerodata::decode_taf(line, kCycle2, defects);
    ASSERT_TRUE(taf.has_value());
    ASSERT_EQ(taf->periods.size(), 2u);
    EXPECT_EQ(taf->periods[1].type, aerodata::TafPeriodType::BECMG);
    EXPECT_EQ(taf->periods[1].to.value_or(""), "2026-11-27T00:00:00Z");
}

TEST(TafDecoder, RejectsImpossibleValidityHour) {
    std::vector<aerodata::Defect> defects;
    const auto taf =
        aerodata::decode_taf("KSEA 261720Z 2625/2724 20008KT P6SM SCT050", kCycle2, defects);
    EXPECT_FALSE(taf.has_value());
    ASSERT_FALSE(defects.empty());
    EXPECT_EQ(defects.front().rule, "taf_validity_range");
    EXPECT_NE(defects.front().detail.find("hour 25"), std::string::npos);
}

// The reports below come from aviationweather.gov, 27 December 2026.
const RefDate kLive{2026, 12, 27};

aerodata::Taf decode_live_taf(const std::string& line) {
    std::vector<aerodata::Defect> defects;
    const auto taf = aerodata::decode_taf(line, kLive, defects);
    EXPECT_TRUE(defects.empty()) << (defects.empty() ? "" : defects.front().detail);
    EXPECT_TRUE(taf.has_value());
    return taf.value_or(aerodata::Taf{});
}

TEST(MetarDecoder, TrailingSlashGroupDoesNotBlankTheTemperature) {
    const auto metar =
        decode_one("METAR ETNW 271220Z AUTO 25011KT 9999 // ////// 07/03 Q1016 ///", kLive);
    EXPECT_DOUBLE_EQ(metar.temp_c.value(), 7.0);
    EXPECT_DOUBLE_EQ(metar.dewpoint_c.value(), 3.0);
}

TEST(MetarDecoder, TrendForecastDoesNotOverwriteTheObservation) {
    const auto metar = decode_one(
        "METAR LTAC 271220Z 24008KT 9999 SCT030 07/03 Q1016 TEMPO 27020G35KT 1500 TSRA", kLive);
    EXPECT_EQ(metar.wind_kt, 8);
    EXPECT_FALSE(metar.gust_kt.has_value());
    EXPECT_NEAR(metar.visibility_sm.value(), 6.21, 0.01);
}

TEST(MetarDecoder, ReadsAutomaticStationClouds) {
    const auto metar = decode_one(
        "METAR ENDR 271220Z AUTO 28031KT 9999NDV FEW026/// BKN063/// 05/00 Q0989", kLive);
    ASSERT_EQ(metar.clouds.size(), 2u);
    EXPECT_EQ(metar.clouds[1].base_ft, 6300);
    EXPECT_NEAR(metar.visibility_sm.value(), 6.21, 0.01);
}

TEST(MetarDecoder, ReadsKilometreVisibility) {
    const auto metar = decode_one("METAR NCAI 271200Z AUTO 12004KT 20KM NCD 26/22 Q1011", kLive);
    EXPECT_NEAR(metar.visibility_sm.value(), 12.43, 0.01);
}

TEST(MetarDecoder, ConvertsGustsReportedInMetresPerSecond) {
    const auto metar = decode_one("METAR UUEE 271230Z 21007G12MPS 9999 OVC010 01/M01 Q1010", kLive);
    EXPECT_EQ(metar.wind_kt, 14);
    EXPECT_EQ(metar.gust_kt, 23);
}

TEST(FlightCategory, IsUnknownWithoutAVisibility) {
    const auto metar =
        decode_one("METAR ENBN 271220Z AUTO 25017G27KT //// FEW021/// 05/02 Q0985", kLive);
    EXPECT_FALSE(metar.visibility_sm.has_value());
    EXPECT_EQ(metar.flight_category, aerodata::FlightCategory::UNKNOWN);
}

TEST(TafDecoder, KeepsProbabilityGroupsOutOfTheBaseForecast) {
    const auto taf = decode_live_taf(
        "TAF ESNG 271230Z 2713/2720 19003KT 9999 -SN BKN015 PROB40 2713/2714 2500 -SN BKN013");
    ASSERT_EQ(taf.periods.size(), 2u);
    EXPECT_NEAR(taf.periods[0].visibility_sm.value(), 6.21, 0.01);
    EXPECT_EQ(taf.periods[0].clouds.size(), 1u);
    EXPECT_EQ(taf.periods[1].type, aerodata::TafPeriodType::PROB);
    EXPECT_NEAR(taf.periods[1].visibility_sm.value(), 1.55, 0.01);
    EXPECT_EQ(taf.periods[1].to, "2026-12-27T14:00:00Z");
}

TEST(TafDecoder, ProbTempoIsOnePeriod) {
    const auto taf = decode_live_taf(
        "TAF EGAE 271217Z 2712/2721 24014KT 9999 SCT018 PROB30 TEMPO 2712/2713 4000 RA BKN006");
    ASSERT_EQ(taf.periods.size(), 2u);
    EXPECT_EQ(taf.periods[1].type, aerodata::TafPeriodType::PROB);
}

TEST(TafDecoder, ChangeStartingWithTheForecastLeavesABasePeriod) {
    const auto taf = decode_live_taf(
        "TAF EGPO 271210Z 2712/2721 24012KT 9999 SCT030 BECMG 2712/2714 27025G38KT");
    EXPECT_EQ(taf.periods[0].from, "2026-12-27T12:00:00Z");
    EXPECT_EQ(taf.periods[0].to, "2026-12-27T14:00:00Z");
}

TEST(TafDecoder, ReadsHour24AsTheNextMidnight) {
    const auto taf = decode_live_taf(
        "TAF ENGM 271100Z 2712/2812 33005KT 9999 SCT040 TEMPO 2724/2806 2000 -RASN BR");
    EXPECT_EQ(taf.periods[1].from, "2026-12-28T00:00:00Z");
}

TEST(MetarFixtures, CycleOneParsesAllAndQuarantinesNothing) {
    const aerodata::Validator validator;
    const auto metars = aerodata::parse_metar_file(fixture("metar_cycle1.txt"), kCycle1, validator);
    EXPECT_EQ(metars.records_attempted, 54u);
    EXPECT_EQ(metars.records.size(), 54u);
    EXPECT_TRUE(metars.quarantine.empty());
    const auto tafs = aerodata::parse_taf_file(fixture("taf_cycle1.txt"), kCycle1, validator);
    EXPECT_EQ(tafs.records_attempted, 12u);
    EXPECT_EQ(tafs.records.size(), 12u);
    EXPECT_TRUE(tafs.quarantine.empty());
}

TEST(MetarFixtures, CycleTwoQuarantinesExactlyTheMalformedRecords) {
    const aerodata::Validator validator;
    const auto metars = aerodata::parse_metar_file(fixture("metar_cycle2.txt"), kCycle2, validator);
    EXPECT_EQ(metars.records_attempted, 58u);
    EXPECT_EQ(metars.records.size(), 56u);
    ASSERT_EQ(metars.quarantine.size(), 2u);
    bool gust = false;
    bool altimeter = false;
    for (const auto& record : metars.quarantine) {
        for (const auto& defect : record.defects) {
            gust = gust || defect.rule == "gust_speed_range";
            altimeter = altimeter || defect.rule == "altimeter_range";
        }
    }
    EXPECT_TRUE(gust);
    EXPECT_TRUE(altimeter);

    const auto tafs = aerodata::parse_taf_file(fixture("taf_cycle2.txt"), kCycle2, validator);
    EXPECT_EQ(tafs.records_attempted, 13u);
    EXPECT_EQ(tafs.records.size(), 12u);
    ASSERT_EQ(tafs.quarantine.size(), 1u);
    EXPECT_EQ(tafs.quarantine.front().record_id, "KSEA");
}

}  // namespace
