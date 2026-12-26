# Security policy and operational boundary

## Reporting a vulnerability

Do not publish sensitive operational data, credentials, or exploit details in a public issue. Contact the repository owner through a private channel and provide a concise description, affected version/commit, reproduction steps using synthetic data, and impact.

## Current safeguards

- Passwords are hashed with PBKDF2-HMAC-SHA256, random 128-bit salts, and 310,000 iterations.
- Session tokens are random opaque values; only SHA-256 hashes are stored.
- Session cookies are HttpOnly, SameSite=Strict, and Secure when `PRIME_SECURE_COOKIE=true`.
- Mutating authenticated API requests require a CSRF double-submit token bound to the stored session hash.
- Login attempts are throttled by a keyed hash of client IP plus normalized username; raw IP addresses are not persisted in the login-attempt table.
- Users have admin, planner, or viewer roles. Disabled users lose active sessions.
- File uploads have per-file size limits and are stored outside the static web root under generated identifiers.
- Native engine subprocess calls use a fixed executable path, argument arrays, no shell, and a timeout.
- The API sets Content Security Policy, frame, MIME-sniffing, referrer, and permissions headers.
- Generated request IDs are returned in `X-Request-ID`; structured logs omit request bodies, cookies, credentials, and uploaded file contents.
- Native-engine subprocess concurrency and execution time are bounded.
- CSV parsing and allocation constraints remain enforced by the native C++ engine.
- Report publication refuses to replace an existing destination.

## Deployment requirements

Use HTTPS through an approved reverse proxy. Keep the container port private, set a unique random `PRIME_SECRET_KEY`, protect the environment file, persist and encrypt the data volume and backups according to agency policy, restrict administrative accounts, and patch dependencies routinely.

The supplied Compose profile runs one application process and one SQLite database. It is not configured for high availability, horizontal scaling, SSO, MFA, external audit-log immutability, or classified-data handling.

## Explicit non-claims

This project has not been independently penetration-tested or certified against ISO 27001, SOC 2, OWASP ASVS, or any law-enforcement information-security regime. No compliance claim should be inferred from these controls. The software is decision support only and does not make final staffing or dispatch decisions.
