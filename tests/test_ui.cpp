// SPDX-License-Identifier: MPL-2.0
/* The screens without a display: whole jobs by the knob alone, also
 * while the car is driven, failed saves, repair, and a long random walk (plan G01-G13, G17-G22). */
#include <string.h>
#include <string>

#include "beta1_book.hpp"
#include "beta1_jobs.hpp"
#include "beta2_book.hpp"
#include "beta3_book.hpp"
#include "check.hpp"
#include "core/codec.hpp"
#include "fake_disk.hpp"
#include "ui/format.hpp"
#include "ui/notebook.hpp"

using namespace garage;

static int32_t day(int y, int m, int d) {
  const Civil c = {y, m, d};
  return days_from_civil(c);
}

struct Car {
  FakeDisk disk;
  Store* store;
  Notebook* n;
  uint64_t now;
  int32_t today;
  int32_t km;  // the car's own odometer; 0: it gives none

  Car() : store(NULL), n(NULL), now(1000), today(day(2026, 12, 22)), km(0) { boot(); }
  ~Car() {
    delete n;
    delete store;
  }
  void boot() {
    delete n;
    delete store;
    store = new Store(disk);
    n = new Notebook(*store);
    CHECK(n->start(true));
    pass();
  }
  void tick() {
    n->car(km ? Reading::at(km * kMmPerKm) : Reading::none());
    n->tick(now, today);
  }
  /* One pass of the main loop. */
  void pass(uint64_t ms = 500) {
    now += ms;
    tick();
    n->view();
    n->presented();
    if (n->busy()) {
      n->work();
      n->view();
      n->presented();
    }
    now += ms;
    tick();
    n->view();
    n->presented();
  }
  void key(Key k) {
    n->key(k);
    pass();
  }
  const View& v() { return n->view(); }

  /* Turns to the row or button with this text; the test fails without one. */
  bool find(const char* text) {
    const uint32_t total =
        v().layout == kHomeLayout ? kFirstJobSlot + v().home.job_count : v().row_total;
    if (v().layout != kHomeLayout)
      while (v().focus) key(kTurnLeft);
    for (uint32_t i = 0; i < total; ++i) {
      const View& w = v();
      const char* have = w.layout != kHomeLayout    ? w.rows[w.focus - w.row_first].text
                         : w.focus < kHomeButtons   ? w.home.buttons[w.focus]
                         : w.focus == kOdometerSlot ? "Odometer"
                                                    : w.home.jobs[w.focus - kFirstJobSlot].name;
      if (!strcmp(have, text)) return true;
      key(kTurnRight);
    }
    return false;
  }
  void press(const char* text) {
    if (!find(text)) {
      fprintf(stderr, "no \"%s\" on \"%s\"\n", text, v().title);
      CHECK(false);
    }
    key(kPress);
  }
  const ViewRow& row(const char* text) {
    CHECK(find(text));
    return v().rows[v().focus - v().row_first];
  }
  void yes() {
    CHECK(v().dialog.shown && v().dialog.focus == 0);
    key(kTurnRight);
    key(kPress);
  }
  void at(const char* title) {
    if (strcmp(v().title, title)) fprintf(stderr, "on \"%s\", not \"%s\"\n", v().title, title);
    CHECK(!strcmp(v().title, title));
  }
  void toast(const char* text) {
    if (strcmp(v().toast, text)) fprintf(stderr, "says \"%s\", not \"%s\"\n", v().toast, text);
    CHECK(!strcmp(v().toast, text));
  }
  /* Turns each digit to its place, then Confirm. */
  void number(int32_t value) {
    CHECK(v().layout == kPickerLayout);
    static const int32_t kSteps[] = {10000, 1000, 100, 10, 1};
    int at = 0;
    while (kSteps[at] != step()) ++at;
    int32_t have = shown();
    for (; at < 5; ++at) {
      while (value / kSteps[at] > have / kSteps[at]) key(kTurnRight), have = shown();
      while (value / kSteps[at] < have / kSteps[at]) key(kTurnLeft), have = shown();
      key(kPress);
    }
    CHECK(shown() == value && v().picker.button == 0);
    key(kPress);
  }
  int32_t step() {
    int32_t s = 1;
    for (uint32_t i = v().picker.segment_count; i-- > 0;) {
      if (v().picker.segments[i].state == 1) return s;
      if (v().picker.segments[i].text[0] != ',') s *= 10;
    }
    CHECK(false);
    return 0;
  }
  int32_t shown() {
    int32_t x = 0;
    for (uint32_t i = 0; i < v().picker.segment_count; ++i)
      if (v().picker.segments[i].text[0] != ',') x = x * 10 + v().picker.segments[i].text[0] - '0';
    return x;
  }
  void home() {
    for (int i = 0; i < 12 && v().layout != kHomeLayout; ++i) {
      key(kBackKey);
      if (v().dialog.shown) yes();
    }
    CHECK(v().layout == kHomeLayout);
  }
  /* From the dashboard and back. */
  void mileage(int32_t miles) {
    press("Odometer");
    press("Enter it by hand");
    number(miles);
    if (v().dialog.shown) return;
    key(kBackKey);
    CHECK(v().layout == kHomeLayout);
  }
  void setup(int32_t miles) {
    at("Welcome to GarageBook");
    if (miles) {
      press("Mileage");
      press("Enter it by hand");
      number(miles);
      key(kBackKey);
    }
    press("Items to track");
    press("Engine oil");
    press("Oil filter");
    press("Brake fluid");
    key(kBackKey);
    CHECK(!strcmp(row("Items to track").value, "3 chosen"));
    press("Done");
    if (v().dialog.shown && !strcmp(v().dialog.title, "Does the mileage match?")) yes();
    CHECK(v().layout == kHomeLayout);
  }
};

static void first_run() {
  Car c;
  c.setup(82500);
  CHECK(!strcmp(c.v().odo, "82,500 mi") && !strcmp(c.v().home.odo_line, "Entered, 12/22/2026"));
  CHECK(!strcmp(c.v().home.digits, "82500") && c.v().home.job_count == 3);
  CHECK(!strcmp(c.v().home.jobs[0].left, "No interval set") && c.v().home.jobs[0].used == -1);
  c.boot();  // everything was written
  CHECK(c.v().layout == kHomeLayout && c.n->book().config.schedule_count == 3);
  CHECK(!strcmp(c.v().odo, "82,500 mi"));
}

static void service_job() {
  Car c;
  c.setup(82500);
  c.press("Schedule");
  c.press("Engine oil");
  c.press("Every distance");
  c.press("5,000 mi");
  c.press("Every months");
  c.press("6 months");
  CHECK(!strcmp(c.row("Every distance").value, "5,000 mi") &&
        !strcmp(c.row("Every months").value, "6 months"));
  CHECK(strstr(c.v().note, "Unknown"));
  c.press("Log this job");
  c.at("Log service");
  CHECK(!c.row("Review").enabled);  // no mileage yet
  c.key(kPress);
  c.at("Log service");
  c.press("Mileage then");
  CHECK(c.shown() == 82500);
  c.number(82500);
  CHECK(c.v().rows[c.v().focus - c.v().row_first].action);  // straight on to Review
  c.key(kPress);
  c.at("Review");
  CHECK(!strcmp(c.v().note, "12/22/2026, 82,500 mi"));
  const Files before = c.disk.files;
  c.key(kPress);
  c.toast("Saved");
  CHECK(!(c.disk.files == before) && c.n->book().event_count() == 1);
  c.at("Engine oil");
  CHECK(!strcmp(c.v().note, "Not due: 5,000 mi or 5 months left"));
  CHECK(!strcmp(c.v().note2, "Due at 87,500 mi or 06/22/2027"));
  c.home();
  CHECK(!strcmp(c.v().home.jobs[0].name, "Engine oil") &&
        !strcmp(c.v().status, "Nothing due at 82,500 mi"));
  CHECK(!strcmp(c.v().home.jobs[0].left, "5,000 mi or 5 months left") &&
        c.v().home.jobs[0].used <= 10);
  CHECK(!strcmp(c.v().home.last[0], "Engine oil") && !strcmp(c.v().home.last[2], "0 mi ago"));

  // Mileage moves on: soon, due, overdue.
  const struct {
    int32_t miles;
    const char *left, *status;
    int16_t used;
  } kSteps[] = {{87100, "400 mi or 5 months left", "1 due soon", 920},
                {87500, "Due now", "1 due now", 1000},
                {87501, "Overdue by 1 mi", "1 due now", 1000}};
  for (unsigned i = 0; i < 3; ++i) {
    c.mileage(kSteps[i].miles);
    CHECK(!strcmp(c.v().home.jobs[0].left, kSteps[i].left) &&
          !strcmp(c.v().status, kSteps[i].status) && c.v().home.jobs[0].used == kSteps[i].used);
  }
  // The unit is only a way to show it.
  c.press("Settings");
  c.press("Units");
  c.home();
  CHECK(!strcmp(c.v().odo, "140,819 km"));
  c.press("Settings");
  c.press("Units");
  c.home();
  CHECK(!strcmp(c.v().odo, "87,501 mi"));

  // Correct it, then void it: the first record stays.
  c.press("History");
  c.press("Engine oil");
  c.press("Correct it");
  c.press("Mileage then");
  c.number(82000);
  c.key(kPress);
  c.at("Review the correction");
  c.press("Save");
  c.toast("Saved");
  CHECK(c.n->book().event_count() == 2 && c.n->book().event(0).odo.mm == 82500 * kMmPerMile);
  CHECK(c.n->book().config.profiles[0].odo.mm ==
        87501 * kMmPerMile);  // a lower one never takes over
  c.at("Engine oil");
  CHECK(strstr(c.v().note, "Corrected by"));
  for (int i = 0; i < 9; ++i) {  // never deeper than one page
    c.press("The correction");
    c.press("What it corrects");
  }
  c.press("The correction");
  c.press("Void it");
  c.yes();
  c.toast("Saved");
  CHECK(c.n->book().event_count() == 3 && !c.n->book().current(1));
  c.boot();
  CHECK(c.n->book().event_count() == 3);
}

