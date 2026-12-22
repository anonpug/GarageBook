// SPDX-License-Identifier: MPL-2.0
/* Draws every kind of screen off screen, at the sizes the cars have, and fails
 * when a text does not fit its place. With a folder, writes them as PPM.
 * Made-up entries of a made-up car: not a photograph of one. */
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "beta1_jobs.hpp"
#include "check.hpp"
#include "fake_disk.hpp"
#include "nbt/ui/renderer.hpp"
#include "ui/notebook.hpp"
#include "ui/paint.hpp"

using namespace garage;

static unsigned cuts = 0;
static const char* drawn = "";
static int drawn_width = 0;
static void cut(const char* text, int32_t width, int32_t room) {
  ++cuts;
  printf("%s at %d: \"%s\" needs %d, has %d\n", drawn, drawn_width, text, static_cast<int>(width),
         static_cast<int>(room));
}

struct Shots {
  std::string dir;
  int width, height;
  std::vector<unsigned char> pixels;
  nbt::ui::Frame frame;
  nbt::ui::PageRenderer renderer;
  Painter painter;

  Shots(const char* to, int w, int h)
      : dir(to), width(w), height(h), pixels(static_cast<size_t>(w * h * 4)) {
    frame.pixels = &pixels[0];
    frame.width = static_cast<size_t>(w);
    frame.height = static_cast<size_t>(h);
    frame.stride = static_cast<size_t>(w) * 4;
    painter.cut = cut;
  }
  void take(Notebook& n, const char* name) {
    drawn = name;
    drawn_width = width;
    renderer.invalidate();
    CHECK(renderer.render(painter.page(n.view()), frame, NULL));
    if (dir.empty()) return;
    char path[512];
    snprintf(path, sizeof(path), "%s/%s-%dx%d.ppm", dir.c_str(), name, width, height);
    FILE* f = fopen(path, "wb");
    CHECK(f);
    fprintf(f, "P6\n%d %d\n255\n", width, height);
    std::vector<unsigned char> rgb(static_cast<size_t>(width * height * 3));
    for (size_t i = 0; i < rgb.size() / 3; ++i)
      rgb[i * 3] = pixels[i * 4 + 2], rgb[i * 3 + 1] = pixels[i * 4 + 1],
              rgb[i * 3 + 2] = pixels[i * 4];
    CHECK(fwrite(&rgb[0], 1, rgb.size(), f) == rgb.size() && fclose(f) == 0);
  }
};

struct Car {
  FakeDisk disk;
  Store store;
  Notebook n;
  uint64_t now;
  Motion motion;
  Reading odometer;  // the car's own
  Car() : store(disk), n(store), now(1000), motion(kStandingStill), odometer(Reading::none()) {
    CHECK(n.start(true));
    n.set_rows(kPanelRows);
    pass();
  }
  void pass() {
    for (int i = 0; i < 2; ++i) {
      now += 500;
      const Civil today = {2026, 12, 22};
      n.car(kGearUnknown, odometer);
      n.tick(now, motion, days_from_civil(today));
      n.view();
      n.presented();
      if (n.busy()) n.work(), n.view(), n.presented();
    }
  }
  void quiet() {
    now += 5000;
    pass();
  }
  void key(Key k, int times = 1) {
    while (times-- > 0) n.key(k), pass();
  }
  void press(const char* text) {
    const View& v = n.view();
    if (v.layout != kHomeLayout)
      while (n.view().focus) key(kTurnLeft);
    for (int i = 0;; ++i) {
      const View& w = n.view();
      const char* here = "";
      if (w.layout != kHomeLayout)
        here = w.rows[w.focus - w.row_first].text;
      else if (w.focus < kHomeButtons)
        here = w.home.buttons[w.focus];
      else if (w.focus == kOdometerSlot)
        here = "Odometer";
      if (!strcmp(here, text)) break;
      if (i > 60) fprintf(stderr, "no \"%s\" on \"%s\"\n", text, w.title);
      CHECK(i <= 60);
      key(kTurnRight);
    }
    key(kPress);
    if (n.view().dialog.shown && !strcmp(n.view().dialog.title, "Is the car parked?")) key(kPress);
  }
  void home() {
    while (n.view().layout != kHomeLayout) {
      key(kBackKey);
      if (n.view().dialog.shown) key(kTurnRight), key(kPress);  // leave without saving
    }
  }
  void confirm() {
    while (n.view().picker.button < 0) key(kPress);
    key(kPress);
  }
};

