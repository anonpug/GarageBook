// SPDX-License-Identifier: MPL-2.0
/* The screens without a display: whole jobs by the knob alone, the editing
 * lock, failed saves, repair, and a long random walk (plan G01-G13, G17-G22). */
#include <string.h>

#include "app/standstill.hpp"
#include "check.hpp"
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
  Motion motion;
  int32_t today;

  Car() : store(NULL), n(NULL), now(1000), motion(kStandingStill), today(day(2026, 12, 22)) {
    boot();
  }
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
  /* One pass of the main loop. */
  void pass(uint64_t ms = 500) {
    now += ms;
    n->tick(now, motion, today);
    n->view();
    n->presented();
    if (n->busy()) {
      n->work();
      n->view();
      n->presented();
    }
    now += ms;
    n->tick(now, motion, today);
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
    const uint32_t total = v().layout == kHomeLayout ? kHomeButtons : v().row_total;
    if (v().layout != kHomeLayout)
      while (v().focus) key(kTurnLeft);
    for (uint32_t i = 0; i < total; ++i) {
      const View& w = v();
      const char* have =
          w.layout == kHomeLayout ? w.home.buttons[w.focus] : w.rows[w.focus - w.row_first].text;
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
    if (v().dialog.shown && !strcmp(v().dialog.title, "Is the car parked?")) key(kPress);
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
  void setup(int32_t miles) {
    at("Welcome to GarageBook");
    press("Mileage now");
    number(miles);
    press("Items to track");
    press("Engine oil");
    press("Oil filter");
    press("Brake fluid");
    key(kBackKey);
    CHECK(!strcmp(row("Items to track").value, "3 chosen"));
    press("Done");
    CHECK(v().layout == kHomeLayout);
  }
};

static void first_run() {
  Car c;
  c.setup(82500);
  CHECK(!strcmp(c.v().home.odo, "82,500 mi") && !strcmp(c.v().home.odo_line, "12/22/2026"));
  CHECK(!strcmp(c.v().home.name, "Set intervals") && !strcmp(c.v().home.counts[2], "0"));
  c.boot();  // everything was written
  CHECK(c.v().layout == kHomeLayout && c.n->book().config.schedule_count == 3);
  CHECK(!strcmp(c.v().home.odo, "82,500 mi"));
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
  CHECK(!strcmp(c.v().home.name, "Engine oil") &&
        !strcmp(c.v().status, "Due at 87,500 mi or 06/22/2027"));
  CHECK(!strcmp(c.v().home.big, "182") && !strcmp(c.v().home.unit, "days left") &&
        c.v().home.ticks == 42);

  // Mileage moves on: soon, due, overdue.
  const struct {
    int32_t miles;
    const char* state;
  } kSteps[] = {{87100, "Soon"}, {87500, "Due"}, {87501, "Overdue"}};
  for (unsigned i = 0; i < 3; ++i) {
    c.press("Mileage");
    c.number(kSteps[i].miles);
    CHECK(!strcmp(c.v().home.state, kSteps[i].state));
  }
  // The unit is only a way to show it.
  c.press("Settings");
  c.press("Units");
  c.home();
  CHECK(!strcmp(c.v().home.odo, "140,819 km"));
  c.press("Settings");
  c.press("Units");
  c.home();
  CHECK(!strcmp(c.v().home.odo, "87,501 mi"));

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
  c.press("Mileage");
  c.number(53000);
  CHECK(!strcmp(c.v().home.counts[3], "1"));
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
  CHECK(!strcmp(c.v().home.counts[3], "1"));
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
  c.press("Log job");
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
  c.at("Log service");
  CHECK(c.n->book().event_count() == 2 && !c.n->book().event(0).odo.known);
  CHECK(c.n->book().event(0).txn == c.n->book().event(1).txn);
}

static void lock() {
  Car c;
  c.setup(60000);
  const Files before = c.disk.files;
  c.press("Log job");
  c.press("Engine oil");
  c.press("Mileage then");
  c.motion = kMotionUnknown;
  c.pass();
  c.at("Log service");  // out of the form, the draft is gone
  CHECK(c.v().row_total > 20);
  c.home();
  CHECK(c.v().locked && !c.v().home.enabled[4] && c.v().home.enabled[1]);
  c.press("Schedule");  // looking is fine
  c.press("Engine oil");
  c.press("Favorite");
  c.toast("Locked: no speed from the car");
  c.motion = kMoving;
  c.pass();
  CHECK(c.v().layout == kHomeLayout && c.v().home.passive);
  c.key(kTurnRight);
  c.key(kPress);
  c.n->tap(0);
  c.pass();
  c.key(kOptionKey);
  CHECK(c.v().layout == kHomeLayout && c.v().focus == 0 && !c.n->closing());
  // Standing still again: asked again.
  c.motion = kStandingStill;
  c.pass();
  CHECK(c.find("Mileage"));
  c.key(kPress);
  CHECK(c.v().dialog.shown && !strcmp(c.v().dialog.title, "Is the car parked?"));
  c.key(kBackKey);
  c.at("GarageBook");
  CHECK(c.disk.files == before);
  c.key(kBackKey);
  CHECK(c.n->closing());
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
  c.press("Log job");
  c.press("Engine oil");
  c.press("Mileage then");
  c.number(60000);
  c.n->key(kPress);
  c.n->tick(++c.now, c.motion, c.today);
  c.n->view();
  c.n->presented();
  c.at("Review");
  c.n->key(kPress);
  c.n->tick(++c.now, c.motion, c.today);
  CHECK(!c.n->busy());
  c.pass();
  c.key(kPress);
  c.toast("Saved");
  CHECK(c.n->book().event_count() == 1);
}

static void failures() {
  Car c;
  c.setup(60000);
  c.press("Log job");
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
  c.press("Log job");
  c.press("Engine oil");
  c.press("Mileage then");
  c.number(62000);
  c.key(kPress);
  c.press("Save");
  c.home();
  c.press("Settings");
  c.press("Backup");
  c.press("Go back to the backup");
  CHECK(strstr(c.v().dialog.text, "has 1 records, the book now 2"));
  c.yes();
  c.toast("Backup restored");
  c.boot();
  CHECK(c.n->book().event_count() == 1);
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
  } kDays[] = {{day(2027, 2, 1), "Not due"},
               {day(2027, 3, 21), "Soon"},
               {day(2027, 3, 22), "Due"},
               {day(2027, 3, 23), "Overdue"},
               {day(2026, 12, 10), "Nothing to tell yet"},
               {0, "Nothing to tell yet"}};
  const Files before = c.disk.files;
  for (unsigned i = 0; i < 6; ++i) {
    c.today = kDays[i].day;
    c.pass();
    CHECK(!strcmp(c.v().home.state, kDays[i].state));
  }
  CHECK(c.disk.files == before);
}

