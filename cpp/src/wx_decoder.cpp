#include "aerodata/wx_decoder.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <regex>
#include <sstream>
#include <stdexcept>

#include "aerodata/nasr_parser.hpp"

namespace aerodata {
namespace {

struct Tokenized {
    std::vector<std::string> tokens;
    std::string raw;
};

Tokenized tokenize(const std::string& raw_text) {
    Tokenized result;
    result.raw = trim(raw_text);
    std::istringstream stream(result.raw);
    std::string token;
    while (stream >> token) {
        std::transform(token.begin(), token.end(), token.begin(),
                       [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        result.tokens.push_back(token);
    }
    return result;
}

bool is_leap(int year) {
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

int days_in_month(int year, int month) {
    static constexpr std::array<int, 12> kDays{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) {
        return 0;
    }
    if (month == 2 && is_leap(year)) {
        return 29;
    }
    return kDays[static_cast<std::size_t>(month - 1)];
}

// Howard Hinnant's civil-date algorithms; days are relative to 1970-01-01.
long long days_from_civil(int year, int month, int day) {
    year -= month <= 2;
    const long long era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(year - era * 400);
    const unsigned doy =
        static_cast<unsigned>((153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1);
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<long long>(doe) - 719468;
}

struct Civil {
    int year;
    int month;
    int day;
};

Civil civil_from_days(long long days) {
    days += 719468;
    const long long era = (days >= 0 ? days : days - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(days - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const long long y = static_cast<long long>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m = mp + (mp < 10 ? 3 : -9);
    return {static_cast<int>(y + (m <= 2)), static_cast<int>(m), static_cast<int>(d)};
}

std::string iso_from_days(long long days, int hour, int minute) {
    const Civil civil = civil_from_days(days);
    std::ostringstream out;
    out << std::setfill('0') << std::setw(4) << civil.year << '-' << std::setw(2) << civil.month
        << '-' << std::setw(2) << civil.day << 'T' << std::setw(2) << hour << ':' << std::setw(2)
        << minute << ":00Z";
    return out.str();
}

std::optional<std::string> resolve_time(int day, int hour, int minute, const RefDate& reference,
                                        bool allow_hour_24, std::string& error) {
    if (day < 1 || day > 31) {
        error = "day " + std::to_string(day) + " is outside [1, 31]";
        return std::nullopt;
    }
    const bool hour_24 = hour == 24 && minute == 0;
    if (hour > 23 && !(allow_hour_24 && hour_24)) {
        error = "hour " + std::to_string(hour) + " is outside [0, 23]" +
                (allow_hour_24 ? " (24:00 is allowed only as a period end)" : "");
        return std::nullopt;
    }
    if (minute < 0 || minute > 59) {
        error = "minute " + std::to_string(minute) + " is outside [0, 59]";
        return std::nullopt;
    }
    if (!allow_hour_24 && hour == 24) {
        error = "hour 24 is not valid for this group";
        return std::nullopt;
    }

    const long long reference_days =
        days_from_civil(reference.year, reference.month, reference.day);
    std::optional<long long> best_days;
    long long best_delta = 0;
    for (int offset = -1; offset <= 1; ++offset) {
        int year = reference.year;
        int month = reference.month + offset;
        if (month < 1) {
            month += 12;
            --year;
        } else if (month > 12) {
            month -= 12;
            ++year;
        }
        if (day > days_in_month(year, month)) {
            continue;
        }
        const long long candidate = days_from_civil(year, month, day);
        const long long delta = std::llabs(candidate - reference_days);
        if (!best_days || delta < best_delta) {
            best_days = candidate;
            best_delta = delta;
        }
    }
    if (!best_days) {
        error = "day " + std::to_string(day) + " does not exist near the reference month";
        return std::nullopt;
    }
    long long days = *best_days;
    int normalized_hour = hour;
    if (hour == 24) {
        days += 1;
        normalized_hour = 0;
    }
    return iso_from_days(days, normalized_hour, minute);
}

struct Wind {
    std::optional<int> direction;
    bool variable = false;
    std::optional<int> speed_kt;
    std::optional<int> gust_kt;
    bool matched = false;
};

Wind parse_wind(const std::string& token) {
    static const std::regex pattern(
        R"(^(VRB|[0-9]{3})P?([0-9]{2,3})(?:GP?([0-9]{2,3}))?(KT|MPS)$)");
    std::smatch match;
    Wind wind;
    if (!std::regex_match(token, match, pattern)) {
        return wind;
    }
    wind.matched = true;
    if (match[1].str() == "VRB") {
        wind.variable = true;
    } else {
        wind.direction = std::stoi(match[1].str());
    }
    int speed = std::stoi(match[2].str());
    if (match[4].str() == "MPS") {
        speed = static_cast<int>(std::lround(speed * 1.943844));
    }
    wind.speed_kt = speed;
    if (match[3].matched) {
        int gust = std::stoi(match[3].str());
        if (match[4].str() == "MPS") {
            gust = static_cast<int>(std::lround(gust * 1.943844));
        }
        wind.gust_kt = gust;
    }
    return wind;
}

std::optional<double> parse_fraction(const std::string& text) {
    const std::size_t slash = text.find('/');
    if (slash == std::string::npos) {
        return std::nullopt;
    }
    const std::string numerator = text.substr(0, slash);
    const std::string denominator = text.substr(slash + 1);
    if (numerator.empty() || denominator.empty()) {
        return std::nullopt;
    }
    char* end = nullptr;
    const double num = std::strtod(numerator.c_str(), &end);
    if (end == nullptr || *end != '\0') {
        return std::nullopt;
    }
    const double den = std::strtod(denominator.c_str(), &end);
    if (end == nullptr || *end != '\0' || den == 0.0) {
        return std::nullopt;
    }
    return num / den;
}

struct Visibility {
    std::optional<double> sm;
    bool cavok = false;
    bool matched = false;
};

/** Parse a single SM token such as 10SM, P6SM, M1/4SM, 1/2SM. */
std::optional<double> parse_sm_token(const std::string& token) {
    if (token.size() < 3 || token.substr(token.size() - 2) != "SM") {
        return std::nullopt;
    }
    std::string body = token.substr(0, token.size() - 2);
    bool less_than = false;
    if (!body.empty() && (body.front() == 'M' || body.front() == 'P')) {
        less_than = body.front() == 'M';
        body = body.substr(1);
    }
    if (body.empty()) {
        return std::nullopt;
    }
    std::optional<double> value;
    if (body.find('/') != std::string::npos) {
        value = parse_fraction(body);
    } else {
        char* end = nullptr;
        const double parsed = std::strtod(body.c_str(), &end);
        if (end != nullptr && *end == '\0') {
            value = parsed;
        }
    }
    (void)less_than;  // M/P qualifiers are retained as a floor/ceiling, not a defect.
    return value;
}

Visibility parse_visibility(const std::vector<std::string>& tokens, std::size_t& index) {
    Visibility result;
    const std::string& token = tokens[index];
    if (token == "CAVOK") {
        result.cavok = true;
        result.sm = 6.2;  // 10 km, expressed in statute miles
        result.matched = true;
        return result;
    }
    if (const auto direct = parse_sm_token(token)) {
        result.sm = direct;
        result.matched = true;
        return result;
    }
    // "1 1/2SM": a whole-mile token followed by a fraction token.
    if (index + 1 < tokens.size() && !token.empty() &&
        token.find_first_not_of("0123456789") == std::string::npos &&
        tokens[index + 1].size() > 2 &&
        tokens[index + 1].substr(tokens[index + 1].size() - 2) == "SM" &&
        tokens[index + 1].find('/') != std::string::npos) {
        const auto fraction = parse_sm_token(tokens[index + 1]);
        if (fraction) {
            result.sm = std::stod(token) + *fraction;
            result.matched = true;
            ++index;
            return result;
        }
    }
    // Whole kilometres, used by some automatic stations (e.g. 20KM).
    if (token.size() > 2 && token.size() <= 4 && token.substr(token.size() - 2) == "KM" &&
        token.find_first_not_of("0123456789") == token.size() - 2) {
        result.sm = std::stod(token.substr(0, token.size() - 2)) / 1.609344;
        result.matched = true;
        return result;
    }
    // Four-digit metre visibility (e.g. 9999), or 9999NDV from an automatic station.
    const std::string digits =
        token.size() == 7 && token.substr(4) == "NDV" ? token.substr(0, 4) : token;
    if (digits.size() == 4 && digits.find_first_not_of("0123456789") == std::string::npos) {
        const int meters = std::stoi(digits);
        if (meters >= 0 && meters <= 9999) {
            result.sm = meters / 1609.344;
            result.matched = true;
        }
    }
    return result;
}

std::optional<CloudLayer> parse_cloud(const std::string& token) {
    static const std::regex pattern(R"(^(FEW|SCT|BKN|OVC|VV)([0-9]{3})(CB|TCU|///)?$)");
    std::smatch match;
    if (!std::regex_match(token, match, pattern)) {
        return std::nullopt;
    }
    const auto cover = cloud_cover_from_string(match[1].str());
    if (!cover) {
        return std::nullopt;
    }
    return CloudLayer{*cover, std::stoi(match[2].str()) * 100};
}

std::optional<double> parse_temperature_value(const std::string& token) {
    if (token == "//" || token.empty()) {
        return std::nullopt;
    }
    bool negative = false;
    std::string body = token;
    if (body.front() == 'M') {
        negative = true;
        body = body.substr(1);
    }
    if (body.size() != 2 || body.find_first_not_of("0123456789") != std::string::npos) {
        return std::nullopt;
    }
    const double value = std::stod(body);
    return negative ? -value : value;
}

bool parse_temperature_pair(const std::string& token, std::optional<double>& temp,
                            std::optional<double>& dewpoint, bool& matched) {
    matched = false;
    static const std::regex pattern(R"(^(M?[0-9]{2}|//)/(M?[0-9]{2}|//)?$)");
    if (!std::regex_match(token, pattern)) {
        return false;
    }
    matched = true;
    const std::size_t slash = token.find('/');
    temp = parse_temperature_value(token.substr(0, slash));
    if (slash + 1 < token.size()) {
        dewpoint = parse_temperature_value(token.substr(slash + 1));
    }
    return true;
}

std::optional<double> parse_altimeter(const std::string& token) {
    static const std::regex a_pattern(R"(^A([0-9]{4})$)");
    static const std::regex q_pattern(R"(^Q([0-9]{4})$)");
    std::smatch match;
    if (std::regex_match(token, match, a_pattern)) {
        return std::stod(match[1].str()) / 100.0;
    }
    if (std::regex_match(token, match, q_pattern)) {
        return std::stod(match[1].str()) * 0.0295299830714;
    }
    return std::nullopt;
}

void add_defect(std::vector<Defect>& defects, const std::string& record_id,
                const std::string& field_name, const std::string& rule, const std::string& detail) {
    defects.push_back(Defect{record_id, field_name, rule, Severity::Error, detail});
}

std::string find_station(const Tokenized& tokenized, std::size_t& index) {
    while (index < tokenized.tokens.size() &&
           (tokenized.tokens[index] == "METAR" || tokenized.tokens[index] == "SPECI" ||
            tokenized.tokens[index] == "TAF" || tokenized.tokens[index] == "AMD" ||
            tokenized.tokens[index] == "COR")) {
        ++index;
    }
    if (index >= tokenized.tokens.size()) {
        return {};
    }
    return tokenized.tokens[index++];
}

std::optional<std::string> parse_metar_timestamp(const std::string& token, const RefDate& reference,
                                                 std::vector<Defect>& defects,
                                                 const std::string& record_id) {
    static const std::regex pattern(R"(^([0-9]{2})([0-9]{2})([0-9]{2})Z$)");
    std::smatch match;
    if (!std::regex_match(token, match, pattern)) {
        return std::nullopt;
    }
    std::string error;
    const auto iso = resolve_time(std::stoi(match[1].str()), std::stoi(match[2].str()),
                                  std::stoi(match[3].str()), reference, false, error);
    if (!iso) {
        add_defect(defects, record_id, "observation_time", "metar_time_range", error);
    }
    return iso;
}

std::vector<std::string> read_weather_lines(const std::string& path) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("cannot open source file: " + path);
    }
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(input, line)) {
        lines.push_back(line);
    }
    return lines;
}

void apply_wind(Wind wind, std::optional<int>& direction, bool& variable, std::optional<int>& speed,
                std::optional<int>& gust) {
    direction = wind.direction;
    variable = wind.variable;
    speed = wind.speed_kt;
    gust = wind.gust_kt;
}

}  // namespace

RefDate today_utc() {
    const std::time_t now = std::time(nullptr);
    std::tm utc{};
#if defined(_WIN32)
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    return RefDate{utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday};
}

bool looks_like_taf(const std::string& line) {
    static const std::regex period(R"((^| )([0-9]{4})/([0-9]{4})( |$))");
    return std::regex_search(line, period);
}

std::optional<Metar> decode_metar(const std::string& raw_text, const RefDate& reference,
                                  std::vector<Defect>& defects) {
    const Tokenized tokenized = tokenize(raw_text);
    if (tokenized.tokens.empty()) {
        add_defect(defects, "empty", "record", "empty_record", "blank METAR line");
        return std::nullopt;
    }
    std::size_t index = 0;
    Metar metar;
    metar.station = find_station(tokenized, index);
    metar.raw_text = tokenized.raw;
    const std::string id = metar.station.empty() ? "unknown" : metar.station;
    if (metar.station.empty()) {
        add_defect(defects, id, "station", "required_field", "METAR station is missing");
        return std::nullopt;
    }

    bool have_time = false;
    bool have_temperature = false;  // a later "///" group must not blank the reading
    while (index < tokenized.tokens.size()) {
        const std::string& token = tokenized.tokens[index];
        // A trend forecast after the observation must not overwrite the observed values.
        if (token == "RMK" || token == "TEMPO" || token == "BECMG" || token == "NOSIG") {
            break;
        }
        if (token == "AUTO") {
            metar.is_auto = true;
            ++index;
            continue;
        }
        if (token == "COR" || token == "NOSPEC") {
            ++index;
            continue;
        }
        if (!have_time) {
            if (const auto iso = parse_metar_timestamp(token, reference, defects, id)) {
                metar.observation_time = *iso;
                have_time = true;
                ++index;
                continue;
            }
        }
        const Wind wind = parse_wind(token);
        if (wind.matched) {
            apply_wind(wind, metar.wind_dir_deg, metar.wind_variable, metar.wind_kt, metar.gust_kt);
            ++index;
            continue;
        }
        const Visibility visibility =
            metar.visibility_sm ? Visibility{} : parse_visibility(tokenized.tokens, index);
        if (visibility.matched) {
            metar.visibility_sm = visibility.sm;
            metar.is_cavok = visibility.cavok;
            ++index;
            continue;
        }
        if (const auto cloud = parse_cloud(token)) {
            metar.clouds.push_back(*cloud);
            ++index;
            continue;
        }
        if (token == "SKC" || token == "CLR" || token == "NSC" || token == "NCD") {
            metar.sky_clear = true;
            ++index;
            continue;
        }
        std::optional<double> temp;
        std::optional<double> dewpoint;
        bool temp_matched = false;
        if (!have_temperature) {
            parse_temperature_pair(token, temp, dewpoint, temp_matched);
        }
        if (temp_matched) {
            have_temperature = temp.has_value();
            metar.temp_c = temp;
            metar.dewpoint_c = dewpoint;
            ++index;
            continue;
        }
        if (const auto altimeter = parse_altimeter(token)) {
            metar.altimeter_inhg = altimeter;
            ++index;
            continue;
        }
        // Anything else is a present-weather group or an informational code.
        ++index;
    }

    if (!have_time) {
        add_defect(defects, id, "observation_time", "required_group",
                   "METAR has no DDHHMMZ observation time");
        return std::nullopt;
    }
    metar.flight_category = derive_flight_category(metar.visibility_sm, metar.clouds);
    return metar;
}

std::optional<Taf> decode_taf(const std::string& raw_text, const RefDate& reference,
                              std::vector<Defect>& defects) {
    const Tokenized tokenized = tokenize(raw_text);
    if (tokenized.tokens.empty()) {
        add_defect(defects, "empty", "record", "empty_record", "blank TAF line");
        return std::nullopt;
    }
    std::size_t index = 0;
    Taf taf;
    taf.raw_text = tokenized.raw;
    taf.station = find_station(tokenized, index);
    const std::string id = taf.station.empty() ? "unknown" : taf.station;
    if (taf.station.empty()) {
        add_defect(defects, id, "station", "required_field", "TAF station is missing");
        return std::nullopt;
    }

    // Issue time.
    if (index < tokenized.tokens.size()) {
        static const std::regex issue_pattern(R"(^([0-9]{2})([0-9]{2})([0-9]{2})Z$)");
        std::smatch match;
        if (std::regex_match(tokenized.tokens[index], match, issue_pattern)) {
            std::string error;
            const auto iso = resolve_time(std::stoi(match[1].str()), std::stoi(match[2].str()),
                                          std::stoi(match[3].str()), reference, false, error);
            if (!iso) {
                add_defect(defects, id, "issue_time", "taf_issue_time_range", error);
                return std::nullopt;
            }
            taf.issue_time = *iso;
            ++index;
        } else {
            add_defect(defects, id, "issue_time", "required_group",
                       "TAF has no DDHHMMZ issue time");
            return std::nullopt;
        }
    }

    // Validity period.
    static const std::regex validity_pattern(R"(^([0-9]{2})([0-9]{2})/([0-9]{2})([0-9]{2})$)");
    if (index >= tokenized.tokens.size()) {
        add_defect(defects, id, "valid_period", "required_group", "TAF has no validity period");
        return std::nullopt;
    }
    std::smatch validity;
    if (!std::regex_match(tokenized.tokens[index], validity, validity_pattern)) {
        add_defect(defects, id, "valid_period", "taf_validity_format",
                   "invalid TAF validity group '" + tokenized.tokens[index] + "'");
        return std::nullopt;
    }
    const int from_day = std::stoi(validity[1].str());
    const int from_hour = std::stoi(validity[2].str());
    const int to_day = std::stoi(validity[3].str());
    const int to_hour = std::stoi(validity[4].str());
    std::string error;
    // Forecasters do write 24 for a start hour; it means 00 on the next day.
    const auto from = resolve_time(from_day, from_hour, 0, reference, true, error);
    if (!from) {
        add_defect(defects, id, "valid_from", "taf_validity_range", error);
        return std::nullopt;
    }
    const auto to = resolve_time(to_day, to_hour, 0, reference, true, error);
    if (!to) {
        add_defect(defects, id, "valid_to", "taf_validity_range", error);
        return std::nullopt;
    }
    if (*from >= *to) {
        add_defect(defects, id, "valid_period", "taf_validity_order",
                   "TAF valid_from is not before valid_to");
        return std::nullopt;
    }
    taf.valid_from = *from;
    taf.valid_to = *to;
    ++index;

    ForecastPeriod base;
    base.type = TafPeriodType::BASE;
    base.from = taf.valid_from;
    base.to = taf.valid_to;
    taf.periods.push_back(base);
    std::size_t current = 0;

    auto start_change = [&](TafPeriodType type, const std::string& from_iso,
                            const std::optional<std::string>& to_iso) {
        ForecastPeriod period;
        period.type = type;
        period.from = from_iso;
        period.to = to_iso;
        taf.periods.push_back(std::move(period));
        current = taf.periods.size() - 1;
    };

    while (index < tokenized.tokens.size()) {
        const std::string& token = tokenized.tokens[index];
        if (token == "RMK") {
            break;
        }
        static const std::regex fm_pattern(R"(^FM([0-9]{2})([0-9]{2})([0-9]{2})$)");
        std::smatch fm;
        if (std::regex_match(token, fm, fm_pattern)) {
            const auto fm_from = resolve_time(std::stoi(fm[1].str()), std::stoi(fm[2].str()),
                                              std::stoi(fm[3].str()), reference, false, error);
            if (!fm_from) {
                add_defect(defects, id, "period.from", "taf_fm_range", error);
                return std::nullopt;
            }
            start_change(TafPeriodType::FM, *fm_from, std::nullopt);
            ++index;
            continue;
        }
        // PROB30/PROB40 opens its own period; "PROB30 TEMPO" is one group, not two.
        const bool probable = token == "PROB30" || token == "PROB40";
        if (probable && index + 1 < tokenized.tokens.size() &&
            (tokenized.tokens[index + 1] == "TEMPO" || tokenized.tokens[index + 1] == "INTER")) {
            ++index;
        }
        if (probable || token == "TEMPO" || token == "BECMG" || token == "INTER") {
            if (index + 1 >= tokenized.tokens.size() ||
                !std::regex_match(tokenized.tokens[index + 1], validity_pattern)) {
                add_defect(defects, id, "period", "taf_change_period_format",
                           token + " is not followed by a DDHH/DDHH period");
                return std::nullopt;
            }
            std::smatch change;
            std::regex_match(tokenized.tokens[index + 1], change, validity_pattern);
            const auto change_from = resolve_time(
                std::stoi(change[1].str()), std::stoi(change[2].str()), 0, reference, true, error);
            if (!change_from) {
                add_defect(defects, id, "period.from", "taf_change_range", error);
                return std::nullopt;
            }
            const auto change_to = resolve_time(
                std::stoi(change[3].str()), std::stoi(change[4].str()), 0, reference, true, error);
            if (!change_to) {
                add_defect(defects, id, "period.to", "taf_change_range", error);
                return std::nullopt;
            }
            if (*change_from >= *change_to) {
                add_defect(defects, id, "period", "taf_change_order",
                           token + " period end is not after its start");
                return std::nullopt;
            }
            start_change(probable           ? TafPeriodType::PROB
                         : token == "BECMG" ? TafPeriodType::BECMG
                                            : TafPeriodType::TEMPO,
                         *change_from, std::optional<std::string>(*change_to));
            index += 2;
            continue;
        }
        Wind wind = parse_wind(token);
        if (wind.matched) {
            ForecastPeriod& period = taf.periods[current];
            apply_wind(wind, period.wind_dir_deg, period.wind_variable, period.wind_kt,
                       period.gust_kt);
            ++index;
            continue;
        }
        const Visibility visibility = parse_visibility(tokenized.tokens, index);
        if (visibility.matched) {
            taf.periods[current].visibility_sm = visibility.sm;
            ++index;
            continue;
        }
        if (const auto cloud = parse_cloud(token)) {
            taf.periods[current].clouds.push_back(*cloud);
            ++index;
            continue;
        }
        if (token == "SKC" || token == "CLR" || token == "NSC" || token == "NCD") {
            taf.periods[current].sky_clear = true;
            ++index;
            continue;
        }
        ++index;
    }

    // FM periods inherit the next prevailing change or the TAF end.
    for (std::size_t i = 0; i < taf.periods.size(); ++i) {
        auto& period = taf.periods[i];
        if (period.type != TafPeriodType::BASE && period.type != TafPeriodType::FM) {
            continue;
        }
        if (period.type == TafPeriodType::FM) {
            period.to = taf.valid_to;
        }
        for (std::size_t j = i + 1; j < taf.periods.size(); ++j) {
            if (taf.periods[j].type == TafPeriodType::FM ||
                taf.periods[j].type == TafPeriodType::BECMG) {
                // A change that starts with this period leaves it in force until the change is
                // done.
                const bool immediate = taf.periods[j].type == TafPeriodType::BECMG &&
                                       taf.periods[j].from <= period.from;
                period.to = immediate ? taf.periods[j].to : taf.periods[j].from;
                break;
            }
        }
    }

    return taf;
}

ParseBatch<Metar> parse_metar_file(const std::string& path, const RefDate& reference,
                                   const Validator& validator) {
    ParseBatch<Metar> batch;
    const auto lines = read_weather_lines(path);
    std::size_t line_number = 0;
    for (const auto& raw : lines) {
        ++line_number;
        ++batch.lines_read;
        const std::string line = trim(raw);
        if (line.empty()) {
            continue;
        }
        ++batch.records_attempted;
        std::vector<Defect> defects;
        auto metar = decode_metar(line, reference, defects);
        std::string id = metar ? metar->station
                               : (defects.empty() ? "line-" + std::to_string(line_number)
                                                  : defects.front().record_id);
        if (metar) {
            const ValidationResult result = validator.validate(*metar);
            defects.insert(defects.end(), result.defects.begin(), result.defects.end());
        }
        if (metar && defects.empty()) {
            batch.records.push_back(std::move(*metar));
        } else {
            batch.quarantine.push_back(QuarantinedRecord{path, id, line, std::move(defects)});
        }
    }
    return batch;
}

ParseBatch<Taf> parse_taf_file(const std::string& path, const RefDate& reference,
                               const Validator& validator) {
    ParseBatch<Taf> batch;
    const auto lines = read_weather_lines(path);
    std::size_t line_number = 0;
    for (const auto& raw : lines) {
        ++line_number;
        ++batch.lines_read;
        const std::string line = trim(raw);
        if (line.empty()) {
            continue;
        }
        ++batch.records_attempted;
        std::vector<Defect> defects;
        auto taf = decode_taf(line, reference, defects);
        std::string id = taf ? taf->station
                             : (defects.empty() ? "line-" + std::to_string(line_number)
                                                : defects.front().record_id);
        if (taf) {
            const ValidationResult result = validator.validate(*taf);
            defects.insert(defects.end(), result.defects.begin(), result.defects.end());
        }
        if (taf && defects.empty()) {
            batch.records.push_back(std::move(*taf));
        } else {
            batch.quarantine.push_back(QuarantinedRecord{path, id, line, std::move(defects)});
        }
    }
    return batch;
}

}  // namespace aerodata