/* A book as the owner would have it after two years. */
static void add(Book& b, uint8_t kind, uint32_t item, uint8_t action, int32_t miles, int y, int m,
                int d) {
  Txn t = b.begin();
  t.count = 1;
  t.items[0].kind = kind, t.items[0].item = item, t.items[0].action = action;
  t.items[0].odo = miles ? Reading::at(miles * kMmPerMile) : Reading::none();
  const Civil c = {y, m, d};
  t.items[0].date = y ? Date::at(days_from_civil(c)) : Date::none();
  CHECK(b.apply(t) == kApplied);
}
static void fit(Book& b, uint8_t preset, uint8_t position, int32_t miles, int y, int m, int d) {
  Txn t = b.begin();
  t.count = 1;
  t.has_part = true;
  t.part.preset = preset, t.part.origin = kAftermarket, t.part.position = position;
  t.items[0].kind = kPartEvent, t.items[0].new_part = true, t.items[0].action = kInstalled;
  t.items[0].odo = Reading::at(miles * kMmPerMile);
  const Civil c = {y, m, d};
  t.items[0].date = Date::at(days_from_civil(c));
  CHECK(b.apply(t) == kApplied);
}
static void plan(Book& b, uint16_t item, int32_t miles, uint16_t months, bool favorite) {
  Schedule* s = b.track(0, item);
  s->every = miles * kMmPerMile, s->months = months, s->favorite = favorite;
}
static void fill(Files& files) {
  FakeDisk d;
  Store store(d);
  Book b;
  CHECK(b.init() && store.load(&b) == kFirstRun);
  const Civil when = {2026, 12, 19};
  b.config.settings.setup_done = true;
  b.config.checked = true;
  add(b, kServiceEvent, 1, kServiced, 77600, 2026, 2, 14);
  add(b, kServiceEvent, 2, kReplaced, 77600, 2026, 2, 14);
  add(b, kServiceEvent, 8, kServiced, 71200, 2025, 6, 30);
  add(b, kServiceEvent, 6, kReplaced, 60100, 2024, 3, 9);
  add(b, kServiceEvent, 16, kServiced, 0, 2023, 8, 2);
  add(b, kServiceEvent, 9, kInspected, 80050, 0, 0, 0);
  add(b, kServiceEvent, 1, kServiced, 82500, 2026, 9, 5);
  add(b, kServiceEvent, 2, kReplaced, 82500, 2026, 9, 5);
  plan(b, 1, 5000, 12, true);
  plan(b, 2, 5000, 12, true);
  for (uint16_t oil = 1; oil <= 2; ++oil) {
    b.track(0, oil)->own_lead = true;
    b.track(0, oil)->lead = 1500 * kMmPerMile;
    b.track(0, oil)->lead_days = 30;
  }
  plan(b, 8, 0, 24, false);
  plan(b, 6, 45000, 0, false);
  plan(b, 16, 50000, 0, false);
  plan(b, 9, 0, 0, false);
  plan(b, 13, 60000, 48, false);
  fit(b, 71, 0, 79900, 2026, 5, 2);
  fit(b, 50, kFront, 80050, 2026, 6, 20);
  fit(b, 10, 0, 81200, 2026, 7, 11);
  fit(b, 40, 0, 81900, 2026, 8, 1);
  CHECK(b.confirm_odometer(86420 * kMmPerMile, Date::at(days_from_civil(when))));
  CHECK(store.save(&b) == kSaved);
  files = d.files;
}

