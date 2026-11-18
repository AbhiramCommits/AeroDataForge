#include <gtest/gtest.h>

#include <string>

#include "aerodata/sha256.hpp"

TEST(Sha256, MatchesKnownVectors) {
    EXPECT_EQ(aerodata::sha256_hex(""),
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_EQ(aerodata::sha256_hex("abc"),
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    EXPECT_EQ(aerodata::sha256_hex("The quick brown fox jumps over the lazy dog"),
              "d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592");
}

TEST(Sha256, HandlesMultiBlockInput) {
    const std::string message(1000, 'a');
    // echo -n $(python3 -c "print('a'*1000, end='')") | sha256sum
    EXPECT_EQ(aerodata::sha256_hex(message),
              "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3");
}

#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include "aerodata/publish.hpp"
#include "aerodata/sqlite.hpp"

namespace {

class TempDirectory {
   public:
    TempDirectory() {
        path_ = std::filesystem::temp_directory_path() /
                ("aerodata-publish-" + std::to_string(::getpid()) + "-" +
                 std::to_string(counter_++));
        std::filesystem::create_directories(path_);
    }
    ~TempDirectory() {
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }
    [[nodiscard]] std::string file(const std::string& name) const {
        return (path_ / name).string();
    }

   private:
    std::filesystem::path path_;
    static inline int counter_ = 0;
};

std::string fixture(const std::string& name) {
    return std::string(AERODATA_FIXTURES_DIR) + "/" + name;
}

aerodata::PublishRequest request(const std::string& cycle, const std::string& effective,
                                 const std::string& metar, const std::string& taf,
                                 const std::string& output) {
    aerodata::PublishRequest value;
    value.cycle_id = cycle;
    value.effective_date = effective;
    value.apt_path = fixture("nasr_apt.txt");
    value.nav_path = fixture("nasr_nav.txt");
    value.awy_path = fixture("nasr_awy.txt");
    value.metar_path = fixture(metar);
    value.taf_path = fixture(taf);
    value.output_path = output;
    return value;
}

std::string meta_value(aerodata::Sqlite& database, const std::string& key) {
    aerodata::Statement query(database, "SELECT value FROM release_meta WHERE key = ?");
    query.bind(1, key);
    if (!query.step()) {
        return {};
    }
    return query.column_text(0);
}

int scalar_int(aerodata::Sqlite& database, const std::string& sql) {
    aerodata::Statement query(database, sql);
    return query.step() ? query.column_int(0) : -1;
}

}  // namespace

TEST(Publish, WritesCompleteCycleOneRelease) {
    TempDirectory directory;
    const std::string output = directory.file("2026-CYCLE-11/aerodata.db");
    const auto summary = aerodata::publish_release(
        request("2026-CYCLE-11", "2026-10-29", "metar_cycle1.txt", "taf_cycle1.txt", output));

    EXPECT_EQ(summary.airports, 40u);
    EXPECT_EQ(summary.navaids, 25u);
    EXPECT_EQ(summary.airways, 15u);
    EXPECT_EQ(summary.metars, 54u);
    EXPECT_EQ(summary.tafs, 12u);
    EXPECT_EQ(summary.quarantine, 0u);
    EXPECT_EQ(summary.records_attempted, 146u);
    EXPECT_DOUBLE_EQ(summary.quarantine_rate, 0.0);

    aerodata::Sqlite database(output, SQLITE_OPEN_READONLY);
    EXPECT_EQ(meta_value(database, "schema_version"), "1");
    EXPECT_EQ(meta_value(database, "cycle_id"), "2026-CYCLE-11");
    EXPECT_EQ(meta_value(database, "effective_date"), "2026-10-29");
    EXPECT_EQ(scalar_int(database, "SELECT COUNT(*) FROM airports"), 40);
    EXPECT_EQ(scalar_int(database, "SELECT COUNT(*) FROM navaids"), 25);
    EXPECT_EQ(scalar_int(database, "SELECT COUNT(*) FROM airways"), 15);
    EXPECT_EQ(scalar_int(database, "SELECT COUNT(*) FROM airway_fixes"), 59);
    EXPECT_EQ(scalar_int(database, "SELECT COUNT(*) FROM metars"), 54);
    EXPECT_EQ(scalar_int(database, "SELECT COUNT(*) FROM tafs"), 12);
    EXPECT_EQ(scalar_int(database, "SELECT COUNT(*) FROM quarantine"), 0);
    EXPECT_EQ(scalar_int(database, "SELECT COUNT(*) FROM airports_rtree"), 40);
    EXPECT_EQ(scalar_int(database, "SELECT COUNT(*) FROM navaids_rtree"), 25);
    EXPECT_EQ(scalar_int(database, "SELECT COUNT(*) FROM airports WHERE faa_id = 'MSP'"), 1);

    const auto counts = nlohmann::json::parse(meta_value(database, "counts"));
    EXPECT_EQ(counts["airports"], 40);
    EXPECT_EQ(counts["tafs"], 12);
    const auto checksums = nlohmann::json::parse(meta_value(database, "source_checksums"));
    EXPECT_EQ(checksums.size(), 5u);
    EXPECT_EQ(checksums["nasr_apt.txt"].get<std::string>().size(), 64u);
}

TEST(Publish, StoresCycleTwoQuarantineWithDefects) {
    TempDirectory directory;
    const std::string output = directory.file("2026-CYCLE-12/aerodata.db");
    const auto summary = aerodata::publish_release(
        request("2026-CYCLE-12", "2026-11-26", "metar_cycle2.txt", "taf_cycle2.txt", output));

    EXPECT_EQ(summary.metars, 56u);
    EXPECT_EQ(summary.tafs, 12u);
    EXPECT_EQ(summary.quarantine, 3u);
    EXPECT_EQ(summary.records_attempted, 151u);
    EXPECT_NEAR(summary.quarantine_rate, 3.0 / 151.0, 1e-12);

    aerodata::Sqlite database(output, SQLITE_OPEN_READONLY);
    EXPECT_EQ(scalar_int(database, "SELECT COUNT(*) FROM quarantine"), 3);
    EXPECT_EQ(scalar_int(database,
                         "SELECT COUNT(*) FROM quarantine WHERE defects_json LIKE '%altimeter_range%'"),
              1);
    EXPECT_EQ(scalar_int(database,
                         "SELECT COUNT(*) FROM quarantine WHERE defects_json LIKE '%gust_speed_range%'"),
              1);
    EXPECT_EQ(scalar_int(database,
                         "SELECT COUNT(*) FROM quarantine WHERE defects_json LIKE '%taf_validity_range%'"),
              1);
    EXPECT_EQ(meta_value(database, "quarantine_rate"), "0.0198675496689");
}
