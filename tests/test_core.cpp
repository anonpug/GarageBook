// SPDX-License-Identifier: MPL-2.0
/* Dates, distances, the due rules, the history and its file. Plan ids (G01...)
 * are the release matrix's. */
#include <string.h>
#include <time.h>
#include <vector>

#include "app/car.hpp"
#include "app/car_clock.hpp"
#include "app/feed.hpp"
#include "app/today.hpp"
#include "beta1_jobs.hpp"
#include "beta3_book.hpp"
#include "check.hpp"
#include "core/book.hpp"
#include "core/codec.hpp"

using namespace garage;

static uint64_t rng = 0x9e3779b97f4a7c15ull;
static uint32_t roll(uint32_t below) {
  rng ^= rng << 13, rng ^= rng >> 7, rng ^= rng << 17;
  return static_cast<uint32_t>((rng >> 16) % below);
}
static int32_t ymd(int y, int m, int d) {
  const Civil c = {y, m, d};
  return days_from_civil(c);
}
static Mm mi(int32_t n) {
  return n * kMmPerMile;
}

static Applied add(Book& b, unsigned item, Action a, Reading odo, Date date, uint32_t link = 0,
                   LinkKind how = kNoLink, EventKind kind = kServiceEvent) {
  Txn t = b.begin();
  Txn::Item& i = t.items[t.count++];
  i.kind = kind, i.action = a, i.item = item, i.odo = odo, i.date = date, i.link = link,
  i.link_kind = how;
  return b.apply(t);
}
static uint32_t add_part(Book& b, unsigned preset, Reading odo, Date date) {
  Txn t = b.begin();
  t.has_part = true;
  t.part.preset = preset;
  Txn::Item& i = t.items[t.count++];
  i.kind = kPartEvent, i.action = kInstalled, i.new_part = true, i.odo = odo, i.date = date;
  CHECK(b.apply(t) == kApplied);
  return b.config.parts[b.config.part_count - 1].id;
}
static uint32_t last_id(const Book& b) {
  return b.event(b.event_count() - 1).id;
}

static void dates() {
  CHECK(ymd(1970, 1, 1) == 0 && ymd(2000, 3, 1) == 11017);
  // Against the C library, every day the book takes.
  for (int32_t d = ymd(1950, 1, 1); d <= ymd(2099, 12, 31); ++d) {
    const time_t t = static_cast<time_t>(d) * 86400;
    struct tm tm;
    gmtime_r(&t, &tm);
    const Civil c = civil_from_days(d);
    CHECK(c.year == tm.tm_year + 1900 && c.month == tm.tm_mon + 1 && c.day == tm.tm_mday);
    CHECK(civil_valid(c) && days_from_civil(c) == d);
  }
  // G06: month ends and leap days.
  CHECK(add_months(ymd(2026, 1, 31), 1) == ymd(2026, 2, 28));
  CHECK(add_months(ymd(2028, 1, 31), 1) == ymd(2028, 2, 29));
  CHECK(add_months(ymd(2028, 2, 29), 12) == ymd(2029, 2, 28));
  CHECK(add_months(ymd(2026, 12, 31), 2) == ymd(2027, 2, 28));
  CHECK(add_months(ymd(2026, 8, 15), 24) == ymd(2028, 8, 15));
  const Civil bad = {2027, 2, 29};
  CHECK(!civil_valid(bad));
}

static void distances() {
  // G08: a typed reading comes back as typed, however often the unit changes.
  for (int n = 0; n < 20000; ++n) {
    const int32_t v = static_cast<int32_t>(roll(kMaxUnits + 1));
    Mm mm;
    CHECK(to_mm(v, kMiles, &mm) && to_units(mm, kMiles) == v && to_units_down(mm, kMiles) == v);
    CHECK(to_mm(v, kKilometres, &mm) && to_units(mm, kKilometres) == v);
  }
  Mm mm;
  CHECK(!to_mm(-1, kMiles, &mm) && !to_mm(kMaxUnits + 1, kMiles, &mm));
  CHECK(to_units(mi(100), kKilometres) == 161 && to_units_down(kMmPerMile - 1, kMiles) == 0);
  CHECK(to_units_down(-(kMmPerMile - 1), kMiles) == 0 && to_units(-mi(3), kMiles) == -3);
}

static void due_rules() {
  Book b;
  CHECK(b.init());
  const Date today = Date::at(ymd(2026, 12, 22));
  Schedule* s = b.track(0, 1);
  CHECK(s && b.due(*s, today).status == kTrackOnly);
  s->every = mi(5000);
  CHECK(b.due(*s, today).status == kUnknown);  // G01: nothing known, nothing claimed
  CHECK(add(b, 1, kServiced, Reading::at(mi(82500)), Date::none()) == kApplied);
  s = b.schedule(0, 1);
  CHECK(b.due(*s, today).status == kNotDue && b.due(*s, today).left == mi(5000));  // its own
  // G05 and the plan's example.
  CHECK(b.confirm_odometer(mi(86420), today));
  DueInfo d = b.due(*s, today);
  CHECK(d.status == kNotDue && d.left == mi(1080) && d.due_at == mi(87500));
  b.confirm_odometer(mi(87000), today);
  CHECK(b.due(*s, today).status == kSoon);
  b.config.settings.reminders = false;  // G28
  CHECK(b.due(*s, today).status == kNotDue);
  b.config.settings.reminders = true;
  s->own_lead = true, s->lead = mi(100);
  CHECK(b.due(*s, today).status == kNotDue);
  b.confirm_odometer(mi(87499), today);
  CHECK(b.due(*s, today).status == kSoon);
  b.confirm_odometer(mi(87500) - 1, today);
  CHECK(b.due(*s, today).status == kSoon);
  b.confirm_odometer(mi(87500), today);
  CHECK(b.due(*s, today).status == kDueNow);
  b.confirm_odometer(mi(87501), today);
  CHECK(b.due(*s, today).status == kOverdue && b.due(*s, today).left == -mi(1));
  // G09: a reading below the job's own gives no distance.
  b.confirm_odometer(mi(80000), today);
  CHECK(b.due(*s, today).status == kUnknown && !b.due(*s, today).has_distance);

  // G07: two thresholds, one unknown.
  s->own_lead = false;
  s->months = 12;
  b.confirm_odometer(mi(84000), today);
  d = b.due(*s, today);
  CHECK(d.status == kUnknown && d.partial && d.has_distance);
  b.confirm_odometer(mi(90000), today);
  d = b.due(*s, today);
  CHECK(d.status == kOverdue && d.partial);
  CHECK(add(b, 1, kServiced, Reading::at(mi(90000)), Date::at(ymd(2026, 1, 31))) == kApplied);
  s = b.schedule(0, 1);
  d = b.due(*s, today);
  CHECK(d.status == kNotDue && !d.partial && d.due_day == ymd(2027, 1, 31) && d.days_left == 40);
  CHECK(b.due(*s, Date::at(ymd(2027, 1, 10))).status == kSoon);
  CHECK(b.due(*s, Date::at(ymd(2027, 1, 31))).status == kDueNow);
  CHECK(b.due(*s, Date::at(ymd(2027, 2, 1))).status == kOverdue);
  CHECK(b.due(*s, Date::none()).status == kUnknown);
  CHECK(b.due(*s, Date::at(ymd(2026, 1, 1))).status == kUnknown);  // the clock ran back

  // G10: an inspection restarts nothing unless the owner says so.
  CHECK(add(b, 9, kReplaced, Reading::at(mi(80000)), Date::none()) == kApplied);
  CHECK(add(b, 9, kInspected, Reading::at(mi(89000)), Date::none()) == kApplied);
  s = b.schedule(0, 9);
  s->every = mi(20000);
  d = b.due(*s, today);
  CHECK(d.due_at == mi(100000) && d.last->action == kInspected && d.base->action == kReplaced);
  s->resets |= bit(kInspected);
  CHECK(b.due(*s, today).due_at == mi(109000));
  s->every = mi(30000);
  CHECK(b.due(*s, today).due_at == mi(119000) && b.event(3).odo.mm == mi(89000));
}

