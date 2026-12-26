# PRIME Police Workforce and Resource Allocation Engine

PRIME is a deterministic C++17 command-line planning tool for matching an officer roster to police workforce requirements. It checks active status, role, skill, zone, shift conflicts, and cumulative hour limits. It produces a proposed allocation CSV and a separate record of staffing demand that could not be filled.

PRIME is a decision-support prototype. It does not dispatch personnel, access police databases, process live operational information, or make final staffing decisions. A supervisor must review every proposed allocation before operational use. The sample data is fictional.

## Features

- CSV import with required-column, type, duplicate-ID, and malformed-row validation.
- Case-insensitive role, skill, and zone matching, with explicit `*` wildcard support for roster roles, skills, and zones.
- Priority-first and scarcity-aware demand ordering.
- Deterministic selection that prefers an officer's home zone, then lower projected workload, then fewer prior assignments, then officer ID.
- No duplicate assignment to the same shift, no overlapping time windows, and no assignment beyond the lower of available and maximum hours.
- Optional, configurable minimum rest between an officer's assigned shifts, disabled by default.
- Separate outputs for filled assignments and unfilled demand, including a reason for each shortage.
- Atomic no-clobber report publication; existing destinations are never replaced, including when multiple processes target the same path. The output filesystem must support hard links.
- Candidate indexes that narrow each demand to the smallest role, skill, or zone group.
- CMake build, CTest unit and CLI smoke tests, and cross-platform GitHub Actions CI.

## Requirements

- CMake 3.20 or newer.
- A C++17 compiler (GCC 10+, Clang 10+, or a current MSVC toolchain recommended).
- Python 3.9+ is optional and only needed for the convenience launcher `main.py`.

The native application has no third-party runtime dependencies.

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The executable is `build/prime` on Linux/macOS and `build/Release/prime.exe` with a Visual Studio multi-configuration generator on Windows. For a single-configuration Windows generator, it is usually `build/prime.exe`.

## Install

Install the CLI, engine library, and public header into a local prefix:

```bash
cmake --install build --prefix install
```

