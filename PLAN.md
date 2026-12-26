# PRIME implementation plan

## Definition of done

- [x] Preserve the original project state on remote branch `backup-before-agent`.
- [x] Implement the deterministic C++17 police workforce planning CLI.
- [x] Validate officer and demand CSV schemas, values, numeric ranges, and duplicate identifiers.
- [x] Match active officers by role, skill, zone, shift uniqueness, time-window overlap, and hour limits.
- [x] Reject invalid local timestamps and workload durations that exceed the elapsed shift window.
- [x] Support explicit ISO-8601 UTC offsets with UTC-normalized elapsed-time, overlap, and rest calculations; preserve backward compatibility for local-naive timestamps.
- [x] Apply an optional, finite, non-negative minimum inter-shift rest buffer in both chronological directions.
- [x] Verify both interval-index conflict directions, adjacent-shift acceptance, and timestamp columns in generated reports.
- [x] Produce assignment and unfilled-demand reports without overwriting existing files.
- [x] Add unit coverage for matching, capacity, conflicts, malformed CSV, formula injection, and output safety.
- [x] Add unit coverage for minimum-rest thresholds, reverse chronological ordering, and invalid rest settings.
- [x] Add a CLI smoke test that validates sample inputs, generates reports, checks row counts, and checks overwrite protection.
- [x] Document setup, usage, inputs, outputs, algorithm, safety boundaries, architecture, and troubleshooting.
- [x] Add cross-platform GitHub Actions CI and weekly Dependabot updates.
- [x] Add CMake installation targets for the CLI, engine library, and public header.
- [x] Prevent output-file collisions where different path spellings normalize to the same destination.
- [x] Run the documented build, test, and sample CLI flow on clean GitHub Actions checkouts.
- [x] Verify the remote Ubuntu and Windows build, test, and install jobs for the 19-test regression revision.
- [ ] Verify the macOS job for the 19-test regression revision; it remains queued.
- [ ] Verify the new minimum-rest implementation on all three CI platforms.
- [ ] Create the requested `backup-before-agent` tag; the connected GitHub actions do not expose tag creation.
- [ ] Create a versioned release after all CI checks and tag operations are available.

## Application delivery extension

- [x] Add a same-origin FastAPI application that orchestrates the existing C++17 engine.
- [x] Add responsive browser UI for sign-in, scenario creation, allocation runs, history, and report downloads.
- [x] Add SQLite user, session, scenario, run, and audit persistence.
- [x] Add administrator/planner/viewer authorization, CSRF validation, session expiry, password rotation, login throttling, and account disable/revocation.
- [x] Add file-size limits, private UUID-based storage paths, native subprocess timeouts, and health/readiness checks.
- [x] Add a non-root multi-stage Docker image and single-instance Docker Compose deployment profile.
- [x] Add gated GitHub Container Registry publishing for versioned images and explicit manual publishing.
- [x] Add JSON request/engine logs, correlation IDs, and bounded native-engine process concurrency.
- [x] Reject common placeholder signing secrets and bootstrap credentials at startup.
- [x] Document API, user workflows, data model, developer setup, backup, deployment and security boundaries.
- [ ] Complete new Python integration tests and the three-platform CI matrix for this application layer.
- [x] Add a deterministic large-roster benchmark harness and a non-threshold CI benchmark artifact after the platform matrix.
- [ ] Complete container build validation and a first-run Compose smoke test in a Docker-enabled environment.
- [ ] Complete an agency-specific security review, backup/restore rehearsal, TLS proxy configuration, and pilot acceptance testing before handling operational data.

## Milestones

1. **Core engine:** CSV parsing, schema validation, deterministic allocation, and unfilled-demand handling.
2. **CLI and reports:** `validate` and `allocate` commands, safe report creation, and sample data.
3. **Quality:** warning-enabled C++17 build, unit tests, CLI smoke test, and sanitizer checks.
4. **Delivery:** README, algorithm notes, plan, changelog, progress log, and cross-platform CI.
5. **Remote verification:** clean checkout, build, test, and sample CLI execution on GitHub-hosted runners.

## Decisions

- Use standard-library-only C++17 to preserve a small dependency surface and match the existing CMake project.
- Use CSV as the input/output contract so the tool is easy to audit and integrate without a database.
- Treat all assignments as proposals requiring supervisor review; the CLI has no dispatch or production integration.
- Use deterministic priority/scarcity ordering and transparent tie-breakers rather than opaque scoring.
- Do not overwrite existing output reports.
- Keep the application local and CLI-based because the existing repository contained no web service or deployment configuration.
