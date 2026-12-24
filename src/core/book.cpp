// SPDX-License-Identifier: MPL-2.0
#include "core/book.hpp"

#include <algorithm>
#include <stdlib.h>
#include <string.h>
#include <utility>

namespace garage {

/* What the car's odometer may do between two looks: a mileage typed by hand
 * may be this much too high, a day has at most this distance in it, and
 * beyond a leap of this size the owner is asked in any case. */
static const Mm kTypedOffMm = 1000 * kMmPerKm;
static const Mm kMostADayMm = 2500 * kMmPerKm;
static const Mm kLeapMm = 50000 * kMmPerKm;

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

Book::Book() : events_(NULL), state_(NULL), order_(NULL), count_(0), swap_count_(0) {
  memset(&config, 0, sizeof(config));
}
Book::~Book() {
  free(events_);
  free(state_);
  free(order_);
}

bool Book::init() {
  if (!events_) events_ = static_cast<Event*>(malloc(sizeof(Event) * kMaxEvents));
  if (!state_) state_ = static_cast<State*>(malloc(sizeof(State) * kMaxEvents));
  if (!order_) order_ = static_cast<uint32_t*>(malloc(sizeof(uint32_t) * kMaxEvents));
  clear();
  return events_ && state_ && order_;
}

void Book::clear() {
  memset(&config, 0, sizeof(config));
  config.next_event = config.next_txn = config.next_part = 1;
  config.profiles[0].used = true;
  for (unsigned i = 0; i < kMaxProfiles; ++i) {
    config.profiles[i].odo_source = config.profiles[i].own_source = kFromOwner;
    config.profiles[i].own_from = config.profiles[i].car_from = 1;
  }
  default_settings(&config.settings);
  count_ = 0;
  swap_count_ = 0;
}

void Book::swap(Book& other) {
  std::swap(config, other.config);
  std::swap(events_, other.events_);
  std::swap(state_, other.state_);
  std::swap(order_, other.order_);
  std::swap(count_, other.count_);
  std::swap(swaps_, other.swaps_);
  std::swap(swap_count_, other.swap_count_);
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
  if (e.kind == kOdometerEvent)  // only voided, never corrected
    return !e.item && e.action == kReplaced && e.odo.known && e.link_kind != kCorrects &&
           (e.link_kind == kVoids || swap_count_ < kMaxSwaps);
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
  if (e.kind == kOdometerEvent && e.link_kind == kNoLink) swaps_[swap_count_++] = count_;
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
  for (unsigned i = 0; i < kMaxProfiles; ++i) {
    const Profile& p = config.profiles[i];
    if (!reading_ok(p.own) || !date_ok(p.own_date) || !p.own_from ||
        p.own_from > config.next_event || !p.car_from || p.car_from > config.next_event ||
        (p.own_source != kFromOwner && p.own_source != kFromCar))
      return false;
  }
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
  if (out == kApplied) {
    ++config.next_txn;
    work_out_odometer(txn.profile);
  } else {
    roll_back(*before, count);
  }
  free(before);
  return out;
}

void Book::roll_back(const Config& before, uint32_t count) {
  while (count_ > count) {
    const Event& e = events_[--count_];
    if (e.link_kind == kNoLink) {
      if (e.kind == kOdometerEvent) --swap_count_;
      continue;
    }
    State& old = state_[find_index(e.link)];
    old.current = true;
    old.replaced_by = 0;
  }
  config = before;
}

/* How many replacements of the odometer lie before a record of `date` that was
 * first written at `root`: by the dates, and in the order of writing where they
 * do not tell. `start`: the first mileage of the last of them. */
unsigned Book::count_swaps(uint8_t profile, Date date, uint32_t root, Reading* start) const {
  unsigned n = 0;
  int last = -1;
  for (unsigned i = 0; i < swap_count_; ++i) {
    const uint32_t at = swaps_[i];
    const Event& e = events_[at];
    if (e.profile != profile || !state_[at].current) continue;
    const bool dated = date.known && e.date.known && e.date.day != date.day;
    if (dated ? e.date.day > date.day : at >= root) continue;
    ++n;
    if (last < 0 || !e.date.known || !events_[last].date.known ||
        e.date.day >= events_[last].date.day)
      last = static_cast<int>(at);
  }
  if (start) *start = last < 0 ? Reading::none() : events_[last].odo;
  return n;
}
unsigned Book::odometer_at(uint32_t index) const {
  const Event& e = events_[index];
  return swap_count_ ? count_swaps(e.profile, e.date, state_[index].root, NULL) : 0;
}
unsigned Book::odometer_at(uint8_t profile, Date date) const {
  return count_swaps(profile, date, count_, NULL);
}
unsigned Book::odometer_now(uint8_t profile) const {
  return count_swaps(profile, Date::none(), count_, NULL);
}

Reading Book::usable(uint32_t index) const {
  const Event& e = events_[index];
  return e.source == kFromCar &&
                 events_[state_[index].root].id < config.profiles[e.profile].car_from
             ? Reading::none()
             : e.odo;
}

bool Book::has_mileages() const {
  for (uint32_t i = 0; i < count_; ++i)
    if (state_[i].current && events_[i].profile == config.active && events_[i].odo.known)
      return true;
  return false;
}

bool Book::driven_since(uint32_t index, Mm* out) const {
  const Event& e = events_[index];
  const Reading then = usable(index), now = config.profiles[e.profile].odo;
  if (!then.known || !now.known || now.mm + kSameMm < then.mm ||
      odometer_at(index) != odometer_now(e.profile))
    return false;
  *out = std::max<Mm>(now.mm - then.mm, 0);
  return true;
}

bool Latest::further(int a, int b) const {
  const unsigned x = book_.odometer_at(static_cast<uint32_t>(a)),
                 y = book_.odometer_at(static_cast<uint32_t>(b));
  return x != y ? x > y : book_.events_[a].odo.mm > book_.events_[b].odo.mm;
}

void Latest::add(uint32_t index) {
  const Event& e = book_.events_[index];
  const uint32_t root = book_.state_[index].root;
  const int i = static_cast<int>(index);
  if (e.date.known) {
    if (e.odo.known && (most_ < 0 || further(i, most_))) most_ = i;
    if (dated_ < 0) {
      dated_ = i;
      return;
    }
    const Event& d = book_.events_[dated_];
    if (e.date.day != d.date.day) {
      if (e.date.day < d.date.day) return;
      blank_ = false;
      dated_ = i;
      return;
    }
    const bool newer = root > book_.state_[dated_].root;
    if (e.odo.known != d.odo.known) blank_ = true;
    if (e.odo.known != d.odo.known ? e.odo.known
        : !e.odo.known             ? newer
        : further(i, dated_)       ? true
                                   : !further(dated_, i) && newer)
      dated_ = i;
  } else if (e.odo.known) {
    if (driven_ < 0 || further(i, driven_) ||
        (!further(driven_, i) && root > book_.state_[driven_].root))
      driven_ = i;
  } else if (bare_ < 0 || root > book_.state_[bare_].root) {
    bare_ = i;
  }
}

int Latest::get(unsigned* doubt) const {
  int best = dated_;
  *doubt = 0;
  if (driven_ >= 0 && (most_ < 0 || further(driven_, most_))) {
    if (dated_ < 0 || book_.events_[dated_].odo.known)
      best = driven_;
    else  // nothing to compare the two by
      *doubt = kOrderDoubt;
  }
  if (best >= 0 && best == dated_ && blank_) *doubt |= kSameDayDoubt;
  if (bare_ >= 0) {
    if (best < 0)
      best = bare_;
    else if (book_.state_[bare_].root > book_.state_[best].root)
      *doubt |= kOrderDoubt;
  }
  return best;
}

const Event* Book::last_service(uint8_t profile, uint16_t item, uint8_t actions,
                                unsigned* doubt) const {
  Latest latest(*this);
  for (uint32_t i = 0; i < count_; ++i) {
    const Event& e = events_[i];
    if (state_[i].current && e.kind == kServiceEvent && e.profile == profile && e.item == item &&
        (actions & (1u << e.action)))
      latest.add(i);
  }
  unsigned found;
  const int best = latest.get(&found);
  if (doubt) *doubt = found;
  return best < 0 ? NULL : &events_[best];
}

DueInfo Book::due(const Schedule& s, Date today) const {
  DueInfo d;
  memset(&d, 0, sizeof(d));
  unsigned last_doubt, doubt;
  d.last = last_service(s.profile, s.item, 0xff, &last_doubt);
  d.base = last_service(s.profile, s.item, s.resets, &doubt);
  d.last_unsure = last_doubt != 0;
  if (!s.every && !s.months) {
    d.status = kTrackOnly;
    return d;
  }
  const Settings& set = config.settings;
  const Mm lead = !set.reminders ? 0 : s.own_lead ? s.lead : set.lead;
  const int32_t lead_days = !set.reminders ? 0 : s.own_lead ? s.lead_days : set.lead_days;
  const bool order = (doubt & kOrderDoubt) != 0, same_day = (doubt & kSameDayDoubt) != 0;
  d.unsure = order || (same_day && s.every);
  /* A later job than the one counted from would only put it off: what is not due
   * then stays so, but nothing else can be said. One of the same day puts the
   * distance off by a day's driving at most. */
  Status worst = kNotDue;
  unsigned unknown = 0;
  if (s.every) {
    const Reading now = config.profiles[s.profile].odo;
    if (d.base && d.base->odo.known) {
      const uint32_t at = index_of(*d.base);
      d.uncompared = !usable(at).known;
      d.replaced = odometer_at(at) != odometer_now(s.profile);
      d.has_due_at = !d.uncompared && !d.replaced;
      if (d.has_due_at) d.due_at = d.base->odo.mm + s.every;
    }
    // A mileage below the job's own says one of the two is wrong, unless they
    // are the same one, rounded.
    if (d.has_due_at && now.known && now.mm + kSameMm >= d.base->odo.mm) {
      d.has_distance = true;
      d.left = d.due_at - std::max(now.mm, d.base->odo.mm);
      const Status st = d.left < 0       ? kOverdue
                        : d.left == 0    ? kDueNow
                        : d.left <= lead ? kSoon
                                         : kNotDue;
      if (st != kNotDue && (order || (same_day && d.left >= -kMostADayMm)))
        d.has_distance = false, ++unknown;
      else if (st < worst)
        worst = st;
    } else {
      ++unknown;
    }
  }
  if (s.months) {
    if (d.base && d.base->date.known) {
      d.has_due_day = true;
      d.due_day = add_months(d.base->date.day, s.months);
    }
    // A day's slack, as in today.hpp: the clock may have been on UTC that evening.
    if (d.has_due_day && today.known && today.day + 1 >= d.base->date.day) {
      d.has_days = true;
      d.days_left = d.due_day - today.day;
      const Status st = d.days_left < 0            ? kOverdue
                        : d.days_left == 0         ? kDueNow
                        : d.days_left <= lead_days ? kSoon
                                                   : kNotDue;
      if (st != kNotDue && order)
        d.has_days = false, ++unknown;
      else if (st < worst)
        worst = st;
    } else {
      ++unknown;
    }
  }
  d.partial = unknown != 0;
  // "Not due" is only said when every threshold could be checked.
  d.status = worst == kNotDue && unknown ? kUnknown : worst;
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

const Event* Book::last_move_of(uint32_t part) const {
  const int i = last_move(part);
  return i < 0 ? NULL : &events_[i];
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
  /* Fittings and removals alternate in the order they were first written. A
   * correction sits later in the book: it goes to the place of its original. */
  uint32_t n = 0;
  for (uint32_t i = 0; i < count_; ++i) {
    const Event& e = events_[i];
    if (!state_[i].current || e.kind != kPartEvent || e.item != p.id ||
        (e.action != kInstalled && e.action != kRemoved))
      continue;
    uint32_t at = n++;
    for (; at && state_[order_[at - 1]].root > state_[i].root; --at) order_[at] = order_[at - 1];
    order_[at] = i;
  }
  /* The part was never on the car twice at a time: what lies below the highest
   * mileage so far is not counted again, and the record that says so is told.
   * Where the odometer was replaced in between, only what the new one has counted
   * since is known. */
  Reading from = Reading::none(), start;
  unsigned from_odometer = 0, odometer = 0;
  Mm highest = -1;
  Date day = Date::none();
  for (uint32_t k = 0; k < n; ++k) {
    const Event& e = events_[order_[k]];
    const Reading odo = usable(order_[k]);
    const unsigned era = count_swaps(e.profile, e.date, state_[order_[k]].root, &start);
    if (era > odometer) highest = -1, odometer = era;
    const bool back = era < odometer || (odo.known && odo.mm + kSameMm < highest) ||
                      (e.date.known && day.known && e.date.day < day.day);
    if (back) {
      u.complete = false;
      if (!u.clash) u.clash = e.id;
    }
    if (e.date.known && (!day.known || e.date.day > day.day)) day = e.date;
    if (e.action == kInstalled) {
      u.ever = u.fitted = true;
      ++u.fittings;
      u.since = e.date;
      u.since_odo = e.odo;
      from = era < odometer ? Reading::none() : odo;
      from_odometer = era;
      u.removed = Date::none();
      if (from.known) from.mm = std::max(from.mm, highest);
    } else {
      u.fitted = false;
      u.removed = e.date;
      if (from.known && odo.known && era == from_odometer) {
        u.distance += std::max<Mm>(odo.mm - from.mm, 0);
        u.any_distance = u.any_distance || !back || odo.mm > from.mm;
      } else if (odo.known && era > from_odometer && odo.mm >= start.mm) {
        u.distance += odo.mm - start.mm;
        u.any_distance = true;
        u.complete = false;
      } else {
        u.complete = false;
      }
    }
    if (odo.known && era == odometer) highest = std::max(highest, odo.mm);
  }
  if (u.fitted) {
    const Reading now = config.profiles[p.profile].odo;
    const unsigned era = count_swaps(p.profile, Date::none(), count_, &start);
    if (era == from_odometer && from.known && now.known && now.mm + kSameMm >= from.mm) {
      u.distance += std::max<Mm>(now.mm - from.mm, 0);
      u.any_distance = true;
    } else if (era > from_odometer && now.known && now.mm >= start.mm) {
      u.distance += now.mm - start.mm;
      u.any_distance = true;
      u.complete = false;
    } else {
      u.complete = false;
    }
  }
  return u;
}

bool Book::may_raise(uint32_t index) const {
  const Event& e = events_[index];
  return events_[state_[index].root].id >= config.profiles[e.profile].own_from &&
         usable(index).known == e.odo.known && odometer_at(index) == odometer_now(e.profile);
}

void Book::work_out_odometer(uint8_t profile) {
  Profile& p = config.profiles[profile];
  p.odo = p.own;
  p.odo_date = p.own_date;
  p.odo_source = p.own_source;
  for (uint32_t i = count_; i-- > 0 && events_[i].id >= p.own_from;) {
    const Event& e = events_[i];
    if (!state_[i].current || e.profile != profile || !e.odo.known ||
        (p.odo.known && e.odo.mm <= p.odo.mm) || !may_raise(i))
      continue;
    p.odo = e.odo;
    p.odo_date = e.date;
    p.odo_source = e.source;
  }
}

void Book::set_odometer(uint8_t profile, Reading odo, Date date, uint8_t source) {
  Profile& p = config.profiles[profile];
  p.own = odo;
  p.own_date = date;
  p.own_source = source;
  p.own_from = config.next_event;
  work_out_odometer(profile);
}

void Book::keep_odometer() {
  config.profiles[config.active].own_from = config.next_event;
  work_out_odometer(config.active);
}

bool Book::confirm_odometer(Mm mm, Date date) {
  const Reading r = Reading::at(mm);
  if (!reading_ok(r) || !date_ok(date)) return false;
  set_odometer(config.active, r, date, kFromOwner);
  return true;
}

bool Book::car_odometer_fits(Mm mm, Date today) const {
  if (config.here == kNoCar) return true;
  const Profile& p = config.profiles[config.here];
  if (!p.odo.known) return true;
  /* Typed by hand it can be a little too much; the car's own never falls. */
  if (mm < p.odo.mm) return p.odo.mm - mm <= (p.odo_source == kFromCar ? kSameMm : kTypedOffMm);
  Mm most = kLeapMm;
  if (p.odo_date.known && today.known && today.day >= p.odo_date.day)
    most = std::min(most, (today.day - p.odo_date.day + 1) * kMostADayMm);
  return mm - p.odo.mm <= most;
}

bool Book::car_odometer(Mm mm, Date today) {
  Reading r = Reading::at(mm);
  if (config.here == kNoCar || !config.checked || !reading_ok(r) || !car_odometer_fits(mm, today))
    return false;
  const Profile& p = config.profiles[config.here];
  // The same kilometre typed in miles is a little further on: that stays.
  if (p.odo.known && p.odo.mm > mm && p.odo.mm - mm <= kSameMm) r = p.odo;
  if (p.odo.known && p.odo.mm == r.mm && p.odo_source == kFromCar &&
      p.odo_date.known == today.known && p.odo_date.day == today.day)
    return false;
  set_odometer(config.here, r, today, kFromCar);
  return true;
}

bool Book::check_odometer(Mm mm, Date today) {
  if (config.here == kNoCar || !reading_ok(Reading::at(mm))) return false;
  config.checked = true;
  config.profiles[config.here].car_from = 1;  // what it gave before was right too
  if (!car_odometer(mm, today) && !car_odometer_fits(mm, today))
    set_odometer(config.here, Reading::at(mm), today, kFromCar);
  return true;
}

Applied Book::replace_odometer(Mm mm, Date date, uint8_t source) {
  Txn t = begin();
  t.count = 1;
  t.items[0].kind = kOdometerEvent;
  t.items[0].action = kReplaced;
  t.items[0].odo = Reading::at(mm);
  t.items[0].date = date;
  t.items[0].source = source;
  const Applied a = apply(t);
  if (a == kApplied) set_odometer(config.active, Reading::at(mm), date, source);
  return a;
}

}  // namespace garage