static void parts() {
  Car c;
  c.setup(50000);
  c.press("Parts");
  c.press("Add a part");
  c.press("Brakes");
  c.press("Brake pad set");
  c.press("Kind");
  c.press("Position");
  c.press("Mileage then");
  c.number(50000);
  c.key(kPress);
  c.press("Save");
  c.toast("Saved");
  c.at("Parts");
  CHECK(!strcmp(c.row("Brake pad set, front").value, "0 mi"));
  c.home();
  c.mileage(53000);
  c.press("Parts");
  c.press("Brake pad set, front");
  CHECK(strstr(c.v().note, "Used: 3,000 mi"));
  c.press("Replace it");
  c.press("Mileage then");
  c.number(53000);
  c.key(kPress);
  CHECK(c.v().row_total == 3);  // removed, installed, Save
  c.press("Save");
  c.toast("Saved");
  CHECK(c.n->book().event_count() == 3 && c.n->book().event(1).txn == c.n->book().event(2).txn);
  c.home();
  // The first part's fitting has a removal after it.
  c.press("Parts");
  c.press("Show");
  c.press("Brake pad set, front");
  c.press("Fit it again");
  c.press("Mileage then");
  c.number(53100);
  c.key(kPress);
  c.press("Save");
  c.toast("Saved");
  c.press("History");
  CHECK(c.v().row_total == 6);
}

static void together() {
  Car c;
  c.setup(60000);
  c.press("Log a job");
  c.press("Oil and filter");
  CHECK(!c.row("Continue").enabled);  // nothing is ticked for the owner
  c.press("Engine oil");
  c.press("Oil filter");
  c.press("Continue");
  c.press("Mileage then");
  // Not sure: an unknown mileage, never a zero.
  while (c.v().picker.button < 0) c.key(kPress);
  c.key(kTurnRight);
  c.key(kTurnRight);
  c.key(kPress);
  CHECK(!strcmp(c.row("Mileage then").value, "Unknown mileage"));
  c.press("Review");
  c.press("Save");
  c.toast("Saved");
  c.at("What was done?");
  CHECK(c.n->book().event_count() == 2 && !c.n->book().event(0).odo.known);
  CHECK(c.n->book().event(0).txn == c.n->book().event(1).txn);
}

/* Nothing is locked while the car is driven: a job is logged, a setting is
 * changed and the backup is brought back as the kilometres pass. */
static void while_driving() {
  Car c;
  c.km = 139100;
  c.pass();
  c.setup(0);
  c.press("Log a job");
  c.press("Engine oil");
  for (int i = 0; i < 5; ++i) ++c.km, c.pass();
  CHECK(c.find("Mileage then"));  // the form is still there
  c.press("Review");
  const int32_t then = c.km;
  ++c.km, c.pass();
  CHECK(c.find("Save"));
  c.key(kPress);
  c.toast("Saved");
  CHECK(c.n->book().event_count() == 1 && c.n->book().event(0).source == kFromCar);
  CHECK(c.n->book().event(0).odo.mm >= then * kMmPerKm - 5 * kMmPerKm &&
        c.n->book().event(0).odo.mm <= c.km * kMmPerKm);
  c.home();
  CHECK(!c.v().locked && !strcmp(c.v().footer, "Car 1"));
  c.press("Settings");
  c.press("Units");
  CHECK(!strcmp(c.row("Units").value, "Kilometres"));
  c.press("Backup");
  c.press("Back up now");
  c.toast("Backup made");
  CHECK(c.find("Go back to the backup"));
  c.n->key(kPress);
  CHECK(c.n->busy());
  ++c.km, c.tick();
  c.n->work();
  c.pass();
  c.yes();
  c.toast("Backup restored");
  c.home();
  CHECK(!strcmp(c.v().home.odo_line, "Read from the car") && c.v().home.enabled[0]);
}

static void unseen() {
  // A press made before the screen it lands on was seen does nothing.
  Car c;
  c.setup(60000);
  CHECK(c.find("Schedule"));
  c.n->key(kPress);
  const View& v = c.v();
  CHECK(!strcmp(v.title, "Schedule"));
  c.n->key(kPress);
  c.n->key(kPress);
  CHECK(!strcmp(c.v().title, "Schedule") && !strcmp(c.v().rows[0].value, "All"));
  c.pass();
  c.home();
  // Nor does Save in the first moments of a review.
  c.press("Log a job");
  c.press("Engine oil");
  c.press("Mileage then");
  c.number(60000);
  c.n->key(kPress);
  ++c.now, c.tick();
  c.n->view();
  c.n->presented();
  c.at("Review");
  c.n->key(kPress);
  ++c.now, c.tick();
  CHECK(!c.n->busy());
  c.pass();
  c.key(kPress);
  c.toast("Saved");
  CHECK(c.n->book().event_count() == 1);
}

static void failures() {
  Car c;
  c.setup(60000);
  c.press("Log a job");
  c.press("Engine oil");
  c.press("Mileage then");
  c.number(61000);
  c.key(kPress);
  c.disk.step = 0;
  c.disk.stop = 0;
  c.key(kPress);
  CHECK(strstr(c.v().toast, "Not saved"));
  c.at("Review");  // still there to try again
  CHECK(c.n->book().event_count() == 0 &&
        c.n->book().config.profiles[0].odo.mm == 60000 * kMmPerMile);
  c.disk.stop = -1;
  c.press("Save");
  c.toast("Saved");
  CHECK(c.n->book().event_count() == 1);

  // Backup, more work, back.
  c.home();
  c.press("Settings");
  c.press("Backup");
  c.press("Back up now");
  c.toast("Backup made");
  c.home();
  c.press("Log a job");
  c.press("Engine oil");
  c.press("Mileage then");
  c.number(62000);
  c.key(kPress);
  c.press("Save");
  c.home();
  c.press("Settings");
  c.press("Backup");
  c.press("Go back to the backup");
  CHECK(strstr(c.v().dialog.text, "has 1 record, the book now 2"));
  c.yes();
  c.toast("Backup restored");
  c.boot();
  CHECK(c.n->book().event_count() == 1);
}

/* A disk that takes long, or longer to fail: what came of it is still said. */
static void slow_disk() {
  for (int fails = 0; fails < 2; ++fails) {
    Car c;
    c.setup(60000);
    c.press("Log a job");
    c.press("Engine oil");
    c.press("Mileage then");
    c.number(61000);
    c.key(kPress);
    c.at("Review");
    c.disk.step = 0;
    c.disk.stop = fails ? 0 : -1;
    c.n->key(kPress);
    c.n->view();
    c.n->presented();
    c.toast("Saving...");
    c.n->work();
    c.now += 20000;  // what it took
    c.tick();
    CHECK(strstr(c.v().toast, fails ? "Not saved" : "Saved"));
    c.n->presented();
    c.now += 3000, c.tick();
    CHECK(c.v().toast[0]);
    c.now += 1000, c.tick();
    CHECK(!c.v().toast[0]);
  }
}

