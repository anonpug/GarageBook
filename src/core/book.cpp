// SPDX-License-Identifier: MPL-2.0
#include "core/book.hpp"

#include <stdlib.h>
#include <string.h>
#include <utility>

namespace garage {

bool reading_ok(const Reading& r) {
  return !r.known || (r.mm >= 0 && r.mm <= kMaxMm);
}
bool date_ok(const Date& d) {
  return !d.known || day_in_range(d.day);
}

bool schedule_ok(const Schedule& s) {
  const CatalogEntry* c = catalog_find(s.item);
  return c && s.profile < kMaxProfiles && s.every >= 0 && s.every <= kMaxMm &&
         s.months <= kMaxMonths && s.lead >= 0 && s.lead <= kMaxMm && s.lead_days <= 3660 &&
         s.resets && !(s.resets & ~c->actions);
}

bool settings_ok(const Settings& s) {
  return s.unit <= kKilometres && s.accent < kAccents && s.date_format <= kIsoDate && s.lead >= 0 &&
         s.lead <= kMaxMm && s.lead_days <= 3660;
}

void default_settings(Settings* s) {
  s->unit = kMiles;
  s->accent = 0;
  s->date_format = kMonthFirst;
  s->reminders = true;
  s->lead = 500 * kMmPerMile;
  s->lead_days = 30;
  s->setup_done = false;
}

Book::Book() : events_(NULL), state_(NULL), count_(0) {
  memset(&config, 0, sizeof(config));
}
Book::~Book() {
  free(events_);
  free(state_);
}

bool Book::init() {
  if (!events_) events_ = static_cast<Event*>(malloc(sizeof(Event) * kMaxEvents));
  if (!state_) state_ = static_cast<State*>(malloc(sizeof(State) * kMaxEvents));
  clear();
  return events_ && state_;
}

void Book::clear() {
  memset(&config, 0, sizeof(config));
  config.next_event = config.next_txn = config.next_part = 1;
  config.profiles[0].used = true;
  for (unsigned i = 0; i < kMaxProfiles; ++i) config.profiles[i].odo_source = kFromOwner;
  default_settings(&config.settings);
  count_ = 0;
}

void Book::swap(Book& other) {
  std::swap(config, other.config);
  std::swap(events_, other.events_);
  std::swap(state_, other.state_);
  std::swap(count_, other.count_);
}

int Book::find_index(uint32_t id) const {
  uint32_t low = 0, high = count_;
  while (low < high) {
    const uint32_t mid = low + (high - low) / 2;
    if (events_[mid].id < id)
      low = mid + 1;
    else
      high = mid;
  }
  return low < count_ && events_[low].id == id ? static_cast<int>(low) : -1;
}

const Event* Book::find_event(uint32_t id) const {
  const int i = find_index(id);
  return i < 0 ? NULL : &events_[i];
}

const Event* Book::replaced_by(uint32_t index) const {
  return state_[index].replaced_by ? &events_[state_[index].replaced_by - 1] : NULL;
}

bool Book::replaced(uint32_t index, uint8_t* how) const {
  const Event* by = replaced_by(index);
  if (by && how) *how = by->link_kind;
  return by != NULL;
}

const Part* Book::part(uint32_t id) const {
  for (uint32_t i = 0; i < config.part_count; ++i)
    if (config.parts[i].id == id) return &config.parts[i];
  return NULL;
}
Part* Book::part(uint32_t id) {
  return const_cast<Part*>(static_cast<const Book*>(this)->part(id));
}

const Schedule* Book::schedule(uint8_t profile, uint16_t item) const {
  for (uint32_t i = 0; i < config.schedule_count; ++i)
    if (config.schedules[i].profile == profile && config.schedules[i].item == item)
      return &config.schedules[i];
  return NULL;
}
Schedule* Book::schedule(uint8_t profile, uint16_t item) {
  return const_cast<Schedule*>(static_cast<const Book*>(this)->schedule(profile, item));
}

Schedule* Book::track(uint8_t profile, uint16_t item) {
  Schedule* s = schedule(profile, item);
  if (s) {
    s->tracked = true;
    return s;
  }
  const CatalogEntry* c = catalog_find(item);
  if (!c || config.schedule_count >= kMaxSchedules) return NULL;
  s = &config.schedules[config.schedule_count++];
  memset(s, 0, sizeof(*s));
  s->item = item;
  s->profile = profile;
  s->tracked = true;
  s->resets = c->resets;
  return s;
}

/* What an event may point at: the current version of the same record. */
bool Book::link_ok(const Event& e) const {
  if (e.link_kind == kNoLink) return e.link == 0;
  if (e.link_kind != kCorrects && e.link_kind != kVoids) return false;
  const int at = find_index(e.link);
  if (at < 0 || !state_[at].current) return false;
  const Event& old = events_[at];
  if (old.profile != e.profile || old.kind != e.kind || old.item != e.item) return false;
  // A part's fitting stays a fitting; a void repeats what it voids.
  return e.link_kind == kCorrects && e.kind == kServiceEvent ? true : old.action == e.action;
}

bool Book::event_ok(const Event& e) const {
  if (e.profile >= kMaxProfiles || !config.profiles[e.profile].used ||
      (e.source != kFromOwner && e.source != kFromCar) || !reading_ok(e.odo) || !date_ok(e.date) ||
      !link_ok(e))
    return false;
  if (e.kind == kServiceEvent) {
    const CatalogEntry* c = e.item <= 0xffff ? catalog_find(static_cast<uint16_t>(e.item)) : NULL;
    return c && e.action < kActions && (c->actions & (1u << e.action));
  }
  if (e.kind != kPartEvent) return false;
  const Part* p = part(e.item);
  if (!p || p->profile != e.profile) return false;
  if (e.action != kInstalled && e.action != kRemoved && e.action != kInspected &&
      e.action != kServiced)
    return false;
  if (e.link_kind == kVoids) return may_void(static_cast<uint32_t>(find_index(e.link)));
  if (e.link_kind == kCorrects) return true;
  const int move = last_move(e.item);
  const bool fitted = move >= 0 && events_[move].action == kInstalled;
  return e.action == kInstalled ? !fitted : fitted;
}

void Book::push(const Event& e) {
  State& s = state_[count_];
  s.root = count_;
  s.replaced_by = 0;
  s.current = e.link_kind != kVoids;
  events_[count_] = e;
  if (e.link_kind != kNoLink) {
    State& old = state_[find_index(e.link)];
    old.current = false;
    old.replaced_by = count_ + 1;
    s.root = old.root;
  }
  ++count_;
}

bool Book::append_stored(const Event& e) {
  if (count_ >= kMaxEvents || e.id == 0 || e.id >= config.next_event || e.txn == 0 ||
      e.txn >= config.next_txn)
    return false;
  if (count_ && (e.id <= events_[count_ - 1].id || e.txn < events_[count_ - 1].txn)) return false;
  if (!event_ok(e)) return false;
  push(e);
  return true;
}

bool Book::consistent() const {
  if (config.here != kNoCar && (config.here >= kMaxProfiles || !config.profiles[config.here].used))
    return false;
  if (config.active >= kMaxProfiles || !config.profiles[config.active].used ||
      !settings_ok(config.settings) || config.schedule_count > kMaxSchedules ||
      config.part_count > kMaxParts || !config.next_event || !config.next_txn || !config.next_part)
    return false;
  for (unsigned i = 0; i < kMaxProfiles; ++i)
    if (!reading_ok(config.profiles[i].odo) || !date_ok(config.profiles[i].odo_date) ||
        (config.profiles[i].odo_source != kFromOwner && config.profiles[i].odo_source != kFromCar))
      return false;
  for (uint32_t i = 0; i < config.schedule_count; ++i) {
    const Schedule& s = config.schedules[i];
    if (!schedule_ok(s) || !config.profiles[s.profile].used || schedule(s.profile, s.item) != &s)
      return false;
  }
  for (uint32_t i = 0; i < config.part_count; ++i) {
    const Part& p = config.parts[i];
    if (!p.id || p.id >= config.next_part || p.profile >= kMaxProfiles ||
        !config.profiles[p.profile].used || !part_preset_find(p.preset) ||
        p.origin > kAftermarket || p.position > kRear || (i && p.id <= config.parts[i - 1].id))
      return false;
  }
  return true;
}

Txn Book::begin() const {
  Txn t;
  memset(&t, 0, sizeof(t));
  t.id = config.next_txn;
  t.profile = config.active;
  return t;
}

Applied Book::apply(const Txn& txn) {
  if (txn.id < config.next_txn) return kAlreadyApplied;
  if (txn.id != config.next_txn || !txn.count || txn.count > kMaxTxnEvents) return kRefused;
  if (count_ + txn.count > kMaxEvents || (txn.has_part && config.part_count >= kMaxParts))
    return kBookFull;
  Config* before = static_cast<Config*>(malloc(sizeof(Config)));
  if (!before) return kRefused;
  *before = config;
  const uint32_t count = count_;
  Applied out = kApplied;
  uint32_t new_part = 0;
  if (txn.has_part) {
    Part p = txn.part;
    p.id = new_part = config.next_part++;
    p.profile = txn.profile;
    if (!part_preset_find(p.preset) || p.origin > kAftermarket || p.position > kRear)
      out = kRefused;
    else
      config.parts[config.part_count++] = p;
  }
  for (unsigned i = 0; i < txn.count && out == kApplied; ++i) {
    const Txn::Item& item = txn.items[i];
    Event e;
    memset(&e, 0, sizeof(e));
    e.id = config.next_event;
    e.txn = txn.id;
    e.item = item.new_part ? new_part : item.item;
    e.link = item.link;
    e.link_kind = item.link_kind;
    e.kind = item.kind;
    e.action = item.action;
    e.profile = txn.profile;
    e.source = item.source ? item.source : static_cast<uint8_t>(kFromOwner);
    e.odo = item.odo.known ? item.odo : Reading::none();
    e.date = item.date.known ? item.date : Date::none();
    if (!event_ok(e)) {
      out = kRefused;
      break;
    }
    if (e.kind == kServiceEvent && e.link_kind == kNoLink &&
        !track(e.profile, static_cast<uint16_t>(e.item))) {
      out = kBookFull;
      break;
    }
    push(e);
    ++config.next_event;
  }
  if (out == kApplied)
    ++config.next_txn;
  else
    roll_back(*before, count);
  free(before);
  return out;
}

void Book::roll_back(const Config& before, uint32_t count) {
  while (count_ > count) {
    const Event& e = events_[--count_];
    if (e.link_kind == kNoLink) continue;
    State& old = state_[find_index(e.link)];
    old.current = true;
    old.replaced_by = 0;
  }
  config = before;
}

/* Whether record `a` is a later job than `b`: by date when both have one that
 * differs, else by mileage, else by the order they were first written. */
bool Book::later(uint32_t a, uint32_t b) const {
  const Event &x = events_[a], &y = events_[b];
  if (x.date.known && y.date.known && x.date.day != y.date.day) return x.date.day > y.date.day;
  if (x.odo.known && y.odo.known && x.odo.mm != y.odo.mm) return x.odo.mm > y.odo.mm;
  return state_[a].root > state_[b].root;
}

const Event* Book::last_service(uint8_t profile, uint16_t item, uint8_t actions) const {
  int best = -1;
  for (uint32_t i = 0; i < count_; ++i) {
    const Event& e = events_[i];
    if (!state_[i].current || e.kind != kServiceEvent || e.profile != profile || e.item != item ||
        !(actions & (1u << e.action)))
      continue;
    if (best < 0 || later(i, static_cast<uint32_t>(best))) best = static_cast<int>(i);
  }
  return best < 0 ? NULL : &events_[best];
}

DueInfo Book::due(const Schedule& s, Date today) const {
  DueInfo d;
  memset(&d, 0, sizeof(d));
  d.last = last_service(s.profile, s.item, 0xff);
  d.base = last_service(s.profile, s.item, s.resets);
  if (!s.every && !s.months) {
    d.status = kTrackOnly;
    return d;
  }
  const Settings& set = config.settings;
  const Mm lead = !set.reminders ? 0 : s.own_lead ? s.lead : set.lead;
  const int32_t lead_days = !set.reminders ? 0 : s.own_lead ? s.lead_days : set.lead_days;
  Status worst = kNotDue;
  unsigned unknown = 0;
  if (s.every) {
    const Reading now = config.profiles[s.profile].odo;
    if (d.base && d.base->odo.known) {
      d.has_due_at = true;
      d.due_at = d.base->odo.mm + s.every;
    }
    // A mileage below the job's own says one of the two is wrong.
    if (d.has_due_at && now.known && now.mm >= d.base->odo.mm) {
      d.has_distance = true;
      d.left = d.due_at - now.mm;
      const Status st = d.left < 0       ? kOverdue
                        : d.left == 0    ? kDueNow
                        : d.left <= lead ? kSoon
                                         : kNotDue;
      if (st < worst) worst = st;
    } else {
      ++unknown;
    }
  }
  if (s.months) {
    if (d.base && d.base->date.known) {
      d.has_due_day = true;
      d.due_day = add_months(d.base->date.day, s.months);
    }
    if (d.has_due_day && today.known && today.day >= d.base->date.day) {
      d.has_days = true;
      d.days_left = d.due_day - today.day;
      const Status st = d.days_left < 0            ? kOverdue
                        : d.days_left == 0         ? kDueNow
                        : d.days_left <= lead_days ? kSoon
                                                   : kNotDue;
      if (st < worst) worst = st;
    } else {
      ++unknown;
    }
  }
  d.partial = unknown != 0;
  // "Not due" is only said when every threshold could be checked.
  d.status = unknown && worst == kNotDue ? kUnknown : worst;
  return d;
}

int Book::last_move(uint32_t part) const {
  int best = -1;
  for (uint32_t i = 0; i < count_; ++i) {
    const Event& e = events_[i];
    if (state_[i].current && e.kind == kPartEvent && e.item == part &&
        (e.action == kInstalled || e.action == kRemoved) &&
        (best < 0 || state_[i].root > state_[best].root))
      best = static_cast<int>(i);
  }
  return best;
}

void Book::fitted(bool* out) const {
  /* The newest move of each part decides. The parts are in the order of their
   * ids, so one pass over the history does. */
  uint32_t newest[kMaxParts];
  for (uint32_t i = 0; i < config.part_count; ++i) out[i] = false, newest[i] = 0;
  for (uint32_t i = 0; i < count_; ++i) {
    const Event& e = events_[i];
    if (!state_[i].current || e.kind != kPartEvent ||
        (e.action != kInstalled && e.action != kRemoved))
      continue;
    uint32_t low = 0, high = config.part_count;
    while (low < high) {
      const uint32_t mid = low + (high - low) / 2;
      if (config.parts[mid].id < e.item)
        low = mid + 1;
      else
        high = mid;
    }
    if (low == config.part_count || config.parts[low].id != e.item ||
        state_[i].root + 1 < newest[low])
      continue;
    newest[low] = state_[i].root + 1;
    out[low] = e.action == kInstalled;
  }
}

bool Book::may_void(uint32_t index) const {
  if (index >= count_ || !state_[index].current) return false;
  const Event& e = events_[index];
  if (e.kind != kPartEvent || (e.action != kInstalled && e.action != kRemoved)) return true;
  // Fittings and removals alternate: only the newest can be taken back.
  return last_move(e.item) == static_cast<int>(index);
}

Usage Book::usage(const Part& p) const {
  Usage u;
  memset(&u, 0, sizeof(u));
  u.complete = true;
  /* Fittings and removals alternate in the order they were first written, but
   * a correction sits later in the book: take them by that order. */
  uint32_t after = 0;
  bool started = false;
  Reading from = Reading::none();
  for (;;) {
    int next = -1;
    for (uint32_t i = 0; i < count_; ++i) {
      const Event& e = events_[i];
      if (!state_[i].current || e.kind != kPartEvent || e.item != p.id ||
          (e.action != kInstalled && e.action != kRemoved) || (started && state_[i].root <= after))
        continue;
      if (next < 0 || state_[i].root < state_[next].root) next = static_cast<int>(i);
    }
    if (next < 0) break;
    started = true;
    after = state_[next].root;
    const Event& e = events_[next];
    if (e.action == kInstalled) {
      u.ever = u.fitted = true;
      ++u.fittings;
      u.since = e.date;
      u.since_odo = from = e.odo;
      u.removed = Date::none();
    } else {
      u.fitted = false;
      u.removed = e.date;
      if (from.known && e.odo.known && e.odo.mm >= from.mm) {
        u.distance += e.odo.mm - from.mm;
        u.any_distance = true;
      } else {
        u.complete = false;
      }
    }
  }
  if (u.fitted) {
    const Reading now = config.profiles[p.profile].odo;
    if (from.known && now.known && now.mm >= from.mm) {
      u.distance += now.mm - from.mm;
      u.any_distance = true;
    } else {
      u.complete = false;
    }
  }
  return u;
}

bool Book::confirm_odometer(Mm mm, Date date) {
  const Reading r = Reading::at(mm);
  if (!reading_ok(r) || !date_ok(date)) return false;
  Profile& p = config.profiles[config.active];
  p.odo = r;
  p.odo_date = date;
  p.odo_source = kFromOwner;
  return true;
}

bool Book::car_odometer(Mm mm, Date today) {
  Reading r = Reading::at(mm);
  if (config.here == kNoCar || !config.checked || !reading_ok(r)) return false;
  Profile& p = config.profiles[config.here];
  // The same kilometre typed in miles is a little further on: that stays.
  if (p.odo.known && p.odo.mm > mm && p.odo.mm - mm <= kSameMm) r = p.odo;
  if (p.odo.known && p.odo.mm == r.mm && p.odo_source == kFromCar &&
      p.odo_date.known == today.known && p.odo_date.day == today.day)
    return false;
  p.odo = r;
  p.odo_date = today;
  p.odo_source = kFromCar;
  return true;
}

}  // namespace garage
