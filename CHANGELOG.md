# Changelog

## Unreleased

- Publish CSV reports through uniquely reserved staging directories and atomic no-replace hard links to prevent concurrent destination replacement.
- Clarify overlap-related shortage diagnostics and strengthen the report overwrite regression test.

- Index roster candidates by role, skill, and zone to reduce allocation-time scanning.
- Validate direct engine API inputs and reject CSV rows with inconsistent field counts.
- Add an optional inter-shift rest buffer with symmetric interval checks and CLI/API validation.
- Test minimum-rest enforcement for short turnarounds, exact thresholds, reverse scheduling order, and invalid values.
- Cancel superseded CI runs on the same ref and cap each platform job at 20 minutes.
- Add regression coverage for specialist preservation, priority ordering, case normalization, and invalid direct inputs.

- Replace the initialization stub with a CSV-driven C++17 workforce allocation planner.
- Add input validation, deterministic role/skill/zone matching, same-shift conflict prevention, and cumulative hour limits.
- Add separate assignment and unfilled-demand reports with overwrite protection.
- Add sample data, CTest coverage, cross-platform GitHub Actions CI, and project documentation.