/* The parts of the date on the wheels, as "Oct 31 2026". */
static std::string wheels(Car& c) {
  std::string out;
  for (uint32_t i = 0; i < c.v().picker.segment_count; ++i)
    out += (i ? " " : "") + std::string(c.v().picker.segments[i].text);
  return out;
}

static void date_wheels() {
  Car c;
  c.today = day(2026, 12, 31);
  c.setup(60000);
  c.press("Log a job");
  c.press("Engine oil");
  c.press("Date");
  CHECK(wheels(c) == "Dec 31 2026");
  // Past November, which has no 31st, to a month that has one.
  c.key(kTurnLeft);
  CHECK(wheels(c) == "Nov 30 2026");
  c.key(kTurnLeft);
  CHECK(wheels(c) == "Oct 31 2026");
  // The 29th of February comes before its year.
  for (int i = 0; i < 8; ++i) c.key(kTurnLeft);
  CHECK(wheels(c) == "Feb 28 2026");
  c.key(kPress);
  c.key(kTurnRight);
  CHECK(wheels(c) == "Feb 29 2026");
  c.key(kPress);
  CHECK(wheels(c) == "Feb 28 2026");
  c.key(kTurnLeft), c.key(kTurnLeft);
  CHECK(wheels(c) == "Feb 29 2024");
  c.key(kPress), c.key(kPress);
  CHECK(!strcmp(c.row("Date").value, "02/29/2024"));
  // The clock may be a day behind: the new year can be chosen on its first day.
  c.press("Date");
  c.key(kTurnLeft);
  CHECK(wheels(c) == "Jan 29 2024");
  c.key(kPress);
  for (int i = 0; i < 28; ++i) c.key(kTurnLeft);
  c.key(kPress);
  for (int i = 0; i < 9; ++i) c.key(kTurnRight);
  CHECK(wheels(c) == "Jan 1 2027");
  c.key(kPress), c.key(kPress);
  CHECK(!strcmp(c.row("Date").value, "01/01/2027"));
  c.home();

  // The day first: in February the 31st of another month can be chosen.
  c.today = day(2027, 2, 10);
  c.press("Settings");
  c.press("Date format");
  c.home();
  c.press("Log a job");
  c.press("Engine oil");
  c.press("Date");
  CHECK(wheels(c) == "10 Feb 2027");
  for (int i = 0; i < 10; ++i) c.key(kTurnLeft);
  CHECK(wheels(c) == "31 Feb 2027");
  c.key(kPress);
  CHECK(wheels(c) == "28 Feb 2027");
  c.key(kTurnLeft);
  CHECK(wheels(c) == "31 Jan 2027");
  c.key(kPress), c.key(kPress), c.key(kPress);
  CHECK(!strcmp(c.row("Date").value, "31.01.2027"));
  // A finger on Confirm while the day is turned: a day that exists.
  c.press("Date");
  c.key(kPress);
  c.key(kTurnRight);
  c.key(kPress);
  c.key(kTurnLeft);
  c.key(kPress);                     // the buttons
  c.key(kTurnRight), c.key(kPress);  // Adjust
  CHECK(wheels(c) == "28 Feb 2026");
  for (int i = 0; i < 3; ++i) c.key(kTurnRight);
  CHECK(wheels(c) == "31 Feb 2026");
  c.n->tap(0), c.pass();
  CHECK(!strcmp(c.row("Date").value, "28.02.2026"));
}

/* From the least there is the wheels go in round steps. */
static void interval_wheels() {
  Car c;
  c.setup(60000);
  c.press("Schedule");
  c.press("Engine oil");
  c.press("Every distance");
  c.press("Another value");
  CHECK(c.shown() == 5000 && c.step() == 1000);
  for (int i = 0; i < 6; ++i) c.key(kTurnLeft);
  CHECK(c.shown() == 1);
  c.key(kTurnRight);
  CHECK(c.shown() == 1000);
  c.key(kTurnLeft);
  c.key(kPress);
  for (int i = 0; i < 5; ++i) c.key(kTurnRight);
  CHECK(c.shown() == 500);
  c.key(kPress), c.key(kPress);
  c.key(kTurnLeft), c.key(kTurnRight);
  CHECK(c.shown() == 500);
  c.key(kPress), c.key(kPress);
  CHECK(!strcmp(c.row("Every distance").value, "500 mi"));
  c.press("Every months");
  c.press("Another value");
  c.key(kTurnLeft), c.key(kTurnLeft);
  CHECK(c.shown() == 1);
  c.key(kPress);
  c.key(kTurnRight);
  CHECK(c.shown() == 2);
}

/* Over by the distance, but not by the time yet: the card says which is which. */
static void over_and_left() {
  Car c;
  c.setup(60000);
  c.press("Log a job");
  c.press("Engine oil");
  c.press("Mileage then");
  c.number(60000);
  c.key(kPress), c.pass();
  c.press("Save");
  c.home();
  c.press("Schedule");
  c.press("Engine oil");
  c.press("Every distance");
  c.press("1,000 mi");
  c.press("Every months");
  c.press("12 months");
  CHECK(!strcmp(c.v().card.lines[0].label, "Left") && !strcmp(c.v().card.lines[1].label, ""));
  c.home();
  c.mileage(61500);
  c.press("Schedule");
  c.press("Engine oil");
  CHECK(!strcmp(c.v().card.lines[0].label, "Over by") &&
        !strcmp(c.v().card.lines[0].value, "500 mi"));
  CHECK(!strcmp(c.v().card.lines[1].label, "Left") &&
        !strcmp(c.v().card.lines[1].value, "12 months"));
}

static std::string due(const DueInfo& d, Unit unit, bool brief) {
  Settings set = Settings();
  set.unit = static_cast<uint8_t>(unit);
  char out[64];
  return brief ? fmt_due_brief(d, set, out, sizeof(out)) : fmt_due(d, set, out, sizeof(out));
}
static std::string used(Mm distance, bool complete, bool brief) {
  Usage u = Usage();
  u.fitted = u.ever = u.any_distance = true;
  u.complete = complete, u.distance = distance;
  char out[64];
  return brief ? fmt_usage_brief(u, kMiles, out, sizeof(out))
               : fmt_usage(u, kMiles, out, sizeof(out));
}
/* What has no room beside a long name has fewer words, not its end cut off. */
static void brief_texts() {
  DueInfo d = DueInfo();
  d.status = kNotDue;
  d.has_distance = d.has_days = true;
  d.left = 5638 * kMmPerMile, d.days_left = 770;
  CHECK(due(d, kMiles, false) == "5,638 mi or 25 months left");
  CHECK(due(d, kMiles, true) == "5,638 mi or 25 months");
  d.status = kOverdue;
  d.left = -900 * kMmPerMile, d.days_left = -12;
  CHECK(due(d, kMiles, false) == "Overdue by 900 mi, 12 days");
  CHECK(due(d, kMiles, true) == "Overdue by 900 mi");
  d.left = 900 * kMmPerMile;
  CHECK(due(d, kMiles, true) == "Overdue by 12 days");
  d.status = kSoon;
  d.has_days = false, d.partial = true;
  CHECK(due(d, kMiles, false) == "900 mi left, or sooner");
  CHECK(due(d, kMiles, true) == "900 mi or sooner");
  CHECK(due(d, kKilometres, true) == "1,448 km or sooner");

  CHECK(used(4000 * kMmPerMile, true, false) == "4,000 mi");
  CHECK(used(4000 * kMmPerMile, true, true) == "4,000 mi");
  CHECK(used(4000 * kMmPerMile, false, false) == "At least 4,000 mi");
  CHECK(used(4000 * kMmPerMile, false, true) == "4,000+ mi");
  // "At least 0 mi" tells nothing.
  CHECK(used(kMmPerMile - 1, false, false) == "Unknown" && used(0, false, true) == "Unknown");
  CHECK(used(0, true, false) == "0 mi" && used(kMmPerMile - 1, true, true) == "under 1 mi");

  // A job of an unknown day and mileage, on the dashboard.
  Car c;
  c.setup(60000);
  c.press("Log a job");
  c.press("Engine oil");
  for (int i = 0; i < 2; ++i) {
    c.press(i ? "Mileage then" : "Date");
    while (c.v().picker.button < 0) c.key(kPress);
    c.key(kTurnRight), c.key(kTurnRight), c.key(kPress);
  }
  c.press("Review");
  c.press("Save");
  c.home();
  CHECK(!strcmp(c.v().home.last[1], "No date") && !strcmp(c.v().home.last[2], "No mileage"));
}

