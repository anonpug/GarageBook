# tests: tests on a computer

`make test` runs everything; `make test-asan` adds memory checks.

## What to read

| Job | Read |
| --- | --- |
| Dates, distances, due rules, file format | test_core.cpp |
| Saving with a failing disk or lost power | test_store.cpp, fake_disk.hpp |
| Screens and knob actions | test_ui.cpp |
| Text that is cut off on any screen size | render_gallery.cpp |
| The real program and the package | test_app.py |
| Speed with a full book | bench.cpp (`make bench`) |

## Skip unless the job is about it

- beta1_book.hpp, beta1_jobs.hpp, beta2_book.hpp, beta3_book.hpp: saved books from old versions, as bytes.

## Careful

- Never edit the old-book files to make a test pass: they prove updates keep data.