/* The due rules again, written another way, on random cases. */
static void due_reference() {
  Book b;
  CHECK(b.init());
  CHECK(add(b, 1, kServiced, Reading::none(), Date::none()) == kApplied);
  Schedule* s = b.schedule(0, 1);
  uint32_t seen[6] = {0};
  for (int n = 0; n < 40000; ++n) {
    Event& e = const_cast<Event&>(b.event(0));
    e.odo = roll(5) ? Reading::at(static_cast<Mm>(roll(60)) * kMmPerKm) : Reading::none();
    e.date = roll(5) ? Date::at(ymd(2026, 1, 1) + static_cast<int32_t>(roll(200))) : Date::none();
    s->every = static_cast<Mm>(roll(40)) * kMmPerKm;
    s->months = static_cast<uint16_t>(roll(7));
    b.config.settings.lead = static_cast<Mm>(roll(12)) * kMmPerKm;
    b.config.settings.lead_days = static_cast<uint16_t>(roll(40));
    b.config.settings.reminders = roll(4) != 0;
    b.config.profiles[0].odo =
        roll(6) ? Reading::at(static_cast<Mm>(roll(120)) * kMmPerKm) : Reading::none();
    const Date today =
        roll(6) ? Date::at(ymd(2026, 1, 1) + static_cast<int32_t>(roll(420))) : Date::none();
    bool over = false, now = false, soon = false, unknown = false;
    const bool lead = b.config.settings.reminders;
    if (s->every) {
      const Reading r = b.config.profiles[0].odo;
      if (!e.odo.known || !r.known || r.mm + kSameMm < e.odo.mm)
        unknown = true;
      else {
        const Mm gone = r.mm > e.odo.mm ? r.mm - e.odo.mm : 0;
        over |= gone > s->every, now |= gone == s->every;
        soon |= lead && gone < s->every && s->every - gone <= b.config.settings.lead;
      }
    }
    if (s->months) {
      if (!e.date.known || !today.known || today.day + 1 < e.date.day)
        unknown = true;
      else {
        Civil c = civil_from_days(e.date.day);
        for (unsigned m = 0; m < s->months; ++m)
          if (++c.month == 13) c.month = 1, ++c.year;
        while (!civil_valid(c)) --c.day;
        const int32_t when = days_from_civil(c);
        over |= today.day > when, now |= today.day == when;
        soon |= lead && today.day < when && when - today.day <= b.config.settings.lead_days;
      }
    }
    const Status want = !s->every && !s->months ? kTrackOnly
                        : over                  ? kOverdue
                        : now                   ? kDueNow
                        : soon                  ? kSoon
                        : unknown               ? kUnknown
                                                : kNotDue;
    const DueInfo d = b.due(*s, today);
    CHECK(d.status == want);
    CHECK(want == kTrackOnly || d.partial == unknown);
    ++seen[want];
  }
  for (unsigned i = 0; i < 6; ++i) CHECK(seen[i] > 100);
}

/* The car's clock sets the head unit's right by up to a day, and no more. */
static void car_clock() {
  static const char kEvening[] =
      "{\"time\":{\"hour\":20,\"minute\":15,\"second\":30,\"date\":24,\"month\":12,"
      "\"weekday\":4,\"year\":2026}}";
  const int64_t evening = ymd(2026, 12, 24) * kDaySeconds + 20 * 3600 + 15 * 60 + 30;
  const int64_t utc = evening + 5 * 3600;  // the 25th by now
  int64_t t = 0;
  CHECK(CarClock::parse(kEvening, &t) && t == evening);
  CarClock c;
  CHECK(c.time(utc, 0) == utc);
  c.sample(kEvening, 7, 1000);  // there from before: it may be hours old
  c.sample(kEvening, 7, 2000);
  CHECK(c.time(utc, 2000) == utc);
  c.sample(NULL, 8, 2500);
  c.sample(kEvening, 8, 3000);
  CHECK(c.time(utc, 3000) == evening && c.time(utc, 63000) == evening + 60);
  CHECK(c.time(utc + 1000, 2999) == utc + 1000);
  CHECK(c.time(evening - kDaySeconds, 3000) == evening);
  CHECK(c.time(evening - kDaySeconds - 1, 3000) == evening - kDaySeconds - 1);
  CHECK(c.time(evening + kDaySeconds, 3000) == evening);
  CHECK(c.time(evening + kDaySeconds + 1, 3000) == evening + kDaySeconds + 1);
  c.sample("{\"time\":-}", 9, 4000);  // the car no longer knows
  CHECK(c.time(utc, 4000) == utc);
  c.sample(kEvening, 10, 5000);
  CHECK(c.time(utc, 5000) == evening);
  c.forget();
  c.sample(kEvening, 11, 6000);
  CHECK(c.time(utc, 6000) == utc);
  static const char kForm[] =
      "{\"time\":{\"hour\":%d,\"minute\":%d,\"second\":%d,\"date\":%d,\"month\":%d,"
      "\"weekday\":%d,\"year\":%d}}";
  static const struct {
    int v[7];
    bool good;
  } kCases[] = {{{0, 0, 0, 1, 1, 0, 2027}, true},   {{23, 59, 59, 31, 12, -1, 2026}, true},
                {{24, 0, 0, 1, 1, 0, 2027}, false}, {{0, 60, 0, 1, 1, 0, 2027}, false},
                {{0, 0, 60, 1, 1, 0, 2027}, false}, {{0, 0, 0, 0, 1, 0, 2027}, false},
                {{0, 0, 0, 29, 2, 0, 2027}, false}, {{0, 0, 0, 1, 0, 0, 2027}, false},
                {{0, 0, 0, 1, 13, 0, 2027}, false}, {{0, 0, 0, 1, 1, 0, 26}, false},
                {{-1, 0, 0, 1, 1, 0, 2027}, false}, {{0, 0, 0, 1, 1, 0, 99999}, false}};
  char text[201];
  for (unsigned i = 0; i < sizeof(kCases) / sizeof(*kCases); ++i) {
    const int* v = kCases[i].v;
    snprintf(text, sizeof(text), kForm, v[0], v[1], v[2], v[3], v[4], v[5], v[6]);
    CHECK(CarClock::parse(text, &t) == kCases[i].good);
  }
  // Cut off anywhere, or with something behind it, it is no time.
  for (size_t n = 0; n < sizeof(kEvening) - 1; ++n) {
    memcpy(text, kEvening, n);
    text[n] = 0;
    CHECK(!CarClock::parse(text, &t));
  }
  snprintf(text, sizeof(text), "%s ", kEvening);
  CHECK(!CarClock::parse(text, &t));
}

