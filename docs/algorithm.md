# Allocation algorithm and constraints

## Inputs

An officer record defines a unique roster ID, role, skills, preferred zone, available planning-period hours, maximum planning-period hours, and active status. A demand record defines a shift ID, local start and end timestamps, destination zone, required role and skill, number of positions, priority, and workload hours consumed by each assignment.

## Eligibility

An officer is eligible for a demand row only when the officer is active, the role matches (or the roster role is `*`/`any`), the required skill is present (or the roster skill list contains `*`), the home zone matches (or is `*`/`any`), and the lower of available and maximum hours can cover the assignment. Role, skill, and zone matching ignore letter case.

Shift timestamps accept legacy local `YYYY-MM-DDTHH:MM` values or explicit ISO-8601 `Z`/`+/-HH:MM` offsets. A plan cannot mix local-naive and explicitly zoned timestamps. Explicit offsets are converted to UTC minutes for elapsed-duration, overlap, and rest calculations, while the original strings are retained for reports. For DST transitions, supply the correct offset on each timestamp from an authoritative timezone source. PRIME does not resolve IANA timezone names or validate whether an offset is valid for a named locality.

The public allocation interface also validates roster identifiers, required text fields, non-negative finite hour limits, and non-empty skill sets. CSV rows must contain exactly the same number of fields as the header.

## Candidate indexing and ordering

PRIME builds lookup indexes for role, skill, and zone, including separate wildcard groups. For each demand row it chooses the smallest of the three matching candidate groups and checks the remaining eligibility conditions only against that subset. This avoids scanning the entire roster when a demand has a narrow skill, role, or zone. Demand rows are processed by descending priority, then ascending count of initially eligible officers, then stable lexical field order.

For each position, PRIME selects the eligible officer with the best tuple: exact-zone preference, projected workload utilization, previous assignment count, and roster ID. A selected officer is not eligible for another position with the same shift ID. An officer is also rejected when the proposed interval overlaps an assigned interval or when the gap to the nearest assigned interval is shorter than the optional `minimum_rest_hours` argument to the public API (or CLI flag `--minimum-rest-hours`). The default is zero hours. The same gap rule is applied before and after an existing assignment, so priority ordering cannot bypass it. A gap equal to the configured minimum is accepted. Cumulative workload hours cannot exceed the officer's effective cap, which is the lower of available and maximum hours.

## Report publication safety

Each output is written to a uniquely reserved staging directory adjacent to its destination. The completed file is published by creating a hard link at the destination path. Hard-link creation is atomic and fails when the destination already exists, avoiding the overwrite behavior that a POSIX rename can have after a separate existence check. Staging and destination remain on the same filesystem. If hard links are unsupported or publication fails, PRIME reports the error and does not use an overwrite-capable fallback. Assignment and shortage reports are published separately; this is not a filesystem transaction spanning both files.

## Shortages

Every partially or fully unfilled demand row is reported with the number of remaining positions and an explanation. No inactive, unqualified, over-capacity, same-shift-conflicted, or overlapping officer is force-assigned to conceal a shortage.

## Limitations

This is an explainable greedy heuristic. Candidate indexes reduce unnecessary roster scans, but the algorithm does not solve a global optimization problem and does not guarantee globally optimal staffing. It does not model travel time, leave data, fatigue, statutory rules, rank approval chains, IANA timezone-database lookups or verification of supplied offsets against named-location daylight-saving rules, or real-time incidents. The minimum-rest parameter is a configurable planning constraint, not a statutory default or a complete fatigue model. Set it from approved agency policy. The quality of the result depends on the accuracy and completeness of the supplied CSV files. A qualified supervisor must validate the inputs and review the outputs before any operational use.
