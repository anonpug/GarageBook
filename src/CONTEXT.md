# src: the app's code

| Folder | What is in it |
| --- | --- |
| core | The book: dates, distances, records, due rules, file format |
| store | Saving, loading and repair |
| ui | What each page shows and does, and the drawing |
| app | Car data, phone page, screen refresh |
| main.cpp | Start-up and the main loop |

## What to read

| Job | Read |
| --- | --- |
| What a page shows | ui/pages.cpp, ui/view.hpp |
| What a press or turn does | ui/notebook.cpp, ui/notebook.hpp |
| Layout, fonts, colors | ui/paint.cpp |
| Due rules, records, parts | core/book.hpp, then core/book.cpp |
| The list of jobs to track | core/catalog.cpp |
| The saved file's format | core/codec.cpp, ../docs/storage.md |
| Saving and repair | store/store.cpp |
| Mileage and date from the car | app/car.hpp, app/feed.hpp, app/car_clock.hpp |
| The phone page | app/phone.cpp |

## Skip unless the job is about it

- ui/pages.cpp and ui/notebook.cpp are very long: search for the page name.
- store/disk.cpp: plain file operations.
- app/repaint.hpp, app/back_link.hpp: small fixes for SDK behavior.

## Careful

- Never renumber or reuse an id in core/catalog.cpp: saved books use them.
- A new file format needs a new schema number, and old books must still open.
- Presses count only after the page has been up for half a second (main.cpp).
