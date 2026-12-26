#include "prime/engine.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <utility>

namespace prime {
namespace {

using CsvRow = std::vector<std::string>;
using CsvTable = std::vector<CsvRow>;

std::string trim(const std::string& value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

CsvTable parse_csv(const std::string& content, const std::string& path) {
    CsvTable rows;
    CsvRow row;
    std::string field;
    bool quoted = false;
    bool quote_closed = false;
    std::size_t line = 1;
    std::size_t record_line = 1;

    for (std::size_t i = 0; i < content.size(); ++i) {
        const char c = content[i];
        if (quoted) {
            if (c == '"') {
                if (i + 1 < content.size() && content[i + 1] == '"') {
                    field.push_back('"');
                    ++i;
                } else {
                    quoted = false;
                    quote_closed = true;
                }
            } else {
                field.push_back(c);
                if (c == '\n') ++line;
            }
            continue;
        }

        if (quote_closed && c != ',' && c != '\n' && c != '\r') {
            throw std::runtime_error(path + ": line " + std::to_string(line) +
                                     ": unexpected character after closing quote");
        }
        if (c == '"') {
            if (!field.empty() || quote_closed) {
                throw std::runtime_error(path + ": line " + std::to_string(line) +
                                         ": quote must begin at the start of a field");
            }
            quoted = true;
        } else if (c == ',') {
            row.push_back(field);
            field.clear();
            quote_closed = false;
        } else if (c == '\n') {
            row.push_back(field);
            const bool blank = std::all_of(row.begin(), row.end(), [](const std::string& item) {
                return trim(item).empty();
            });
            if (!blank) {
                rows.push_back(row);
                if (rows.size() > 100001) {
                    throw std::runtime_error(path + ": CSV exceeds the 100,000-record safety limit");
                }
            }
            row.clear();
            field.clear();
            quote_closed = false;
            ++line;
            record_line = line;
        } else if (c != '\r') {
            field.push_back(c);
        }
    }

    if (quoted) {
        throw std::runtime_error(path + ": line " + std::to_string(record_line) +
                                 ": unterminated quoted field");
    }
    if (!field.empty() || !row.empty()) {
        row.push_back(field);
        const bool blank = std::all_of(row.begin(), row.end(), [](const std::string& item) {
            return trim(item).empty();
        });
        if (!blank) {
            rows.push_back(row);
            if (rows.size() > 100001) {
                throw std::runtime_error(path + ": CSV exceeds the 100,000-record safety limit");
            }
        }
    }

    if (rows.empty()) throw std::runtime_error(path + ": CSV file is empty");
    if (!rows.front().empty() && rows.front().front().size() >= 3 &&
        rows.front().front().compare(0, 3, "\xEF\xBB\xBF") == 0) {
        rows.front().front().erase(0, 3);
    }
    return rows;
}

CsvTable read_csv(const std::string& path) {
    std::error_code size_error;
    const auto file_size = std::filesystem::file_size(path, size_error);
    if (!size_error && file_size > 25U * 1024U * 1024U) {
        throw std::runtime_error(path + ": CSV exceeds the 25 MiB safety limit");
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("cannot open input file: " + path);
    const std::string content((std::istreambuf_iterator<char>(input)),
                              std::istreambuf_iterator<char>());
    if (input.bad()) throw std::runtime_error("failed while reading input file: " + path);
    return parse_csv(content, path);
}

std::map<std::string, std::size_t> make_header(const CsvRow& header,
                                                const std::vector<std::string>& required,
                                                const std::string& path) {
    std::map<std::string, std::size_t> columns;
    for (std::size_t i = 0; i < header.size(); ++i) {
        const std::string name = lower(trim(header[i]));
        if (name.empty()) throw std::runtime_error(path + ": header contains an empty column name");
        if (!columns.emplace(name, i).second) {
            throw std::runtime_error(path + ": duplicate column: " + name);
        }
    }
    for (const auto& name : required) {
        if (columns.find(name) == columns.end()) {
            throw std::runtime_error(path + ": missing required column: " + name);
        }
    }
    return columns;
}

std::string cell(const CsvRow& row, const std::map<std::string, std::size_t>& columns,
                 const std::string& name, const std::string& path, std::size_t line) {
    const auto index = columns.at(name);
    if (index >= row.size()) {
        throw std::runtime_error(path + ": line " + std::to_string(line) +
                                 ": missing value for column " + name);
    }
    return trim(row[index]);
}

std::string required_cell(const CsvRow& row, const std::map<std::string, std::size_t>& columns,
                          const std::string& name, const std::string& path, std::size_t line) {
    const std::string value = cell(row, columns, name, path, line);
    if (value.empty()) {
        throw std::runtime_error(path + ": line " + std::to_string(line) +
                                 ": column " + name + " cannot be empty");
    }
    return value;
}

void validate_row_width(const CsvRow& row, std::size_t expected,
                        const std::string& path, std::size_t line) {
    if (row.size() != expected) {
        throw std::runtime_error(path + ": line " + std::to_string(line) +
            ": expected " + std::to_string(expected) + " columns but found " +
            std::to_string(row.size()));
    }
}

double parse_hours(const std::string& value, const std::string& column,
                   const std::string& path, std::size_t line, bool allow_zero) {
    std::size_t consumed = 0;
    double number = 0.0;
    try {
        number = std::stod(value, &consumed);
    } catch (const std::exception&) {
        throw std::runtime_error(path + ": line " + std::to_string(line) +
                                 ": column " + column + " must be a number");
    }
    if (consumed != value.size() || !std::isfinite(number) || number < 0.0 ||
        (!allow_zero && number == 0.0)) {
        throw std::runtime_error(path + ": line " + std::to_string(line) +
                                 ": column " + column + " must be " +
                                 (allow_zero ? "a finite non-negative number" : "a finite positive number"));
    }
    return number;
}

bool has_explicit_timezone(const std::string& value) {
    return (value.size() == 17 && value[16] == 'Z') ||
           (value.size() == 22 &&
            (value[16] == '+' || value[16] == '-') && value[19] == ':');
}

std::int64_t parse_datetime_minutes(const std::string& value, const std::string& field) {
    const auto fail = [&]() -> std::invalid_argument {
        return std::invalid_argument(
            field + " must use YYYY-MM-DDTHH:MM, YYYY-MM-DDTHH:MMZ, "
                    "or YYYY-MM-DDTHH:MM+/-HH:MM format");
    };
    const bool utc_suffix = value.size() == 17 && value[16] == 'Z';
    const bool offset_suffix = value.size() == 22 &&
        (value[16] == '+' || value[16] == '-') && value[19] == ':';
    if ((value.size() != 16 && !utc_suffix && !offset_suffix) ||
        value[4] != '-' || value[7] != '-' || value[10] != 'T' || value[13] != ':') {
        throw fail();
    }
    const auto digits = [&](std::size_t offset, std::size_t count) {
        int number = 0;
        for (std::size_t i = offset; i < offset + count; ++i) {
            const unsigned char c = static_cast<unsigned char>(value[i]);
            if (!std::isdigit(c)) throw fail();
            number = number * 10 + static_cast<int>(c - static_cast<unsigned char>('0'));
        }
        return number;
    };

    const int year = digits(0, 4);
    const int month = digits(5, 2);
    const int day = digits(8, 2);
    const int hour = digits(11, 2);
    const int minute = digits(14, 2);
    if (year < 1 || month < 1 || month > 12 || hour > 23 || minute > 59) {
        throw fail();
    }

    int offset_minutes = 0;
    if (offset_suffix) {
        const int offset_hours = digits(17, 2);
        const int offset_remainder = digits(20, 2);
        if (offset_hours > 14 || offset_remainder > 59 ||
            (offset_hours == 14 && offset_remainder != 0)) {
            throw fail();
        }
        offset_minutes = offset_hours * 60 + offset_remainder;
        if (value[16] == '-') offset_minutes = -offset_minutes;
    }

    static const int month_lengths[] = {31, 28, 31, 30, 31, 30, 31, 30, 31, 30, 31, 30};
    const bool leap = (year % 400 == 0) || (year % 4 == 0 && year % 100 != 0);
    int maximum_day = month_lengths[month - 1];
    if (month == 2 && leap) maximum_day = 29;
    if (day < 1 || day > maximum_day) throw fail();

    const int adjusted_year = year - (month <= 2 ? 1 : 0);
    const int era = adjusted_year / 400;
    const unsigned int year_of_era = static_cast<unsigned int>(adjusted_year - era * 400);
    const unsigned int adjusted_month = month > 2
        ? static_cast<unsigned int>(month - 3)
        : static_cast<unsigned int>(month + 9);
    const unsigned int day_of_year = (153U * adjusted_month + 2U) / 5U +
                                     static_cast<unsigned int>(day - 1);
    const unsigned int day_of_era = year_of_era * 365U + year_of_era / 4U -
                                    year_of_era / 100U + day_of_year;
    const std::int64_t days_since_epoch =
        static_cast<std::int64_t>(era) * 146097 + static_cast<std::int64_t>(day_of_era) - 719468;
    const std::int64_t local_minutes =
        days_since_epoch * 1440 + static_cast<std::int64_t>(hour) * 60 + minute;
    // ISO-8601 offsets describe local time relative to UTC, so subtract the
    // offset to compare all explicitly-zoned shift instants on the UTC timeline.
    return local_minutes - offset_minutes;
}

int parse_integer(const std::string& value, const std::string& column,
                  const std::string& path, std::size_t line, int minimum, int maximum) {
    std::size_t consumed = 0;
    int number = 0;
    try {
        number = std::stoi(value, &consumed);
    } catch (const std::exception&) {
        throw std::runtime_error(path + ": line " + std::to_string(line) +
                                 ": column " + column + " must be an integer");
    }
    if (consumed != value.size() || number < minimum || number > maximum) {
        throw std::runtime_error(path + ": line " + std::to_string(line) +
                                 ": column " + column + " must be between " +
                                 std::to_string(minimum) + " and " + std::to_string(maximum));
    }
    return number;
}

bool parse_bool(const std::string& value, const std::string& path, std::size_t line) {
    const std::string normalized = lower(value);
    if (normalized == "true" || normalized == "1" || normalized == "yes") return true;
    if (normalized == "false" || normalized == "0" || normalized == "no") return false;
    throw std::runtime_error(path + ": line " + std::to_string(line) +
                             ": column active must be true/false, yes/no, or 1/0");
}

std::vector<std::string> split_skills(const std::string& value) {
    std::vector<std::string> skills;
    std::istringstream input(value);
    std::string item;
    while (std::getline(input, item, '|')) {
        item = lower(trim(item));
        if (!item.empty() && std::find(skills.begin(), skills.end(), item) == skills.end()) {
            skills.push_back(item);
        }
    }
    return skills;
}

bool matches_skill(const Officer& officer, const std::string& skill) {
    const std::string wanted = lower(trim(skill));
    return std::any_of(officer.skills.begin(), officer.skills.end(), [&](const std::string& item) {
        const std::string normalized = lower(trim(item));
        return normalized == "*" || normalized == wanted;
    });
}

bool matches_role(const Officer& officer, const std::string& role) {
    const std::string actual = lower(trim(officer.role));
    return actual == "*" || actual == "any" || actual == lower(trim(role));
}

bool matches_zone(const Officer& officer, const std::string& zone) {
    const std::string actual = lower(trim(officer.home_zone));
    return actual == "*" || actual == "any" || actual == lower(trim(zone));
}

double capacity(const Officer& officer) {
    return std::min(officer.available_hours, officer.max_hours);
}

bool eligible_for(const Officer& officer, const Demand& demand) {
    return officer.active && matches_role(officer, demand.role) &&
           matches_skill(officer, demand.skill) && matches_zone(officer, demand.zone) &&
           capacity(officer) + 1e-9 >= demand.shift_hours;
}

using OfficerIndex = std::unordered_map<std::string, std::vector<std::size_t>>;

struct CandidateIndex {
    OfficerIndex by_skill;
    OfficerIndex by_role;
    OfficerIndex by_zone;
    std::vector<std::size_t> any_skill;
    std::vector<std::size_t> any_role;
    std::vector<std::size_t> any_zone;
};

struct CandidateSource {
    const std::vector<std::size_t>* exact{nullptr};
    const std::vector<std::size_t>* wildcard{nullptr};

    std::size_t size() const {
        return (exact == nullptr ? 0U : exact->size()) +
               (wildcard == nullptr ? 0U : wildcard->size());
    }
};

CandidateIndex build_candidate_index(const std::vector<Officer>& officers) {
    CandidateIndex index;
    for (std::size_t i = 0; i < officers.size(); ++i) {
        const auto& officer = officers[i];
        if (!officer.active) continue;

        const std::string role = lower(trim(officer.role));
        if (role == "*" || role == "any") {
            index.any_role.push_back(i);
        } else {
            index.by_role[role].push_back(i);
        }

        const std::string zone = lower(trim(officer.home_zone));
        if (zone == "*" || zone == "any") {
            index.any_zone.push_back(i);
        } else {
            index.by_zone[zone].push_back(i);
        }

        std::vector<std::string> normalized_skills;
        bool wildcard_skill = false;
        for (const auto& skill : officer.skills) {
            const std::string normalized = lower(trim(skill));
            if (normalized == "*") {
                wildcard_skill = true;
                break;
            }
            if (!normalized.empty() &&
                std::find(normalized_skills.begin(), normalized_skills.end(), normalized) ==
                    normalized_skills.end()) {
                normalized_skills.push_back(normalized);
            }
        }
        if (wildcard_skill) {
            index.any_skill.push_back(i);
        } else {
            for (const auto& skill : normalized_skills) {
                index.by_skill[skill].push_back(i);
            }
        }
    }
    return index;
}

CandidateSource source_for(const OfficerIndex& exact_index,
                           const std::vector<std::size_t>& wildcard_index,
                           const std::string& key) {
    static const std::vector<std::size_t> empty;
    const auto found = exact_index.find(lower(trim(key)));
    return CandidateSource{
        found == exact_index.end() ? &empty : &found->second,
        &wildcard_index
    };
}

CandidateSource narrowest_source(const CandidateIndex& index, const Demand& demand) {
    const CandidateSource skill = source_for(index.by_skill, index.any_skill, demand.skill);
    const CandidateSource role = source_for(index.by_role, index.any_role, demand.role);
    const CandidateSource zone = source_for(index.by_zone, index.any_zone, demand.zone);

    const CandidateSource* selected = &skill;
    if (role.size() < selected->size()) selected = &role;
    if (zone.size() < selected->size()) selected = &zone;
    return *selected;
}

template <typename Callback>
void visit_candidates(const CandidateSource& source, Callback&& callback) {
    if (source.exact != nullptr) {
        for (const std::size_t index : *source.exact) callback(index);
    }
    if (source.wildcard != nullptr) {
        for (const std::size_t index : *source.wildcard) callback(index);
    }
}

std::string csv_escape(const std::string& value) {
    std::string safe = value;
    const auto first = safe.find_first_not_of(" \t\r\n");
    if (first != std::string::npos &&
        (safe[first] == '=' || safe[first] == '+' || safe[first] == '-' || safe[first] == '@')) {
        safe.insert(0, "'");
    }
    if (safe.find_first_of(",\"\r\n") == std::string::npos) return safe;
    std::string escaped = "\"";
    for (const char c : safe) {
        if (c == '"') escaped.push_back('"');
        escaped.push_back(c);
    }
    escaped.push_back('"');
    return escaped;
}

void write_new_file(const std::string& path, const std::string& content) {
    const std::filesystem::path destination(path);
    if (std::filesystem::exists(destination)) {
        throw std::runtime_error("refusing to overwrite existing output file: " + path);
    }

    const auto requested_parent = destination.parent_path();
    const auto parent = requested_parent.empty()
        ? std::filesystem::path(".") : requested_parent;
    if (!std::filesystem::exists(parent)) {
        throw std::runtime_error("output directory does not exist: " + parent.string());
    }

    // Reserve a unique staging directory atomically. A fixed ".tmp" sibling could
    // be shared by concurrent runs and opened with truncation by both processes.
    static std::atomic<unsigned long long> sequence{0};
    const auto clock_value = std::chrono::steady_clock::now().time_since_epoch().count();
    std::filesystem::path staging_directory;
    bool staging_reserved = false;
    for (unsigned int attempt = 0; attempt < 128; ++attempt) {
        const std::string name = ".prime-tmp-" + std::to_string(clock_value) + "-" +
            std::to_string(sequence.fetch_add(1, std::memory_order_relaxed));
        const auto candidate = parent / name;
        std::error_code create_error;
        if (std::filesystem::create_directory(candidate, create_error)) {
            staging_directory = candidate;
            staging_reserved = true;
            break;
        }
        if (create_error && create_error != std::errc::file_exists) {
            throw std::runtime_error("cannot reserve temporary output directory: " +
                                     create_error.message());
        }
    }
    if (!staging_reserved) {
        throw std::runtime_error("cannot reserve a unique temporary output directory");
    }

    const auto temporary = staging_directory / "payload";
    const auto cleanup = [&]() {
        std::error_code ignored;
        std::filesystem::remove_all(staging_directory, ignored);
    };

    try {
        {
            std::ofstream output(temporary, std::ios::binary | std::ios::out);
            if (!output) {
                throw std::runtime_error("cannot create temporary output file: " + temporary.string());
            }
            output << content;
            output.flush();
            if (!output) {
                throw std::runtime_error("failed while writing temporary output file: " +
                                         temporary.string());
            }
        }

        // Creating a hard link is an atomic, no-replace publication operation:
        // unlike POSIX rename(), it cannot replace a destination created by a
        // concurrent process after the initial existence check.
        std::error_code publish_error;
        std::filesystem::create_hard_link(temporary, destination, publish_error);
        if (publish_error) {
            if (std::filesystem::exists(destination)) {
                throw std::runtime_error("refusing to overwrite existing output file: " + path);
            }
            throw std::runtime_error("cannot atomically publish output file " + path +
                ": " + publish_error.message() +
                " (the destination filesystem must support hard links)");
        }
    } catch (...) {
        cleanup();
        throw;
    }

    cleanup();
}

}  // namespace

std::vector<Officer> load_officers_csv(const std::string& path) {
    const CsvTable table = read_csv(path);
    const auto columns = make_header(table.front(),
        {"id", "name", "role", "skills", "home_zone", "available_hours", "max_hours", "active"}, path);
    std::vector<Officer> officers;
    std::set<std::string> ids;
    for (std::size_t index = 1; index < table.size(); ++index) {
        const auto& row = table[index];
        const std::size_t line = index + 1;
        validate_row_width(row, table.front().size(), path, line);
        Officer officer;
        officer.id = required_cell(row, columns, "id", path, line);
        officer.name = required_cell(row, columns, "name", path, line);
        officer.role = required_cell(row, columns, "role", path, line);
        officer.skills = split_skills(required_cell(row, columns, "skills", path, line));
        officer.home_zone = required_cell(row, columns, "home_zone", path, line);
        officer.available_hours = parse_hours(required_cell(row, columns, "available_hours", path, line),
                                              "available_hours", path, line, true);
        officer.max_hours = parse_hours(required_cell(row, columns, "max_hours", path, line),
                                         "max_hours", path, line, true);
        officer.active = parse_bool(required_cell(row, columns, "active", path, line), path, line);
        if (officer.skills.empty()) {
            throw std::runtime_error(path + ": line " + std::to_string(line) +
                                     ": skills must contain at least one value separated by |");
        }
        if (!ids.insert(officer.id).second) {
            throw std::runtime_error(path + ": line " + std::to_string(line) +
                                     ": duplicate officer id: " + officer.id);
        }
        officers.push_back(std::move(officer));
        if (officers.size() > 100000) throw std::runtime_error(path + ": more than 100,000 officers are not supported");
    }
    if (officers.empty()) throw std::runtime_error(path + ": no officer records found");
    return officers;
}

std::vector<Demand> load_demand_csv(const std::string& path) {
    const CsvTable table = read_csv(path);
    const auto columns = make_header(table.front(),
        {"shift_id", "shift_start", "shift_end", "zone", "role", "skill",
         "required_count", "priority", "shift_hours"}, path);
    std::vector<Demand> demands;
    long long total_slots = 0;
    bool timestamp_mode_set = false;
    bool explicit_timezone_mode = false;
    for (std::size_t index = 1; index < table.size(); ++index) {
        const auto& row = table[index];
        const std::size_t line = index + 1;
        validate_row_width(row, table.front().size(), path, line);
        Demand demand;
        demand.shift_id = required_cell(row, columns, "shift_id", path, line);
        demand.shift_start = required_cell(row, columns, "shift_start", path, line);
        demand.shift_end = required_cell(row, columns, "shift_end", path, line);
        const bool start_has_timezone = has_explicit_timezone(demand.shift_start);
        const bool end_has_timezone = has_explicit_timezone(demand.shift_end);
        if (start_has_timezone != end_has_timezone) {
            throw std::runtime_error(path + ": line " + std::to_string(line) +
                ": shift_start and shift_end must both include a timezone offset or both omit it");
        }
        if (timestamp_mode_set && explicit_timezone_mode != start_has_timezone) {
            throw std::runtime_error(path + ": all demand timestamps must consistently include "
                                     "explicit timezone offsets or omit them");
        }
        timestamp_mode_set = true;
        explicit_timezone_mode = start_has_timezone;
        std::int64_t parsed_start = 0;
        std::int64_t parsed_end = 0;
        try {
            parsed_start = parse_datetime_minutes(demand.shift_start, "shift_start");
            parsed_end = parse_datetime_minutes(demand.shift_end, "shift_end");
        } catch (const std::invalid_argument& error) {
            throw std::runtime_error(path + ": line " + std::to_string(line) + ": " + error.what());
        }
        if (parsed_end <= parsed_start) {
            throw std::runtime_error(path + ": line " + std::to_string(line) +
                                     ": shift_end must be later than shift_start");
        }
        demand.zone = required_cell(row, columns, "zone", path, line);
        demand.role = required_cell(row, columns, "role", path, line);
        demand.skill = lower(required_cell(row, columns, "skill", path, line));
        demand.required_count = parse_integer(required_cell(row, columns, "required_count", path, line),
                                              "required_count", path, line, 1, 100000);
        demand.priority = parse_integer(required_cell(row, columns, "priority", path, line),
                                        "priority", path, line, 1, 5);
        demand.shift_hours = parse_hours(required_cell(row, columns, "shift_hours", path, line),
                                         "shift_hours", path, line, false);
        const double window_hours = static_cast<double>(parsed_end - parsed_start) / 60.0;
        if (demand.shift_hours > window_hours + 1e-9) {
            throw std::runtime_error(path + ": line " + std::to_string(line) +
                                     ": shift_hours cannot exceed the shift time window");
        }
        total_slots += demand.required_count;
        if (total_slots > 100000) throw std::runtime_error(path + ": total required_count exceeds the 100,000-slot safety limit");
        demands.push_back(std::move(demand));
    }
    if (demands.empty()) throw std::runtime_error(path + ": no demand records found");
    return demands;
}

AllocationResult allocate(const std::vector<Officer>& officers,
                          const std::vector<Demand>& demands,
                          double minimum_rest_hours) {
    AllocationResult result;
    if (officers.empty()) throw std::invalid_argument("at least one officer is required");
    if (demands.empty()) throw std::invalid_argument("at least one demand row is required");
    if (officers.size() > 100000) {
        throw std::invalid_argument("more than 100,000 officers are not supported");
    }
    if (demands.size() > 100000) {
        throw std::invalid_argument("more than 100,000 demand rows are not supported");
    }
    if (!std::isfinite(minimum_rest_hours) || minimum_rest_hours < 0.0) {
        throw std::invalid_argument("minimum_rest_hours must be a finite non-negative number");
    }

    std::set<std::string> officer_ids;
    for (std::size_t i = 0; i < officers.size(); ++i) {
        const auto& officer = officers[i];
        if (trim(officer.id).empty() || trim(officer.name).empty() ||
            trim(officer.role).empty() || trim(officer.home_zone).empty()) {
            throw std::invalid_argument("officer at index " + std::to_string(i) +
                                        " has an empty required field");
        }
        if (!officer_ids.insert(trim(officer.id)).second) {
            throw std::invalid_argument("duplicate officer id: " + trim(officer.id));
        }
        if (!std::isfinite(officer.available_hours) || officer.available_hours < 0.0 ||
            !std::isfinite(officer.max_hours) || officer.max_hours < 0.0) {
            throw std::invalid_argument("officer " + officer.id +
                                        " has invalid available_hours or max_hours");
        }
        const bool has_skill = std::any_of(
            officer.skills.begin(), officer.skills.end(),
            [](const std::string& skill) { return !trim(skill).empty(); });
        if (!has_skill) {
            throw std::invalid_argument("officer " + officer.id + " must have at least one skill");
        }
    }

    long long total_slots = 0;
    bool timestamp_mode_set = false;
    bool explicit_timezone_mode = false;
    std::vector<std::pair<std::int64_t, std::int64_t>> demand_windows(demands.size());
    for (std::size_t i = 0; i < demands.size(); ++i) {
        const auto& demand = demands[i];
        if (demand.required_count <= 0 || demand.priority < 1 || demand.priority > 5 ||
            !std::isfinite(demand.shift_hours) || demand.shift_hours <= 0.0 ||
            trim(demand.shift_id).empty() || trim(demand.zone).empty() ||
            trim(demand.role).empty() || trim(demand.skill).empty()) {
            throw std::invalid_argument("invalid demand at index " + std::to_string(i));
        }
        const bool start_has_timezone = has_explicit_timezone(demand.shift_start);
        const bool end_has_timezone = has_explicit_timezone(demand.shift_end);
        if (start_has_timezone != end_has_timezone) {
            throw std::invalid_argument(
                "shift_start and shift_end must both include a timezone offset or both omit it");
        }
        if (timestamp_mode_set && explicit_timezone_mode != start_has_timezone) {
            throw std::invalid_argument(
                "all demand timestamps must consistently include explicit timezone offsets or omit them");
        }
        timestamp_mode_set = true;
        explicit_timezone_mode = start_has_timezone;
        const std::int64_t start = parse_datetime_minutes(demand.shift_start, "shift_start");
        const std::int64_t end = parse_datetime_minutes(demand.shift_end, "shift_end");
        if (end <= start) {
            throw std::invalid_argument("shift_end must be later than shift_start for demand " +
                                        demand.shift_id);
        }
        const double window_hours = static_cast<double>(end - start) / 60.0;
        if (demand.shift_hours > window_hours + 1e-9) {
            throw std::invalid_argument("shift_hours cannot exceed the shift time window for demand " +
                                        demand.shift_id);
        }
        demand_windows[i] = {start, end};
        total_slots += demand.required_count;
        if (total_slots > 100000) {
            throw std::invalid_argument("total required_count exceeds the 100,000-slot safety limit");
        }
    }

    const CandidateIndex candidate_index = build_candidate_index(officers);
    std::vector<std::size_t> order(demands.size());
    std::vector<std::size_t> options(demands.size(), 0);
    std::vector<CandidateSource> sources(demands.size());

    for (std::size_t i = 0; i < demands.size(); ++i) {
        order[i] = i;
        sources[i] = narrowest_source(candidate_index, demands[i]);
        visit_candidates(sources[i], [&](std::size_t officer_index) {
            if (eligible_for(officers[officer_index], demands[i])) {
                ++options[i];
            }
        });
    }

    std::stable_sort(order.begin(), order.end(), [&](std::size_t left, std::size_t right) {
        const auto& a = demands[left];
        const auto& b = demands[right];
        if (a.priority != b.priority) return a.priority > b.priority;
        if (options[left] != options[right]) return options[left] < options[right];
        return std::tie(a.shift_id, a.zone, a.role, a.skill) <
               std::tie(b.shift_id, b.zone, b.role, b.skill);
    });

    std::vector<double> assigned_hours(officers.size(), 0.0);
    std::vector<std::size_t> assignment_counts(officers.size(), 0);
    std::vector<std::set<std::string>> assigned_shifts(officers.size());
    std::vector<std::map<std::int64_t, std::int64_t>> assigned_windows(officers.size());
    std::vector<int> filled(demands.size(), 0);

    for (const std::size_t demand_index : order) {
        const auto& demand = demands[demand_index];
        for (int slot = 0; slot < demand.required_count; ++slot) {
            std::size_t best = officers.size();
            std::tuple<int, double, std::size_t, std::string> best_score;

            visit_candidates(sources[demand_index], [&](std::size_t officer_index) {
                const auto& officer = officers[officer_index];
                if (!eligible_for(officer, demand)) return;
                if (assigned_shifts[officer_index].count(trim(demand.shift_id)) != 0) return;
                const auto [start, end] = demand_windows[demand_index];
                const auto& officer_windows = assigned_windows[officer_index];
                const auto next_window = officer_windows.lower_bound(start);
                if (next_window != officer_windows.end()) {
                    const double gap_hours =
                        static_cast<double>(next_window->first - end) / 60.0;
                    if (gap_hours + 1e-9 < minimum_rest_hours) return;
                }
                if (next_window != officer_windows.begin()) {
                    const auto previous_window = std::prev(next_window);
                    const double gap_hours =
                        static_cast<double>(start - previous_window->second) / 60.0;
                    if (gap_hours + 1e-9 < minimum_rest_hours) return;
                }

                const double limit = capacity(officer);
                const double projected = assigned_hours[officer_index] + demand.shift_hours;
                if (projected > limit + 1e-9) return;

                const int zone_penalty =
                    lower(trim(officer.home_zone)) == lower(trim(demand.zone)) ? 0 : 1;
                const auto score = std::make_tuple(
                    zone_penalty, projected / limit, assignment_counts[officer_index], officer.id);
                if (best == officers.size() || score < best_score) {
                    best = officer_index;
                    best_score = score;
                }
            });

            if (best == officers.size()) continue;
            const auto& officer = officers[best];
            assigned_hours[best] += demand.shift_hours;
            ++assignment_counts[best];
            assigned_shifts[best].insert(trim(demand.shift_id));
            assigned_windows[best].emplace(demand_windows[demand_index].first,
                                           demand_windows[demand_index].second);
            ++filled[demand_index];
            result.assignments.push_back(Assignment{
                demand.shift_id, demand.shift_start, demand.shift_end, officer.id, officer.name,
                demand.zone, demand.role, demand.skill, demand.priority,
                demand.shift_hours, assigned_hours[best]});
        }
    }

    for (std::size_t i = 0; i < demands.size(); ++i) {
        const int remaining = demands[i].required_count - filled[i];
        if (remaining <= 0) continue;
        const std::string reason = options[i] == 0
            ? "No active officer matches the required role, skill, zone, and shift capacity."
            : (minimum_rest_hours > 0.0
                ? "Matching officers are already assigned in this shift, do not meet the configured minimum rest interval, have an overlapping shift, or lack remaining hours."
                : "Matching officers are already assigned in this shift, have an overlapping shift, or lack remaining hours.");
        const auto& demand = demands[i];
        result.unfilled.push_back(UnfilledDemand{demand.shift_id, demand.shift_start,
            demand.shift_end, demand.zone, demand.role, demand.skill,
            demand.priority, remaining, reason});
    }
    return result;
}

void write_assignments_csv(const std::string& path, const AllocationResult& result) {
    std::ostringstream output;
    output << "shift_id,shift_start,shift_end,officer_id,officer_name,zone,role,skill,priority,shift_hours,total_assigned_hours\n";
    output << std::fixed << std::setprecision(2);
    for (const auto& item : result.assignments) {
        output << csv_escape(item.shift_id) << ',' << csv_escape(item.shift_start) << ','
               << csv_escape(item.shift_end) << ',' << csv_escape(item.officer_id) << ','
               << csv_escape(item.officer_name) << ',' << csv_escape(item.zone) << ','
               << csv_escape(item.role) << ',' << csv_escape(item.skill) << ','
               << item.priority << ',' << item.shift_hours << ',' << item.total_assigned_hours << '\n';
    }
    write_new_file(path, output.str());
}

void write_unfilled_csv(const std::string& path, const AllocationResult& result) {
    std::ostringstream output;
    output << "shift_id,shift_start,shift_end,zone,role,skill,priority,remaining_count,reason\n";
    for (const auto& item : result.unfilled) {
        output << csv_escape(item.shift_id) << ',' << csv_escape(item.shift_start) << ','
               << csv_escape(item.shift_end) << ',' << csv_escape(item.zone) << ','
               << csv_escape(item.role) << ',' << csv_escape(item.skill) << ','
               << item.priority << ',' << item.remaining_count << ','
               << csv_escape(item.reason) << '\n';
    }
    write_new_file(path, output.str());
}

}  // namespace prime