/* Logged with the date of tomorrow, while the clock was on UTC. */
static void a_day_ahead() {
  Book b;
  CHECK(b.init());
  Schedule* s = b.track(0, catalog_at(0).id);
  s->months = 6;
  Txn t = b.begin();
  t.count = 1;
  t.items[0].kind = kServiceEvent;
  t.items[0].item = catalog_at(0).id;
  t.items[0].action = catalog_at(0).first;
  t.items[0].date = Date::at(ymd(2026, 12, 25));
  CHECK(b.apply(t) == kApplied);
  CHECK(b.due(*s, Date::at(ymd(2026, 12, 24))).status == kNotDue);
  CHECK(b.due(*s, Date::at(ymd(2026, 12, 23))).status == kUnknown);
}

static void history() {
  Book b;
  CHECK(b.init());
  // G03: the same transaction twice adds nothing.
  Txn t = b.begin();
  t.count = 1;
  t.items[0].kind = kServiceEvent, t.items[0].item = 1, t.items[0].action = kServiced;
  t.items[0].odo = Reading::at(mi(1000));
  CHECK(b.apply(t) == kApplied && b.apply(t) == kAlreadyApplied && b.event_count() == 1);
  // G04: all or nothing: the second item's action is not one it takes.
  t = b.begin();
  t.count = 2;
  t.items[0].kind = t.items[1].kind = kServiceEvent;
  t.items[0].item = 2, t.items[0].action = kReplaced;
  t.items[1].item = 21, t.items[1].action = kReplaced;
  CHECK(b.apply(t) == kRefused && b.event_count() == 1 && !b.schedule(0, 2));

  // G11: a correction dated earlier, then a void; the first record stays.
  const uint32_t first = b.event(0).id;
  CHECK(add(b, 1, kServiced, Reading::at(mi(5000)), Date::at(ymd(2026, 6, 1))) == kApplied);
  const uint32_t second = last_id(b);
  CHECK(add(b, 1, kServiced, Reading::at(mi(900)), Date::at(ymd(2025, 1, 1)), second, kCorrects) ==
        kApplied);
  const uint32_t fixed = last_id(b);
  CHECK(b.event(1).odo.mm == mi(5000) && !b.current(1));
  CHECK(b.replaced_by(1)->id == fixed);
  CHECK(b.last_service(0, 1, 0xff)->id == first);  // 1000 mi is later than 900 mi
  CHECK(add(b, 1, kServiced, Reading::none(), Date::none(), second, kCorrects) == kRefused);
  CHECK(add(b, 1, kServiced, Reading::none(), Date::none(), first, kVoids) == kApplied);
  CHECK(b.last_service(0, 1, 0xff)->id == fixed);
  CHECK(add(b, 1, kServiced, Reading::none(), Date::none(), fixed, kVoids) == kApplied);
  CHECK(!b.last_service(0, 1, 0xff) && b.event_count() == 5);

  // A failed save takes everything back, a void too.
  CHECK(add(b, 1, kServiced, Reading::at(mi(1)), Date::none()) == kApplied);
  Config before = b.config;
  const uint32_t count = b.event_count();
  CHECK(add(b, 1, kServiced, Reading::none(), Date::none(), last_id(b), kVoids) == kApplied);
  CHECK(!b.last_service(0, 1, 0xff));
  b.roll_back(before, count);
  CHECK(b.last_service(0, 1, 0xff) && b.event_count() == count);

  // G13: another car sees none of it.
  b.config.profiles[1].used = true;
  b.config.active = 1;
  CHECK(!b.last_service(1, 1, 0xff));
  CHECK(add(b, 1, kServiced, Reading::none(), Date::none(), last_id(b), kVoids) == kRefused);
  CHECK(add(b, 1, kServiced, Reading::at(kMaxMm + 1), Date::none()) == kRefused);
  CHECK(add(b, 999, kServiced, Reading::none(), Date::none()) == kRefused);
}

static void parts() {
  Book b;
  CHECK(b.init());
  b.confirm_odometer(mi(20000), Date::none());
  // G12: replacing closes one part and opens another.
  const uint32_t old = add_part(b, 80, Reading::at(mi(10000)), Date::at(ymd(2025, 1, 1)));
  Usage u = b.usage(*b.part(old));
  CHECK(u.fitted && u.complete && u.distance == mi(10000));
  Txn t = b.begin();
  t.count = 2;
  t.has_part = true;
  t.part.preset = 80;
  t.items[0].kind = t.items[1].kind = kPartEvent;
  t.items[0].item = old, t.items[0].action = kRemoved, t.items[0].odo = Reading::at(mi(18000));
  t.items[1].new_part = true, t.items[1].action = kInstalled,
  t.items[1].odo = Reading::at(mi(18000));
  CHECK(b.apply(t) == kApplied);
  const uint32_t now = b.config.parts[1].id;
  u = b.usage(*b.part(old));
  CHECK(now != old && !u.fitted && u.complete && u.distance == mi(8000));
  CHECK(b.usage(*b.part(now)).distance == mi(2000));
  CHECK(add(b, old, kRemoved, Reading::none(), Date::none(), 0, kNoLink, kPartEvent) == kRefused);
  CHECK(add(b, now, kInstalled, Reading::none(), Date::none(), 0, kNoLink, kPartEvent) == kRefused);
  // Only the newest fitting or removal can be voided.
  CHECK(!b.may_void(0) && b.may_void(1));
  CHECK(add(b, old, kInstalled, Reading::none(), Date::none(), b.event(0).id, kVoids, kPartEvent) ==
        kRefused);
  CHECK(add(b, old, kRemoved, Reading::none(), Date::none(), b.event(1).id, kVoids, kPartEvent) ==
        kApplied);
  CHECK(b.usage(*b.part(old)).fitted);

  // G27: a wheel set over two seasons, then one with a gap.
  const uint32_t w = add_part(b, 62, Reading::at(mi(1000)), Date::none());
  CHECK(add(b, w, kRemoved, Reading::at(mi(4000)), Date::none(), 0, kNoLink, kPartEvent) ==
        kApplied);
  CHECK(add(b, w, kInstalled, Reading::at(mi(9000)), Date::none(), 0, kNoLink, kPartEvent) ==
        kApplied);
  const uint32_t refit = last_id(b);
  CHECK(add(b, w, kRemoved, Reading::at(mi(11000)), Date::none(), 0, kNoLink, kPartEvent) ==
        kApplied);
  u = b.usage(*b.part(w));
  CHECK(u.complete && u.distance == mi(5000) && u.fittings == 2);
  // A correction keeps its place between the others.
  CHECK(add(b, w, kInstalled, Reading::at(mi(10000)), Date::none(), refit, kCorrects, kPartEvent) ==
        kApplied);
  u = b.usage(*b.part(w));
  CHECK(!u.fitted && u.complete && u.distance == mi(4000));
  CHECK(add(b, w, kInstalled, Reading::none(), Date::none(), 0, kNoLink, kPartEvent) == kApplied);
  CHECK(add(b, w, kRemoved, Reading::at(mi(15000)), Date::none(), 0, kNoLink, kPartEvent) ==
        kApplied);
  u = b.usage(*b.part(w));
  CHECK(!u.complete && u.any_distance && u.distance == mi(4000));
}

