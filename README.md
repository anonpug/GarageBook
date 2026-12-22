# GarageBook for iDrive

> **Warning: installing or modifying this software can brick your head unit. Recovery may require professional service or replacement, at your expense. Provided AS IS; use at your own risk, subject to applicable law.** [Read the risk and liability disclaimer](DISCLAIMER.md).

**Your car's service notebook, on its own screen.** Log the jobs you do, set your own intervals, keep track of the parts you fit, and see what is due next. The iDrive knob is all you need.

[Install](#install) · [Use](#use) · [On your phone](#on-your-phone) · [Changelog](CHANGELOG.md)

<img src="docs/assets/home.png" alt="GarageBook's dashboard: engine oil due in 1,080 miles, a mileage of 86,420 and counts of jobs due, due soon and not known" width="960">

> **Not tested in a car yet.** There is no release to download so far. GarageBook has only been run on a computer.

*Previews of the iDrive interface with example entries, not in-car photos.*

**Schedule** · What is due, soon or not known, sorted by what comes first.

<img src="docs/assets/schedule.png" alt="Schedule with engine oil and oil filter marked Soon, and coolant with no job recorded" width="960">

<details>
<summary>See more screens: a tracked item, Review, Parts, History, Settings, and the view while driving</summary>

**A tracked item** · Its last job, and the intervals you set.

<img src="docs/assets/item.png" alt="Brake fluid, not due for 6 months, with its last job and a 24 month interval" width="960">

**Review** · Nothing is written before you see this page and press Save.

<img src="docs/assets/review.png" alt="Review of an oil and filter job with the date, the mileage and a Save button" width="960">

**Parts** · What is fitted, and the distance on each part.

<img src="docs/assets/parts.png" alt="Parts list with coilovers, a flex-fuel kit, front brake pads and a differential" width="960">

**History** · Every record, newest first.

<img src="docs/assets/history.png" alt="History with filters and the newest oil and filter records" width="960">

**Settings** · Units, date format, accent color and reminders.

<img src="docs/assets/settings.png" alt="Settings with items to track, units, date format, accent color and reminder options" width="960">

**While driving** · Only the summary, with nothing to press.

<img src="docs/assets/home-moving.png" alt="The dashboard while the car moves, with its buttons greyed out" width="960">

</details>

## Install

GarageBook runs in [NBT Manager](https://github.com/NBTFoundry/manager) and opens from its **App Manager**. There is no published package yet: you can [build and sign your own](docs/development.md#package-for-your-car).

- **NBT Evo (iDrive 6):** built and checked against NBT Manager 0.51.1.
- **Original NBT (Intel x86):** a separate package. NBT Manager's own support for this unit is in beta.

Neither has been tried in a car. See [compatibility](docs/compatibility.md) for what was checked and how.

**Allow car data when NBT Manager asks.** GarageBook reads one value, the speed iDrive shows, to tell that the car stands still. Without it you can look at the book but not change it.

## Use

1. On the first start, choose the units and date format, enter the mileage from the instrument cluster, and pick the items to track.
2. Open an item in **Schedule** to set how often it is due, by distance, by months, or both. Take the numbers from your owner's manual or your own plan. GarageBook suggests none.
3. After a job, choose **Log job**, pick what was done, set the date and mileage, and press **Save** on the review. Jobs done together can be saved in one go.
4. Confirm the mileage now and then with **Mileage** on the dashboard. GarageBook does not read the odometer.

Turn the knob to choose and press to open. **BACK** goes one step back, and holding it closes the app. On NBT Evo, **OPTION** switches between the dashboard and Settings.

Entries can be changed only while the car reports that it stands still and you have confirmed that it is parked.

## On your phone

The NBT Manager phone app can show the book: open the car, then **GarageBook → Phone page**. It has the next jobs, the schedule, the parts, the history and the app's status.

It is view only, and GarageBook has to be open in the car. While iDrive shows another screen, the phone keeps the last page it received.

## Good to know

- **It knows only what you enter.** It reads no service data from the car and does not replace BMW's Condition Based Service or reset it.
- **Unknown stays unknown.** A job without a date or mileage is never treated as zero, and an item that cannot be worked out says so.
- **Nothing is deleted.** A correction or a void is a new record, and the original stays in the history. The book holds 6,000 records for up to 4 cars.
- **Your book stays on the head unit.** It is sent nowhere. The backup in Settings is on the unit too, so uninstalling the app or replacing the unit loses both ([storage](docs/storage.md)).
- **Reminders only show in the app.** Nothing pops up over iDrive.
- The app's text is in English.

[Changelog](CHANGELOG.md) · [Compatibility](docs/compatibility.md) · [Storage and backup](docs/storage.md) · [Build and release](docs/development.md) · [Tests](docs/testing.md) · [Credits and licences](legal/README.md) · [License](LICENSE) · [Disclaimer](DISCLAIMER.md)

Not affiliated with or endorsed by BMW AG. BMW, iDrive and NBT are trademarks of BMW AG.