static void accent_colors() {
  static const char* const names[] = {"Orange",      "Electric Blue", "Neon Green",
                                      "Ultraviolet", "Race Red",      "Racing Yellow"};
  Car c;
  c.setup(60000);
  c.press("Settings");
  for (unsigned i = 0; i <= kAccents; ++i) {
    CHECK(!strcmp(c.row("Accent color").value, names[i % kAccents]));
    c.press("Accent color");
  }
}

static void repair() {
  for (int choice = 0; choice < 3; ++choice) {
    Car c;
    c.setup(60000);
    c.press("Settings");
    c.press("Backup");
    c.press("Back up now");
    c.home();
    c.press("Settings");
    c.press("Accent color");
    c.home();
    const std::vector<uint8_t> good = c.disk.files["garagebook.dat"];
    c.disk.files["garagebook.dat"][30] ^= 4;
    const std::vector<uint8_t> bad = c.disk.files["garagebook.dat"];
    c.boot();
    c.at("Your book needs attention");
    CHECK(c.n->loaded() == kUsePrevious);
    c.home();
    c.press("Settings");
    c.press("Units");
    CHECK(strstr(c.v().toast, "Read only"));
    CHECK(c.disk.files["garagebook.dat"] == bad);
    c.press("Repair the book");
    // The disk refuses at first: the choice is still there, nothing is lost.
    for (int fail = 1; fail >= 0; --fail) {
      c.press(choice == 0 ? "Use the copy" : choice == 1 ? "Use your backup" : "Start a new book");
      c.disk.step = 0;
      c.disk.stop = fail ? 0 : -1;
      c.yes();
      c.disk.stop = -1;
      if (fail) {
        c.at("Your book needs attention");
        CHECK(c.n->loaded() == kUsePrevious && c.n->book().config.schedule_count == 3);
        CHECK(c.disk.files["garagebook.dat"] == bad);
      }
    }
    CHECK(c.disk.files["garagebook-damaged-1.dat"] == bad);
    c.boot();
    CHECK(c.n->loaded() == kLoadedBook);
    CHECK(c.n->book().config.schedule_count == (choice == 2 ? 0u : 3u));
  }
  Car c;
  c.setup(60000);
  c.disk.files["garagebook.dat"][30] ^= 4;
  c.disk.files["garagebook-previous.dat"][30] ^= 4;
  c.boot();
  CHECK(c.n->loaded() == kDamaged && !c.n->usable());
  c.key(kBackKey);
  CHECK(c.n->closing());
}

/* The day changes while the app is open; a clock set back is not believed. */
static void new_day() {
  Car c;
  c.setup(60000);
  c.press("Schedule");
  c.press("Brake fluid");
  c.press("Every months");
  c.press("3 months");
  c.press("Log this job");
  c.press("Mileage then");
  c.number(60000);
  c.key(kPress);
  c.press("Save");
  c.home();
  const struct {
    int32_t day;
    const char* state;
  } kDays[] = {{day(2027, 2, 1), "49 days left"},
               {day(2027, 3, 21), "1 day left"},
               {day(2027, 3, 22), "Due today"},
               {day(2027, 3, 23), "Overdue by 1 day"},
               {day(2026, 12, 10), "Cannot be worked out"},
               {0, "Cannot be worked out"}};
  const Files before = c.disk.files;
  for (unsigned i = 0; i < 6; ++i) {
    c.today = kDays[i].day;
    c.pass();
    const View::Home& h = c.v().home;
    unsigned at = 0;
    while (at < h.job_count && strcmp(h.jobs[at].name, "Brake fluid")) ++at;
    CHECK(at < h.job_count && !strcmp(h.jobs[at].left, kDays[i].state));
  }
  CHECK(c.disk.files == before);
}

/* The mileage came from a record that is then corrected: the owner is told. */
static void typo() {
  Car c;
  c.setup(60000);
  c.press("Log a job");
  c.press("Engine oil");
  c.press("Mileage then");
  c.number(90000);
  c.key(kPress);
  c.press("Save");
  c.toast("Saved");
  c.home();
  c.press("History");
  c.press("Engine oil");
  c.press("Correct it");
  c.press("Mileage then");
  c.number(60100);
  c.key(kPress);
  c.press("Save");
  c.toast("Saved. The mileage is now 60,100 mi: check it");
  CHECK(!strcmp(c.v().odo, "60,100 mi"));
  // Voided altogether: back to what the owner had entered, for good.
  c.press("The correction");
  c.press("Void it");
  c.yes();
  c.toast("Saved. The mileage is now 60,000 mi: check it");
  c.boot();
  CHECK(!strcmp(c.v().odo, "60,000 mi") && !strcmp(c.v().home.odo_line, "Entered, 12/22/2026"));
}

/* What the car says does not follow from the book: held until it is compared. */
static void leaps() {
  Car c;
  c.km = 139100;
  c.pass();
  c.setup(0);
  CHECK(c.n->live());
  c.pass(5000);
  // A long absence, and an ordinary day, are nothing to ask about.
  c.km += 900, c.today += 1, c.pass();
  CHECK(c.n->live() && !c.v().toast[0]);
  c.today += 120, c.km += 30000, c.boot();
  CHECK(c.n->live() && !c.v().toast[0] && !strcmp(c.v().odo, "105,633 mi"));
  // Something else for a moment: nothing is taken, nothing is left of it.
  const int32_t right = c.km;
  static const int32_t kWrong[] = {50, 169000, 400000};
  for (unsigned i = 0; i < 3; ++i) {
    c.km = kWrong[i];
    c.pass();
    CHECK(!c.n->live() && c.n->unchecked() && !strcmp(c.v().odo, "105,633 mi"));
    CHECK(strstr(c.v().toast, "check the mileage") &&
          !strcmp(c.v().home.odo_line, "Press to check it"));
    c.press("Log a job");
    c.press("Engine oil");
    CHECK(!strcmp(c.row("Mileage then").value, "Set"));  // not filled in
    c.home();
    c.km = right;
    c.pass();
    CHECK(c.n->live() && !strcmp(c.v().home.odo_line, "Read from the car"));
  }
  // It is right after all (another cluster was fitted): once, by the owner.
  c.km = 5000;
  c.pass();
  CHECK(c.n->flush(true));
  c.n->work();
  c.boot();
  c.pass();
  CHECK(c.n->unchecked() && !strcmp(c.v().odo, "105,633 mi"));
  c.press("Odometer");
  CHECK(!strcmp(c.v().card.big, "3,107 mi"));
  c.press("It matches the cluster");
  CHECK(c.n->live() && !strcmp(c.v().odo, "3,107 mi"));
  c.boot();
  c.pass();
  CHECK(c.n->live());
}

/* The number compared is the one that was on the screen. */
static void same_number() {
  Car c;
  c.km = 139100;
  c.pass();
  c.press("Done");
  CHECK(strstr(c.v().dialog.text, "86,433 mi"));
  c.km = 145000;
  c.pass();
  c.yes();
  CHECK(!c.n->live() && c.n->unchecked() && strstr(c.v().toast, "compare it again"));
  c.at("Welcome to GarageBook");
  c.press("Done");
  CHECK(strstr(c.v().dialog.text, "90,099 mi"));
  c.yes();
  CHECK(c.n->live() && c.v().layout == kHomeLayout);
}

/* The car's mileage is lost: the last one stays, as what it is. */
static void feed_lost() {
  Car c;
  c.km = 139100;
  c.pass();
  c.setup(0);
  c.km = 0;
  c.today += 3;
  c.pass();
  CHECK(!strcmp(c.v().odo, "86,433 mi"));
  CHECK(!strcmp(c.v().home.odo_line, "From the car, 12/22/2026"));  // not of today
  c.press("Log a job");
  c.press("Engine oil");
  CHECK(!strcmp(c.row("Mileage then").value, "Set") && !c.row("Review").enabled);
  c.home();
  c.km = 139100;
  c.pass();
  CHECK(!strcmp(c.v().home.odo_line, "Read from the car"));
}

