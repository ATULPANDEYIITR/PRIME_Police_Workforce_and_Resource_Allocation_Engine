# PRIME application deployment

This guide deploys the browser-based PRIME planning console and the existing C++17 allocation engine as one container. The application is suitable for a controlled internal pilot after the owning organization completes its security, policy, privacy, and operational reviews. It is not a live dispatch platform.

## Runtime architecture

- FastAPI serves the web interface and versioned JSON API.
- SQLite stores user accounts, sessions, scenario metadata, allocation-run metadata, and audit events.
- Uploaded CSV inputs and generated reports are stored in a private persistent data directory.
- The C++17 PRIME CLI validates CSV inputs and performs allocation.
- The browser UI uses same-origin requests and has no third-party runtime assets.

The container uses a multi-stage build. The C++ compiler and CMake are used in the build stage only. The runtime runs as the unprivileged UID/GID 10001, drops Linux capabilities, uses a read-only container root filesystem, and writes persistent data only to the mounted data volume.

## Requirements

- Docker Engine with Docker Compose v2.
- A host with a supported 64-bit Linux kernel for the recommended Compose deployment.
- An approved TLS-terminating reverse proxy for access beyond localhost.
- A protected, backed-up storage location for the named volume.
- An agency-approved account, password, retention, and access-control policy.

## First deployment

1. Clone the repository and enter its root directory.
2. Create a private environment file:

   ```bash
   cp .env.example .env
   chmod 600 .env
   ```

3. Generate a unique application signing secret and set the first administrator credentials:

   ```bash
   openssl rand -hex 32
   ```

   Place the generated value in `PRIME_SECRET_KEY`. Set `PRIME_BOOTSTRAP_ADMIN_USERNAME` and a unique password of at least 12 characters in `PRIME_BOOTSTRAP_ADMIN_PASSWORD`. Do not reuse a production password in documentation, source control, CI, or chat.

4. Review every setting in `.env`. Keep `PRIME_SECURE_COOKIE=true` for HTTPS deployments.
5. Build and start:

   ```bash
   docker compose build --pull
   docker compose up -d
   docker compose ps
   docker compose logs --tail=100 prime
   ```

6. Confirm readiness locally:

   ```bash
   curl --fail http://127.0.0.1:8080/health/ready
   ```

7. Access the console through an approved HTTPS reverse proxy. The container port is bound to loopback and is not intended for direct internet exposure.
8. Sign in with the bootstrap administrator account. Create named planner and viewer accounts. After the administrator is created and sign-in works, remove `PRIME_BOOTSTRAP_ADMIN_PASSWORD` from the environment file and recreate the service. Bootstrap credentials are only used when the database contains no users.

## Environment reference

| Variable | Required | Default | Purpose |
|---|---|---|---|
| `PRIME_SECRET_KEY` | Yes | None | Unique signing secret, minimum 32 bytes |
| `PRIME_BOOTSTRAP_ADMIN_USERNAME` | First startup only | None | Initial administrator username |
| `PRIME_BOOTSTRAP_ADMIN_PASSWORD` | First startup only | None | Initial administrator password, 12-256 characters |
| `PRIME_DATA_DIR` | No | `./var` | Private input and report storage |
| `PRIME_DB_PATH` | No | `$PRIME_DATA_DIR/prime.sqlite3` | SQLite database path |
| `PRIME_EXECUTABLE` | No | `build/prime` | Native allocation engine path |
| `PRIME_SECURE_COOKIE` | No | `true` | Marks authentication cookies Secure |
| `PRIME_MAX_UPLOAD_BYTES` | No | 26214400 | Per-file upload ceiling; 1 KiB-100 MiB |
| `PRIME_SESSION_TTL_SECONDS` | No | 28800 | Session lifetime; 5 minutes-24 hours |
| `PRIME_ALLOCATION_TIMEOUT_SECONDS` | No | 180 | Allocation process timeout; 5-1800 seconds |
| `PRIME_MAX_CONCURRENT_ENGINE_PROCESSES` | No | 2 | Maximum simultaneous native processes; 1-8 |

For local HTTP development only, set `PRIME_SECURE_COOKIE=false`. Never disable secure cookies on an HTTPS deployment.

## Local development without Docker

