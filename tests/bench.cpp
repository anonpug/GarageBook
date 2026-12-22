// SPDX-License-Identifier: MPL-2.0
/* How long a full book takes: 6,000 records, 160 schedules, 400 parts. Prints
 * times on this computer; a head unit is many times slower. */
#include <string.h>
#include <time.h>
#include <algorithm>

#include "app/today.hpp"
#include "check.hpp"
#include "core/codec.hpp"
#include "fake_disk.hpp"
#include "ui/notebook.hpp"

using namespace garage;

static double ms() {
  timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static void fill(Book& b) {
  CHECK(b.init());
  const Civil from = {2010, 1, 1};
  const int32_t first = days_from_civil(from);
  for (uint8_t p = 0; p < kMaxProfiles; ++p) {
    b.config.profiles[p].used = true;
    b.config.active = p;
    CHECK(b.confirm_odometer(200000 * kMmPerMile, Date::none()));
    for (size_t i = 0; i < catalog_count(); ++i)
      if (Schedule* s = b.track(p, catalog_at(i).id)) s->every = 5000 * kMmPerMile, s->months = 12;
  }
  b.config.active = 0;
  b.config.settings.setup_done = true;
  b.config.checked = true;
  for (uint32_t i = 0; b.event_count() < kMaxEvents; ++i) {
    Txn t = b.begin();
    Txn::Item& x = t.items[0];
    t.count = 1;
    x.odo = Reading::at((1000 + i * 30) * kMmPerMile);
    x.date = Date::at(first + static_cast<int32_t>(i));
    if (i < kMaxParts) {
      t.has_part = x.new_part = true;
      t.part.preset = part_preset_at(i % part_preset_count()).id;
      x.kind = kPartEvent;
      x.action = kInstalled;
    } else if (i % 2) {
      x.kind = kPartEvent;
      x.item = b.config.parts[i / 2 % kMaxParts].id;
      x.action = i / 2 / kMaxParts % 2 ? kInstalled : kRemoved;
    } else {
      const CatalogEntry& c = catalog_at(i / 2 % catalog_count());
      x.kind = kServiceEvent;
      x.item = c.id;
      x.action = c.first;
    }
    const Applied a = b.apply(t);
    if (a != kApplied) x.action = x.action == kInstalled ? kRemoved : kInstalled;
    CHECK(a == kApplied || b.apply(t) == kApplied);
  }
}

/* The heaviest part there can be: one wheel set, on and off 3,000 times. */
static void one_part() {
  Book b;
  CHECK(b.init());
  for (int32_t i = 0; b.event_count() < kMaxEvents; ++i) {
    Txn t = b.begin();
    t.count = 1;
    t.has_part = t.items[0].new_part = !i;
    t.part.preset = part_preset_at(0).id;
    t.items[0].kind = kPartEvent;
    t.items[0].item = 1;
    t.items[0].action = i % 2 ? kRemoved : kInstalled;
    t.items[0].odo = Reading::at((1000 + i * 10) * kMmPerMile);
    CHECK(b.apply(t) == kApplied);
  }
  const double from = ms();
  const Usage u = b.usage(b.config.parts[0]);
  printf("one part, %u times fitted  %7.2f ms\n", u.fittings, ms() - from);
  CHECK(u.complete && u.distance == 30000 * kMmPerMile);
}

int main() {
  one_part();
  FakeDisk disk;
  {
    Book full;
    fill(full);
    Store store(disk);
    Book none;
    CHECK(none.init());
    CHECK(store.load(&none) == kFirstRun);
    const double from = ms();
    CHECK(store.save(&full) == kSaved);
    printf("encode and hand to the disk  %7.2f ms, %u bytes\n", ms() - from,
           static_cast<unsigned>(encoded_size(full)));
  }
  Store store(disk);
  Notebook n(store);
  double from = ms();
  CHECK(n.start(true) && n.loaded() == kLoadedBook);
  printf("load and check               %7.2f ms\n", ms() - from);
  const Civil now = {2026, 12, 22};
  uint64_t clock = 1000;
  struct Pass {
    static double run(Notebook& n, uint64_t* clock, int32_t day) {
      const double start = ms();
      n.tick(*clock += 500, kStandingStill, day);
      n.view();
      const double took = ms() - start;
      n.presented();
      return took;
    }
  };
  const int32_t today = days_from_civil(now);
  printf("first dashboard              %7.2f ms\n", Pass::run(n, &clock, today));
  static const char* const kPages[] = {"What was done?", "Schedule", "Parts", "History",
                                       "Settings"};
  for (unsigned i = 0; i < kTabs; ++i) {
    if (!i) n.key(kOptionKey), Pass::run(n, &clock, today);  // tabs are on a section's page
    n.tap(kTabSlot + i);
    const double open = Pass::run(n, &clock, today);
    CHECK(!strcmp(n.view().title, kPages[i]));
    double worst = 0;
    for (int k = 0; k < 100; ++k) {
      n.key(kTurnRight);
      worst = std::max(worst, Pass::run(n, &clock, today));
    }
    printf("%-12s open %7.2f ms, slowest of 100 turns %7.2f ms\n", kPages[i], open, worst);
  }
  return 0;
}
