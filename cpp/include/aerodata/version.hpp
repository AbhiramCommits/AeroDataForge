#pragma once

#include <string>

namespace aerodata {

inline constexpr const char* kVersion = "0.1.0";
inline constexpr const char* kSchemaVersion = "1";

/** Semantic version of the AeroDataForge binary. */
const std::string& version();

}  // namespace aerodata
