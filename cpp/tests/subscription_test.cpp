#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <string>

#include "aerodata/nasr_parser.hpp"
#include "aerodata/nasr_subscription.hpp"
#include "aerodata/publish.hpp"
#include "aerodata/sqlite.hpp"

// The files under nasr_subscription are records copied from the FAA cycle effective
// 2026-12-24, with the owner and manager contact columns blanked.
namespace {

std::string fixture(const std::string& name) {
    return std::string(AERODATA_FIXTURES_DIR) + "/" + name;
}

const aerodata::Validator kValidator;

template <typename Record, typename Match>
const Record* find(const std::vector<Record>& records, Match match) {
    const auto it = std::find_if(records.begin(), records.end(), match);
    return it == records.end() ? nullptr : &*it;
}

TEST(Subscription, TellsTheRealLayoutFromTheFixtureLayout) {
    for (const char* name : {"APT.txt", "NAV.txt", "FIX.txt", "AWY.txt"}) {
        EXPECT_TRUE(aerodata::subscription::is_subscription_file(
            fixture(std::string("nasr_subscription/") + name)))
            << name;
    }
    for (const char* name : {"nasr_apt.txt", "nasr_nav.txt", "nasr_awy.txt"}) {
        EXPECT_FALSE(aerodata::subscription::is_subscription_file(fixture(name))) << name;
    }
    EXPECT_EQ(aerodata::subscription::effective_date(fixture("nasr_subscription/APT.txt")),
              "2026-12-24");
    EXPECT_EQ(aerodata::subscription::effective_date(fixture("nasr_apt.txt")), "");
}

TEST(Subscription, ReadsAirportsAndCountsTheirRunways) {
    const auto batch =
        aerodata::parse_airport_file(fixture("nasr_subscription/APT.txt"), kValidator);
    EXPECT_EQ(batch.records_attempted, 5u);
    ASSERT_EQ(batch.records.size(), 4u);
    const auto* jfk = find(batch.records, [](const auto& a) { return a.faa_id == "JFK"; });
    ASSERT_NE(jfk, nullptr);
    EXPECT_EQ(jfk->icao_id, "KJFK");
    EXPECT_EQ(jfk->name, "JOHN F KENNEDY INTL");
    EXPECT_NEAR(jfk->position.lat, 40.639928, 1e-6);
    EXPECT_NEAR(jfk->position.lon, -73.778692, 1e-6);
    EXPECT_EQ(jfk->elevation_ft, 13);
    EXPECT_EQ(jfk->runway_count, 4);
    EXPECT_EQ(jfk->ownership, "PUBLIC");
    EXPECT_FALSE(jfk->ctaf_mhz.has_value());
    EXPECT_FALSE(jfk->closed());
    const auto* closed = find(batch.records, [](const auto& a) { return a.faa_id == "45AK"; });
    ASSERT_NE(closed, nullptr);
    EXPECT_TRUE(closed->closed());
    const auto* guam = find(batch.records, [](const auto& a) { return a.faa_id == "GUM"; });
    ASSERT_NE(guam, nullptr);
    EXPECT_GT(guam->position.lon, 0.0);
}

TEST(Subscription, QuarantinesAFrequencyOutsideEveryAirBand) {
    const auto batch =
        aerodata::parse_airport_file(fixture("nasr_subscription/APT.txt"), kValidator);
    ASSERT_EQ(batch.quarantine.size(), 1u);
    EXPECT_EQ(batch.quarantine.front().record_id, "07AL");
    ASSERT_EQ(batch.quarantine.front().defects.size(), 1u);
    EXPECT_EQ(batch.quarantine.front().defects.front().rule, "ctaf_range");
}

TEST(Subscription, ReadsNavaidUnitsChannelsAndStatus) {
    const auto batch =
        aerodata::parse_navaid_file(fixture("nasr_subscription/NAV.txt"), kValidator);
    EXPECT_TRUE(batch.quarantine.empty());
    ASSERT_EQ(batch.records.size(), 6u);
    const auto by_ident = [&](const std::string& ident) {
        return find(batch.records, [&](const auto& n) { return n.ident == ident; });
    };
    EXPECT_EQ(by_ident("JFK")->type, aerodata::NavaidType::VOR_DME);
    EXPECT_EQ(by_ident("JFK")->frequency_khz, 115900);  // listed as 115.90 MHz
    EXPECT_EQ(by_ident("ANI")->frequency_khz, 359);     // listed in kHz
    EXPECT_EQ(by_ident("ADK")->frequency_khz, 530);
    EXPECT_EQ(by_ident("JDL")->frequency_khz, 75000);  // fan marker, no frequency listed
    EXPECT_EQ(by_ident("NUD")->frequency_khz, 0);      // TACAN with a channel only
    EXPECT_EQ(by_ident("NUD")->channel, "77X");
    EXPECT_TRUE(by_ident("AMF")->decommissioned());
    EXPECT_FALSE(by_ident("ANI")->decommissioned());
}

TEST(Subscription, ReadsFixesOfAnyIdentLength) {
    const auto batch =
        aerodata::parse_waypoint_file(fixture("nasr_subscription/FIX.txt"), kValidator);
    EXPECT_TRUE(batch.quarantine.empty());
    ASSERT_EQ(batch.records.size(), 3u);
    const auto* named = find(batch.records, [](const auto& f) { return f.ident == "GEORGETOWN"; });
    ASSERT_NE(named, nullptr);
    EXPECT_NEAR(named->position.lat, 38.9299, 1e-4);
    EXPECT_THROW(aerodata::parse_waypoint_file(fixture("nasr_nav.txt"), kValidator),
                 std::runtime_error);
}

TEST(Subscription, KeepsRegionalAirwaysApartAndSkipsBorderPoints) {
    const auto batch =
        aerodata::parse_airway_file(fixture("nasr_subscription/AWY.txt"), kValidator);
    EXPECT_TRUE(batch.quarantine.empty());
    ASSERT_EQ(batch.records.size(), 3u);
    EXPECT_EQ(batch.records[0].record_id(), "V473");
    EXPECT_EQ(batch.records[1].record_id(), "V473/A");
    ASSERT_EQ(batch.records[1].sequence.size(), 3u);
    EXPECT_EQ(batch.records[1].sequence[1].ident, "FLIPS");
    EXPECT_EQ(batch.records[2].type, aerodata::AirwayType::Jet);
    EXPECT_EQ(batch.records[2].sequence.size(), 2u);
    EXPECT_EQ(batch.points_without_position, 1u);
}

class PublishSubscription : public ::testing::Test {
   protected:
    void SetUp() override {
        request.cycle_id = "2026-CYCLE-13";
        request.effective_date = "2026-12-24";
        request.output_path =
            (std::filesystem::temp_directory_path() / "aerodata-subscription-test.db").string();
        request.apt_path = fixture("nasr_subscription/APT.txt");
        request.nav_path = fixture("nasr_subscription/NAV.txt");
        request.awy_path = fixture("nasr_subscription/AWY.txt");
        request.fix_path = fixture("nasr_subscription/FIX.txt");
        request.metar_path = fixture("metar_cycle1.txt");
        request.taf_path = fixture("taf_cycle1.txt");
    }
    void TearDown() override { std::filesystem::remove(request.output_path); }

    aerodata::PublishRequest request;
};

TEST_F(PublishSubscription, KeepsClosedAndDecommissionedRecordsOutOfTheIndexes) {
    const auto summary = aerodata::publish_release(request);
    EXPECT_EQ(summary.airports, 4u);
    EXPECT_EQ(summary.fixes, 3u);
    aerodata::Sqlite database(request.output_path);
    const auto count = [&](const std::string& table) {
        aerodata::Statement select(database, "SELECT count(*) FROM " + table);
        select.step();
        return select.column_int(0);
    };
    EXPECT_EQ(count("airports"), 4);
    EXPECT_EQ(count("airports_rtree"), 3);
    EXPECT_EQ(count("navaids"), 6);
    EXPECT_EQ(count("navaids_rtree"), 3);
    EXPECT_EQ(count("fixes_rtree"), 3);
}

TEST_F(PublishSubscription, RefusesToFileACycleUnderAnotherDate) {
    request.effective_date = "2026-11-26";
    EXPECT_THROW(aerodata::publish_release(request), std::runtime_error);
}

}  // namespace
