#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace prime {

struct Officer {
    std::string id;
    std::string name;
    std::string role;
    std::vector<std::string> skills;
    std::string home_zone;
    double available_hours{0.0};
    double max_hours{0.0};
    bool active{true};
};

struct Demand {
    std::string shift_id;
    std::string zone;
    std::string role;
    std::string skill;
    int required_count{0};
    int priority{0};
    double shift_hours{0.0};
    std::string shift_start;
    std::string shift_end;
};

struct Assignment {
    std::string shift_id;
    std::string shift_start;
    std::string shift_end;
    std::string officer_id;
    std::string officer_name;
    std::string zone;
    std::string role;
    std::string skill;
    int priority{0};
    double shift_hours{0.0};
    double total_assigned_hours{0.0};
};

struct UnfilledDemand {
    std::string shift_id;
    std::string shift_start;
    std::string shift_end;
    std::string zone;
    std::string role;
    std::string skill;
    int priority{0};
    int remaining_count{0};
    std::string reason;
};

struct AllocationResult {
    std::vector<Assignment> assignments;
    std::vector<UnfilledDemand> unfilled;
};

std::vector<Officer> load_officers_csv(const std::string& path);
std::vector<Demand> load_demand_csv(const std::string& path);
AllocationResult allocate(const std::vector<Officer>& officers,
                          const std::vector<Demand>& demands,
                          double minimum_rest_hours = 0.0);
void write_assignments_csv(const std::string& path, const AllocationResult& result);
void write_unfilled_csv(const std::string& path, const AllocationResult& result);

}  // namespace prime