The executable is placed under `install/bin` (or the platform's configured runtime directory). The library and `prime/engine.hpp` header are installed for downstream C++ integrations. This is a local installation step; it does not publish or deploy the application to a server.

## Validate inputs

```bash
./build/prime validate --officers data/sample_officers.csv --demand data/sample_demand.csv
```

On Windows, use `build\\Release\\prime.exe` or `build\\prime.exe` as appropriate.

## Generate an allocation

```bash
./build/prime allocate \
  --officers data/sample_officers.csv \
  --demand data/sample_demand.csv \
  --output allocation.csv \
  --unfilled-output unfilled.csv
```

Both output files must not already exist. Choose new paths or move previous reports before running again. PRIME stages each report in a uniquely reserved temporary directory and publishes it with an atomic hard-link operation, so a destination created concurrently is not replaced. If the output filesystem does not support hard links, publication fails safely rather than falling back to an overwrite-capable operation. The two reports are published separately, not as one cross-file transaction. The command exits successfully when the plan is generated, including when some demand remains unfilled; inspect `unfilled.csv` and the console summary before using the result.

Use the optional `--minimum-rest-hours HOURS` flag to require a minimum rest gap between every pair of shifts assigned to the same officer. It accepts a finite, non-negative number of hours and defaults to `0` (no additional rest buffer). The rule is checked in both time directions, regardless of demand priority. Set this value only from an approved agency policy; it is not a legal recommendation or a complete fatigue-management model.

Optional Python launcher (builds the native application and forwards the remaining arguments):

```bash
python main.py validate --officers data/sample_officers.csv --demand data/sample_demand.csv
```

## CSV configuration

### Officer roster

Required columns, in any order:

| Column | Meaning | Validation |
|---|---|---|
| `id` | Stable, unique roster identifier | Required and unique |
| `name` | Display name | Required |
| `role` | Officer role or `*` for any role | Required |
| `skills` | One or more skills separated by `|`; `*` matches any skill | Required |
| `home_zone` | Preferred zone or `*` for any zone | Required |
| `available_hours` | Hours available in the planning period | Finite number, zero or greater |
| `max_hours` | Maximum hours permitted in the planning period | Finite number, zero or greater |
| `active` | Whether the officer may be considered | `true`/`false`, `yes`/`no`, or `1`/`0` |

### Staffing demand

Required columns, in any order:

| Column | Meaning | Validation |
|---|---|---|
| `shift_id` | Shared identifier for a shift; an officer can be used once per shift | Required |
| `shift_start` | Local shift start in `YYYY-MM-DDTHH:MM` format | Valid calendar date and time |
| `shift_end` | Local shift end in `YYYY-MM-DDTHH:MM` format; must be later than start | Valid calendar date and time |
| `zone` | Deployment zone | Required |
| `role` | Required role | Required |
| `skill` | Required skill | Required |
| `required_count` | Number of officers needed | Integer from 1 to 100,000 |
| `priority` | Demand priority; 5 is highest and 1 is lowest | Integer from 1 to 5 |
| `shift_hours` | Workload hours consumed by the assignment; it may be shorter than the wall-clock shift span | Finite positive number, no greater than the shift window |

Fields containing commas, quotes, or line breaks should use standard CSV quoting. Skill lists use `|` within one CSV field. Wildcards are supported only where explicitly documented above.

## Allocation method

PRIME builds role, skill, and zone lookup indexes, then checks each demand against the smallest matching candidate group. It processes higher-priority demand first. For equal priority, demand with fewer eligible officers is processed first. Each staffing slot is matched to an active officer with the requested role, skill, and zone (or an explicit wildcard). Candidate selection prefers an exact home-zone match, then the lower projected utilization of the officer's available/max-hour limit, then fewer previous assignments, then the lexicographically smaller roster ID. An officer cannot fill two requirements with the same `shift_id` or receive overlapping shift windows. When `--minimum-rest-hours` is configured, the gap on either side of every assignment must meet that rest buffer; the default is zero hours. Total assigned hours cannot exceed `min(available_hours, max_hours)`. Adjacent windows are allowed when the configured rest buffer is zero. Shift timestamps are local wall-clock values without timezone offsets; use one timezone consistently within a plan and manually review daylight-saving transitions. The workload-hour value must not exceed the elapsed time between the two timestamps.

Role, skill, and zone matching is case-insensitive. Input rows must match their CSV header width, and the public engine API independently validates officer IDs and hour limits. The method is deterministic for identical inputs. It is a transparent greedy heuristic, not an optimizer and not a guarantee of globally optimal staffing. The output does not account for travel time, leave systems, qualifications not represented in the CSV, union rules, cumulative fatigue scoring, protected characteristics, daylight-saving transitions, or real-time incidents. The optional rest buffer is only a configurable time-gap constraint and does not replace agency policy or supervisor review. Model such constraints in reviewed source data or keep the result as a draft pending manual checks.

## Test

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Architecture

- `include/prime/engine.hpp`: core data types and public engine interface.
- `src/engine.cpp`: CSV loading/validation, matching, and CSV output.
- `src/main.cpp`: command-line interface and error handling.
- `tests/test_engine.cpp`: allocation and CSV validation tests.
- `data/`: fictional sample officer and demand CSV files.
- `.github/workflows/ci.yml`: build and test on Linux, Windows, and macOS.

## Configuration and security

No environment variables, API keys, network access, external services, or secrets are required. CLI flags define input and output paths. `.env.example` is retained as an explicit note that no environment-based configuration is currently used. Do not place classified, personal, or live operational data in this repository or in sample files. Restrict access to any real roster and generated allocation reports according to the owning agency's policies.

## Troubleshooting

- **CMake cannot find a compiler:** install a C++17 compiler and ensure it is available to CMake.
- **A CSV column is missing:** compare the header with the required columns listed above; column order is flexible.
- **A row is rejected:** the error reports the file and line. Check empty required values, invalid numbers, duplicate officer IDs, active flags, and CSV quoting.
- **Some demand is unfilled:** inspect `unfilled.csv`. Check the role, skill, zone, active flag, hours, same-shift constraints, configured rest interval, and time-window overlaps. Do not relax roster checks merely to force full coverage.
- **The output already exists:** PRIME does not overwrite report files. Select a new output path or archive the earlier report.\n- **Atomic report publication is unavailable:** use an output filesystem that supports hard links. PRIME fails safely when it cannot publish without replacement.
- **No allocation file was produced:** check the console error and ensure the destination directory exists and is writable.

## License

No license is declared by this repository. Do not assume that the code is licensed for reuse or redistribution unless the repository owner adds an appropriate license.
