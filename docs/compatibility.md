# Compatibility

GarageBook has run in one car, its author's with NBT Evo, where only the mileage was checked. This page says what it was built for and what was checked on a computer.

| | Version |
| --- | --- |
| NBT App SDK | 0.24.1 (`f93319135e340ff1a8c87157e8248744d8872c95`, in `release/sdk.ref`) |
| NBT toolchain | 1.5.0, the one that SDK pins |
| NBT Manager used for the package check | 0.51.1 (`7d9a1b307270efee34dfd2ee1365fbbe16aaa5bc`) |
| Lowest bridge version in the package | 1.11 |

| Head unit | Package | State |
| --- | --- | --- |
| NBT Evo, iDrive 6 (ARM) | module, `qnx6.5-armv7le` | Builds and passes NBT Manager's package check. Runs in the author's car |
| Original NBT (Intel x86) | module, `qnx6.5-x86` | Builds and passes the same check. Not run in a car. NBT Manager's support for the unit is in beta |

## What it asks for

| Permission | Why | Without it |
| --- | --- | --- |
| Screen and controller | To show the app and use the knob | It cannot run |
| Car data: `driving.odometer` | The mileage | You enter it by hand |
| Car data: `driving.speedActual`, `driving.gear` | To tell that the car stands still and is in Park | Without a speed the book is read only. Without a gear the app asks if the car is parked |
| Phone screen | The page in the phone app | No phone page |
| Status, settings, gamepad, touch | Heartbeat text, the debug log setting, other inputs | The rest works |

It sends nothing to the car and does not start by itself.

## What has been checked in a car

So far only the mileage, on 22 December 2026 with 0.1.0-beta.1. The rest of this table is filled in from [the parked-car test](testing.md#test-in-a-parked-car).

| Path | On a computer | In a car |
| --- | --- | --- |
| First start, and comparing the mileage | Passed | Not yet |
| Mileage from `driving.odometer`, whole kilometres | Passed with made-up values | Matches the cluster exactly, in miles (0.1.0-beta.1) |
| Lock from `driving.speedActual` and `driving.gear` | Passed with made-up values | Not yet |
| Logging a job, saving and opening the book again | Passed | Not yet |
| Update from 0.1.0-beta.1 | Passed with a book made by that version's code | Not yet |
| Phone page | Passed on a computer | Not yet |
| Package for NBT Evo | Built, and accepted by NBT Manager's verifier | Installs and runs (0.1.0-beta.1) |
| Package for the original NBT (x86) | Built, and accepted by NBT Manager's verifier. NBT Manager's simulator was not run | Not yet |

## Choices and limits

- **The odometer is read as whole kilometres.** NBT Manager lists `driving.odometer` without a unit. Three other projects agree on kilometres: [BMWConnectedAnalysis](https://github.com/BimmerGestalt/BMWConnectedAnalysis/blob/main/docs/cds.md), NBTFoundry's [nf-ha-bridge](https://github.com/NBTFoundry/nf-ha-bridge) and a [gauge app](https://github.com/MGD4096/Gauge-App-for-NBTEvo-and-EntryNav2) that was checked in an EntryNav2 car. In the author's NBT Evo car GarageBook's mileage matches the cluster exactly, in miles. Other cars have not been checked, so it asks you to compare its mileage with the cluster and works nothing out from it until you say that they match. In miles the two can differ by 1.
- **An odd value is not taken.** GarageBook uses a total only when two readings in a row agree, and ignores 0 and anything above 2,000,000 km. The car's total then replaces one entered by hand. A total that does not follow from the last one is not taken until you compare it with the cluster: one that fell, or one that rose by more than 2,500 km a day or 50,000 km at once. Saved records never change.
- **Parked means standing still and in Park.** Standing still is NBT Manager's own rule: a fresh speed of 0 within the last 3 seconds. Gear 3 is taken as Park, from the same projects. Once the car has been in Park while GarageBook is open, any other gear locks editing. A car whose gearbox never says Park may have a manual one: there the app asks you to confirm once per stop that the car is parked.
- **The car's mileage is live only while it can be read.** NBT Manager passes on changes only, so an unchanged total is still right. When it can no longer be read, or the speed that comes every second has stopped for 10 seconds, the last mileage stays with its date and is not filled into new jobs.
- **A record without a date or mileage** counts as older than those written after it. If it was written after the last known job, it may be the later one, and the app says that it is not certain instead of saying that the job is due.
- **The date is the head unit's clock.** It is not used when it is earlier than this version or than a date already in the active car's book. Due dates then show as unknown.
- **Screens** were drawn at 800×480, 1024×480, 1280×480, 1440×540 and 1920×720 with no text cut.
- **A refused frame** is noticed on the original NBT only. On NBT Evo NBT Manager's runner shows the frame and does not tell the app whether that worked, so there a drawn frame counts as shown.
- **The phone page** needs a phone app that knows lists (bridge 1.11). An older one shows the first page and the state, but not the lists. The page keeps its last content while GarageBook is behind iDrive or closed: the time at the top says of when it is.
- **English only.** The accent color is chosen in the app.
- The original NBT keeps OPTION for iDrive, so Settings opens from the dashboard's button there.
