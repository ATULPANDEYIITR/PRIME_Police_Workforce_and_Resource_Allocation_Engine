# PRIME developer guide

## Project structure

- `src/`, `include/`: native C++17 allocation engine and CLI.
- `app/config.py`: environment-backed application settings.
- `app/database.py`: SQLite schema and connection helpers.
- `app/security.py`: password hashing, token hashing, and identity hashing.
- `app/main.py`: FastAPI application, API routes, subprocess orchestration, and security middleware.
- `app/static/`: responsive same-origin dashboard.
- `tests/test_engine.cpp`: native allocation and CSV regression tests.
- `tests/test_app.py`: API authentication, RBAC, CSRF, upload, allocation, and report tests.

## Development setup

Build the native engine first because web tests execute the real binary:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release --parallel 2
python -m venv .venv
# Activate .venv, then:
python -m pip install -r requirements-dev.txt
```

Set `PRIME_SECRET_KEY` to a unique random value of at least 32 bytes, bootstrap administrator credentials, `PRIME_EXECUTABLE` to the compiled CLI, a local `PRIME_DATA_DIR`, and `PRIME_SECURE_COOKIE=false` for localhost HTTP.

Start the server:

```bash
uvicorn app.main:app --reload --host 127.0.0.1 --port 8080
```

## Test commands

```bash
ctest --test-dir build -C Release --output-on-failure
python -m compileall -q app tests/test_app.py
python -m pytest -q
```

The Python integration tests use temporary SQLite databases and the compiled sample-data workflow. They do not access real agency systems.

## Implementation rules

- Keep C++ allocation business logic in the native engine. Do not duplicate matching rules in Python or JavaScript.
- Never execute shell strings. Invoke the engine using an argument list, a fixed executable path, `shell=False`, and a timeout.
- Treat uploaded file names as display-only and never use them to construct storage paths.
- Keep uploads and generated reports outside `app/static`.
- Add role checks to every new protected route and CSRF validation to every browser mutation.
- Do not return password hashes, session tokens, private storage paths, or raw client IP addresses from the API.
- Add regression tests for validation, unauthorized access, and failure cleanup.
- Keep the application single-worker with SQLite. A multi-instance design requires a shared database, shared object storage, centralized session/rate-limit state, and a migration plan.
- Update README, API reference, security notes, and deployment instructions when public behavior changes.

## Dependency management

Runtime dependencies are pinned in `requirements.txt`. Test dependencies are in `requirements-dev.txt`. Review package release notes and vulnerability advisories before intentional upgrades. Upgrade runtime libraries and regenerate test evidence in the same pull request.

## Database changes

The current SQLite schema version is 1. A future schema change must:
1. Increment `PRAGMA user_version`.
2. Provide a sequential, idempotent migration from the previous supported schema.
3. Preserve existing plans, users, sessions, report metadata, and audit history as appropriate.
4. Add migration tests using a database created by the prior schema version.
5. Document backup and rollback behavior before deployment.

Do not treat `CREATE TABLE IF NOT EXISTS` alone as a migration system for non-additive changes.


## Performance measurement

Use `benchmarks/benchmark_allocator.py` to generate deterministic synthetic officer and demand data, run the native validation and allocation commands, and record JSON timings. Keep performance claims tied to the executable hash, workload dimensions, compiler/build mode, hardware, and repeated-run statistics. Do not turn a single GitHub-hosted runner measurement into a production capacity claim. The CI job uploads the benchmark JSON as a workflow artifact.


## Timezone input contract

The C++ timestamp parser supports legacy local timestamps and explicit ISO-8601 offsets. Use explicit offsets consistently across all demand rows when a schedule crosses timezone or DST boundaries. The engine normalizes explicit-offset timestamps to UTC minutes before comparing windows and calculating rest gaps, but preserves the original timestamp strings in reports. It intentionally does not bundle a timezone database: callers must supply correct per-timestamp offsets from a trusted IANA timezone implementation or agency source. Tests cover the spring DST transition, invalid offsets, mixed timestamp modes, and CSV preservation.
