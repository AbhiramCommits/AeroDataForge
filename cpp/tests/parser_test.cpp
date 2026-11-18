#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

#include "aerodata/nasr_parser.hpp"

namespace {

using aerodata::parse_dms;

std::string fixture(const std::string& name) {
    return std::string(AERODATA_FIXTURES_DIR) + "/" + name;
}

class TempFile {
   public:
    explicit TempFile(const std::string& contents) {
        path_ = std::filesystem::temp_directory_path() /
                ("aerodata-test-" + std::to_string(::getpid()) + "-" +
                 std::to_string(counter_++) + ".txt");
        std::ofstream out(path_);
        out << contents;
    }
    ~TempFile() {
        std::error_code error;
        std::filesystem::remove(path_, error);
    }
    [[nodiscard]] std::string path() const { return path_.string(); }

   private:
    std::filesystem::path path_;
    static inline int counter_ = 0;
};

TEST(DmsParsing, DecodesNorthWestCoordinates) {
    const auto lat = parse_dms("45-04-26.2000N");
    ASSERT_TRUE(lat.value.has_value());
    EXPECT_NEAR(*lat.value, 45.073944, 1e-6);

    const auto lon = parse_dms("093-13-15.5000W");
    ASSERT_TRUE(lon.value.has_value());
    EXPECT_NEAR(*lon.value, -93.220972, 1e-6);
}

TEST(DmsParsing, HandlesSouthAndEast) {
    const auto lat = parse_dms("33-56-33.3000S");
    ASSERT_TRUE(lat.value.has_value());
    EXPECT_NEAR(*lat.value, -33.942583, 1e-6);
    const auto lon = parse_dms("151-10-48.0000E");
    ASSERT_TRUE(lon.value.has_value());
    EXPECT_NEAR(*lon.value, 151.18, 1e-6);
}

TEST(DmsParsing, RejectsBadMinutesAndSeconds) {
    EXPECT_FALSE(parse_dms("45-60-00.0000N").value.has_value());
    EXPECT_FALSE(parse_dms("45-04-60.0000N").value.has_value());
    EXPECT_FALSE(parse_dms("45-04-26.2000X").value.has_value());
    EXPECT_FALSE(parse_dms("bogus").value.has_value());
}

TEST(DmsParsing, EnforcesHemisphereLimits) {
    EXPECT_TRUE(parse_dms("90-00-00.0000N").value.has_value());
    EXPECT_FALSE(parse_dms("90-00-00.0001N").value.has_value());
    EXPECT_TRUE(parse_dms("180-00-00.0000W").value.has_value());
    EXPECT_FALSE(parse_dms("180-00-00.0001W").value.has_value());
}

TEST(FixedWidth, ColumnBoundariesExtractDocumentedFields) {
    const std::string line = "APTMSP KMSPMINNEAPOLIS-SAINT PAUL INTL/WOLD-CHAMBERLAIN        MN"
                             "44-52-59.7000N093-13-15.5000W    841PUBLIC          118.700  4"
                             "20261029";
    ASSERT_EQ(line.size(), aerodata::kAptRecordWidth);
    EXPECT_EQ(aerodata::trim(aerodata::field(line, aerodata::kAptColumns[1])), "MSP");
    EXPECT_EQ(aerodata::trim(aerodata::field(line, aerodata::kAptColumns[2])), "KMSP");
    EXPECT_EQ(aerodata::trim(aerodata::field(line, aerodata::kAptColumns[6])), "093-13-15.5000W");
    EXPECT_EQ(aerodata::trim(aerodata::field(line, aerodata::kAptColumns[7])), "841");
    EXPECT_EQ(aerodata::trim(aerodata::field(line, aerodata::kAptColumns[10])), "4");
}

TEST(NasrAirports, ParsesEveryFixtureRecord) {
    const aerodata::Validator validator;
    const auto batch = aerodata::parse_airport_file(fixture("nasr_apt.txt"), validator);
    EXPECT_EQ(batch.lines_read, 40u);
    EXPECT_EQ(batch.records_attempted, 40u);
    ASSERT_EQ(batch.records.size(), 40u);
    EXPECT_TRUE(batch.quarantine.empty());

    const auto& msp = batch.records.front();
    EXPECT_EQ(msp.faa_id, "MSP");
    ASSERT_TRUE(msp.icao_id.has_value());
    EXPECT_EQ(*msp.icao_id, "KMSP");
    EXPECT_NEAR(msp.position.lat, 44.88325, 1e-5);
    EXPECT_NEAR(msp.position.lon, -93.220972, 1e-5);
    EXPECT_EQ(msp.elevation_ft, 841);
    ASSERT_TRUE(msp.ctaf_mhz.has_value());
    EXPECT_NEAR(*msp.ctaf_mhz, 118.700, 1e-9);
    EXPECT_EQ(msp.runway_count, 4);
}

TEST(NasrAirports, QuarantinesTruncatedLineWithReason) {
    const std::string truncated = "APTMSP KMSPMINNEAPOLIS-SAINT PAUL";
    TempFile file(truncated + "\n");
    const aerodata::Validator validator;
    const auto batch = aerodata::parse_airport_file(file.path(), validator);
    EXPECT_TRUE(batch.records.empty());
    ASSERT_EQ(batch.quarantine.size(), 1u);
    EXPECT_EQ(batch.quarantine.front().record_id, "MSP");
    const auto& defects = batch.quarantine.front().defects;
    ASSERT_FALSE(defects.empty());
    EXPECT_EQ(defects.front().rule, "fixed_width_length");
}

TEST(NasrAirports, QuarantinesOverlongContent) {
    std::string line = "APTMSP KMSPMINNEAPOLIS-SAINT PAUL INTL/WOLD-CHAMBERLAIN        MN"
                       "44-52-59.7000N093-13-15.5000W    841PUBLIC          118.700  4"
                       "20261029";
    line += "EXTRA";
    TempFile file(line + "\n");
    const aerodata::Validator validator;
    const auto batch = aerodata::parse_airport_file(file.path(), validator);
    ASSERT_EQ(batch.quarantine.size(), 1u);
    bool found = false;
    for (const auto& defect : batch.quarantine.front().defects) {
        found = found || defect.rule == "fixed_width_overflow";
    }
    EXPECT_TRUE(found);
}

TEST(NasrAirports, QuarantinesBadCoordinatesAndElevation) {
    std::string line = "APTMSP KMSPMINNEAPOLIS-SAINT PAUL INTL/WOLD-CHAMBERLAIN        MN"
                       "45-99-59.7000N093-13-15.5000W  ABCDE PUBLIC          118.700  4"
                       "20261029";
    TempFile file(line + "\n");
    const aerodata::Validator validator;
    const auto batch = aerodata::parse_airport_file(file.path(), validator);
    ASSERT_EQ(batch.quarantine.size(), 1u);
    const auto& defects = batch.quarantine.front().defects;
    bool dms_error = false;
    bool int_error = false;
    for (const auto& defect : defects) {
        dms_error = dms_error || defect.rule == "dms_parse";
        int_error = int_error || defect.rule == "integer_parse";
    }
    EXPECT_TRUE(dms_error);
    EXPECT_TRUE(int_error);
}

TEST(NasrNavaids, ParsesAllTypesAndOptionalVariation) {
    const aerodata::Validator validator;
    const auto batch = aerodata::parse_navaid_file(fixture("nasr_nav.txt"), validator);
    ASSERT_EQ(batch.records.size(), 25u);
    EXPECT_TRUE(batch.quarantine.empty());
    bool saw_ndb = false;
    bool saw_tacan = false;
    bool saw_dme = false;
    for (const auto& navaid : batch.records) {
        saw_ndb = saw_ndb || navaid.type == aerodata::NavaidType::NDB;
        saw_tacan = saw_tacan || navaid.type == aerodata::NavaidType::TACAN;
        saw_dme = saw_dme || navaid.type == aerodata::NavaidType::DME;
    }
    EXPECT_TRUE(saw_ndb);
    EXPECT_TRUE(saw_tacan);
    EXPECT_TRUE(saw_dme);
    const auto& msp = batch.records.front();
    EXPECT_EQ(msp.ident, "MSP");
    EXPECT_EQ(msp.frequency_khz, 115300);
    ASSERT_TRUE(msp.magnetic_variation_deg.has_value());
    EXPECT_DOUBLE_EQ(*msp.magnetic_variation_deg, 3.0);
}

TEST(NasrNavaids, ParsesWestMagneticVariationAsNegative) {
    const aerodata::Validator validator;
    const auto batch = aerodata::parse_navaid_file(fixture("nasr_nav.txt"), validator);
    for (const auto& navaid : batch.records) {
        if (navaid.ident == "JFK") {
            ASSERT_TRUE(navaid.magnetic_variation_deg.has_value());
            EXPECT_DOUBLE_EQ(*navaid.magnetic_variation_deg, -13.0);
            return;
        }
    }
    FAIL() << "JFK navaid not found";
}

TEST(NasrAirways, ParsesHeadersAndFixes) {
    const aerodata::Validator validator;
    const auto batch = aerodata::parse_airway_file(fixture("nasr_awy.txt"), validator);
    ASSERT_EQ(batch.records.size(), 15u);
    EXPECT_TRUE(batch.quarantine.empty());
    std::size_t fixes = 0;
    for (const auto& airway : batch.records) {
        fixes += airway.sequence.size();
        EXPECT_FALSE(airway.sequence.empty());
    }
    EXPECT_EQ(fixes, 59u);
    EXPECT_EQ(batch.lines_read, 74u);
    EXPECT_EQ(batch.records.front().designator, "V2");
    EXPECT_EQ(batch.records.front().type, aerodata::AirwayType::Victor);
}

TEST(NasrAirways, QuarantinesFixCountMismatch) {
    std::string contents =
        "AWYV999 VICTOR  3020261029\n"
        "FIXV999   1MSP   44-54-06.0000N093-13-56.0000W\n"
        "FIXV999   2GEP   45-08-42.0000N093-22-25.0000W\n";
    TempFile file(contents);
    const aerodata::Validator validator;
    const auto batch = aerodata::parse_airway_file(file.path(), validator);
    EXPECT_TRUE(batch.records.empty());
    ASSERT_EQ(batch.quarantine.size(), 1u);
    bool mismatch = false;
    for (const auto& defect : batch.quarantine.front().defects) {
        mismatch = mismatch || defect.rule == "fix_count_mismatch";
    }
    EXPECT_TRUE(mismatch);
}

}  // namespace