/* Without a clock the car's mileage is not taken for a day that was typed. */
static void no_clock() {
  Car c;
  c.km = 139100;
  c.today = 0;
  c.pass();
  c.setup(0);
  c.press("Log a job");
  c.press("Engine oil");
  CHECK(!strcmp(c.row("Mileage then").value, "86,433 mi"));
  c.press("Date");
  while (c.v().picker.button < 0) c.key(kPress);
  c.key(kPress);
  CHECK(!strcmp(c.row("Mileage then").value, "Set") && !c.row("Review").enabled);
}

/* Logs one job of today at `miles` from the dashboard, and goes back there. */
static void log_job(Car& c, const char* name, int32_t miles) {
  c.press("Log a job");
  c.press(name);
  if (miles) {
    c.press("Mileage then");
    c.number(miles);
  } else {
    CHECK(c.find("Review"));
  }
  c.key(kPress);
  c.press("Save");
  c.home();
}
static void every(Car& c, const char* name, const char* distance) {
  c.press("Schedule");
  c.press(name);
  c.press("Every distance");
  c.press(distance);
  c.home();
}

/* Another cluster is fitted: asked once, and the old records are set apart. */
static void replaced() {
  for (int way = 0; way < 3; ++way) {
    Car c;
    c.km = 139100;
    c.pass();
    c.setup(0);
    every(c, "Engine oil", "5,000 mi");
    log_job(c, "Engine oil", 0);
    CHECK(!strcmp(c.v().status, "Nothing due"));
    c.km = 5000;
    c.pass();
    c.press("Odometer");
    c.press("It matches the cluster");
    CHECK(!strcmp(c.v().dialog.title, "Was the odometer replaced?"));
    CHECK(!strcmp(c.v().dialog.buttons[0], "No"));
    if (way == 2) {  // BACK is no answer
      c.key(kBackKey);
      CHECK(!c.n->live() && c.n->unchecked() && c.n->book().event_count() == 1);
      continue;
    }
    if (way == 0)
      c.yes();
    else
      c.key(kPress);
    CHECK(c.n->live() && !strcmp(c.v().odo, "3,107 mi"));
    CHECK(c.n->book().event_count() == (way == 0 ? 2u : 1u));
    c.home();
    c.boot();  // written at once
    c.km = 5001, c.pass();
    CHECK(c.n->live() && c.n->book().odometer_now(0) == (way == 0 ? 1u : 0u));
    // Years later the new one says as much as the old one did.
    for (int i = 0; i < 3; ++i) c.today += 100, c.km += 45000, c.pass();
    CHECK(c.n->live());
    if (way == 1) {
      CHECK(strstr(c.v().home.jobs[0].left, " mi left"));
      continue;
    }
    CHECK(!strcmp(c.v().home.jobs[0].left, "Odometer was replaced"));
    CHECK(!strcmp(c.v().home.last[2], "86,433 mi"));  // not "ago"
    c.press("History");
    c.press("Odometer");
    CHECK(!strcmp(c.v().rows[0].value, "Replaced") && !c.find("Correct it"));
    c.press("Void it");  // it was not: one count again
    c.yes();
    c.toast("Saved");
    c.home();
    CHECK(c.n->live() && strstr(c.v().home.jobs[0].left, " mi left"));
  }
  // By hand.
  Car c;
  c.setup(60000);
  every(c, "Engine oil", "5,000 mi");
  log_job(c, "Engine oil", 60000);
  c.press("Odometer");
  c.press("Enter it by hand");
  c.number(100);
  CHECK(!strcmp(c.v().dialog.title, "Lower than before?"));
  c.yes();
  CHECK(!strcmp(c.v().dialog.title, "Was the odometer replaced?"));
  c.yes();
  CHECK(!strcmp(c.v().odo, "100 mi"));
  c.home();
  CHECK(c.n->book().odometer_now(0) == 1);
  c.boot();
  CHECK(!strcmp(c.v().odo, "100 mi") && c.n->book().event_count() == 2);
}

/* The car stops giving its mileage while a job is entered. */
static void lost_in_form() {
  Car c;
  c.km = 139100;
  c.pass();
  c.setup(0);
  c.press("Log a job");
  c.press("Engine oil");
  CHECK(!strcmp(c.row("Mileage then").value, "86,433 mi") && !strstr(c.v().card.text, "check"));
  c.km = 0;
  c.pass();
  CHECK(strstr(c.v().card.text, "gives no mileage any more: check this one"));
  c.press("Review");
  CHECK(strstr(c.v().card.text, "gives no mileage any more: check this one"));
}

/* Where distances come from is told on each page once it is not the car now. */
static void as_of_when() {
  Car c;
  c.km = 139100;
  c.pass();
  c.setup(0);
  every(c, "Engine oil", "5,000 mi");
  log_job(c, "Engine oil", 0);
  char text[80];
  CHECK(!strcmp(c.v().status, "Nothing due") && !*c.n->mileage_of(text, sizeof(text)));
  c.press("Schedule");
  CHECK(c.find("Engine oil") && !c.v().card.text[0]);
  c.home();
  c.km = 0;  // the same day
  c.pass();
  CHECK(!strcmp(c.v().status, "Nothing due at 86,433 mi"));
  CHECK(!strcmp(c.n->mileage_of(text, sizeof(text)), "86,433 mi, read from the car 12/22/2026"));
  c.press("Schedule");
  CHECK(strstr(c.v().note, "from 86,433 mi, read from the car 12/22/2026"));
  CHECK(c.find("Engine oil"));
  CHECK(!strcmp(c.v().card.text, "Distance as of 86,433 mi, 12/22/2026."));
  c.home();
  c.today += 1, c.pass();
  CHECK(!strcmp(c.v().status, "Nothing due as of 12/22/2026"));
  c.today = 0, c.pass();
  CHECK(!strcmp(c.v().status, "Nothing due at 86,433 mi"));
  // Soon by the distance, while the months cannot be told.
  c.today = day(2026, 12, 22);
  c.km = 139100, c.pass();
  for (int i = 0; i < 3; ++i) c.km += 2450, c.pass();
  CHECK(c.n->live());
  c.press("Schedule");
  c.press("Engine oil");
  c.press("Every months");
  c.press("6 months");
  c.home();
  CHECK(!strcmp(c.v().status, "1 due soon"));
  c.today = 0, c.pass();
  CHECK(!strcmp(c.v().status, "1 due soon, 1 may be sooner"));
}

/* The list is sorted anew under the knob: it stays on its job. */
static void sorted_anew() {
  Car c;
  c.setup(60000);
  every(c, "Engine oil", "10,000 mi");
  every(c, "Oil filter", "15,000 mi");
  c.press("Schedule");
  c.press("Oil filter");
  c.press("Every months");
  c.press("6 months");
  c.home();
  log_job(c, "Engine oil", 60000);
  log_job(c, "Oil filter", 60000);
  c.press("Schedule");
  CHECK(c.find("Oil filter"));
  const uint32_t before = c.v().focus;
  // On the dashboard as well, and on a page that is only come back to.
  for (int way = 0; way < 3; ++way) {
    c.today = day(2026, 12, 22), c.pass();
    c.home();
    if (way == 1) {
      CHECK(c.find("Oil filter"));
      CHECK(c.v().focus == kFirstJobSlot + 1 || c.v().focus == kFirstJobSlot);
    } else {
      c.press("Schedule");
      CHECK(c.find("Oil filter"));
    }
    const uint32_t was = c.v().focus;
    if (way == 2) c.key(kPress);
    c.today = day(2027, 6, 21), c.pass();  // the filter is due by its months
    if (way == 2) c.key(kBackKey);
    if (way == 1) {
      CHECK(c.v().focus == kFirstJobSlot && !strcmp(c.v().home.jobs[0].name, "Oil filter"));
    } else {
      CHECK(!strcmp(c.v().rows[c.v().focus - c.v().row_first].text, "Oil filter"));
      CHECK(c.v().focus <= was && !strcmp(c.v().rows[1].text, "Oil filter"));
    }
    c.key(kPress);
    c.at("Oil filter");
  }
  CHECK(before >= 1);
}