static std::vector<uint8_t> bytes_of(const Book& b) {
  std::vector<uint8_t> v(encoded_size(b));
  CHECK(encode(b, &v[0], v.size()) == v.size());
  return v;
}

/* A book from random valid and invalid actions. */
static void fill(Book& b, unsigned events, bool swaps = true) {
  b.config.profiles[1].used = true;
  unsigned tries = 0;
  while (b.event_count() < events && ++tries < events * 20) {
    b.config.active = static_cast<uint8_t>(roll(2));
    const Reading odo =
        roll(4) ? Reading::at(mi(static_cast<int32_t>(roll(200000)))) : Reading::none();
    const Date date =
        roll(4) ? Date::at(ymd(2015, 1, 1) + static_cast<int32_t>(roll(4300))) : Date::none();
    const uint32_t kind = roll(10);
    if (swaps && !roll(60)) {
      b.replace_odometer(mi(static_cast<int32_t>(roll(200000))), date,
                         static_cast<uint8_t>(roll(2) ? kFromCar : kFromOwner));
    } else if (kind < 6) {
      add(b, catalog_at(roll(static_cast<uint32_t>(catalog_count()))).id,
          static_cast<Action>(roll(kActions)), odo, date);
    } else if (kind < 7 && b.config.part_count < kMaxParts) {
      add_part(b, part_preset_at(roll(static_cast<uint32_t>(part_preset_count()))).id, odo, date);
    } else if (kind < 9 && b.config.part_count) {
      add(b, 1 + roll(b.config.part_count), static_cast<Action>(roll(kActions)), odo, date, 0,
          kNoLink, kPartEvent);
    } else if (b.event_count()) {
      const Event e = b.event(roll(b.event_count()));
      add(b, e.item, static_cast<Action>(e.action), odo, date, e.id, roll(2) ? kCorrects : kVoids,
          static_cast<EventKind>(e.kind));
    }
  }
}

/* The profiles' last two fields came with schemas 4 and 5. */
static void without_own_from(std::vector<uint8_t>* v) {
  for (unsigned p = kMaxProfiles; p-- > 0;)
    v->erase(v->begin() + 55 + 24 * p + 16, v->begin() + 55 + 24 * p + 24);
}

static void files() {
  Book a, b;
  CHECK(a.init() && b.init());
  for (int n = 0; n < 60; ++n) {
    a.clear();
    a.config.here = 0;
    fill(a, 1 + roll(300));
    a.config.profiles[0].car_from = 1 + roll(a.config.next_event);
    a.work_out_odometer(0);
    const std::vector<uint8_t> v = bytes_of(a);
    CHECK(decode(&v[0], v.size(), &b) == kDecoded);
    CHECK(bytes_of(b) == v && b.event_count() == a.event_count());
    for (uint32_t i = 0; i < a.event_count(); ++i) CHECK(a.current(i) == b.current(i));
    for (uint32_t i = 0; i < a.config.part_count; ++i) {
      const Usage x = a.usage(a.config.parts[i]), y = b.usage(b.config.parts[i]);
      CHECK(x.distance == y.distance && x.fitted == y.fitted && x.complete == y.complete);
    }
  }
  // G15: cut short, or any bit changed.
  a.clear();
  fill(a, 25, false);  // as an old version could have it, too
  std::vector<uint8_t> v = bytes_of(a);
  for (size_t n = 0; n < v.size(); ++n) CHECK(decode(&v[0], n, &b) == kCorrupt && !b.event_count());
  for (size_t n = 0; n < v.size() * 8; ++n) {
    v[n / 8] ^= static_cast<uint8_t>(1u << (n % 8));
    CHECK(decode(&v[0], v.size(), &b) == kCorrupt);
    v[n / 8] ^= static_cast<uint8_t>(1u << (n % 8));
  }
  // Changed with a checksum to match: decoded to a valid book or refused, never worse.
  unsigned refused = 0;
  for (int n = 0; n < 60000; ++n) {
    std::vector<uint8_t> w = v;
    for (uint32_t k = 1 + roll(3); k; --k)
      w[24 + roll(static_cast<uint32_t>(w.size()) - 28)] = static_cast<uint8_t>(roll(256));
    const uint32_t crc = crc32(&w[0], w.size() - 4);
    for (int i = 0; i < 4; ++i) w[w.size() - 4 + i] = static_cast<uint8_t>(crc >> (8 * i));
    const Decoded d = decode(&w[0], w.size(), &b);
    if (d == kDecoded) {
      CHECK(b.consistent() && bytes_of(b) == w);
      for (uint32_t i = 0; i < b.config.schedule_count; ++i)
        b.due(b.config.schedules[i], Date::at(20000));
      for (uint32_t i = 0; i < b.config.part_count; ++i) b.usage(b.config.parts[i]);
    } else {
      ++refused;
    }
  }
  CHECK(refused > 1000);
  // A book of schema 2, as 0.1.0-beta.1 left it: a mileage of the car's own is
  // dropped until the owner has checked it, one the owner entered stays.
  for (int from_car = 0; from_car < 2; ++from_car) {
    CHECK(decode(&v[0], v.size(), &a) == kDecoded && !a.config.checked);
    Profile& p = a.config.profiles[0];
    p.own = Reading::at(mi(60000)), p.own_date = Date::at(ymd(2026, 12, 22));
    p.own_source = static_cast<uint8_t>(from_car ? kFromCar : kFromOwner);
    std::vector<uint8_t> old = bytes_of(a);
    without_own_from(&old);
    old.erase(old.begin() + 38);
    old[8] = 2;
    for (int i = 0; i < 4; ++i) old[12 + i] = static_cast<uint8_t>(old.size() >> (8 * i));
    const uint32_t sum = crc32(&old[0], old.size() - 4);
    for (int i = 0; i < 4; ++i) old[old.size() - 4 + i] = static_cast<uint8_t>(sum >> (8 * i));
    CHECK(decode(&old[0], old.size(), &b) == kDecoded && !b.config.checked && b.config.here == 0);
    CHECK(b.config.profiles[0].odo.known == !from_car && b.event_count() == a.event_count());
    CHECK(b.config.profiles[0].odo_source == kFromOwner);
    CHECK(!b.car_odometer(96561 * kMmPerKm, Date::none()));
  }
  // A book of schema 1: the mileage was the owner's, and now comes from the car.
  {
    std::vector<uint8_t> old = v;
    CHECK(decode(&v[0], v.size(), &a) == kDecoded && a.config.here == 0);
    without_own_from(&old);
    for (unsigned p = kMaxProfiles; p-- > 0;) old.erase(old.begin() + 55 + 16 * p + 15);
    old.erase(old.begin() + 37, old.begin() + 39);
    old[8] = 1;
    for (int i = 0; i < 4; ++i) old[12 + i] = static_cast<uint8_t>(old.size() >> (8 * i));
    const uint32_t sum = crc32(&old[0], old.size() - 4);
    for (int i = 0; i < 4; ++i) old[old.size() - 4 + i] = static_cast<uint8_t>(sum >> (8 * i));
    CHECK(decode(&old[0], old.size(), &b) == kDecoded && b.event_count() == a.event_count());
    b.config.profiles[0].own_from = a.config.profiles[0].own_from;
    CHECK(encoded_size(b) == v.size());
  }
  // A newer version's file is told from a damaged one.
  v[8] = kSchema + 1;
  const uint32_t crc = crc32(&v[0], v.size() - 4);
  for (int i = 0; i < 4; ++i) v[v.size() - 4 + i] = static_cast<uint8_t>(crc >> (8 * i));
  CHECK(decode(&v[0], v.size(), &b) == kNewer);
  // G17: full, and what a full book weighs.
  a.clear();
  while (add(a, 1 + a.event_count() % 20, a.event_count() % 20 == 7 ? kServiced : kInspected,
             Reading::at(mi(static_cast<int32_t>(a.event_count()))), Date::none()) == kApplied) {
  }
  CHECK(a.event_count() == kMaxEvents);
  CHECK(add(a, 1, kServiced, Reading::none(), Date::none()) == kBookFull);
  CHECK(encoded_size(a) < kMaxFile / 2);
}

