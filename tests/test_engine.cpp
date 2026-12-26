#include "prime/engine.hpp"

#include <utility>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

prime::Officer officer(std::string id, std::string name, std::string role,
                       std::vector<std::string> skills, std::string zone,
                       double available, double maximum, bool active = true) {
    return prime::Officer{std::move(id), std::move(name), std::move(role),
        std::move(skills), std::move(zone), available, maximum, active};
}

prime::Demand demand(std::string shift, std::string zone, std::string role,
                     std::string skill, int count, int priority, double hours,
                     std::string start = "2026-01-01T06:00",
                     std::string end = "2026-01-01T14:00") {
    return prime::Demand{std::move(shift), std::move(zone), std::move(role),
        std::move(skill), count, priority, hours, std::move(start), std::move(end)};
}

void test_role_skill_and_zone_matching() {
    const std::vector<prime::Officer> officers{
        officer("A", "Alex", "Constable", {"traffic"}, "North", 8, 8),
        officer("B", "Blair", "Constable", {"patrol"}, "North", 8, 8),
        officer("C", "Casey", "Sergeant", {"traffic"}, "North", 8, 8),
        officer("D", "Drew", "Constable", {"traffic"}, "South", 8, 8)};
    const auto result = prime::allocate(officers,
        {demand("DAY", "North", "Constable", "traffic", 1, 5, 8)});
    require(result.assignments.size() == 1, "one eligible officer should be allocated");
    require(result.assignments.front().officer_id == "A", "exact zone, role and skill should match");
}

void test_no_double_booking_in_same_shift() {
    const std::vector<prime::Officer> officers{
        officer("A", "Alex", "Constable", {"traffic", "patrol"}, "North", 16, 40)};
    const auto result = prime::allocate(officers, {
        demand("DAY", "North", "Constable", "traffic", 1, 5, 8),
        demand("DAY", "North", "Constable", "patrol", 1, 5, 8)});
    require(result.assignments.size() == 1, "an officer must not receive two assignments in one shift");
    require(result.unfilled.size() == 1 && result.unfilled.front().remaining_count == 1,
            "conflicting demand must be reported as unfilled");
}

void test_capacity_across_shifts() {
    const std::vector<prime::Officer> officers{
        officer("A", "Alex", "Constable", {"traffic"}, "North", 8, 8)};
    const auto result = prime::allocate(officers, {
        demand("DAY", "North", "Constable", "traffic", 1, 5, 6,
               "2026-01-01T06:00", "2026-01-01T14:00"),
        demand("NIGHT", "North", "Constable", "traffic", 1, 4, 6,
               "2026-01-01T14:00", "2026-01-01T22:00")});
    require(result.assignments.size() == 1, "cumulative hour cap must be enforced across shifts");
    require(result.unfilled.size() == 1, "the over-capacity shift must be reported");
    require(result.unfilled.front().reason.find("minimum rest interval") == std::string::npos,
            "the default zero-hour setting must not claim a rest constraint caused a shortage");
}

void test_minimum_rest_blocks_short_turnaround() {
    const std::vector<prime::Officer> officers{
        officer("A", "Alex", "Constable", {"traffic"}, "North", 16, 16)};
    const auto result = prime::allocate(officers, {
        demand("DAY", "North", "Constable", "traffic", 1, 5, 8,
               "2026-01-01T06:00", "2026-01-01T14:00"),
        demand("EVENING", "North", "Constable", "traffic", 1, 4, 8,
               "2026-01-01T18:00", "2026-01-02T02:00")}, 8.0);
    require(result.assignments.size() == 1 && result.unfilled.size() == 1,
            "a configured rest interval must block a short turnaround");
    require(result.unfilled.front().reason.find("minimum rest interval") != std::string::npos,
            "unfilled demand should explain the configured rest constraint");
}

void test_exact_minimum_rest_is_allowed() {
    const std::vector<prime::Officer> officers{
        officer("A", "Alex", "Constable", {"traffic"}, "North", 16, 16)};
    const auto result = prime::allocate(officers, {
        demand("DAY", "North", "Constable", "traffic", 1, 5, 8,
               "2026-01-01T06:00", "2026-01-01T14:00"),
        demand("NEXT", "North", "Constable", "traffic", 1, 4, 8,
               "2026-01-01T22:00", "2026-01-02T06:00")}, 8.0);
    require(result.assignments.size() == 2,
            "a gap equal to the configured minimum rest interval must be allowed");
}