/* Another car's book is looked at while this car drives on. */
static void other_car() {
  Car c;
  c.km = 139100;
  c.pass();
  c.setup(0);
  c.press("Settings");
  c.press("Vehicles");
  c.press("Add a vehicle");
  c.yes();
  // A record of a later day in car 2, made while the clock was ahead.
  c.today += 400, c.pass();
  log_job(c, "Engine oil", 1000);
  c.today -= 399, c.km += 40, c.pass();
  CHECK(!c.n->today().known);
  const Profile& p = c.n->book().config.profiles[0];
  CHECK(p.odo.mm == 139140 * kMmPerKm && p.odo_date.known && p.odo_date.day == day(2026, 12, 23));
}

/* Jobs that 0.1.0-beta.1 took from a car nobody had compared. */
static void old_jobs() {
  Car c;
  c.disk.files.clear();
  c.disk.files["garagebook.dat"] =
      std::vector<uint8_t>(kBeta1Jobs, kBeta1Jobs + sizeof(kBeta1Jobs));
  c.boot();
  CHECK(c.n->book().event_count() == 4);
  c.km = 139100, c.pass();
  // The owner finds another number: the car is not believed, nor what it gave.
  c.press("Odometer");
  c.press("Enter it by hand");
  c.number(90000);
  c.home();
  CHECK(!c.n->live() && !strstr(c.v().home.jobs[0].left, " mi"));
  c.press("Schedule");
  CHECK(c.find("Engine oil") && strstr(c.v().card.text, "never compared"));
  c.home();
  c.boot();
  CHECK(!strstr(c.v().home.jobs[0].left, " mi"));
  // Compared after all.
  c.press("Odometer");
  c.press("Read from the car");
  c.press("It matches the cluster");
  if (c.v().dialog.shown) c.key(kPress);
  c.home();
  CHECK(c.n->live() && strstr(c.v().home.jobs[0].left, "1,066 mi"));
}

/* An update over 0.1.0-beta.3: nothing is asked, nothing is different. */
static void update_from_beta3() {
  Car c;
  c.disk.files.clear();
  c.disk.files["garagebook.dat"] =
      std::vector<uint8_t>(kBeta3Book, kBeta3Book + sizeof(kBeta3Book));
  c.km = 139100;
  c.boot();
  c.pass();
  CHECK(c.n->loaded() == kLoadedBook && c.v().layout == kHomeLayout);
  CHECK(c.n->live() && !c.v().toast[0] && !c.v().dialog.shown);
  CHECK(!strcmp(c.v().odo, "86,433 mi") && strstr(c.v().home.jobs[0].left, "1,066 mi"));
  CHECK(!strstr(c.v().status, "unknown"));
  std::vector<Event> old;
  for (uint32_t i = 0; i < 4; ++i) old.push_back(c.n->book().event(i));
  c.km += 30, c.pass();
  log_job(c, "Engine oil", 0);
  CHECK(c.disk.files["garagebook.dat"][8] == kSchema);
  CHECK(c.disk.files["garagebook-previous.dat"][8] == 4);
  c.boot();
  c.pass();
  CHECK(c.n->live() && c.n->book().event_count() == 5);
  for (uint32_t i = 0; i < 4; ++i)
    CHECK(!memcmp(&old[i], &c.n->book().event(i), sizeof(uint32_t) * 4) &&
          old[i].odo.mm == c.n->book().event(i).odo.mm &&
          old[i].date.day == c.n->book().event(i).date.day);
}

/* A new date on an old record leaves the mileage as the owner gave it. */
static void date_only() {
  Car c;
  c.setup(60000);
  log_job(c, "Engine oil", 80000);
  c.press("Odometer");
  c.press("Enter it by hand");
  c.number(50000);
  c.yes();
  c.key(kPress);  // not replaced: the old number was wrong
  c.home();
  CHECK(!strcmp(c.v().odo, "50,000 mi"));
  c.press("History");
  c.press("Engine oil");
  c.press("Correct it");
  c.press("Date");
  c.key(kTurnLeft);
  while (c.v().picker.button < 0) c.key(kPress);
  c.key(kPress);
  c.press("Review");
  CHECK(strstr(c.v().card.text, "50,000 mi"));
  c.press("Save");
  c.toast("Saved");
  CHECK(!strcmp(c.v().odo, "50,000 mi"));
  c.boot();
  CHECK(!strcmp(c.v().odo, "50,000 mi"));
}

static void unknown_jobs() {
  Car c;
  c.setup(60000);
  CHECK(!strcmp(c.v().status, "Set intervals to see what is due"));
  c.press("Schedule");
  c.press("Engine oil");
  c.press("Every distance");
  c.press("5,000 mi");
  c.home();
  CHECK(!strcmp(c.v().status, "Log jobs to see what is due"));
  c.press("Schedule");
  c.press("Engine oil");
  c.press("Log this job");
  c.press("Mileage then");
  while (c.v().picker.button < 0) c.key(kPress);
  c.key(kTurnRight);
  c.key(kTurnRight);  // not sure
  c.key(kPress);
  c.key(kPress);
  c.press("Save");
  c.home();  // logged, and still nothing to work out
  CHECK(!strcmp(c.v().status, "Not known what is due: press a job to see why"));
  c.press("Schedule");
  c.press("Engine oil");
  c.press("Last job");
  c.press("Void it");
  c.key(kTurnRight);
  c.key(kPress);
  c.home();
  c.press("Schedule");
  c.press("Engine oil");
  c.press("Log this job");
  c.press("Mileage then");
  c.number(59000);
  c.key(kPress);
  c.press("Save");
  c.home();
  CHECK(!strcmp(c.v().status, "Nothing due at 60,000 mi"));
  c.press("Schedule");
  c.press("Oil filter");
  c.press("Every distance");
  c.press("5,000 mi");
  c.home();
  CHECK(!strcmp(c.v().status, "No known job is due at 60,000 mi, 1 unknown"));
  c.today += 2;
  c.pass();
  c.press("Schedule");
  c.press("Oil filter");
  c.press("Every distance");
  c.press("None");
  c.home();
  CHECK(!strcmp(c.v().status, "Nothing due as of 12/22/2026"));
}

static void cars() {
  Car c;
  c.setup(60000);
  c.press("Settings");
  c.press("Vehicles");
  c.press("Add a vehicle");
  c.yes();
  CHECK(!strcmp(c.v().footer, "Car 2") && !strcmp(c.v().odo, ""));
  c.mileage(1200);
  c.press("Settings");
  c.press("Vehicles");
  c.press("Car 1");
  c.yes();
  CHECK(!strcmp(c.v().odo, "60,000 mi"));
  // A lower reading is asked about.
  c.mileage(59000);
  CHECK(c.v().dialog.shown);
  c.key(kPress);
  c.key(kBackKey);
  CHECK(!strcmp(c.v().odo, "60,000 mi"));
}

static void sections() {
  Car c;
  c.setup(60000);
  c.key(kOptionKey);
  c.at("Settings");
  CHECK(c.v().section == 4);
  c.key(kTiltRight);
  c.at("What was done?");
  c.key(kTiltRight);
  c.at("Schedule");
  CHECK(c.v().focus == 0 && !strcmp(c.v().rows[0].value, "All"));
  c.press("Engine oil");
  CHECK(c.v().section == 1);
  c.key(kTiltLeft);  // only between the sections themselves
  c.at("Engine oil");
  c.key(kBackKey);
  c.key(kTiltLeft);
  c.at("What was done?");
  c.key(kBackKey);
  c.at("GarageBook");
  // The dashboard: jobs, odometer, buttons, in the order they stand.
  c.key(kTurnLeft);
  CHECK(c.v().focus == kOdometerSlot);
  c.key(kTurnLeft);
  CHECK(c.v().focus == kFirstJobSlot + 2);
  c.key(kTurnLeft);
  c.key(kTurnLeft);
  c.key(kTurnLeft);
  CHECK(c.v().focus == kHomeButtons - 1);
  c.key(kTurnRight);
  CHECK(c.v().focus == kFirstJobSlot);
  c.key(kPress);
  c.at("Engine oil");
  c.key(kBackKey);
  c.n->tap(kOdometerSlot);
  c.pass();
  c.at("Mileage");
  c.key(kOptionKey);
  c.at("GarageBook");
  c.press("Settings");
  c.n->tap(kTabSlot + 3);
  c.pass();
  c.at("History");
  c.key(kOptionKey);
  c.at("GarageBook");
}