static void car() {
  // G20: a speed that no longer comes says that the values are from before.
  Feed s;
  const char *zero = "{\"speedActual\":0}", *fast = "{\"speedActual\":12}",
             *none = "{\"speedActual\":-1}";
  CHECK(!s.silent(1000000));  // never heard: nothing is said of the other values
  s.sample(zero, 7, 1000);
  CHECK(!s.silent(1000000));  // may be from before
  s.sample(zero, 8, 2000);
  CHECK(!s.silent(12000) && s.silent(12001));
  s.sample(fast, 9, 12000);  // driving or not
  CHECK(!s.silent(22000) && s.silent(22001));
  s.sample(fast, 9, 20000);  // the same sequence is nothing new
  s.sample(none, 10, 20000);
  s.sample(NULL, 0, 20000);
  CHECK(s.silent(22001));
  s.sample(zero, 11, 30000);
  CHECK(!s.silent(40000));
  s.forget();
  s.sample(zero, 11, 40100);
  CHECK(!s.silent(1000000));
  static const char* const bad[] = {"",
                                    "{\"speedActual\":}",
                                    "{\"speedActual\":00}",
                                    "{\"speedActual\":65536}",
                                    "{\"speedActual\":0",
                                    "{\"speedActual\":0} ",
                                    "{\"speedActual\":99999999999}",
                                    "{\"speedActual\": 0}",
                                    "{\"speedDisplayed\":0}"};
  for (unsigned i = 0; i < sizeof(bad) / sizeof(*bad); ++i) CHECK(!Feed::speed(bad[i]));

  // The odometer: whole kilometres, taken when two looks agree.
  Odometer o;
  CHECK(!o.reading().known);
  o.sample("{\"odometer\":139100}");
  CHECK(!o.reading().known);
  o.sample("{\"odometer\":139100}");
  CHECK(o.reading().known && o.reading().mm == 139100 * kMmPerKm);
  static const char* const odd[] = {"{\"odometer\":0}",
                                    "{\"odometer\":4294967295}",
                                    "{\"odometer\":16777215}",
                                    "{\"odometer\":-1}",
                                    "{\"odometer\":139100.5}",
                                    "{\"odometer\":0139100}",
                                    "{\"odometer\":99999999999}",
                                    "{\"odometer\":}",
                                    "{\"odo\":139100}",
                                    "{\"odometer\":139100} ",
                                    "",
                                    NULL};
  for (unsigned i = 0; i < sizeof(odd) / sizeof(*odd); ++i) {
    o.sample(odd[i]);
    o.sample(odd[i]);
    CHECK(o.reading().mm == 139100 * kMmPerKm);
    for (int k = 0; k < 3; ++k) o.sample(odd[i]);
    CHECK(!o.reading().known);  // gone: not the car's word any more
    o.sample("{\"odometer\":139100}");
    CHECK(!o.reading().known);
    o.sample("{\"odometer\":139100}");
  }
  for (int i = 0; i < 100000; ++i) o.sample("{\"odometer\":139100}");  // parked for a day
  CHECK(o.reading().known);
  o.sample("{\"odometer\":900000}");  // one odd look
  o.sample("{\"odometer\":139101}");
  CHECK(o.reading().mm == 139100 * kMmPerKm);
  o.sample("{\"odometer\":139102}");
  CHECK(o.reading().mm == 139102 * kMmPerKm);
  // Values that come and go, or never agree, do not keep an old total alive.
  for (int way = 0; way < 2; ++way) {
    o.sample("{\"odometer\":139102}"), o.sample("{\"odometer\":139102}");
    CHECK(o.reading().known);
    for (int i = 0; i < 6; ++i) {
      char text[40];
      snprintf(text, sizeof(text), "{\"odometer\":%d}", way ? 139200 + 100 * i : 139104);
      o.sample(!way && i % 2 == 0 ? NULL : text);
      CHECK(o.reading().known == (i < 4));
    }
  }
  // But now and then one that is missing does no harm.
  for (int i = 0; i < 40; ++i) {
    o.sample(i % 3 == 2 ? NULL : "{\"odometer\":139110}");
    CHECK(i < 1 || o.reading().known);
  }
  o.forget();
  CHECK(!o.reading().known);
  Book m;
  const Date now = Date::at(ymd(2026, 12, 22));
  CHECK(m.init() && m.confirm_odometer(mi(60000), Date::none()));
  CHECK(!m.car_odometer(96560 * kMmPerKm, now));  // not before the owner has checked it
  m.config.checked = true;
  CHECK(m.car_odometer(96560 * kMmPerKm, now));  // the same kilometre: the owner's mile stays
  CHECK(m.config.profiles[0].odo.mm == mi(60000) && m.config.profiles[0].odo_source == kFromCar &&
        !m.car_odometer(96560 * kMmPerKm, now));
  // What the car cannot have done is not taken, until the owner has looked.
  CHECK(!m.car_odometer(90000 * kMmPerKm, now) && !m.car_odometer(180000 * kMmPerKm, now));
  CHECK(m.car_odometer(98000 * kMmPerKm, now));
  CHECK(!m.car_odometer(98000 * kMmPerKm - 3 * kMmPerKm, now));
  CHECK(!m.car_odometer(120000 * kMmPerKm, now));
  CHECK(m.car_odometer(120000 * kMmPerKm, Date::at(now.day + 60)));  // two months later it can
  CHECK(m.check_odometer(90000 * kMmPerKm, now) && m.config.profiles[0].odo.mm == 90000 * kMmPerKm);
  m.config.here = kNoCar;
  CHECK(!m.car_odometer(90001 * kMmPerKm, now) && m.consistent());
  m.config.here = 1;
  CHECK(!m.consistent());  // there is no car 2

  // G06: the clock is believed only when it fits what is known.
  Book b;
  CHECK(b.init());
  CHECK(!believe_today(0, b, b.config.active).known &&
        !believe_today(ymd(2020, 1, 1), b, b.config.active).known);
  CHECK(!believe_today(ymd(2090, 1, 1), b, b.config.active).known &&
        believe_today(ymd(2026, 12, 22), b, b.config.active).known);
  CHECK(add(b, 1, kServiced, Reading::none(), Date::at(ymd(2027, 5, 1))) == kApplied);
  CHECK(!believe_today(ymd(2027, 4, 1), b, b.config.active).known &&
        believe_today(ymd(2027, 4, 30), b, b.config.active).known);
  b.config.profiles[1].used = true, b.config.active = 1;
  CHECK(believe_today(ymd(2027, 4, 1), b, b.config.active).known);  // another car's book
}

