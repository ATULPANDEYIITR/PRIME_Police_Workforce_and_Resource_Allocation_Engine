# PRIME API reference

The API is same-origin and versioned under `/api/v1`. Interactive documentation is available at `/api/docs`; the OpenAPI schema is at `/api/openapi.json`. Health probes are unauthenticated and reveal only service readiness.

All mutation routes require an authenticated session and the `X-CSRF-Token` header matching the `prime_csrf` cookie. Browser requests must remain same-origin. JSON endpoints use `application/json`; scenario creation uses `multipart/form-data`.

## Authentication

| Method | Route | Purpose | Access |
|---|---|---|---|
| POST | `/api/v1/auth/login` | Sign in; sets session and CSRF cookies | Public, rate limited |
| GET | `/api/v1/auth/me` | Current user and role | Signed in |
| POST | `/api/v1/auth/logout` | Revoke current session | Signed in + CSRF |
| POST | `/api/v1/auth/password` | Change own password and revoke all sessions | Signed in + CSRF |

Login body:

```json
{"username":"planner1","password":"example-password-from-secret-manager"}
```

Password-change body:

```json
{"current_password":"current-password","new_password":"new-password-at-least-12"}
```

## Users

| Method | Route | Purpose | Access |
|---|---|---|---|
| GET | `/api/v1/users` | List user accounts | Admin |
| POST | `/api/v1/users` | Create an admin, planner, or viewer | Admin + CSRF |
| PATCH | `/api/v1/users/{id}` | Enable or disable an account | Admin + CSRF |

Create-user body:

```json
{"username":"planning.viewer","password":"long-unique-temporary-password","role":"viewer"}
```

The username accepts letters, digits, dot, underscore, and hyphen. Password length is 12-256 characters.

## Planning and reporting

| Method | Route | Purpose | Access |
|---|---|---|---|
| GET | `/api/v1/metrics` | Scenario, run, assigned and unfilled totals | Signed in |
| GET | `/api/v1/plans` | List the latest 200 scenarios | Signed in |
| POST | `/api/v1/plans` | Upload, validate and save a scenario | Admin/planner + CSRF |
| GET | `/api/v1/plans/{id}` | Scenario metadata and run history | Signed in |
| POST | `/api/v1/plans/{id}/allocate` | Generate a proposed allocation | Admin/planner + CSRF |
| GET | `/api/v1/runs/{id}/assignments.csv` | Download assignment report | Signed in |
| GET | `/api/v1/runs/{id}/unfilled.csv` | Download shortage report | Signed in |
| GET | `/api/v1/audit?limit=100` | Read recent audit events | Admin |

Scenario upload fields:

- `name`: scenario name (maximum 100 characters).
- `officers_file`: officer roster CSV.
- `demand_file`: staffing demand CSV.

Allocation request:

```json
{"minimum_rest_hours":8}
```

The rest interval accepts a finite value from 0 to 168 hours. This is a configurable planning parameter, not a legal recommendation.

## Health probes

| Method | Route | Meaning |
|---|---|---|
| GET | `/health/live` | Process is responding |
| GET | `/health/ready` | SQLite and the native engine are available |

## Error responses

The API uses standard HTTP status codes with a JSON `detail` field:

- `400`: invalid operation or current password.
- `401`: missing/expired session or invalid credentials.
- `403`: insufficient role or invalid CSRF token.
- `404`: scenario or report not found.
- `409`: duplicate username.
- `413`: upload size limit exceeded.
- `422`: invalid request or CSV validation rejected by PRIME.
- `429`: login throttling.
- `502` / `503`: engine integration or readiness issue.
- `504`: engine execution timed out.

Do not expose full error traces to end users. The service does not return session tokens or password hashes in API responses.
