# GarageBook for iDrive

> **Warning: installing or modifying this software can brick your head unit. Recovery may require professional service or replacement, at your expense. Provided AS IS; use at your own risk, subject to applicable law.** [Read the risk and liability disclaimer](DISCLAIMER.md).

**Your car's service notebook, on its own screen.** GarageBook reads the mileage from the car. Log the jobs you do, set your own intervals, keep track of the parts you fit, and see what is due next. The iDrive knob is all you need.

[Install](#install) · [Use](#use) · [On your phone](#on-your-phone) · [Changelog](CHANGELOG.md)

<img src="docs/assets/home.png" alt="GarageBook's dashboard: four coming jobs with bars for how much of each interval is used, the odometer read from the car, and the last job" width="960">

> **Barely tested in a car.** There is no release to download so far. In one NBT Evo car the mileage matches the cluster. Everything else has only been checked on a computer.

*Previews of the iDrive interface with example entries, not in-car photos.*

**Schedule** · What is due, soon or not known, sorted by what comes first. The card on the right follows the knob.

<img src="docs/assets/schedule.png" alt="Schedule with engine oil and oil filter due soon, and a card with what is left, when it is due and when it was last done" width="960">

<details>
<summary>See more screens: a tracked item, Review, Parts, History, Settings, and the view while driving</summary>

**A tracked item** · Its last job, and the intervals you set.

<img src="docs/assets/item.png" alt="Brake fluid, not due for 6 months, with its last job, a 24 month interval and a bar for how much of it is used" width="960">

**Review** · The mileage is filled in from the car. Nothing is written before you press Save.

<img src="docs/assets/review.png" alt="Review of an oil and filter job with the date, the mileage and a Save button" width="960">

**Parts** · What is fitted, and the distance on each part.

<img src="docs/assets/parts.png" alt="Parts list with the distance on coilovers, a flex-fuel kit, front brake pads and a differential" width="960">

**History** · Every record, newest first.

<img src="docs/assets/history.png" alt="History with filters, the newest records and a card for the chosen one" width="960">

**Settings** · Mileage, units, date format, accent color and reminders.

<img src="docs/assets/settings.png" alt="Settings with items to track, mileage from the car, units, date format, accent color and reminder options" width="960">

**While driving** · Only the summary, with nothing to press.

<img src="docs/assets/home-moving.png" alt="The dashboard while the car moves, with its buttons greyed out" width="960">

</details>

## Install

GarageBook runs in [NBT Manager](https://github.com/NBTFoundry/manager) and opens from its **App Manager**. There is no published package yet: you can [build and sign your own](docs/development.md#package-for-your-car).

- **NBT Evo (iDrive 6):** built and checked against NBT Manager 0.51.1.
- **Original NBT (Intel x86):** a separate package. NBT Manager's own support for this unit is in beta.

In a car only the mileage has been checked, on NBT Evo. See [compatibility](docs/compatibility.md) for what was checked and how.

**Allow car data when NBT Manager asks.** GarageBook reads three values: the odometer, and the speed and the gear to tell that the car is parked. Without them you can look at the book but not change it.

## Use

1. On the first start, choose the units and date format, and pick the items to track. The mileage comes from the car. Compare it with the instrument cluster and say that it matches: until then nothing is worked out from it.
2. Open an item in **Schedule** to set how often it is due, by distance, by months, or both. Take the numbers from your owner's manual or your own plan. GarageBook suggests none.
3. After a job, choose **Log a job** and pick what was done. Today's date and the car's mileage are filled in. Change them if the job was done earlier, then press **Save** on the review. Jobs done together can be saved in one go.
4. If your car gives no mileage, choose the odometer on the dashboard and enter it by hand. You can also turn the automatic reading off there.

Turn the knob to choose and press to open. Tilt it left or right to go from one section to the next. **BACK** goes one step back, and holding it closes the app. On NBT Evo, **OPTION** switches between the dashboard and Settings.

Entries can be changed only while the car stands still and is in Park. If the car reports no gear, or Neutral as a manual gearbox does, the app asks you once per stop.

## On your phone

The NBT Manager phone app can show the book: open the car, then **GarageBook → Phone page**. It has the next jobs, the schedule, the parts, the history and the app's status.

It is view only, and GarageBook has to be open in the car. While iDrive shows another screen, the phone keeps the last page it received. The time at the top says of when it is.

## Good to know

- **The jobs are yours to enter.** Only the mileage comes from the car. GarageBook reads no service data from the car and does not replace BMW's Condition Based Service or reset it.
- **Unknown stays unknown.** A job without a date or mileage is never treated as zero, and an item that cannot be worked out says so.
- **Nothing is deleted.** A correction or a void is a new record, and the original stays in the history. The book holds 6,000 records for up to 4 cars.
- **Your book stays on the head unit.** It is sent nowhere. The backup in Settings is on the unit too, so uninstalling the app or replacing the unit loses both ([storage](docs/storage.md)).
- **The mileage moves on while GarageBook runs.** When you open it after a drive, it reads the new total within a second or two.
- **It follows the car it is in.** With more than one car in the book, only the one marked **Read from the car** takes the mileage.
- **Reminders only show in the app.** Nothing pops up over iDrive.
- The app's text is in English.

[Changelog](CHANGELOG.md) · [Compatibility](docs/compatibility.md) · [Storage and backup](docs/storage.md) · [Build and release](docs/development.md) · [Tests](docs/testing.md) · [Credits and licences](legal/README.md) · [License](LICENSE) · [Disclaimer](DISCLAIMER.md)

Not affiliated with or endorsed by BMW AG. BMW, iDrive and NBT are trademarks of BMW AG.