/* Which job was the last, when dates or mileages are missing. */
static void last_job() {
  struct Rec {
    int32_t miles, day;
  };  // -1: not known
  const int32_t d0 = ymd(2026, 10, 1);
  const Date today = Date::at(ymd(2026, 12, 22));
  static const Rec kCases[][3] = {
      {{90000, 60}, {-1, -1}, {85000, 0}},     // a bare one between
      {{90000, 60}, {85000, 0}, {-1, -1}},     // written last
      {{-1, -1}, {85000, 0}, {90000, 60}},     // written first
      {{85000, 0}, {-1, -1}, {90000, 60}},     // before the last one
      {{89000, -1}, {90000, 60}, {85000, 0}},  // a mileage only
      {{85000, 0}, {-1, 30}, {90000, -1}},     // the last has no date, the one before no mileage
      {{90000, 60}, {90100, 60}, {-1, 60}},    // one day
  };
  static const int32_t kBase[] = {90000, 90000, 90000, 90000, 90000, -1, 90100};
  // The last case: of that one day only the distance is in doubt.
  static const bool kUnsure[] = {true, true, false, false, false, true, true};
  for (unsigned c = 0; c < sizeof(kCases) / sizeof(*kCases); ++c) {
    Book b;
    CHECK(b.init());
    for (int i = 0; i < 3; ++i) {
      const Rec& r = kCases[c][i];
      CHECK(add(b, 1, kServiced, r.miles < 0 ? Reading::none() : Reading::at(mi(r.miles)),
                r.day < 0 ? Date::none() : Date::at(d0 + r.day)) == kApplied);
    }
    Schedule* s = b.schedule(0, 1);
    s->every = mi(5000);
    CHECK(b.confirm_odometer(mi(91000), today));
    DueInfo d = b.due(*s, today);
    CHECK(d.unsure == kUnsure[c]);
    CHECK(d.base->odo.known ? d.base->odo.mm == mi(kBase[c]) : kBase[c] < 0);
    if (kBase[c] < 0) continue;
    CHECK(d.status == kNotDue && d.left == mi(kBase[c] - 86000));  // sure either way
    CHECK(b.confirm_odometer(mi(96000), today));
    d = b.due(*s, today);
    CHECK(d.status == (kUnsure[c] ? kUnknown : kOverdue) && d.has_distance == !kUnsure[c]);
  }
  // With everything known the order of writing does not matter, and there is
  // one answer: checked against a plain search.
  for (int round = 0; round < 3000; ++round) {
    Book b;
    CHECK(b.init());
    int32_t best = -1, best_day = -1;
    const uint32_t n = 1 + roll(9);
    for (uint32_t i = 0; i < n; ++i) {
      const int32_t when = static_cast<int32_t>(roll(6)), miles = static_cast<int32_t>(roll(50));
      CHECK(add(b, 1, kServiced, Reading::at(mi(miles)), Date::at(d0 + when)) == kApplied);
      if (when > best_day || (when == best_day && miles > best)) best_day = when, best = miles;
    }
    unsigned doubt = 1;
    const Event* e = b.last_service(0, 1, 0xff, &doubt);
    CHECK(!doubt && e->odo.mm == mi(best) && e->date.day == d0 + best_day);
  }
}

static Applied move(Book& b, uint32_t part, Action a, int32_t miles, int32_t day) {
  Txn t = b.begin();
  t.count = 1;
  t.has_part = !part;
  t.part.preset = part_preset_at(0).id;
  t.items[0].kind = kPartEvent, t.items[0].action = static_cast<uint8_t>(a);
  t.items[0].item = part, t.items[0].new_part = !part;
  t.items[0].odo = miles < 0 ? Reading::none() : Reading::at(mi(miles));
  t.items[0].date = Date::at(day);
  return b.apply(t);
}

/* A part is never on the car twice at a time. */
static void overlaps() {
  const int32_t d = ymd(2024, 4, 1);
  Book b;
  CHECK(b.init());
  // Summer wheels, two years: nothing to doubt.
  CHECK(move(b, 0, kInstalled, 100000, d) == kApplied);
  CHECK(move(b, 1, kRemoved, 106000, d + 180) == kApplied);
  CHECK(move(b, 1, kInstalled, 110000, d + 365) == kApplied);
  CHECK(b.confirm_odometer(mi(112000), Date::at(d + 400)));
  Usage u = b.usage(*b.part(1));
  CHECK(u.complete && !u.clash && u.distance == mi(8000) && u.fittings == 2);
  // Off and on again on the same day at the same mileage.
  CHECK(move(b, 1, kRemoved, 112000, d + 400) == kApplied);
  CHECK(move(b, 1, kInstalled, 112000, d + 400) == kApplied);
  u = b.usage(*b.part(1));
  CHECK(u.complete && u.distance == mi(8000));
  // Fitted again before it was taken off.
  b.clear();
  CHECK(move(b, 0, kInstalled, 100000, d) == kApplied);
  CHECK(move(b, 1, kRemoved, 101000, d + 30) == kApplied);
  CHECK(move(b, 1, kInstalled, 100500, d + 60) == kApplied);
  CHECK(b.confirm_odometer(mi(102000), Date::at(d + 90)));
  u = b.usage(*b.part(1));
  CHECK(!u.complete && u.clash == 3 && u.distance == mi(2000));
  // Corrected: certain again.
  Txn t = b.begin();
  t.count = 1;
  t.items[0].kind = kPartEvent, t.items[0].action = kInstalled, t.items[0].item = 1;
  t.items[0].link = 3, t.items[0].link_kind = kCorrects;
  t.items[0].odo = Reading::at(mi(101500)), t.items[0].date = Date::at(d + 60);
  CHECK(b.apply(t) == kApplied);
  u = b.usage(*b.part(1));
  CHECK(u.complete && !u.clash && u.distance == mi(1500));
  // The dates alone clash.
  t = b.begin();
  t.count = 1;
  t.items[0].kind = kPartEvent, t.items[0].action = kInstalled, t.items[0].item = 1;
  t.items[0].link = 4, t.items[0].link_kind = kCorrects;
  t.items[0].odo = Reading::at(mi(101500)), t.items[0].date = Date::at(d + 10);
  CHECK(b.apply(t) == kApplied);
  u = b.usage(*b.part(1));
  CHECK(!u.complete && u.clash == 5 && u.distance == mi(1500));
}

