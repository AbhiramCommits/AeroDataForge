#pragma once

#include <string>

namespace aerodata {

/** Lower-case hex SHA-256 of the given bytes. */
std::string sha256_hex(const std::string& bytes);

/** Lower-case hex SHA-256 of a file's contents. */
std::string sha256_file(const std::string& path);

}  // namespace aerodata