/* What the car says counts for nothing until the owner has compared it. */
static void compared_first() {
  const int32_t kKm = 139100;  // 86,433 mi
  // A fresh install: shown to compare, and nothing worked out from it.
  for (int way = 0; way < 4; ++way) {
    Car c;
    c.km = kKm;
    c.pass();
    c.at("Welcome to GarageBook");
    CHECK(c.n->unchecked() && !c.n->live());
    CHECK(!strcmp(c.row("Mileage").value, "86,433 mi"));
    CHECK(!c.n->book().config.profiles[0].odo.known);
    c.press("Done");
    CHECK(strstr(c.v().dialog.text, "The car says 86,433 mi"));
    if (way == 0) {
      c.yes();
      CHECK(c.v().layout == kHomeLayout && c.n->live());
      CHECK(c.n->book().config.profiles[0].odo.mm == kKm * kMmPerKm);
      c.boot();
      c.pass();
      CHECK(c.n->live() && c.n->book().config.checked);
      continue;
    }
    c.key(kPress);  // no: to the page where it can be put right
    c.at("Mileage");
    CHECK(!c.n->book().config.settings.setup_done && !c.n->book().config.checked);
    if (way == 1) {
      c.press("Read from the car");
      CHECK(c.n->book().config.here == kNoCar && !c.n->unchecked());
    } else {
      c.press("Enter it by hand");
      c.number(way == 2 ? 86432 : 139100);
      CHECK(c.n->live() == (way == 2));
      CHECK(c.n->book().config.here == (way == 2 ? 0 : static_cast<int>(kNoCar)));
      CHECK(strstr(c.v().toast, way == 2 ? "read from it now" : "not read from it"));
      CHECK(way == 2 || c.n->book().config.profiles[0].odo.mm == 139100 * kMmPerMile);
    }
  }
  // An update from a version that never asked: asked for on the dashboard.
  Car c;
  c.setup(60000);
  c.km = kKm;
  c.pass();
  CHECK(!strcmp(c.v().home.odo_line, "Press to check it"));
  CHECK(c.n->book().config.profiles[0].odo.mm == 60000 * kMmPerMile);
  c.press("Odometer");
  CHECK(!strcmp(c.v().card.big, "86,433 mi"));
  c.press("It matches the cluster");
  CHECK(c.v().layout == kHomeLayout && c.n->live() && !strcmp(c.v().home.digits, "86433"));
  // Turned off and on again: compared again.
  c.press("Odometer");
  c.press("Read from the car");
  c.press("Read from the car");
  CHECK(c.n->unchecked() && !c.n->live());
}

/* An update over 0.1.0-beta.1: its records stay, its unchecked mileage goes. */
static void update_from_beta() {
  Car c;
  c.disk.files.clear();
  c.disk.files["garagebook.dat"] =
      std::vector<uint8_t>(kBeta1Book, kBeta1Book + sizeof(kBeta1Book));
  c.km = 0;
  c.boot();
  CHECK(c.n->loaded() == kLoadedBook && c.v().layout == kHomeLayout);
  CHECK(c.n->book().event_count() == 1 && c.n->book().config.schedule_count == 1);
  CHECK(!c.v().odo[0] && !c.v().home.digits[0]);
  CHECK(!strstr(c.v().home.jobs[0].left, " mi"));  // the months still count, no distance does
  c.km = 139100;
  c.pass();
  CHECK(c.n->unchecked() && !c.v().odo[0]);
  CHECK(!strstr(c.v().home.jobs[0].left, " mi"));
  c.boot();
  c.pass();
  CHECK(c.n->unchecked());  // still, after a restart
  c.press("Odometer");
  c.press("It matches the cluster");
  CHECK(!strcmp(c.v().odo, "86,433 mi") && strstr(c.v().home.jobs[0].left, "1,066 mi"));
  c.boot();
  c.pass();
  CHECK(c.n->live() && c.n->book().event_count() == 1);
  CHECK(c.disk.files["garagebook.dat"][8] == kSchema);
}

/* An update over 0.1.0-beta.2: every record stays, and nothing is asked again. */
static void update_from_beta2() {
  Car c;
  c.disk.files.clear();
  c.disk.files["garagebook.dat"] =
      std::vector<uint8_t>(kBeta2Book, kBeta2Book + sizeof(kBeta2Book));
  c.km = 139100;
  c.boot();
  CHECK(c.n->loaded() == kLoadedBook && c.v().layout == kHomeLayout);
  CHECK(c.n->live() && !c.n->unchecked() && !c.v().toast[0] && !c.v().dialog.shown);
  CHECK(!strcmp(c.v().odo, "86,433 mi") && strstr(c.v().home.jobs[0].left, "1,066 mi"));
  const Book& b = c.n->book();
  CHECK(b.event_count() == 4 && b.config.part_count == 1);
  CHECK(b.usage(b.config.parts[0]).complete);
  CHECK(b.last_service(0, 16, 0xff)->odo.mm == 81000 * kMmPerMile);
  // A new job goes on top; the old ones are byte for byte what they were.
  std::vector<Event> old;
  for (uint32_t i = 0; i < 4; ++i) old.push_back(b.event(i));
  c.km += 300, c.pass();
  c.press("Log a job");
  c.press("Engine oil");
  c.press("Review");
  c.press("Save");
  c.toast("Saved");
  CHECK(c.disk.files["garagebook.dat"][8] == kSchema);
  CHECK(c.disk.files["garagebook-previous.dat"][8] == 3);
  c.boot();
  c.pass();
  CHECK(c.n->live() && c.n->book().event_count() == 5 && !strcmp(c.v().odo, "86,619 mi"));
  for (uint32_t i = 0; i < 4; ++i) {
    const Event &x = old[i], &y = c.n->book().event(i);
    CHECK(x.id == y.id && x.item == y.item && x.link == y.link && x.odo.mm == y.odo.mm &&
          x.date.day == y.date.day && x.source == y.source && x.action == y.action);
  }
}

/* The mileage comes from the car. */
static void automatic() {
  Car c;
  c.km = 139100;
  c.pass();
  c.setup(0);
  CHECK(c.n->live() && !strcmp(c.v().odo, "86,433 mi"));
  CHECK(!strcmp(c.v().home.odo_line, "Read from the car"));
  // Driving moves it on, and writes nothing.
  const Files before = c.disk.files;
  for (int i = 0; i < 50; ++i) ++c.km, c.pass();
  CHECK(!strcmp(c.v().home.digits, "86464") && c.disk.files == before);
  // A job of today needs neither the date nor the mileage typed.
  c.press("Log a job");
  c.press("Engine oil");
  CHECK(!strcmp(c.row("Mileage then").value, "86,464 mi"));
  c.press("Review");
  c.press("Save");
  c.toast("Saved");
  CHECK(c.n->book().event(0).source == kFromCar &&
        c.n->book().event(0).odo.mm == 139150 * kMmPerKm);
  CHECK(c.n->book().config.profiles[0].odo_source == kFromCar);
  // Of another day the mileage is asked for.
  c.press("Oil filter");
  c.press("Date");
  c.key(kTurnLeft);
  while (c.v().picker.button < 0) c.key(kPress);
  c.key(kPress);
  CHECK(!c.row("Review").enabled);
  c.press("Mileage then");
  c.number(86000);
  c.key(kPress);
  c.press("Save");
  c.toast("Saved");
  CHECK(c.n->book().event(1).source == kFromOwner && !strcmp(c.v().odo, "86,464 mi"));
  // Above what the car says: a warning, and the car's own mileage stays.
  c.press("Brake fluid");
  c.press("Mileage then");
  c.number(90000);
  CHECK(strstr(c.v().card.text, "the car itself says 86,464 mi"));
  c.key(kPress);
  c.press("Save");
  c.toast("Saved");
  CHECK(!strcmp(c.v().odo, "86,464 mi"));
  c.home();
  // Kept when the program ends, and only then.
  c.km += 20;
  c.pass();
  const Files parked = c.disk.files;
  CHECK(!c.n->flush());
  CHECK(c.n->flush(true));
  c.n->work();
  CHECK(!(c.disk.files == parked) && !c.n->flush(true));
  c.km = 0;
  c.boot();
  CHECK(!c.n->live() && !strcmp(c.v().odo, "86,476 mi"));
  CHECK(!strcmp(c.v().home.odo_line, "From the car, 12/22/2026"));
  // Without the car it can be entered; the car's word then wins again.
  c.mileage(87000);
  CHECK(!strcmp(c.v().home.odo_line, "Entered, 12/22/2026"));
  c.km = 139171;
  c.pass();
  CHECK(!strcmp(c.v().odo, "86,477 mi") && strstr(c.v().toast, "The car says 86,477 mi"));
  // Off: by hand, whatever the car says.
  c.press("Odometer");
  CHECK(!c.row("Enter it by hand").enabled);
  c.press("Read from the car");
  c.press("Enter it by hand");
  c.number(86500);
  CHECK(!c.n->live() && !strcmp(c.v().odo, "86,500 mi"));
  c.press("Read from the car");
  CHECK(!c.n->live());
  c.press("It matches the cluster");
  CHECK(c.n->live() && !strcmp(c.v().odo, "86,477 mi"));
  // A clock that was ahead for a while does no lasting harm.
  c.today = day(2031, 1, 1);
  c.pass();
  c.today = day(2026, 12, 23);
  c.pass();
  c.pass();
  CHECK(c.n->book().config.profiles[0].odo_date.day == day(2026, 12, 23));
  // Another car's book does not take this car's mileage.
  c.home();
  c.press("Settings");
  c.press("Vehicles");
  c.press("Add a vehicle");
  c.yes();
  CHECK(!c.n->live() && !c.v().odo[0]);
  c.km += 10;
  c.pass();
  CHECK(!c.v().odo[0] && c.n->book().config.profiles[0].odo.mm == 139181 * kMmPerKm);
}

