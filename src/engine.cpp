#include "prime/engine.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <tuple>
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
    const std::string wanted = lower(skill);
    return std::find(officer.skills.begin(), officer.skills.end(), "*") != officer.skills.end() ||
           std::find(officer.skills.begin(), officer.skills.end(), wanted) != officer.skills.end();
}

bool matches_role(const Officer& officer, const std::string& role) {
    return lower(officer.role) == "*" || lower(officer.role) == "any" ||
           lower(officer.role) == lower(role);
}

bool matches_zone(const Officer& officer, const std::string& zone) {
    return officer.home_zone == "*" || lower(officer.home_zone) == "any" ||
           lower(officer.home_zone) == lower(zone);
}

double capacity(const Officer& officer) {
    return std::min(officer.available_hours, officer.max_hours);
}

bool eligible_for(const Officer& officer, const Demand& demand) {
    return officer.active && matches_role(officer, demand.role) &&
           matches_skill(officer, demand.skill) && matches_zone(officer, demand.zone) &&
           capacity(officer) + 1e-9 >= demand.shift_hours;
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
    const auto parent = destination.parent_path();
    if (!parent.empty() && !std::filesystem::exists(parent)) {
        throw std::runtime_error("output directory does not exist: " + parent.string());
    }
    std::filesystem::path temporary = destination;
    temporary += ".tmp";
    if (std::filesystem::exists(temporary)) {
        throw std::runtime_error("temporary output file already exists: " + temporary.string());
    }
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::out);
        if (!output) throw std::runtime_error("cannot create output file: " + temporary.string());
        output << content;
        output.flush();
        if (!output) {
            output.close();
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            throw std::runtime_error("failed while writing output file: " + temporary.string());
        }
    }
    std::error_code error;
    std::filesystem::rename(temporary, destination, error);
    if (error) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw std::runtime_error("cannot finalize output file " + path + ": " + error.message());
    }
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
        {"shift_id", "zone", "role", "skill", "required_count", "priority", "shift_hours"}, path);
    std::vector<Demand> demands;
    long long total_slots = 0;
    for (std::size_t index = 1; index < table.size(); ++index) {
        const auto& row = table[index];
        const std::size_t line = index + 1;
        Demand demand;
        demand.shift_id = required_cell(row, columns, "shift_id", path, line);
        demand.zone = required_cell(row, columns, "zone", path, line);
        demand.role = required_cell(row, columns, "role", path, line);
        demand.skill = lower(required_cell(row, columns, "skill", path, line));
        demand.required_count = parse_integer(required_cell(row, columns, "required_count", path, line),
                                              "required_count", path, line, 1, 100000);
        demand.priority = parse_integer(required_cell(row, columns, "priority", path, line),
                                        "priority", path, line, 1, 5);
        demand.shift_hours = parse_hours(required_cell(row, columns, "shift_hours", path, line),
                                         "shift_hours", path, line, false);
        total_slots += demand.required_count;
        if (total_slots > 100000) throw std::runtime_error(path + ": total required_count exceeds the 100,000-slot safety limit");
        demands.push_back(std::move(demand));
    }
    if (demands.empty()) throw std::runtime_error(path + ": no demand records found");
    return demands;
}

AllocationResult allocate(const std::vector<Officer>& officers,
                          const std::vector<Demand>& demands) {
    AllocationResult result;
    if (officers.empty()) throw std::invalid_argument("at least one officer is required");
    if (demands.empty()) throw std::invalid_argument("at least one demand row is required");

    std::vector<std::size_t> order(demands.size());
    std::vector<std::size_t> options(demands.size(), 0);
    for (std::size_t i = 0; i < demands.size(); ++i) {
        const auto& demand = demands[i];
        if (demand.required_count <= 0 || demand.priority < 1 || demand.priority > 5 ||
            !std::isfinite(demand.shift_hours) || demand.shift_hours <= 0.0 ||
            demand.shift_id.empty() || demand.zone.empty() || demand.role.empty() || demand.skill.empty()) {
            throw std::invalid_argument("invalid demand at index " + std::to_string(i));
        }
        order[i] = i;
        for (const auto& officer : officers) {
            if (eligible_for(officer, demand)) ++options[i];
        }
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
    std::vector<int> filled(demands.size(), 0);

    for (const std::size_t demand_index : order) {
        const auto& demand = demands[demand_index];
        for (int slot = 0; slot < demand.required_count; ++slot) {
            std::size_t best = officers.size();
            std::tuple<int, double, std::size_t, std::string> best_score;

            for (std::size_t officer_index = 0; officer_index < officers.size(); ++officer_index) {
                const auto& officer = officers[officer_index];
                if (!eligible_for(officer, demand)) continue;
                if (assigned_shifts[officer_index].count(demand.shift_id) != 0) continue;
                const double limit = capacity(officer);
                const double projected = assigned_hours[officer_index] + demand.shift_hours;
                if (projected > limit + 1e-9) continue;
                const int zone_penalty = lower(officer.home_zone) == lower(demand.zone) ? 0 : 1;
                const auto score = std::make_tuple(zone_penalty, projected / limit,
                                                   assignment_counts[officer_index], officer.id);
                if (best == officers.size() || score < best_score) {
                    best = officer_index;
                    best_score = score;
                }
            }

            if (best == officers.size()) continue;
            const auto& officer = officers[best];
            assigned_hours[best] += demand.shift_hours;
            ++assignment_counts[best];
            assigned_shifts[best].insert(demand.shift_id);
            ++filled[demand_index];
            result.assignments.push_back(Assignment{
                demand.shift_id, officer.id, officer.name, demand.zone, demand.role,
                demand.skill, demand.priority, demand.shift_hours, assigned_hours[best]});
        }
    }

    for (std::size_t i = 0; i < demands.size(); ++i) {
        const int remaining = demands[i].required_count - filled[i];
        if (remaining <= 0) continue;
        const std::string reason = options[i] == 0
            ? "No active officer matches the required role, skill, zone, and shift capacity."
            : "Matching officers are already assigned in this shift or lack remaining hours.";
        const auto& demand = demands[i];
        result.unfilled.push_back(UnfilledDemand{demand.shift_id, demand.zone, demand.role,
            demand.skill, demand.priority, remaining, reason});
    }
    return result;
}

void write_assignments_csv(const std::string& path, const AllocationResult& result) {
    std::ostringstream output;
    output << "shift_id,officer_id,officer_name,zone,role,skill,priority,shift_hours,total_assigned_hours\n";
    output << std::fixed << std::setprecision(2);
    for (const auto& item : result.assignments) {
        output << csv_escape(item.shift_id) << ',' << csv_escape(item.officer_id) << ','
               << csv_escape(item.officer_name) << ',' << csv_escape(item.zone) << ','
               << csv_escape(item.role) << ',' << csv_escape(item.skill) << ','
               << item.priority << ',' << item.shift_hours << ',' << item.total_assigned_hours << '\n';
    }
    write_new_file(path, output.str());
}

void write_unfilled_csv(const std::string& path, const AllocationResult& result) {
    std::ostringstream output;
    output << "shift_id,zone,role,skill,priority,remaining_count,reason\n";
    for (const auto& item : result.unfilled) {
        output << csv_escape(item.shift_id) << ',' << csv_escape(item.zone) << ','
               << csv_escape(item.role) << ',' << csv_escape(item.skill) << ','
               << item.priority << ',' << item.remaining_count << ','
               << csv_escape(item.reason) << '\n';
    }
    write_new_file(path, output.str());
}

}  // namespace prime