static void all(const char* dir, int width, int height) {
  Shots s(dir, width, height);
  Files files;
  fill(files);
  {
    Car c;
    s.take(c.n, "setup");
    c.press("Items to track");
    c.press("Engine oil");
    c.quiet();
    s.take(c.n, "items");
    c.key(kBackKey);
    c.odometer = Reading::at(139100 * kMmPerKm);
    c.quiet();
    s.take(c.n, "setup-compare");
    c.press("Mileage");
    s.take(c.n, "mileage-compare");
    c.key(kBackKey);
    c.press("Done");
    s.take(c.n, "ask-compare");
    c.key(kPress);
    c.press("Read from the car");  // by hand: the next pictures have no mileage
    c.key(kBackKey);
    c.odometer = Reading::none();
    c.quiet();
    c.press("Done");
    c.quiet();
    s.take(c.n, "home-new");
  }
  Car c;
  c.disk.files = files;
  CHECK(c.n.start(true));
  c.quiet();
  s.take(c.n, "home-by-hand");
  c.odometer = Reading::at(139100 * kMmPerKm);
  c.pass();
  c.quiet();
  s.take(c.n, "home");
  c.key(kTurnLeft);
  s.take(c.n, "home-odometer");
  c.key(kTurnLeft, 4);
  s.take(c.n, "home-job");
  c.press("Odometer");
  s.take(c.n, "mileage");
  c.press("Read from the car");
  c.quiet();
  s.take(c.n, "mileage-by-hand");
  c.press("Read from the car");
  c.quiet();
  c.press("It matches the cluster");
  c.motion = kMoving;
  c.pass();
  s.take(c.n, "home-moving");
  c.motion = kMotionUnknown;
  c.pass();
  s.take(c.n, "home-locked");
  c.motion = kStandingStill;
  c.pass();
  c.quiet();
  c.press("Schedule");
  c.key(kTurnRight);
  s.take(c.n, "schedule");
  c.press("Brake fluid");
  s.take(c.n, "item");
  c.press("Every distance");
  s.take(c.n, "choose");
  c.press("Another value");
  s.take(c.n, "picker-number");
  c.home();
  c.press("Log a job");
  s.take(c.n, "log");
  c.press("Oil and filter");
  c.press("Engine oil");
  c.press("Oil filter");
  s.take(c.n, "bundle");
  c.press("Continue");
  s.take(c.n, "job");
  c.press("Date");
  s.take(c.n, "picker-date");
  c.key(kPress, 3);
  s.take(c.n, "picker-confirm");
  c.key(kBackKey);
  c.press("Mileage then");
  s.take(c.n, "picker-mileage");
  c.key(kBackKey);
  c.press("Review");
  s.take(c.n, "review");
  c.press("Save");
  s.take(c.n, "saved");
  c.home();
  c.press("Parts");
  c.key(kTurnRight, 2);
  s.take(c.n, "parts");
  c.press("Brake pad set, front");
  s.take(c.n, "part");
  c.press("Replace it");
  s.take(c.n, "replace");
  c.key(kBackKey, 2);
  c.press("Add a part");
  s.take(c.n, "part-groups");
  c.home();
  c.press("History");
  c.key(kTurnRight, 3);
  s.take(c.n, "history");
  c.press("Engine oil");
  s.take(c.n, "record");
  c.press("Void it");
  s.take(c.n, "void");
  c.home();
  c.press("Settings");
  s.take(c.n, "settings");
  for (unsigned i = 1; i <= kAccents; ++i) {  // all of them, and back to the default
    c.press("Accent color");
    CHECK(c.n.view().accent == i % kAccents);
    s.take(c.n, ("settings-color-" + std::to_string(i % kAccents)).c_str());
  }
  c.press("Vehicles");
  s.take(c.n, "cars");
  c.press("Add a vehicle");
  s.take(c.n, "add-car");
  c.key(kBackKey, 2);
  c.press("Backup");
  s.take(c.n, "backup");
  c.key(kBackKey);
  c.press("Help and about");
  for (int i = 0; i < 8; ++i) {
    s.take(c.n, "help");
    c.key(kTurnRight);
  }
  c.home();
  c.disk.files["garagebook.dat"][30] ^= 1;
  c.disk.files["garagebook-previous.dat"] = files["garagebook.dat"];
  CHECK(c.n.start(true));
  s.take(c.n, "repair");
  c.press("Start a new book");
  s.take(c.n, "start-new");

  // What the book cannot be sure of.
  {
    Car d;
    Store doubt(d.disk);
    Book b;
    CHECK(b.init() && doubt.load(&b) == kFirstRun);
    b.config.settings.setup_done = b.config.checked = true;
    add(b, kServiceEvent, 1, kServiced, 80000, 2026, 2, 14);
    add(b, kServiceEvent, 1, kServiced, 0, 0, 0, 0);  // when, nobody knows
    add(b, kServiceEvent, 2, kReplaced, 85000, 2026, 9, 5);
    plan(b, 1, 5000, 0, true);
    plan(b, 2, 5000, 0, true);
    fit(b, 71, 0, 80000, 2026, 5, 2);
    add(b, kPartEvent, 1, kRemoved, 82000, 2026, 6, 2);
    add(b, kPartEvent, 1, kInstalled, 81000, 2026, 7, 2);
    CHECK(b.check_odometer(139100 * kMmPerKm, Date::none()) && doubt.save(&b) == kSaved);
    d.odometer = Reading::at(239100 * kMmPerKm);
    CHECK(d.n.start(true));
    d.pass();
    s.take(d.n, "home-doubt-new");
    d.quiet();
    s.take(d.n, "home-doubt");
    d.press("Odometer");
    s.take(d.n, "mileage-doubt");
    d.home();
    d.press("Schedule");
    d.press("Engine oil");
    s.take(d.n, "item-doubt");
    d.home();
    d.press("Parts");
    d.key(kTurnRight, 2);
    d.key(kPress);
    s.take(d.n, "part-doubt");
    d.press("Remove it");
    d.press("Mileage then");
    d.key(kTurnLeft, 9);
    d.confirm();
    s.take(d.n, "job-doubt");
    // The odometer was replaced.
    d.home();
    d.quiet();
    d.press("Odometer");
    d.press("It matches the cluster");
    s.take(d.n, "ask-replaced");
    d.key(kTurnRight);
    d.key(kPress);
    d.home();
    s.take(d.n, "home-replaced");
    d.press("Schedule");
    d.key(kTurnRight);
    s.take(d.n, "schedule-replaced");
    d.key(kTurnRight);
    s.take(d.n, "schedule-replaced");
    d.home();
    d.press("Parts");
    d.key(kTurnRight, 2);
    s.take(d.n, "parts-replaced");
    d.home();
    d.press("History");
    d.key(kTurnRight, 3);
    s.take(d.n, "history-replaced");
    d.press("Odometer");
    s.take(d.n, "record-replaced");
  }
  // Mileages that 0.1.0-beta.1 took from the car, never compared; then lost.
  {
    Car d;
    d.disk.files.clear();
    d.disk.files["garagebook.dat"] =
        std::vector<uint8_t>(kBeta1Jobs, kBeta1Jobs + sizeof(kBeta1Jobs));
    CHECK(d.n.start(true));
    d.pass();
    s.take(d.n, "home-uncompared");
    d.press("Schedule");
    d.key(kTurnRight);
    s.take(d.n, "schedule-uncompared");
    d.home();
    d.odometer = Reading::at(139100 * kMmPerKm);
    d.quiet();
    d.press("Odometer");
    d.press("It matches the cluster");
    d.home();
    d.odometer = Reading::none();
    d.quiet();
    s.take(d.n, "home-lost");
    d.press("Schedule");
    s.take(d.n, "schedule-lost");
    d.key(kTurnRight);
    s.take(d.n, "schedule-lost");
    d.home();
    d.press("Parts");
    d.key(kTurnRight, 2);
    s.take(d.n, "parts-lost");
  }

  // Long names, numbers and units together.
  Book b;
  Store store(c.disk);
  CHECK(b.init());
  c.disk.files.clear();
  CHECK(store.load(&b) == kFirstRun);
  b.config.settings.setup_done = true;
  b.config.checked = true;
  b.config.settings.unit = kKilometres;
  for (size_t i = 0; i < catalog_count(); ++i) {
    add(b, kServiceEvent, catalog_at(i).id, catalog_at(i).first, 1100000, 2022, 12, 30);
    plan(b, catalog_at(i).id, i % 3 ? 99999 : 240000, i % 2 ? 120 : 6, i % 2 == 0);
    b.track(0, catalog_at(i).id)->own_lead = true;
    b.track(0, catalog_at(i).id)->lead = 150000 * kMmPerMile;
    b.track(0, catalog_at(i).id)->lead_days = 3000;
  }
  for (size_t i = 0; i < part_preset_count(); ++i)
    fit(b, part_preset_at(i).id, i % 3, 1100000, 2025, 12, 30);
  const Civil when = {2026, 12, 19};
  CHECK(b.confirm_odometer(1198765 * kMmPerMile, Date::at(days_from_civil(when))) &&
        store.save(&b) == kSaved);
  CHECK(c.n.start(true));
  s.take(c.n, "long-home");
  const char* const pages[] = {"Schedule", "Log a job", "Parts", "History", "Settings"};
  for (int p = 0; p < 5; ++p) {
    c.press(pages[p]);
    const uint32_t total = c.n.view().row_total;
    for (uint32_t i = 0; i < total; ++i) {
      s.take(c.n, "long-rows");
      c.key(kTurnRight);
    }
    if (p == 0 || p == 2 || p == 3) {
      // Each one's own page too.
      for (uint32_t i = p == 3 ? 3 : 2; i < total; ++i) {
        while (c.n.view().focus > i) c.key(kTurnLeft);
        while (c.n.view().focus < i) c.key(kTurnRight);
        c.key(kPress);
        s.take(c.n, "long-page");
        c.key(kBackKey);
      }
    }
    c.key(kOptionKey);
  }
}

int main(int argc, char** argv) {
  static const int kSizes[][2] = {{1280, 480}, {1440, 540}, {800, 480}, {1024, 480}, {1920, 720}};
  const int only = argc > 2 ? atoi(argv[2]) : 0;
  for (int i = 0; i < 5; ++i)
    if (!only || kSizes[i][0] == only) all(argc > 1 ? argv[1] : "", kSizes[i][0], kSizes[i][1]);
  printf("gallery: %u checks passed, %u texts cut\n", checks_made, cuts);
  return cuts ? 1 : 0;
}
