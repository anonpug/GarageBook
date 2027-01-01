# Project state

Updated 2027-01-01. Keep this short and current: replace old lines, do not add a log.

## Version

- 0.1.3 (release/version), merged to main.
- The NBTFoundry community catalog has 0.1.2. 0.1.3 is not submitted.

## Decisions

- Nothing is locked while the car is driven.
- The car mileage counts only after the owner says it matches the cluster.
- Records are append-only; a correction or void is a new record.

## Done

- 0.1.3: cut-off or split text, messages gone too soon, date wheels, a second push on the menu entry opening "Log a job".

## Known issues

- No known bug from testing on a computer.
- The date from the car clock has not been confirmed in a car.

## Test results

- CI on main passed (tests, memory-error checks, head-unit build) on 2027-01-01.
- In a car, only the mileage has been checked (docs/compatibility.md). Everything else is simulated.

## Next steps

- Submit 0.1.3 to the catalog, if the owner approves.
- Run the parked-car test in docs/testing.md.
