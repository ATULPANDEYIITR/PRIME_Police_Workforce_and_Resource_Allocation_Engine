# PRIME progress

## Completed

- Confirmed repository ownership and admin/push permissions for `ATULPANDEYIITR/PRIME_Police_Workforce_and_Resource_Allocation_Engine`.
- Preserved the original commit `f9c4d6ca0d0a7d85d5957e6d0b4b3f45f1c9b0c4` on remote branch `backup-before-agent`.
- Inspected all original root files, commit history, branches, issues, pull requests, Actions runs, and releases. The starting repository had no tests or CI.
- Replaced the initialization stub with the C++17 workforce allocation engine and CLI.
- Indexed officers by role, skill, and zone; each demand now scans the narrowest candidate group rather than the full roster.
- Added direct API validation for duplicate IDs, finite/non-negative hour limits, required fields, and skills; matching is case-insensitive.
- Added strict CSV row-width validation and regression tests for specialist preservation, priority ordering, and direct API validation.
- Added CMake install targets and CI install verification; normalized output paths to prevent alias collisions.
- Added explicit local shift start/end timestamps and block assignments that overlap in time, including across different shift IDs; adjacent shift windows remain eligible.
- Added officer and demand CSV validation, deterministic matching, same-shift and overlapping-time conflict prevention, cumulative hour limits, unfilled-demand reasons with shift timestamps, formula-injection mitigation, and safe output handling.
- Added timestamp validation and regression tests for overlapping, adjacent, invalid-date, and impossible-duration shifts.
- Added CLI report-header checks for timestamp fields and ignored the local install prefix.
- Indexed each officer's already assigned time windows in an ordered map so overlap checks inspect only neighboring intervals instead of scanning every previous assignment.
- Added 19 unit-test cases covering allocation, validation, specialist preservation, priorities, both overlap-index directions, adjacent shifts, invalid CSV timestamps, duration checks, and CSV safety, plus an end-to-end CLI smoke test.
- Added a configurable minimum inter-shift rest buffer to the public API and CLI; enforced gaps before and after assigned intervals, with a zero-hour default.
- Added four regression tests for short turnarounds, exact rest thresholds, reverse chronological priority, and invalid rest values; extended CLI smoke coverage for accepted and rejected rest settings.
- Added fictional sample CSV files, README, algorithm documentation, PLAN.md, CHANGELOG.md, .env.example, and .gitignore.
- Added Ubuntu, Windows, and macOS GitHub Actions CI plus weekly GitHub Actions Dependabot updates.
- Configured CI to cancel superseded runs for the same ref and stop jobs after 20 minutes.
- Fixed the CMake smoke-test variable handling and a Windows temporary-file cleanup issue found by remote CI.
- Upgraded `actions/checkout` to `v7`, which uses the Node 24 runtime.
- Pushed all changes directly to `main` using fast-forward updates and Conventional Commit messages.

## Application layer development (2026-12-26)

- Added a FastAPI web/API layer while retaining the C++17 allocation engine as the sole allocation implementation.
- Added responsive browser workflow for login, scenario upload and validation, allocation runs, run history, report downloads, user administration, and audit review.
- Added SQLite persistence for users, sessions, plans, runs, audit events, and login throttling.
- Added admin/planner/viewer RBAC, PBKDF2 password hashing, opaque hashed sessions, CSRF verification, secure cookie settings, login throttling, password rotation, and disabled-account session revocation.
- Added health/readiness probes, request/file limits, private UUID-based upload paths, fixed-path subprocess execution, and allocation timeouts.
- Added Docker multi-stage build and hardened single-worker Compose deployment with non-root user, read-only root filesystem, dropped capabilities, and persistent data volume.
- Added bounded native-engine subprocess concurrency, per-process timeouts, generated request IDs, structured JSON request/engine logs, and a regression assertion for the correlation header.
- Hardened first-run configuration by requiring non-placeholder signing secrets and bootstrap credentials; updated `.env.example` to leave credentials blank until explicitly configured.
- Added a gated GitHub Container Registry publication workflow for version tags or an explicitly approved manual publish.
- Added user/API/developer/database/architecture/deployment/security documentation and web integration tests.
- Added CI steps for Python integration tests across the OS matrix and a Docker image build.
- Continued all changes on fix/atomic-report-publication and its existing PR #2. The main branch was not modified by this application extension.

## Decisions and constraints

- PRIME remains a local planning CLI with no database, network, dispatch, or operational integrations.
- Matching is deterministic and uses priority, candidate scarcity, role, skill, zone, shift uniqueness, and hour capacity.
- All outputs require human review; the program is not a final staffing authority.
- The original-state backup is a branch, not a tag. The connected GitHub actions in this session do not expose tag or release creation.
- A direct local `git clone` was blocked because this runtime could not resolve `github.com`. GitHub Actions successfully performs clean remote checkouts for the build and test workflow.

## Verification status

- Candidate indexing, direct-input validation, CMake install targets, normalized output-path checks, timestamped reports, shift-window conflict prevention, and workload-duration validation have been pushed. The latest CI run on the preceding commit passed Ubuntu and Windows build/test/install jobs; macOS remained queued.

- GCC 14.2 / CMake 3.31.6 Release build and both CTest targets: passed.
- Clang 17 Release build and both CTest targets: passed.
- AddressSanitizer and UndefinedBehaviorSanitizer build and CTest run: passed.
- Python convenience launcher: compiled and ran the validation and allocation commands successfully.
- Sample input validation: 6 officers and 4 demand rows accepted.
- Sample allocation: 5 assignment rows and 0 unfilled demand rows.
- Malformed CSV quote rejection, spreadsheet formula neutralization, and report overwrite protection: passed.
- Secret-pattern scan: no matching credential patterns found.
- Unfinished-code marker scan: no TODO, FIXME, XXX, or PLACEHOLDER markers found in source files.
- GitHub Actions run `51230917248` for the 19-test revision passed Ubuntu and Windows build, CTest, and install jobs; macOS remained queued when checked.
- The minimum-rest feature and its 23-test suite are now on `main`; CI for this newer revision is pending.

## Pending

- Confirm the latest 23-test CI matrix completes on Ubuntu, Windows, and macOS.
- Create the `backup-before-agent` tag and a versioned release when tag/release creation is supported by the connected GitHub integration.

- Latest expanded CI identified two cross-platform test issues: the own-admin test expected the wrong error branch, and the invalid-UTF-8 fixture encoded literal backslash text. Both are being corrected based on the Ubuntu/Windows/macOS logs; the native tests, container build/startup smoke test, and CodeQL were successful in that run.
- Added a reproducible synthetic large-roster benchmark harness with separate validation/allocation timings, executable hashing, result counts, and a CI artifact workflow.

- Added explicit ISO-8601 UTC-offset support for shift timestamps. Explicitly zoned timestamps are normalized to UTC for elapsed duration, overlap, and rest calculations; legacy local-naive timestamps remain supported, and mixed timestamp modes are rejected.
