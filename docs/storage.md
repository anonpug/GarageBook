# Storage and backup

GarageBook keeps the whole book in one file in the private data folder NBT Manager gives it. It uses no network and sends the book nowhere. The phone page is shown through NBT Manager's paired phone app.

| File | What it is |
| --- | --- |
| `garagebook.dat` | The book |
| `garagebook-previous.dat` | The book as it was one save earlier |
| `garagebook-backup.dat` | The copy you make in Settings |
| `garagebook-damaged-1.dat` and so on | Files that could not be read, kept as they were |
| `garagebook-new.dat` | A save in progress, or one that was interrupted |

## A save

1. The new book is written whole to `garagebook-new.dat` and flushed to the disk.
2. `garagebook.dat` is renamed to `garagebook-previous.dat`.
3. The new file is renamed to `garagebook.dat` and flushed again. Only then does the app say **Saved**.

If a step fails, the app says that nothing was saved, goes back to the book as it was, and keeps your entries on the review page. If the power goes between steps 2 and 3, the next start uses the previous file.

Records are saved at once. Settings and intervals are saved when you leave the page, after 5 seconds without input, and when the app closes. A mileage read from the car is saved with the next of these, and when the app closes. A new mileage alone is not written before that, and the car gives it again at the next start.

## A file that cannot be read

A damaged book is never treated as a first start. The app shows the copy from the save before it, read only, and asks what to do: use that copy, use your backup, or start a new book. The damaged file is renamed and kept.

A book written by a newer GarageBook is left alone. This version does not open it.

**Going back to an older version.** The first save after an update writes the book in the new format. From then on all earlier betas, 0.1.0-beta.1 to beta.3, refuse it: they say that the book is from a newer version, show nothing and change nothing. Install the newer version again and the book opens as you left it. There is no way to turn a new book into an old one, and uninstalling GarageBook to go back erases the book. The backup does not help here once it was made by the new version.

## Backup

**Settings → Backup** keeps one copy in the same folder. It helps after a mistake, not after losing the unit: uninstalling the app or wiping or replacing the unit loses the backup together with the book. NBT Manager offers apps no way to export a file to the phone, so GarageBook has none.

## The format

Little-endian numbers without padding, at most one file of about 217 KB with 6,000 records. The code is `src/core/codec.cpp`.

- **Frame, the same in every version:** the magic `GBOOK\r\n\x1a`, a schema number (now 5), a zero, the file's length, a counter raised by each save, and a CRC-32 over everything before it at the end.
- **Body:** counters and settings, which car the unit is in, whether its mileage was compared with the cluster, 4 cars with the last mileage each was given for itself, where it came from, from which record on others may raise it and before which one the car's mileages were never compared, schedules, parts, then the records in the order they were saved.

Distances are whole millimetres, so a reading in miles or kilometres is stored exactly and changing the unit changes no record. Dates are days since 1970. An unknown date or mileage has a flag of its own.

The mileage shown is that one, or a higher one in a record saved after it. It is worked out at each start, so it falls back when that record is corrected or voided. Correcting a record from before it never raises it.

A replaced odometer is a record of its own. Mileages from before and after it are never compared. A book holds at most 16 of them.

Older books are still read:

- **Schema 4** (0.1.0-beta.3) did not say which of the car's mileages had been compared with the cluster. If you had said that the mileage matches, all of them count as compared. If not, or if reading from the car was turned off again, those mileages stay in the records but no distance is worked out from them until you compare. The same goes for older books.
- **Schema 3** (0.1.0-beta.2) did not say which record had raised a mileage. The mileage it holds stands for itself. A mileage you have already compared with the cluster is not asked about again.
- **Schema 2** (0.1.0-beta.1) took the car's mileage without asking you to compare it. The records stay as they are. The mileage read from the car is dropped, and nothing is worked out from the car's mileage again until you say on the **Mileage** page that it matches the cluster. A mileage you entered stays.
- **Schema 1** had no automatic mileage. Its mileages count as entered by you.

Loading checks the frame, every value's range and every link between records. One wrong value makes the whole file count as damaged.
