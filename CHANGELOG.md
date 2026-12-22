# Changelog

Newest first.

## 0.1.0 (not released)

The first version. In a car only the mileage has been checked.

- Mileage read from the car's odometer, with entry by hand as a fallback. You compare it with the instrument cluster once before anything is worked out from it.
- A dashboard with the coming jobs, how much of each interval is used, the odometer and the last job.
- Service log with 24 kinds of jobs and 8 custom slots, single or together.
- Your own intervals by distance, months or both, with an optional reminder before they are due.
- Parts with the distance on each, through removal, refitting and replacement.
- A history where corrections and voids keep the original record.
- Up to 4 cars, each with its own mileage, schedule, parts and history.
- Checked, power-safe saves, recovery from a damaged file, and one backup on the unit.
- A view-only page in the NBT Manager phone app.
- Packages for NBT Evo and the original NBT.

Since 0.1.0-beta.2:

- The mileage counts as the car's own only while the car gives it. The last one stays with its date.
- A car mileage that fell or leapt is held back until you compare it with the cluster. Normal driving asks nothing.
- Your check of the mileage counts for the number that was on the screen.
- Correcting or voiding a record takes back the mileage it had set.
- A record without a date or mileage no longer makes an older job count as the last one.
- A part's distance is not counted twice when its records overlap, and the record to check is named.
- The dashboard says how many jobs are unknown and no longer says "Nothing due" over them.
- Once the car has been in Park, any other gear locks editing.
- The phone page names the car and the time on every page, and is sent again after a failed write.
- The package carries the license notices, and `make package` names the head unit it is for.

Books of both betas are kept. Neither beta can open a book saved by this version ([going back](docs/storage.md#a-file-that-cannot-be-read)).

Since 0.1.0-beta.1: GarageBook's own book mark replaces the three stripes beside the name, and the car's mileage waits for your check.
