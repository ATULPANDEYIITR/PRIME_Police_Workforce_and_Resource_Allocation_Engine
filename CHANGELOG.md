# Changelog

## Unreleased

- Index roster candidates by role, skill, and zone to reduce allocation-time scanning.
- Validate direct engine API inputs and reject CSV rows with inconsistent field counts.
- Add an optional inter-shift rest buffer with symmetric interval checks and CLI/API validation.
- Test minimum-rest enforcement for short turnarounds, exact thresholds, reverse scheduling order, and invalid values.
- Add regression coverage for specialist preservation, priority ordering, case normalization, and invalid direct inputs.

- Replace the initialization stub with a CSV-driven C++17 workforce allocation planner.
- Add input validation, deterministic role/skill/zone matching, same-shift conflict prevention, and cumulative hour limits.
- Add separate assignment and unfilled-demand reports with overwrite protection.
- Add sample data, CTest coverage, cross-platform GitHub Actions CI, and project documentation.