/* The mileage came from a record that is then corrected: the owner is told. */
static void typo() {
  Car c;
  c.setup(60000);
  c.press("Log job");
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
  c.toast("Saved. Check Mileage: it still says 90,000 mi");
  CHECK(c.n->book().config.profiles[0].odo.mm == 90000 * kMmPerMile);
}

/* The car moves off while the backup is read: nothing is asked any more. */
static void backup_on_the_move() {
  Car c;
  c.setup(60000);
  c.press("Settings");
  c.press("Backup");
  c.press("Back up now");
  CHECK(c.find("Go back to the backup"));
  c.n->key(kPress);
  CHECK(c.n->busy());
  c.motion = kMoving;
  c.n->tick(c.now, c.motion, c.today);
  c.n->work();
  c.pass();
  CHECK(!c.v().dialog.shown && c.v().home.passive);
  c.motion = kStandingStill;
  c.pass();
  CHECK(!c.v().dialog.shown);
}

static void cars() {
  Car c;
  c.setup(60000);
  c.press("Settings");
  c.press("Vehicles");
  c.press("Add a vehicle");
  c.yes();
  CHECK(!strcmp(c.v().footer, "Car 2  |  Standing still") && !strcmp(c.v().home.odo, "--"));
  c.press("Mileage");
  c.number(1200);
  c.press("Settings");
  c.press("Vehicles");
  c.press("Car 1");
  c.yes();
  CHECK(!strcmp(c.v().home.odo, "60,000 mi"));
  // A lower reading is asked about.
  c.press("Mileage");
  c.number(59000);
  CHECK(c.v().dialog.shown);
  c.key(kPress);
  c.key(kBackKey);
  CHECK(!strcmp(c.v().home.odo, "60,000 mi"));
}

static void sections() {
  Car c;
  c.setup(60000);
  c.key(kOptionKey);
  c.at("Settings");
  c.key(kBackKey);  // to the tabs, as in MEthanol
  CHECK(c.v().tabs && c.v().section == 4);
  c.key(kTurnRight);
  CHECK(c.v().tabs && c.v().section == 0);
  c.key(kTurnRight);
  c.at("Schedule");
  c.key(kPress);
  CHECK(!c.v().tabs && c.v().focus == 0 && !strcmp(c.v().rows[0].value, "All"));
  c.press("Engine oil");
  CHECK(c.v().section == 1);
  c.key(kTiltLeft);
  c.at("Engine oil");
  c.key(kBackKey);
  c.key(kTiltLeft);
  CHECK(c.v().tabs);
  c.key(kTiltRight);
  CHECK(!c.v().tabs);
  c.n->tap(kTabSlot + 3);
  c.pass();
  c.at("History");
  c.key(kOptionKey);
  c.at("GarageBook");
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
        c.motion = kMoving, c.pass(), c.motion = kStandingStill, c.pass();
      else if ((r / 100) % 30 == 1)
        c.n->resumed(), c.pass();
      else if ((r / 100) % 30 == 2)
        c.disk.step = 0, c.disk.stop = static_cast<int>(r / 3000 % 6);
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
  lock();
  unseen();
  failures();
  repair();
  new_day();
  typo();
  backup_on_the_move();
  cars();
  sections();
  walk();
  printf("ui: %u checks passed\n", checks_made);
  return 0;
}
