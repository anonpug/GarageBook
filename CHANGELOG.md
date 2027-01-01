# Changelog

Newest first.

## 0.1.3

Fixes only, found by drawing thousands of made-up books on every screen size.

- Text beside a long name is no longer cut off. The dashboard and the lists then use fewer words ("Overdue by 900 mi" for "Overdue by 900 mi, 12 days", "4,000+ mi" for "At least 4,000 mi") or smaller letters, and so do long buttons.
- A number or a date no longer breaks over two lines ("86," and "433 mi").
- A message stays for its 3.5 seconds even when the disk took longer than that, and the one about a failed save is shown in full.
- The date wheels keep the day through a shorter month: January 31, past February, is March 31. February 29 can be picked before its year, the 31st before its month, and the new year while the clock is a day behind.
- The number wheels go in round steps from their lowest value: 1 to 1,000, not 1,001.
- When a job is over by the distance but not by the time, the card says "Left" beside the time.
- A part whose known distance is less than 1 mi or km says "Unknown", not "At least 0 mi".
- "1 record", not "1 records".
- Pushing GarageBook's entry in iDrive twice no longer opens **Log a job** as well. The second push reached the app when its page came up. Pushes now count once the page has been there for half a second, also when it comes back from behind another screen.

## 0.1.2

- Built with NBT App SDK 0.29.2 and toolchain 1.6.0. SDK 0.24.1 cut the app's waits for input to 10 ms, so it woke far more often than it needed to.
- The SDK now handles a firm press of **BACK** itself, so the app's own workaround is gone. A controller link that drops while BACK is down is still not taken as a press.
- The dashboard says that **BACK** closes the app. Its bars stand clear of the text, and all buttons are taller, so the focus ring no longer touches the letters.

## 0.1.1

- The community catalog now also has the package for the original NBT. It has never run on a real one.
- One press of **BACK** goes one page back, and closes the app from the dashboard, however firmly it is pressed. A press longer than 0.4 seconds used to do nothing until it was held for 1.4.
- The number keys keep running iDrive's favorites while the app is open. Needs NBT Manager 0.57; on older versions they do nothing, as before.

## 0.1.0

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
- The phone page names the car and the time on every page, and is sent again after a failed write.
- The package carries the license notices, and `make package` names the head unit it is for.

Since 0.1.0-beta.3:

- Nothing is locked while the car is driven any more, and the app no longer asks if the car is parked. It no longer reads the gear.
- A mileage that comes and goes no longer keeps an old total alive as the car's own.
- The dashboard, schedule, parts and phone page say which mileage they were worked out from when the car gives none.
- Two jobs on one day, one without a mileage, no longer make a job look overdue for certain.
- Correcting the date of an old record no longer raises the mileage you entered since.
- A replaced odometer is asked about once and kept as a record. Older mileages are not compared with it.
- Mileages that beta.1 took from the car without your check are shown but not worked with until you compare.
- The knob stays on the same job when a list is sorted anew.
- Another car's book no longer affects the date of this car's mileage.
- A phone page is sent again after a failed write even if it has not changed.
- Confirming a mileage you did not change no longer asks "Lower than before?" with the same number twice.
- A mileage rounded to whole miles no longer turns a job's distance to unknown right after it was logged.
- A new record with the same mileage as one of another day is no longer marked "Check this".
- BACK on "Does the mileage match?" goes back, and the button that says no is named No.
- The date is the one the car shows, when the head unit's clock runs in another time zone. A job logged in the evening no longer gets tomorrow's date. This reads one more value from the car, `vehicle.time`, and has not been tried in a car.
- A job that has tomorrow's date for that reason no longer makes its due date unknown until then.
- While the display refuses frames, the knob and touch do nothing that nobody can see. Holding BACK still closes the app.
- The dashboard no longer asks for jobs and intervals that are there. It says what is missing.
- The boxes to tick are square on every screen.
- "1 day" and "1 month" instead of "1 days" and "1 months".

The books of all three betas are kept. None of them can open a book saved by this version ([going back](docs/storage.md#a-file-that-cannot-be-read)).

The accent colors are now Orange, Electric Blue, Neon Green, Ultraviolet, Race Red and Racing Yellow. A book with one of the paler colors opens with the one that replaced it.

Since 0.1.0-beta.1: GarageBook's own book mark replaces the three stripes beside the name, and the car's mileage waits for your check.
