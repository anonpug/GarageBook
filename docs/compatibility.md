# Compatibility

GarageBook has not been run in any car. This page says what it was built for and what was checked on a computer.

| | Version |
| --- | --- |
| NBT App SDK | 0.24.1 (`f93319135e340ff1a8c87157e8248744d8872c95`, in `release/sdk.ref`) |
| NBT toolchain | 1.5.0, the one that SDK pins |
| NBT Manager used for the package check | 0.51.1 (`7d9a1b307270efee34dfd2ee1365fbbe16aaa5bc`) |
| Lowest bridge version in the package | 1.11 |

| Head unit | Package | State |
| --- | --- | --- |
| NBT Evo, iDrive 6 (ARM) | module, `qnx6.5-armv7le` | Builds and passes NBT Manager's package check. Not run in a car |
| Original NBT (Intel x86) | module, `qnx6.5-x86` | The same. NBT Manager's support for the unit is in beta |

## What it asks for

| Permission | Why | Without it |
| --- | --- | --- |
| Screen and controller | To show the app and use the knob | It cannot run |
| Car data: `driving.speedActual` only | To tell that the car stands still | The book is read only |
| Phone screen | The page in the phone app | No phone page |
| Status, settings, gamepad, touch | Heartbeat text, the debug log setting, other inputs | The rest works |

It sends nothing to the car and does not start by itself.

## Choices and limits

- **Mileage is entered by hand.** NBT Manager lists an odometer value but documents neither its unit nor how fresh it is, so GarageBook does not use it.
- **Parked means standing still, plus your word.** GarageBook uses NBT Manager's own standstill rule: a fresh speed of 0 within the last 3 seconds. No document says which value of the gear signal means Park, so the app asks you to confirm it once per stop.
- **The date is the head unit's clock.** It is not used when it is earlier than this version or than a date already in the book. Due dates then show as unknown.
- **Screens** were drawn at 800×480, 1024×480, 1280×480, 1440×540 and 1920×720 with no text cut.
- **English only.** The accent color is chosen in the app.
- The original NBT keeps OPTION for iDrive, so Settings opens from the dashboard's button there.