Build the C++ engine and install Python requirements:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release --parallel 2
python -m venv .venv
# Activate the virtual environment, then:
python -m pip install -r requirements-dev.txt
```

Set the environment variables from `.env.example` in the shell. Use a local database/data directory, the built engine path, a random secret, a bootstrap username/password, and `PRIME_SECURE_COOKIE=false`. Start the app:

```bash
uvicorn app.main:app --reload --host 127.0.0.1 --port 8080
```

Open `http://127.0.0.1:8080`. The `--reload` option is for development only.

## Reverse proxy and TLS

Place an organization-managed reverse proxy in front of the loopback-bound container. Terminate TLS there, redirect HTTP to HTTPS, restrict access to approved network segments, configure a request-body limit slightly above twice the configured per-file ceiling to account for multipart overhead, and forward only the headers needed by the application. Do not expose port 8080 publicly. Configure proxy timeouts to exceed the configured allocation timeout only where operational policy allows.

Do not enable arbitrary trusted proxy headers or broad CORS origins. This application intentionally uses same-origin browser requests and does not configure CORS.

## Backup and recovery

The persistent volume contains the database, uploaded input CSVs, and generated report CSVs. Back up the complete data directory as one protected unit using a consistent storage snapshot or a maintenance window. For a direct SQLite copy while running, use the SQLite online backup API rather than copying only the main database file while WAL writes may be pending.

Example maintenance-window backup:

```bash
docker compose stop prime
docker run --rm -v <compose-project>_prime_data:/source:ro \
  -v "$PWD/backups:/backup" alpine:3.21 \
  sh -c 'tar -czf /backup/prime-data-$(date -u +%Y%m%dT%H%M%SZ).tar.gz -C /source .'
docker compose start prime
```

Protect backups to the same or stronger standard as the live roster and allocation reports. Test restoration periodically into an isolated environment before relying on the backup. Retention periods must follow the owning organization's policy.

## Upgrade

1. Back up the persistent data volume.
2. Review the release notes and dependency changes.
3. Build the new image and run the validation workflow.
4. Recreate the service:

   ```bash
   docker compose build --pull
   docker compose up -d
   docker compose ps
   docker compose logs --tail=100 prime
   ```

The app initializes additive SQLite tables and retains existing data. Do not downgrade a database after a schema upgrade without a tested restore.

## Container registry publication

The repository includes `.github/workflows/publish-container.yml` to distribute versioned images to GitHub Container Registry (GHCR).

- Pushing a version tag such as `v1.1.0` builds and publishes the image.
- A manual workflow run builds without publishing by default. Publishing requires explicitly enabling the `publish` input.
- The image name is `ghcr.io/atulpandeyiitr/prime-police-workforce-allocation`.
- Published packages may default to private visibility. Review the package access policy in GitHub before sharing an image outside the owning account or organization.

For a controlled host, pull the reviewed version tag and deploy with a protected `.env` and persistent volume. Pin deployment to a version tag or digest rather than `latest`. Verify the image digest and deployment record during release acceptance.

The registry workflow is a release-delivery mechanism, not a hosting service. It does not create a virtual machine, reverse proxy, domain, TLS certificate, production secrets, or agency deployment approval.

## Operational limitations

- SQLite and one Uvicorn worker are used for a single-instance internal deployment. Do not scale this container horizontally or put multiple app replicas against the same SQLite file.
- There is no external identity provider, agency directory integration, multi-factor authentication, or centralized secret manager in this release.
- The login limiter is keyed by a keyed hash of client IP plus normalized username and stored in SQLite. Ensure a reverse proxy does not allow clients to spoof forwarded IP headers.
- Native engine subprocess concurrency is bounded by `PRIME_MAX_CONCURRENT_ENGINE_PROCESSES`; requests wait briefly for a slot and receive a retryable service response when capacity remains full.
- HTTP logs are JSON records with generated request IDs, method, path, status, and duration. Request bodies, cookies, credentials, and CSV contents are not logged.
- Audit events cover application authentication, user administration, scenario creation, and successful allocation. They are not a tamper-proof external audit service.
- Assignment and unfilled reports are published separately, not as one cross-file transaction.
- The application has not been independently penetration-tested, certified, or approved for classified or live operational information.
- The C++ planner remains a greedy decision-support heuristic and does not replace supervisor review or agency policy.

Before a production pilot, complete threat modelling, a security assessment, backup/restore rehearsal, data-retention review, load testing with representative synthetic data, TLS/proxy validation, and an agency-authorized user acceptance test.
