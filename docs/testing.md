# Tests

In a car only the mileage has been checked ([what and when](compatibility.md#what-has-been-checked-in-a-car)). `make test` runs all of it on a computer, and CI repeats it on every pull request. There the package test signs the modules of both head units with a throwaway key and checks them with NBT Manager's own verifier. On a computer without that verifier it is skipped.

| Program | What it checks |
| --- | --- |
| `test_core` | Dates, distances, due rules, records and the file format, with a second, simpler calculator and seeded random cases |
| `test_store` | Saving and loading with the disk failing or the power going at every single step |
| `test_ui` | Whole jobs by the knob alone, a fresh install, updates from all three betas, the mileage from the car and what happens when it stops, comes and goes, leaps, or the odometer is replaced, lists that are sorted anew under the knob, the editing lock, repair, and 6 random walks through the app that are reloaded and compared |
| `render_gallery` | Every screen at five sizes, with no text cut |
| `test_app.py` | The real program on a virtual display: launch, saved book, moving car, damaged book, idle load, phone page, signed packages |
| `bench` | Times with a full book. Not a pass or fail test |

`make test-asan` runs the same programs, without the package test, under AddressSanitizer and UndefinedBehaviorSanitizer.

## The plan's test list

**Done** means covered by the tests above. **Car** means only a car can show it.

| ID | Scenario | State |
| --- | --- | --- |
| G01 | First start with no mileage or date | Done: `test_ui`, `test_core`. The car's mileage counts for nothing until you say that it matches the cluster |
| G02, G03 | One record per save, none on cancel, no double press | Done: `test_ui` |
| G04 | Several jobs together, disk failure | Done: `test_core`, `test_ui` |
| G05, G06, G07 | Due limits, month ends, leap days, one unknown limit | Done: `test_core` |
| G08 | Changing the unit changes no record | Done: `test_core` |
| G09 | Lower or much higher mileage is asked about | Done for entry by hand, and for a car reading that does not follow from the last one: `test_core`, `test_ui` |
| G10, G11 | Inspections, later intervals, corrections, voids, records without a date or mileage | Done: `test_core`, `test_ui`. There is no import |
| G12 | Fit, service, remove, replace, fit again, fittings that overlap | Done: `test_core`, `test_ui` |
| G13 | Several cars never mix | Done: `test_core`, `test_ui`. A book cannot be moved to another unit |
| G14, G15 | Power loss, full disk, damaged or newer files | Done on a simulated disk and a real folder: `test_store`. **Car** for the real one |
| G16 | Going back to an older version | A newer book is refused and kept: `test_store`. The older formats are still read, and a mileage nobody compared is dropped: `test_core` |
| G17 | 5,000 records and more | Done at the limit of 6,000: `test_core`, `bench` |
| G18 | All screen sizes | Done at five sizes. English only |
| G19 | BACK, fast turns, presses on a screen not seen yet | Done: `test_ui`, `test_app.py`. **Car** for the feel |
| G20 | No or old speed, and after a pause | Done: `test_core`, `test_ui`, `test_app.py`. **Car** for the gear's Park value |
| G21, G22 | Camera, parking sensors, sleep and wake | **Car**. The health check is covered by `test_app.py` |
| G23 | Both packages | Done: built and accepted by `nbt-verify`, altered copies refused |
| G24 | NBT Manager update | Checked against 0.51.1 only |
| G25 | Backup and restore | Done for the copy on the unit: `test_store`, `test_ui` |
| G26 | Idle load and save time | Done on a computer: idle load in `test_app.py`, times in `bench`. **Car** for real times |
| G27 | A wheel set with a missing mileage | Done as for any part: `test_core`. The total says "At least" |
| G28 | Reminders on and off, a new day | Done: `test_core`, `test_ui` |

NBT Manager's virtual-machine test of the module was not run, because it needs BlackBerry's QNX development kit.

## Test in a parked car

Use only a car that is parked and stays parked. Write down the unit, the NBT Manager version, the package's SHA-256 and what happened. Do not drive to test anything. A passenger can look at step 10 on a normal trip.

1. Install the package. Note which permissions NBT Manager lists.
2. Open GarageBook. The welcome page appears, and the footer changes to **In Park** (or **Standing still**) within a few seconds.
3. Set the units. The mileage is filled in: compare every digit with the cluster, once in miles and once in kilometres. In miles it may differ by 1. Choose **It matches** only if it does. Track two items and choose **Done**. In Park, no question whether the car is parked should come up. If the footer says **In gear** although the car is in Park, note it: the app then cannot be edited in this car.
4. Log a job, check that the mileage is filled in, and save it. Close the app by holding BACK, and open it again. The record is there.
5. After a normal trip, open GarageBook and compare the mileage with the cluster again.
6. Correct the record, then void it. All three entries are in the history.
7. Fit a part. After the next trip, check the distance on it. Replace it.
8. Make a backup, log another job, and go back to the backup.
9. With a job half entered, shift to reverse with your foot on the brake so that the camera appears, then go back to Park. The app returns, and nothing was saved. In any gear but Park the footer says **Not in Park: read only**.
10. While the car is driven, only the summary shows and its buttons are grey. The odometer moves on.
11. Lock the car until iDrive sleeps, then come back. The book is complete.
12. Open the phone page. The car and the time are at its top. Look through the schedule and the history, then switch iDrive to another screen: the time stops. Switch back: it goes on.
13. Install the same version with a higher sequence number. The book is still there.
