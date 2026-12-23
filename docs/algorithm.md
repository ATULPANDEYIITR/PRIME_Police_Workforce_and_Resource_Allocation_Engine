# Allocation algorithm and constraints

## Inputs

An officer record defines a unique roster ID, role, skills, preferred zone, available planning-period hours, maximum planning-period hours, and active status. A demand record defines a shift ID, destination zone, required role and skill, number of positions, priority, and hours consumed by each assignment.

## Eligibility

An officer is eligible for a demand row only when the officer is active, the role matches (or the roster role is \`*\`/\`any\`), the required skill is present (or the roster skill list contains \`*\`), the home zone matches (or is \`*\`/\`any\`), and the lower of available and maximum hours can cover the shift.

## Ordering and selection

Demand rows are processed by descending priority, then ascending count of initially eligible officers, then stable lexical field order. Each position selects the eligible officer with the best tuple: exact-zone preference, projected utilization, previous assignment count, and roster ID. A selected officer is not eligible for another position with the same shift ID. Cumulative assigned hours cannot exceed the officer's effective cap.

## Shortages

Every partially or fully unfilled demand row is reported with the number of remaining positions and an explanation. No inactive, unqualified, over-capacity, or same-shift-conflicted officer is force-assigned to conceal a shortage.

## Limitations

This is an explainable greedy heuristic. It does not solve a global optimization problem and does not model time-of-day overlap within differently named shifts, travel time, leave data, fatigue, statutory rules, rank approval chains, or real-time incidents. The quality of the result depends on the accuracy and completeness of the supplied CSV files. A qualified supervisor must validate the inputs and review the outputs before any operational use.
