# PRIME implementation plan

## Definition of done

- [x] Preserve the original project state on remote branch `backup-before-agent`.
- [x] Implement the deterministic C++17 police workforce planning CLI.
- [x] Validate officer and demand CSV schemas, values, numeric ranges, and duplicate identifiers.
- [x] Match active officers by role, skill, zone, shift uniqueness, time-window overlap, and hour limits.
- [x] Reject invalid local timestamps and workload durations that exceed the elapsed shift window.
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
