#include "prime/engine.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>

namespace {

void print_help() {
    std::cout
        << "PRIME Police Workforce and Resource Allocation Engine\n\n"
        << "Usage:\n"
        << "  prime --help\n"
        << "  prime --version\n"
        << "  prime validate --officers FILE --demand FILE\n"
        << "  prime allocate --officers FILE --demand FILE [--output FILE] [--unfilled-output FILE]\n\n"
        << "Commands:\n"
        << "  validate   Validate both CSV inputs without creating an allocation.\n"
        << "  allocate   Generate assignment and unfilled-demand CSV files.\n\n"
        << "Options:\n"
        << "  --officers FILE          Officer roster CSV (required).\n"
        << "  --demand FILE            Staffing demand CSV (required).\n"
        << "  --output FILE            Assignment output (default: allocation.csv).\n"
        << "  --unfilled-output FILE   Unfilled demand output (default: unfilled.csv).\n"
        << "  --minimum-rest-hours H   Minimum rest between shifts (default: 0).\n\n"
        << "Outputs are planning recommendations and require supervisor review.\n";
}

double parse_minimum_rest_hours(const std::string& value) {
    std::size_t consumed = 0;
    double hours = 0.0;
    try {
        hours = std::stod(value, &consumed);
    } catch (const std::exception&) {
        throw std::invalid_argument("--minimum-rest-hours must be a finite non-negative number");
    }
    if (consumed != value.size() || !std::isfinite(hours) || hours < 0.0) {
        throw std::invalid_argument("--minimum-rest-hours must be a finite non-negative number");
    }
    return hours;
}

std::map<std::string, std::string> parse_options(int argc, char** argv, int start) {
    std::map<std::string, std::string> options;
    const std::set<std::string> allowed{
        "--officers", "--demand", "--output", "--unfilled-output", "--minimum-rest-hours"};
    for (int i = start; i < argc; ++i) {
        const std::string key = argv[i];
        if (allowed.count(key) == 0) throw std::invalid_argument("unknown option: " + key);
        if (i + 1 >= argc) throw std::invalid_argument("missing value for option: " + key);
        const std::string value = argv[++i];
        if (value.empty() || value.rfind("--", 0) == 0) {
            throw std::invalid_argument("invalid value for option: " + key);
        }
        if (!options.emplace(key, value).second) {
            throw std::invalid_argument("option supplied more than once: " + key);
        }
    }
    if (options.count("--officers") == 0 || options.count("--demand") == 0) {
        throw std::invalid_argument("--officers and --demand are required");
    }
    return options;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 1 || std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h") {
        print_help();
        return 0;
    }
    if (std::string(argv[1]) == "--version") {
        std::cout << "PRIME 1.0.0\n";
        return 0;
    }

    try {
        const std::string command = argv[1];
        if (command != "validate" && command != "allocate") {
            throw std::invalid_argument("unknown command: " + command);
        }
        const auto options = parse_options(argc, argv, 2);
        const double minimum_rest_hours = options.count("--minimum-rest-hours")
            ? parse_minimum_rest_hours(options.at("--minimum-rest-hours")) : 0.0;
        const auto officers = prime::load_officers_csv(options.at("--officers"));
        const auto demands = prime::load_demand_csv(options.at("--demand"));

        if (command == "validate") {
            std::cout << "Input valid: " << officers.size() << " officers and "
                      << demands.size() << " demand rows.\n";
            return 0;
        }

        const std::string assignments_path = options.count("--output")
            ? options.at("--output") : "allocation.csv";
        const std::string unfilled_path = options.count("--unfilled-output")
            ? options.at("--unfilled-output") : "unfilled.csv";
        const auto normalized_assignments =
            std::filesystem::absolute(assignments_path).lexically_normal();
        const auto normalized_unfilled =
            std::filesystem::absolute(unfilled_path).lexically_normal();
        if (normalized_assignments == normalized_unfilled) {
            throw std::invalid_argument("assignment and unfilled outputs must use different paths");
        }
        if (std::filesystem::exists(assignments_path) || std::filesystem::exists(unfilled_path)) {
            throw std::runtime_error("an output file already exists; choose new paths to avoid overwriting data");
        }

        const auto result = prime::allocate(officers, demands, minimum_rest_hours);
        prime::write_assignments_csv(assignments_path, result);
        try {
            prime::write_unfilled_csv(unfilled_path, result);
        } catch (...) {
            std::error_code ignored;
            std::filesystem::remove(assignments_path, ignored);
            throw;
        }

        std::size_t unfilled_count = 0;
        for (const auto& item : result.unfilled) {
            unfilled_count += static_cast<std::size_t>(item.remaining_count);
        }
        std::cout << "Allocation complete: " << result.assignments.size()
                  << " officers assigned; " << unfilled_count << " demand slots unfilled.\n"
                  << "Assignments: " << assignments_path << "\n"
                  << "Unfilled demand: " << unfilled_path << "\n"
                  << "Review all proposed assignments before operational use.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << "\nRun 'prime --help' for usage.\n";
        return 2;
    }
}
