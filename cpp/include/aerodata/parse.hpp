#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "aerodata/types.hpp"
#include "aerodata/validation.hpp"

namespace aerodata {

/** Shared result container for a source file parse. */
template <typename T>
struct ParseBatch {
    std::vector<T> records;
    std::vector<QuarantinedRecord> quarantine;
    std::size_t lines_read = 0;
    std::size_t records_attempted = 0;
    std::size_t points_without_position = 0;  // airway border crossings, not defects
};

struct RefDate {
    int year = 1970;
    int month = 1;
    int day = 1;
};

struct WxBatch {
    std::vector<Metar> metars;
    std::vector<Taf> tafs;
    std::vector<QuarantinedRecord> quarantine;
    std::size_t lines_read = 0;
    std::size_t records_attempted = 0;
};

}  // namespace aerodata