/* A mileage that came from a record goes when the record does. */
static void where_from() {
  const Date day = Date::at(ymd(2026, 12, 1));
  for (int way = 0; way < 4; ++way) {
    Book b, c;
    CHECK(b.init() && c.init() && b.confirm_odometer(mi(50000), day));
    CHECK(add(b, 1, kServiced, Reading::at(mi(80000)), Date::at(day.day + 1)) == kApplied);
    const Reading& odo = b.config.profiles[0].odo;
    CHECK(odo.mm == mi(80000));
    if (way == 3) CHECK(b.confirm_odometer(mi(80000), day));  // the owner says so too
    // Across a restart.
    std::vector<uint8_t> v = bytes_of(b);
    CHECK(decode(&v[0], v.size(), &c) == kDecoded && c.config.profiles[0].odo.mm == mi(80000));
    CHECK(decode(&v[0], v.size(), &b) == kDecoded);
    Txn t = b.begin();
    t.count = 1;
    t.items[0].kind = kServiceEvent, t.items[0].item = 1, t.items[0].action = kServiced;
    t.items[0].link = 1, t.items[0].link_kind = way == 1 ? kCorrects : kVoids;
    t.items[0].odo = Reading::at(mi(way == 1 ? 50800 : 80000));
    if (way == 2) {  // a save that failed: as before
      const Config before = b.config;
      const uint32_t count = b.event_count();
      CHECK(b.apply(t) == kApplied && odo.mm == mi(50000));
      b.roll_back(before, count);
      CHECK(odo.mm == mi(80000) && bytes_of(b) == v);
      continue;
    }
    CHECK(b.apply(t) == kApplied);
    CHECK(odo.mm == mi(way == 0 ? 50000 : way == 1 ? 50800 : 80000));
    v = bytes_of(b);
    CHECK(decode(&v[0], v.size(), &c) == kDecoded);
    CHECK(c.config.profiles[0].odo.mm == odo.mm && bytes_of(c) == v);
  }
}

/* Two jobs of one day, one without a mileage. */
static void same_day() {
  const int32_t d0 = ymd(2025, 11, 30);
  for (int blank_first = 0; blank_first < 2; ++blank_first) {
    Book b;
    CHECK(b.init());
    for (int i = 0; i < 2; ++i)
      CHECK(add(b, 1, kServiced,
                (i == 0) == (blank_first == 1) ? Reading::none() : Reading::at(mi(90000)),
                Date::at(d0)) == kApplied);
    Schedule* s = b.schedule(0, 1);
    s->every = mi(5000);
    const Date today = Date::at(d0 + 60);
    CHECK(b.confirm_odometer(mi(95050), today));
    DueInfo d = b.due(*s, today);  // the other may have been 60 miles later
    CHECK(d.status == kUnknown && d.unsure && d.last_unsure && !d.has_distance && d.partial);
    CHECK(d.base->odo.mm == mi(90000));
    CHECK(b.confirm_odometer(mi(93000), today));
    CHECK(b.due(*s, today).status == kNotDue);
    CHECK(b.confirm_odometer(mi(97000), today));  // no day is that long
    CHECK(b.due(*s, today).status == kOverdue);
    // The date is certain all the same.
    CHECK(b.confirm_odometer(mi(95050), today));
    s->months = 1;
    d = b.due(*s, today);
    CHECK(d.status == kOverdue && d.has_days && !d.has_distance && d.partial);
    s->every = 0;
    d = b.due(*s, today);
    CHECK(d.status == kOverdue && !d.unsure);
    // Corrected with its mileage: nothing is left to doubt.
    s->every = mi(5000);
    CHECK(add(b, 1, kServiced, Reading::at(mi(90100)), Date::at(d0), blank_first ? 1 : 2,
              kCorrects) == kApplied);
    d = b.due(*b.schedule(0, 1), today);
    CHECK(!d.unsure && !d.last_unsure && d.due_at == mi(95100));
  }
  // A date only and a mileage only: neither can be called the later one.
  for (int first = 0; first < 2; ++first) {
    Book b;
    CHECK(b.init());
    for (int i = 0; i < 2; ++i)
      CHECK((i == first ? add(b, 1, kServiced, Reading::none(), Date::at(d0))
                        : add(b, 1, kServiced, Reading::at(mi(90000)), Date::none())) == kApplied);
    Schedule* s = b.schedule(0, 1);
    s->months = 1;
    CHECK(b.due(*s, Date::at(d0 + 10)).unsure);
    CHECK(b.due(*s, Date::at(d0 + 60)).status == kUnknown);
  }
}

/* A record's date is corrected: that says nothing about the mileage now. */
static void later_check() {
  const Date day = Date::at(ymd(2026, 12, 1));
  Book b, c;
  CHECK(b.init() && c.init());
  CHECK(add(b, 1, kServiced, Reading::at(mi(80000)), day) == kApplied);
  CHECK(b.config.profiles[0].odo.mm == mi(80000));
  CHECK(b.confirm_odometer(mi(50000), day));
  const Config before = b.config;
  CHECK(add(b, 1, kServiced, Reading::at(mi(80000)), Date::at(day.day - 40), 1, kCorrects) ==
        kApplied);
  CHECK(b.config.profiles[0].odo.mm == mi(50000) && !b.may_raise(1));
  // Not by a correction of the correction either, nor after a restart.
  CHECK(add(b, 1, kServiced, Reading::at(mi(81000)), Date::at(day.day - 41), 2, kCorrects) ==
        kApplied);
  CHECK(b.config.profiles[0].odo.mm == mi(50000));
  const std::vector<uint8_t> v = bytes_of(b);
  CHECK(decode(&v[0], v.size(), &c) == kDecoded && c.config.profiles[0].odo.mm == mi(50000));
  b.roll_back(before, 1);
  CHECK(b.config.profiles[0].odo.mm == mi(50000) && b.current(0));
  // A new job still moves it on.
  CHECK(add(b, 1, kServiced, Reading::at(mi(50500)), day) == kApplied);
  CHECK(b.config.profiles[0].odo.mm == mi(50500));
}