/* A mileage of the car's lies between two whole miles. Confirming the number
 * that is shown keeps it: nothing got lower, and nothing is asked. */
static void rounding() {
  Car c;
  c.km = 139099;  // 86,432.1 mi
  c.pass();
  c.setup(0);
  c.press("Schedule");
  c.press("Engine oil");
  c.press("Every distance");
  c.press("5,000 mi");
  c.home();
  log_job(c, "Engine oil", 0);
  CHECK(!strcmp(c.v().home.jobs[0].left, "5,000 mi left"));
  c.press("Odometer");
  c.press("Read from the car");
  c.press("Enter it by hand");
  while (c.v().picker.button < 0) c.key(kPress);
  CHECK(c.shown() == 86432);
  c.key(kPress);
  CHECK(!c.v().dialog.shown);
  c.at("Mileage");
  CHECK(c.n->book().config.profiles[0].odo.mm == 139099 * kMmPerKm);
  c.home();
  CHECK(!strcmp(c.v().home.jobs[0].left, "5,000 mi left"));
  // The same in a record: its date is corrected, its mileage only looked at.
  c.press("History");
  c.press("Engine oil");
  c.press("Correct it");
  c.press("Mileage then");
  while (c.v().picker.button < 0) c.key(kPress);
  c.key(kPress);
  c.press("Review");
  c.press("Save");
  c.toast("Saved");
  CHECK(c.n->book().event(1).odo.mm == 139099 * kMmPerKm);
  CHECK(c.n->book().event(1).source == kFromOwner);
  // The next day, by hand, the same number: nothing to check about it.
  c.today += 1;
  c.pass();
  c.home();
  c.press("Log a job");
  c.press("Oil filter");
  c.press("Mileage then");
  c.number(86431), c.press("Mileage then"), c.number(86432);
  CHECK(!strstr(c.v().card.text, "Check this"));
}

/* BACK out of a question answers neither way. */
static void back_from_compare() {
  Car c;
  c.km = 139100;
  c.pass();
  c.press("Done");
  CHECK(!strcmp(c.v().dialog.title, "Does the mileage match?"));
  c.key(kBackKey);
  CHECK(!c.v().dialog.shown);
  c.at("Welcome to GarageBook");
}

static void ended(const char* s, size_t size) {
  CHECK(memchr(s, 0, size) != NULL);
}

/* Any order of any input leaves a book that loads. */
static void walk() {
  uint32_t seed = 12345, events_made = 0, pages = 0;
  for (int round = 0; round < 6; ++round) {
    Car c;
    if (round & 1) c.setup(60000);
    c.n->set_rows(3 + static_cast<unsigned>(round));
    for (int i = 0; i < 30000 && c.n->book().event_count() < 900; ++i) {
      seed = seed * 1103515245u + 12345u;
      const uint32_t r = seed >> 16;
      const uint32_t kind = r % 100;
      if (kind < 45)
        c.key(kTurnRight);
      else if (kind < 58)
        c.key(kTurnLeft);
      else if (kind < 90)
        c.key(kPress);
      else if (kind < 94)
        c.key(kBackKey);
      else if (kind < 96)
        c.n->tap(seed >> 20 & 15), c.pass();
      else if (kind < 97)
        c.n->tap(kTabSlot + (seed >> 20) % 7), c.pass();
      else if (kind < 98)
        c.key(static_cast<Key>(kTiltLeft + (seed >> 20) % 3));
      else if ((r / 100) % 30 == 0)
        ++c.km, c.pass(), ++c.km, c.pass();
      else if ((r / 100) % 30 == 1)
        c.n->resumed(), c.pass();
      else if ((r / 100) % 30 == 2)
        c.disk.step = 0, c.disk.stop = static_cast<int>(r / 3000 % 6);
      else if ((r / 100) % 30 < 6)
        c.km = c.km ? c.km + static_cast<int32_t>(r % 7) : static_cast<int32_t>(r % 3) * 50000;
      else if ((r / 100) % 30 < 8)
        c.km = 0;
      else
        c.disk.stop = -1;
      const View& v = c.v();
      CHECK(v.title[0]);
      if (i % 64 == 0) {
        bool fitted[kMaxParts];
        const Book& b = c.n->book();
        b.fitted(fitted);
        for (uint32_t k = 0; k < b.config.part_count; ++k)
          CHECK(fitted[k] == b.usage(b.config.parts[k]).fitted);
      }
      pages |= 1u << (v.title[0] & 31);
      ended(v.title, sizeof(v.title));
      ended(v.note, sizeof(v.note));
      if (v.layout == kRowsLayout) {
        CHECK(v.row_total && v.focus < v.row_total && v.focus >= v.row_first &&
              v.focus - v.row_first < v.row_count);
        CHECK(v.row_first + v.row_count <= v.row_total);
        if (!v.card.shown && !v.note[0]) fprintf(stderr, "nothing beside \"%s\"\n", v.title);
        CHECK(v.card.shown || v.note[0]);
        for (uint32_t k = 0; k < v.row_count; ++k) CHECK(v.rows[k].text[0]);
      }
      if (c.n->closing() || i % 5000 == 4999) {
        c.disk.stop = -1;
        if (c.n->flush()) c.n->work();
        const uint32_t events = c.n->book().event_count(),
                       schedules = c.n->book().config.schedule_count;
        const uint32_t parts = c.n->book().config.part_count;
        c.boot();
        CHECK(c.n->loaded() == kLoadedBook || c.n->loaded() == kFirstRun);
        CHECK(c.n->book().event_count() == events &&
              c.n->book().config.schedule_count == schedules);
        CHECK(c.n->book().config.part_count == parts);
      }
    }
    events_made += c.n->book().event_count();
  }
  printf("walk: %u records, titles %08x\n", events_made, pages);
}

int main() {
  first_run();
  service_job();
  parts();
  together();
  while_driving();
  unseen();
  failures();
  slow_disk();
  date_wheels();
  interval_wheels();
  over_and_left();
  brief_texts();
  accent_colors();
  repair();
  new_day();
  typo();
  leaps();
  same_number();
  feed_lost();
  no_clock();
  unknown_jobs();
  cars();
  sections();
  compared_first();
  update_from_beta();
  update_from_beta2();
  update_from_beta3();
  old_jobs();
  replaced();
  lost_in_form();
  as_of_when();
  sorted_anew();
  other_car();
  date_only();
  automatic();
  rounding();
  back_from_compare();
  walk();
  printf("ui: %u checks passed\n", checks_made);
  return 0;
}