void test_minimum_rest_checks_future_assignment() {
    const std::vector<prime::Officer> officers{
        officer("A", "Alex", "Constable", {"traffic"}, "North", 16, 16)};
    const auto result = prime::allocate(officers, {
        demand("LATE", "North", "Constable", "traffic", 1, 5, 8,
               "2026-01-01T18:00", "2026-01-02T02:00"),
        demand("EARLY", "North", "Constable", "traffic", 1, 4, 8,
               "2026-01-01T06:00", "2026-01-01T14:00")}, 8.0);
    require(result.assignments.size() == 1 &&
            result.assignments.front().shift_id == "LATE" &&
            result.unfilled.size() == 1,
            "rest checks must also protect the gap before an already assigned future shift");
}

void test_invalid_minimum_rest_values_rejected() {
    const std::vector<double> invalid_values{
        -0.1, std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::infinity()};
    for (const double value : invalid_values) {
        bool rejected = false;
        try {
            (void)prime::allocate({
                officer("A", "Alex", "Constable", {"traffic"}, "North", 8, 8)
            }, {demand("DAY", "North", "Constable", "traffic", 1, 5, 8)}, value);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        require(rejected, "negative and non-finite minimum rest values must be rejected");
    }
}

void test_inactive_and_insufficient_officers() {
    const std::vector<prime::Officer> officers{
        officer("A", "Alex", "Constable", {"traffic"}, "North", 12, 12, false),
        officer("B", "Blair", "Constable", {"traffic"}, "North", 2, 8, true)};
    const auto result = prime::allocate(officers,
        {demand("DAY", "North", "Constable", "traffic", 1, 5, 6)});
    require(result.assignments.empty(), "inactive and unavailable officers must not be assigned");
    require(result.unfilled.size() == 1, "unfilled staffing must be explicit");
    require(result.unfilled.front().reason.find("No active officer") != std::string::npos,
            "reason should explain that no fully eligible officer exists");
}

void test_zone_and_role_wildcards() {
    const std::vector<prime::Officer> officers{
        officer("A", "Alex", "*", {"*"}, "*", 10, 10)};
    const auto result = prime::allocate(officers,
        {demand("DAY", "Central", "Sergeant", "command", 1, 3, 4)});
    require(result.assignments.size() == 1, "explicit wildcard roster values should be supported");
}


void test_scarcity_order_preserves_specialists() {
    const std::vector<prime::Officer> officers{
        officer("A-SPECIALIST", "Alex", "Constable", {"traffic"}, "North", 8, 8),
        officer("B-GENERALIST", "Blair", "Constable", {"traffic", "patrol"}, "North", 8, 8)};
    const auto result = prime::allocate(officers, {
        demand("TRAFFIC", "North", "Constable", "traffic", 1, 4, 8),
        demand("PATROL", "North", "Constable", "patrol", 1, 4, 8)});
    require(result.assignments.size() == 2, "both demands should be filled when the specialist is preserved");
    bool specialist_on_traffic = false;
    bool generalist_on_patrol = false;
    for (const auto& assignment : result.assignments) {
        specialist_on_traffic = specialist_on_traffic ||
            (assignment.shift_id == "TRAFFIC" && assignment.officer_id == "A-SPECIALIST");
        generalist_on_patrol = generalist_on_patrol ||
            (assignment.shift_id == "PATROL" && assignment.officer_id == "B-GENERALIST");
    }
    require(specialist_on_traffic && generalist_on_patrol,
            "the narrowest candidate group should be allocated before a broader demand");
}

void test_priority_precedes_scarcity() {
    const std::vector<prime::Officer> officers{
        officer("A", "Alex", "Constable", {"traffic", "patrol"}, "North", 8, 8),
        officer("B", "Blair", "Constable", {"traffic"}, "North", 8, 8)};
    const auto result = prime::allocate(officers, {
        demand("LOW", "North", "Constable", "patrol", 1, 1, 8),
        demand("HIGH", "North", "Constable", "traffic", 1, 5, 8)});
    require(result.assignments.size() == 1 &&
            result.assignments.front().shift_id == "HIGH",
            "higher priority demand must be processed before a scarcer lower priority demand");
}


void test_overlapping_different_shifts_are_blocked() {
    const std::vector<prime::Officer> officers{
        officer("A", "Alex", "Constable", {"traffic"}, "North", 16, 16)};
    const auto result = prime::allocate(officers, {
        demand("SHIFT-A", "North", "Constable", "traffic", 1, 4, 8,
               "2026-01-01T06:00", "2026-01-01T14:00"),
        demand("SHIFT-B", "North", "Constable", "traffic", 1, 5, 8,
               "2026-01-01T12:00", "2026-01-01T20:00")});
    require(result.assignments.size() == 1,
            "an officer must not receive overlapping shifts with different IDs");
    require(result.unfilled.size() == 1 &&
            result.unfilled.front().reason.find("overlapping shift") != std::string::npos,
            "overlapping shift shortage must be explained");
}

void test_prior_assignment_blocks_later_overlap() {
    const std::vector<prime::Officer> officers{
        officer("A", "Alex", "Constable", {"traffic"}, "North", 16, 16)};
    const auto result = prime::allocate(officers, {
        demand("EARLY", "North", "Constable", "traffic", 1, 5, 8,
               "2026-01-01T06:00", "2026-01-01T14:00"),
        demand("LATE", "North", "Constable", "traffic", 1, 4, 8,
               "2026-01-01T12:00", "2026-01-01T20:00")});
    require(result.assignments.size() == 1 &&
            result.assignments.front().shift_id == "EARLY",
            "an earlier assigned interval must block a later overlapping interval");
    require(result.unfilled.size() == 1,
            "the later overlapping shift must remain unfilled");
}

void test_demand_csv_rejects_invalid_timestamp_and_duration() {
    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto directory = std::filesystem::temp_directory_path() /
        ("prime-demand-time-" + std::to_string(unique));
    std::filesystem::create_directories(directory);
    const auto path = directory / "demand.csv";
    const auto write_demand = [&](const std::string& start, const std::string& end,
                                  const std::string& hours) {
        std::ofstream output(path);
        output << "shift_id,shift_start,shift_end,zone,role,skill,required_count,priority,shift_hours\n"
               << "SHIFT," << start << ',' << end
               << ",North,Constable,traffic,1,5," << hours << "\n";
    };

    write_demand("2026-02-30T06:00", "2026-02-30T14:00", "8");
    bool invalid_date_rejected = false;
    try { (void)prime::load_demand_csv(path.string()); }
    catch (const std::runtime_error& error) {
        invalid_date_rejected = std::string(error.what()).find("line 2") != std::string::npos;
    }
    require(invalid_date_rejected,
            "CSV loader must reject invalid calendar dates and identify the row");

    write_demand("2026-01-01T06:00", "2026-01-01T14:00", "9");
    bool excessive_duration_rejected = false;
    try { (void)prime::load_demand_csv(path.string()); }
    catch (const std::runtime_error& error) {
        excessive_duration_rejected =
            std::string(error.what()).find("shift_hours") != std::string::npos;
    }
    std::filesystem::remove_all(directory);
    require(excessive_duration_rejected,
            "CSV loader must reject workload hours greater than the elapsed shift window");
}

void test_adjacent_shifts_are_allowed() {
    const std::vector<prime::Officer> officers{
        officer("A", "Alex", "Constable", {"traffic"}, "North", 16, 16)};
    const auto result = prime::allocate(officers, {
        demand("SHIFT-A", "North", "Constable", "traffic", 1, 5, 8,
               "2026-01-01T06:00", "2026-01-01T14:00"),
        demand("SHIFT-B", "North", "Constable", "traffic", 1, 4, 8,
               "2026-01-01T14:00", "2026-01-01T22:00")});
    require(result.assignments.size() == 2,
            "back-to-back shifts with no time overlap should both be allowed");
}

void test_explicit_timezone_offsets_handle_dst_elapsed_time() {
    const std::vector<prime::Officer> officers{
        officer("A", "Alex", "Constable", {"traffic"}, "North", 2, 2)};
    const auto shifts = std::vector<prime::Demand>{
        demand("BEFORE-DST", "North", "Constable", "traffic", 1, 5, 1,
               "2026-03-08T00:30-05:00", "2026-03-08T01:30-05:00"),
        demand("AFTER-DST", "North", "Constable", "traffic", 1, 4, 1,
               "2026-03-08T03:30-04:00", "2026-03-08T04:30-04:00")};

    const auto exact_rest = prime::allocate(officers, shifts, 1.0);
    require(exact_rest.assignments.size() == 2,
            "explicit offsets must calculate the one-hour elapsed gap across a DST transition");

    const auto insufficient_rest = prime::allocate(officers, shifts, 1.5);
    require(insufficient_rest.assignments.size() == 1 &&
            insufficient_rest.unfilled.size() == 1,
            "rest validation must use elapsed UTC time, not the apparent wall-clock gap across DST");
}

void test_invalid_timezone_offsets_and_mixed_modes_rejected() {
    const std::vector<prime::Officer> officers{
        officer("A", "Alex", "Constable", {"traffic"}, "North", 16, 16)};
    bool excessive_offset_rejected = false;
    try {
        (void)prime::allocate(officers, {
            demand("BAD-OFFSET", "North", "Constable", "traffic", 1, 5, 1,
                   "2026-03-08T01:30+15:00", "2026-03-08T03:30+15:00")});
    } catch (const std::invalid_argument&) {
        excessive_offset_rejected = true;
    }
    require(excessive_offset_rejected, "UTC offsets beyond ISO-8601's supported range must be rejected");

    bool mixed_pair_rejected = false;
    try {
        (void)prime::allocate(officers, {
            demand("MIXED-PAIR", "North", "Constable", "traffic", 1, 5, 1,
                   "2026-01-01T06:00Z", "2026-01-01T14:00")});
    } catch (const std::invalid_argument&) {
        mixed_pair_rejected = true;
    }
    require(mixed_pair_rejected, "start and end timestamps must use the same timezone mode");

    bool mixed_plan_rejected = false;
    try {
        (void)prime::allocate(officers, {
            demand("ZONED", "North", "Constable", "traffic", 1, 5, 1,
                   "2026-01-01T06:00Z", "2026-01-01T07:00Z"),
            demand("LOCAL", "North", "Constable", "traffic", 1, 4, 1,
                   "2026-01-02T06:00", "2026-01-02T07:00")});
    } catch (const std::invalid_argument&) {
        mixed_plan_rejected = true;
    }
    require(mixed_plan_rejected, "one plan must not mix explicit-offset and local-naive timestamps");
}

void test_timezone_offsets_are_supported_by_csv_loader() {
    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() /
        ("prime-zoned-demand-" + std::to_string(unique) + ".csv");
    {
        std::ofstream output(path);
        output << "shift_id,shift_start,shift_end,zone,role,skill,required_count,priority,shift_hours\n"
               << "DST,2026-03-08T01:30-05:00,2026-03-08T03:30-04:00,North,Constable,traffic,1,5,1\n";
    }
    const auto demands = prime::load_demand_csv(path.string());
    require(demands.size() == 1 &&
            demands.front().shift_start == "2026-03-08T01:30-05:00" &&
            demands.front().shift_end == "2026-03-08T03:30-04:00",
            "CSV loading must retain explicit offsets in reportable timestamp fields");

    {
        std::ofstream output(path);
        output << "shift_id,shift_start,shift_end,zone,role,skill,required_count,priority,shift_hours\n"
               << "ZONED,2026-03-08T01:30-05:00,2026-03-08T03:30-04:00,North,Constable,traffic,1,5,1\n"
               << "LOCAL,2026-03-09T06:00,2026-03-09T07:00,North,Constable,traffic,1,4,1\n";
    }
    bool mixed_modes_rejected = false;
    try { (void)prime::load_demand_csv(path.string()); }
    catch (const std::runtime_error&) { mixed_modes_rejected = true; }
    std::filesystem::remove(path);
    require(mixed_modes_rejected,
            "CSV loader must reject a plan that mixes explicit timezone offsets and local-naive timestamps");
}

void test_invalid_shift_date_rejected() {
    bool rejected = false;
    try {
        (void)prime::allocate({
            officer("A", "Alex", "Constable", {"traffic"}, "North", 8, 8)
        }, {demand("BAD-DATE", "North", "Constable", "traffic", 1, 5, 8,
                   "2026-02-30T06:00", "2026-02-30T14:00")});
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    require(rejected, "invalid calendar dates must be rejected by the allocation API");
}

void test_shift_workload_cannot_exceed_time_window() {
    bool rejected = false;
    try {
        (void)prime::allocate({
            officer("A", "Alex", "Constable", {"traffic"}, "North", 16, 16)
        }, {demand("TOO-LONG", "North", "Constable", "traffic", 1, 5, 9,
                   "2026-01-01T06:00", "2026-01-01T14:00")});
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    require(rejected, "workload hours must not exceed the shift's elapsed time window");
}


void test_direct_input_validation_and_case_normalization() {
    bool duplicate_rejected = false;
    try {
        (void)prime::allocate({
            officer("DUP", "Alex", "Constable", {"traffic"}, "North", 8, 8),
            officer("DUP", "Blair", "Constable", {"traffic"}, "North", 8, 8)
        }, {demand("DAY", "North", "Constable", "traffic", 1, 5, 8)});
    } catch (const std::invalid_argument&) {
        duplicate_rejected = true;
    }
    require(duplicate_rejected, "duplicate officer IDs must be rejected by the public API");

    bool non_finite_rejected = false;
    try {
        (void)prime::allocate({
            officer("NAN", "Alex", "Constable", {"traffic"}, "North",
                    std::numeric_limits<double>::quiet_NaN(), 8)
        }, {demand("DAY", "North", "Constable", "traffic", 1, 5, 8)});
    } catch (const std::invalid_argument&) {
        non_finite_rejected = true;
    }
    require(non_finite_rejected, "non-finite officer hour limits must be rejected");

    const auto normalized = prime::allocate({
        officer("MIXED", "Casey", "CONSTABLE", {"Traffic"}, "north", 8, 8)
    }, {demand("DAY", "North", "Constable", "traffic", 1, 5, 8)});
    require(normalized.assignments.size() == 1,
            "role, skill, and zone matching must be case-insensitive for direct API inputs");
}

void test_csv_row_width_mismatch_rejected() {
    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() /
        ("prime-width-" + std::to_string(unique) + ".csv");
    {
        std::ofstream output(path);
        output << "id,name,role,skills,home_zone,available_hours,max_hours,active\n"
               << "A,Alex,Constable,traffic,North,8,8,true,unexpected\n";
    }
    bool rejected = false;
    try { (void)prime::load_officers_csv(path.string()); }
    catch (const std::runtime_error&) { rejected = true; }
    std::filesystem::remove(path);
    require(rejected, "CSV rows with extra or missing columns must be rejected");
}

void test_csv_loading_and_quoted_names() {
    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto directory = std::filesystem::temp_directory_path() /
        ("prime-test-" + std::to_string(unique));
    std::filesystem::create_directories(directory);
    const auto officer_path = directory / "officers.csv";
    const auto demand_path = directory / "demand.csv";
    {
        std::ofstream output(officer_path);
        output << "id,name,role,skills,home_zone,available_hours,max_hours,active\n"
               << "A,\"Morgan, Alex\",Constable,traffic|patrol,North,8,8,true\n";
    }
    {
        std::ofstream output(demand_path);
        output << "shift_id,shift_start,shift_end,zone,role,skill,required_count,priority,shift_hours\n"
               << "DAY,2026-01-01T06:00,2026-01-01T14:00,North,Constable,traffic,1,5,8\n";
    }
    const auto officers = prime::load_officers_csv(officer_path.string());
    const auto demands = prime::load_demand_csv(demand_path.string());
    require(officers.size() == 1 && officers.front().name == "Morgan, Alex",
            "quoted comma in name must be parsed");
    require(demands.size() == 1, "valid demand CSV must load");
    require(demands.front().shift_start == "2026-01-01T06:00" &&
            demands.front().shift_end == "2026-01-01T14:00",
            "valid shift timestamps must be retained by the CSV loader");
    std::filesystem::remove_all(directory);
}

void test_duplicate_officer_ids_rejected() {
    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() /
        ("prime-duplicate-" + std::to_string(unique) + ".csv");
    {
        std::ofstream output(path);
        output << "id,name,role,skills,home_zone,available_hours,max_hours,active\n"
               << "A,Alex,Constable,traffic,North,8,8,true\n"
               << "A,Blair,Constable,traffic,North,8,8,true\n";
    }
    bool rejected = false;
    try { (void)prime::load_officers_csv(path.string()); }
    catch (const std::runtime_error&) { rejected = true; }
    std::filesystem::remove(path);
    require(rejected, "duplicate officer identifiers must fail validation");
}


void test_malformed_csv_quotes_rejected() {
    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() /
        ("prime-malformed-" + std::to_string(unique) + ".csv");
    {
        std::ofstream output(path);
        output << "id,name,role,skills,home_zone,available_hours,max_hours,active\n"
               << "A,\"Malformed\"tail,Constable,traffic,North,8,8,true\n";
    }
    bool rejected = false;
    try { (void)prime::load_officers_csv(path.string()); }
    catch (const std::runtime_error&) { rejected = true; }
    std::filesystem::remove(path);
    require(rejected, "characters after a closing CSV quote must be rejected");
}

void test_csv_formula_injection_and_overwrite_protection() {
    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() /
        ("prime-output-" + std::to_string(unique) + ".csv");
    prime::AllocationResult result;
    result.assignments.push_back(prime::Assignment{
        "DAY", "2026-01-01T06:00", "2026-01-01T14:00",
        "A", "=SUM(1,1)", "North", "Constable", "traffic", 5, 8.0, 8.0});
    prime::write_assignments_csv(path.string(), result);

    std::string original_content;
    {
        std::ifstream input(path);
        original_content.assign(std::istreambuf_iterator<char>(input),
                                std::istreambuf_iterator<char>());
        require(original_content.find("'=SUM(1,1)") != std::string::npos,
                "spreadsheet formula-like text must be neutralized in CSV exports");
    }

    bool overwrite_rejected = false;
    try { prime::write_assignments_csv(path.string(), result); }
    catch (const std::runtime_error&) { overwrite_rejected = true; }
    require(overwrite_rejected, "existing report files must not be overwritten");

    {
        std::ifstream input(path);
        const std::string preserved_content{std::istreambuf_iterator<char>(input),
                                              std::istreambuf_iterator<char>()};
        require(preserved_content == original_content,
                "a rejected report write must preserve the existing file byte-for-byte");
    }
    std::filesystem::remove(path);
}

}  // namespace

int main() {
    try {
        test_role_skill_and_zone_matching();
        test_no_double_booking_in_same_shift();
        test_capacity_across_shifts();
        test_overlapping_different_shifts_are_blocked();
        test_prior_assignment_blocks_later_overlap();
        test_demand_csv_rejects_invalid_timestamp_and_duration();
        test_adjacent_shifts_are_allowed();
        test_minimum_rest_blocks_short_turnaround();
        test_exact_minimum_rest_is_allowed();
        test_minimum_rest_checks_future_assignment();
        test_invalid_minimum_rest_values_rejected();
        test_explicit_timezone_offsets_handle_dst_elapsed_time();
        test_invalid_timezone_offsets_and_mixed_modes_rejected();
        test_timezone_offsets_are_supported_by_csv_loader();
        test_invalid_shift_date_rejected();
        test_shift_workload_cannot_exceed_time_window();
        test_inactive_and_insufficient_officers();
        test_zone_and_role_wildcards();
        test_scarcity_order_preserves_specialists();
        test_priority_precedes_scarcity();
        test_direct_input_validation_and_case_normalization();
        test_csv_row_width_mismatch_rejected();
        test_csv_loading_and_quoted_names();
        test_malformed_csv_quotes_rejected();
        test_csv_formula_injection_and_overwrite_protection();
        test_duplicate_officer_ids_rejected();
        std::cout << "All PRIME tests passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Test failure: " << error.what() << '\n';
        return 1;
    }
}
