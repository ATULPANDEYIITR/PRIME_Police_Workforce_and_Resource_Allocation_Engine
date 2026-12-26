# PRIME database and storage

## SQLite schema

The application uses a single SQLite database file configured by `PRIME_DB_PATH`. Foreign-key enforcement, WAL journaling, and a 30-second busy timeout are enabled.

| Table | Purpose | Key relationships |
|---|---|---|
| `users` | Usernames, password hashes, roles, disabled status | Parent of sessions, plans, runs, audit events |
| `sessions` | Hashed opaque session token, CSRF hash, expiry | Belongs to a user |
| `plans` | Scenario name, input paths, validation counts, creator | Belongs to a user |
| `allocation_runs` | Run status, rest value, result counts, private output directory | Belongs to a plan and user |
| `audit_events` | Actor, action, resource and JSON metadata | References user where available |
| `login_attempts` | Keyed identity hash, attempt window, lockout expiry | No raw IP or password stored |

The current schema is initialized at SQLite `user_version=1`. There is no independent database server, migration CLI, or automatic multi-instance synchronization.

## File storage

The private data directory contains:
- `plans/{uuid}/input/officers.csv`
- `plans/{uuid}/input/demand.csv`
- `plans/{uuid}/runs/{uuid}/assignments.csv`
- `plans/{uuid}/runs/{uuid}/unfilled.csv`

The browser cannot fetch these files by path. Downloads are served only after checking the authenticated user role and database run record.

## Backup boundary

A restorable backup must include both the SQLite database and the complete private plan directory. Preserve file permissions and timestamps where the backup medium supports them. Protect backup media and test restores in an isolated environment. See the maintenance-window example in [deployment.md](deployment.md).

## Retention

The application does not automatically delete plans, uploaded roster data, reports, or audit events. Configure retention and secure deletion in accordance with the owning organization's approved records policy. Implement and test automated retention before collecting non-synthetic records at scale.
