#include <gtest/gtest.h>

#include "aerodata/version.hpp"

TEST(Version, ReportsSchemaVersion) {
    EXPECT_EQ(aerodata::version(), "0.1.0");
    EXPECT_STREQ(aerodata::kSchemaVersion, "1");
}