/* The odometer is replaced: old and new mileages are never compared. */
static void new_odometer() {
  const int32_t d0 = ymd(2026, 3, 1);
  Book b;
  CHECK(b.init());
  CHECK(!b.has_mileages());
  CHECK(add(b, 1, kServiced, Reading::at(mi(60000)), Date::at(d0)) == kApplied);
  const uint32_t part = add_part(b, 80, Reading::at(mi(60000)), Date::at(d0));
  Schedule* s = b.schedule(0, 1);
  s->every = mi(5000);
  CHECK(b.confirm_odometer(mi(62000), Date::at(d0 + 30)) && b.has_mileages());
  CHECK(b.due(*s, Date::none()).status == kNotDue && b.usage(*b.part(part)).distance == mi(2000));
  const Config before = b.config;
  const uint32_t count = b.event_count();
  CHECK(b.replace_odometer(mi(100), Date::at(d0 + 31), kFromOwner) == kApplied);
  CHECK(b.config.profiles[0].odo.mm == mi(100) && b.odometer_now(0) == 1);
  // As the new one passes the old job's mileage nothing comes back.
  static const int32_t kNow[] = {100, 59000, 61000, 70000};
  for (unsigned i = 0; i < 4; ++i) {
    CHECK(b.confirm_odometer(mi(kNow[i]), Date::at(d0 + 40)));
    const DueInfo d = b.due(*s, Date::none());
    CHECK(d.status == kUnknown && d.replaced && !d.has_distance && !d.has_due_at);
    const Usage u = b.usage(*b.part(part));
    CHECK(!u.complete && u.any_distance && u.distance == mi(kNow[i] - 100) && !u.clash);
  }
  // Written down later, but of a day before: the old count, and no mileage of now.
  CHECK(add(b, 16, kServiced, Reading::at(mi(90000)), Date::at(d0 + 5)) == kApplied);
  CHECK(b.config.profiles[0].odo.mm == mi(70000));
  // The months go on as before, and the next job counts by the new one.
  s = b.schedule(0, 1);
  s->months = 12;
  CHECK(b.due(*s, Date::at(d0 + 50)).has_days);
  CHECK(add(b, 1, kServiced, Reading::at(mi(70000)), Date::at(d0 + 50)) == kApplied);
  CHECK(b.due(*b.schedule(0, 1), Date::at(d0 + 50)).left == mi(5000));
  // The part comes off: at least what the new one counted.
  CHECK(add(b, part, kRemoved, Reading::at(mi(71000)), Date::at(d0 + 60), 0, kNoLink, kPartEvent) ==
        kApplied);
  Usage u = b.usage(*b.part(part));
  CHECK(!u.complete && u.distance == mi(70900) && !u.clash);
  // Kept in the file; voided, everything is one count again.
  Book c;
  CHECK(c.init());
  const std::vector<uint8_t> v = bytes_of(b);
  CHECK(decode(&v[0], v.size(), &c) == kDecoded && c.odometer_now(0) == 1 && bytes_of(c) == v);
  const uint32_t swap = b.event(count).id;
  CHECK(add(b, 0, kReplaced, Reading::at(mi(5)), Date::none(), swap, kCorrects, kOdometerEvent) ==
        kRefused);
  CHECK(add(b, 0, kReplaced, Reading::at(mi(100)), Date::none(), swap, kVoids, kOdometerEvent) ==
        kApplied);
  CHECK(b.odometer_now(0) == 0 && b.usage(*b.part(part)).distance == mi(11000));
  // A save that failed.
  b.roll_back(before, count);
  CHECK(b.odometer_now(0) == 0 && b.config.profiles[0].odo.mm == mi(62000));
  CHECK(b.due(*b.schedule(0, 1), Date::none()).status == kNotDue);
  for (unsigned i = 0; i < kMaxSwaps; ++i)
    CHECK(b.replace_odometer(mi(100), Date::none(), kFromOwner) == kApplied);
  CHECK(b.replace_odometer(mi(100), Date::none(), kFromOwner) == kRefused);
  CHECK(b.odometer_now(0) == kMaxSwaps);
}

/* Books of the betas, whose jobs carry mileages the car gave. */
static void old_car_mileages() {
  Book b;
  CHECK(b.init());
  const Date today = Date::at(ymd(2026, 12, 22));
  // beta.1 never had them compared.
  CHECK(decode(kBeta1Jobs, sizeof(kBeta1Jobs), &b) == kDecoded && b.event_count() == 4);
  CHECK(b.event(0).source == kFromCar && b.event(0).odo.mm == 132770 * kMmPerKm);  // kept
  CHECK(!b.config.profiles[0].odo.known);
  CHECK(b.confirm_odometer(mi(90000), today));
  DueInfo d = b.due(*b.schedule(0, 1), today);
  CHECK(d.uncompared && !d.has_distance && d.has_days && d.status == kUnknown);
  CHECK(!b.usage(b.config.parts[0]).any_distance);
  Mm since;
  CHECK(!b.driven_since(0, &since) && b.driven_since(2, &since));  // typed ones count
  // A new date alone does not make the mileage a compared one; a typed one does.
  Txn t = b.begin();
  t.count = 1;
  t.items[0].kind = kServiceEvent, t.items[0].item = 1, t.items[0].action = kServiced;
  t.items[0].link = 1, t.items[0].link_kind = kCorrects, t.items[0].source = kFromCar;
  t.items[0].odo = b.event(0).odo, t.items[0].date = Date::at(ymd(2026, 9, 4));
  const Config before = b.config;
  CHECK(b.apply(t) == kApplied && b.due(*b.schedule(0, 1), today).uncompared);
  b.roll_back(before, 4);
  t.items[0].source = kFromOwner;
  CHECK(b.apply(t) == kApplied && !b.due(*b.schedule(0, 1), today).uncompared);
  b.roll_back(before, 4);
  // Kept across a restart, until the owner compares: then all of them count.
  const std::vector<uint8_t> v = bytes_of(b);
  CHECK(decode(&v[0], v.size(), &b) == kDecoded && b.due(*b.schedule(0, 1), today).uncompared);
  CHECK(b.check_odometer(139100 * kMmPerKm, today));
  d = b.due(*b.schedule(0, 1), today);
  CHECK(!d.uncompared && d.has_distance && b.usage(b.config.parts[0]).complete);
  CHECK(b.usage(b.config.parts[0]).distance == 6330 * kMmPerKm);
  // beta.3 had: nothing to ask, and the same distances.
  CHECK(decode(kBeta3Book, sizeof(kBeta3Book), &b) == kDecoded && b.event_count() == 4);
  CHECK(b.config.checked && b.config.profiles[0].odo.mm == 139100 * kMmPerKm);
  d = b.due(*b.schedule(0, 1), today);
  CHECK(!d.uncompared && !d.unsure && d.status == kNotDue && d.left == mi(5000) - 6330 * kMmPerKm);
  CHECK(b.usage(b.config.parts[0]).complete);
}

int main() {
  dates();
  distances();
  due_rules();
  due_reference();
  car_clock();
  a_day_ahead();
  history();
  last_job();
  parts();
  overlaps();
  where_from();
  same_day();
  later_check();
  new_odometer();
  old_car_mileages();
  files();
  car();
  printf("core: %u checks passed\n", checks_made);
  return 0;
}
