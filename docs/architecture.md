# PRIME application architecture

## Components

```text
Browser
  |
  | same-origin HTTPS (reverse proxy)
  v
FastAPI application (one worker)
  |-- /assets/*        Static responsive dashboard
  |-- /api/v1/auth/*   Login, logout, session
  |-- /api/v1/users    Administrator user management
  |-- /api/v1/plans    Scenario validation and listing
  |-- /api/v1/runs     CSV report download
  |-- /api/v1/audit    Administrator audit view
  |
  |-- SQLite           users, sessions, plans, runs, audit
  |
  |-- Private storage  uploaded CSV inputs and generated reports
  |
  v
PRIME C++17 CLI
  |-- validate
  |-- allocate
  v
CSV validation / deterministic staffing allocation
```

## Trust boundaries

- The browser is untrusted. The API validates every request and never trusts the uploaded filename for a storage path.
- Uploaded data is stored under generated UUID paths in the private data directory, not under the static web root.
- The engine is invoked with an argument array and `shell=False`; uploads and plan names are never interpolated into a shell command. Native invocations are bounded by a configurable in-process semaphore and a per-operation timeout. Request logs include a generated correlation ID and timing metadata, not request bodies or secrets.
- Session cookies are opaque, random, HttpOnly, SameSite=Strict and Secure when configured. Only a hash of the session token is stored in SQLite.
- A separate readable CSRF cookie is compared against the request header and a hash stored with the session.
- Passwords are stored as PBKDF2-HMAC-SHA256 hashes with random per-password salts.
- Role checks distinguish administrator, planner and viewer operations.
- Report downloads use database-controlled paths and verify that the resolved directory remains within the private plan storage root.

## Data model

- `users`: unique case-insensitive username, password hash, role, disabled state and creation time.
- `sessions`: hashed opaque token, CSRF-token hash, user, and expiry.
- `plans`: scenario label, private input paths, validated roster/demand counts and creator.
- `allocation_runs`: scenario, status, rest constraint, report counts, private report directory and creator.
- `audit_events`: actor, action, resource, compact JSON metadata and timestamp.
- `login_attempts`: keyed hash of client identity, attempt count, rolling window and lockout expiry.

The SQLite schema is initialized at `PRAGMA user_version=1`. Schema creation is idempotent. Future non-additive migrations must be versioned and tested before a production upgrade.

## Request flow

1. An administrator signs in and receives an opaque session cookie and CSRF cookie.
2. The administrator creates planner/viewer accounts. Disabled accounts cannot sign in and existing sessions are revoked when an account is disabled.
3. A planner uploads two CSV files. Each file is subject to a configured size limit.
4. The application stores files under a UUID scenario directory and invokes `prime validate`.
5. A scenario is inserted only after successful native validation.
6. A planner submits a minimum-rest value. The API validates the range and invokes `prime allocate` using a timeout and argument array.
7. The application records completed-run metadata and audits the action.
8. Authorized users download the generated CSV reports.

## Application boundaries

The application does not include live police-system integration, automated dispatch, personnel tracking, payroll, leave synchronization, geolocation, identity-provider SSO, multi-factor authentication, or a global optimization solver. The roster and demand CSVs remain the source of truth for each scenario. All allocations are proposals requiring human approval.
