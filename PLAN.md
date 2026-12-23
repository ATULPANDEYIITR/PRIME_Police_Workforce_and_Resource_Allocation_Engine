# PRIME implementation plan

## Definition of done

- [x] Preserve the initial repository state on a remote backup branch.
- [x] Define the project as a deterministic police workforce planning CLI.
- [x] Validate officer and demand CSV schemas, values, and duplicate identifiers.
- [x] Match by active status, role, skill, zone, shift conflict, and hour limits.
- [x] Produce assignment and unfilled-demand reports without overwriting existing files.
- [x] Add tests for matching, workload limits, shift conflicts, and malformed roster data.
- [x] Document build, inputs, outputs, algorithm, safety boundaries, and troubleshooting.
- [x] Add cross-platform CI for build and tests.
- [ ] Create the requested \`backup-before-agent\` tag (requires a tag-creation GitHub operation not available in the active connector).
- [ ] Verify a fresh clone using the README on a network-enabled runner.
- [ ] Verify GitHub Actions completes successfully after the final push.
- [ ] Tag a versioned release after all checks pass.

## Milestones

1. **Core engine:** CSV parsing, schema validation, deterministic allocation, unfilled-demand handling.
2. **CLI and reports:** \`validate\` and \`allocate\` commands, safe report creation, sample data.
3. **Quality:** C++ unit tests and warning-enabled CMake build.
4. **Delivery:** README, architecture notes, changelog, progress log, and cross-platform CI.
5. **Remote verification:** clean-checkout build/test and Actions status review.

## Decisions

- Use standard-library-only C++17 to preserve a small dependency surface and match the existing CMake project.
- Use CSV as the input/output contract so the tool is easy to audit and integrate without a database.
- Treat all assignments as proposals requiring supervisor review; the CLI has no dispatch or production integration.
- Use deterministic priority/scarcity ordering and transparent tie-breakers rather than opaque scoring.
- Do not overwrite existing output reports.
