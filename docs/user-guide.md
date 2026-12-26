# PRIME user guide

## Sign in

Open the PRIME application through the approved internal HTTPS address. Sign in with the account created by the application administrator. Sessions use a browser cookie and expire after the configured session lifetime. Use **Sign out** when finished.

The first administrator is created from bootstrap environment variables on the first database startup only. After that account exists, remove the bootstrap password from the deployment environment.

## Roles

| Role | Capabilities |
|---|---|
| Administrator | View scenarios and reports, create allocations, create/disable users, view audit events |
| Planner | Create and validate scenarios, run allocations, download reports |
| Viewer | View scenarios and download completed reports |

Disabled accounts cannot sign in. Disabling an account revokes its existing sessions. An administrator cannot disable their own account or the last active administrator.

Users can change their own password from the account menu. Passwords must contain at least 12 characters. A successful password change revokes all sessions for that user and requires a new sign-in.

## Create a planning scenario

1. Open **New scenario**.
2. Give the scenario a descriptive name.
3. Select the officer roster CSV.
4. Select the staffing demand CSV.
5. Choose **Validate and save scenario**.

The application invokes the native `prime validate` command before saving the scenario. A validation error is displayed and the invalid upload is removed from the private scenario directory. The original filenames are not used as storage paths.

Use the CSV column definitions and examples in the project README. The sample roster and demand data are fictional and suitable only for testing.

## Generate an allocation

1. Select a validated scenario.
2. Choose **Generate allocation**.
3. Enter a minimum rest interval in hours from 0 to 168.
4. The application invokes the C++17 allocation engine.
5. Review the assigned and unfilled position totals.
6. Open the scenario history to download both CSV reports.

The rest interval must be set according to approved agency policy. Zero means no extra rest buffer beyond overlap prevention. PRIME does not decide statutory or contractual rest policy.

## Review reports

- **Assignments CSV** lists each proposed assignment, shift time, officer, zone, role, skill, priority, and cumulative assigned hours.
- **Unfilled CSV** lists remaining positions and shortage explanations.

An allocation can complete successfully while some staffing demand remains unfilled. Do not treat successful report generation as proof that demand was fully met.

## Audit and access administration

Administrators can create new accounts with an assigned role, disable or re-enable accounts, and inspect recent audit events. The application records login/logout, password changes, user administration, scenario creation, and successful allocation events. Do not treat the application audit table as an immutable external audit archive.

## Data handling

All uploaded CSV inputs, SQLite records, and reports are stored in the private data directory configured by `PRIME_DATA_DIR`. They are not served as static files. Protect the persistent volume and backups. Use only synthetic data for public demonstrations and development.


## Shift times and daylight-saving changes

Existing local timestamps such as `2026-12-26T06:00` remain supported. For plans that cross timezone or daylight-saving changes, use ISO-8601 timestamps with an explicit UTC offset, for example `2026-03-08T01:30-05:00` and `2026-03-08T03:30-04:00`, or UTC timestamps ending in `Z`. PRIME converts these values to UTC instants for overlap, duration, and minimum-rest calculations while retaining the supplied text in reports.

Use explicit offsets for every start and end in the plan; do not mix offset timestamps with timestamps that have no offset. PRIME does not look up IANA timezone names or confirm that an offset is valid for a named locality. Obtain offsets from the agency's authoritative timezone rules and have a supervisor review schedules that cross DST transitions.
