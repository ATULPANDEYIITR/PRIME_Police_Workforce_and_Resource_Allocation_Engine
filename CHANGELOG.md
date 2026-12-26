# Changelog

## Unreleased

- Add explicit ISO-8601 UTC-offset timestamps and UTC-normalized overlap/rest calculations for daylight-saving transitions.

- Add deterministic 5,000-officer performance benchmark with separate validation/allocation measurements and CI artifact retention.
- Correct two web integration test assertions based on observed cross-platform CI failures.

- Add JSON request logs with correlation IDs and duration metadata, plus bounded native-engine process concurrency.
- Reject placeholder signing secrets and bootstrap passwords, and require operators to set deployment credentials explicitly.

- Add a FastAPI application layer with a responsive same-origin workforce planning dashboard.
- Add SQLite persistence for users, sessions, scenarios, allocation runs, login throttling, and audit events.
- Add administrator, planner, and viewer roles with CSRF-protected mutations, PBKDF2 password hashes, session revocation, password rotation, and login throttling.
- Add validated scenario uploads, native-engine orchestration, allocation history, CSV downloads, and health/readiness endpoints.
- Add a multi-stage Docker build, a single-instance hardened Compose deployment, and deployment, API, database, user, developer, architecture, and security documentation.
- Add gated GHCR image publication on version tags or an explicit manual publish selection.
- Extend CI to run Python API integration tests on Ubuntu, Windows, and macOS and build the container image.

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
