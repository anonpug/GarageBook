// SPDX-License-Identifier: MPL-2.0
/* What each page shows. */
#include <algorithm>
#include <stdio.h>
#include <string.h>

#include "ui/format.hpp"
#include "ui/notebook_impl.hpp"

#ifndef GARAGE_VERSION
#define GARAGE_VERSION "dev"
#endif

namespace garage {

#define PUT(to, ...) snprintf(to, sizeof(to), __VA_ARGS__)

namespace {

uint8_t status_tone(Status s) {
  return s == kOverdue || s == kDueNow ? kBad : s == kSoon ? kWarn : s == kNotDue ? kGood : kMuted;
}

/* For the order inside one status only, never shown: a job's nearer limit in
 * days, taking 50 km for a day. */
int64_t nearness(const DueInfo& d) {
  int64_t n = INT64_MAX;
  if (d.has_distance) n = d.left / (50 * kMmPerKm);
  if (d.has_days) n = std::min<int64_t>(n, d.days_left);
  return n;
}

bool sooner(const DueRow& a, const DueRow& b) {
  if (a.due.status != b.due.status) return a.due.status < b.due.status;
  const int64_t x = nearness(a.due), y = nearness(b.due);
  return x != y ? x < y : a.schedule->item < b.schedule->item;
}

struct Later {
  const int32_t* key;
  bool operator()(uint16_t a, uint16_t b) const {
    return key[a] != key[b] ? key[a] > key[b] : a > b;
  }
};

const char* const kAccentNames[kAccents] = {"Orange", "Blue", "Green", "Lavender", "Rose"};
const char* const kFormatNames[] = {"MM/DD/YYYY", "DD.MM.YYYY", "YYYY-MM-DD"};
const char* const kOriginNames[] = {"Not set", "Stock", "Aftermarket"};
const char* const kPositionNames[] = {"Not set", "Front", "Rear"};
const int32_t kEverySteps[] = {1000,  3000,  5000,  7500,  10000, 15000,
                               20000, 30000, 50000, 60000, 100000};
const int32_t kMonthSteps[] = {3, 6, 12, 18, 24, 36, 48, 60};
const int32_t kLeadSteps[] = {250, 500, 1000, 2000};
const int32_t kLeadDaySteps[] = {7, 14, 30, 60, 90};

const char* months_text(unsigned months, char* out, size_t size) {
  if (!months)
    snprintf(out, size, "None");
  else
    snprintf(out, size, "%u month%s", months, months == 1 ? "" : "s");
  return out;
}

const char* item_name(uint32_t id) {
  const CatalogEntry* c = catalog_find(static_cast<uint16_t>(id));
  return c ? c->name : "Item";
}

const char* resets_text(uint8_t resets, char* out, size_t size) {
  size_t n = 0;
  out[0] = 0;
  for (unsigned a = 0; a < kActions && n < size; ++a)
    if (resets & (1u << a))
      n += static_cast<size_t>(snprintf(out + n, size - n, "%s%s", n ? ", " : "", action_name(a)));
  return out;
}

}  // namespace

// --- Worked out once for each state of the book ---

void Notebook::refresh_due() {
  if (due_revision_ == data_revision_) return;
  due_revision_ = data_revision_;
  due_count_ = 0;
  for (uint32_t i = 0; i < book_.config.schedule_count; ++i) {
    const Schedule& s = book_.config.schedules[i];
    if (s.profile != book_.config.active || !s.tracked) continue;
    due_[due_count_].schedule = &s;
    due_[due_count_++].due = book_.due(s, today_);
  }
  std::sort(due_, due_ + due_count_, sooner);
}

size_t Notebook::due_count() {
  refresh_due();
  return due_count_;
}

void Notebook::refresh_parts() {
  if (parts_revision_ == data_revision_) return;
  parts_revision_ = data_revision_;
  book_.fitted(fitted_);
}

void Notebook::refresh_history() {
  if (history_revision_ == data_revision_) return;
  history_revision_ = data_revision_;
  history_count_ = 0;
  // A record without a date keeps its place next to the one saved before it.
  int32_t carry = INT32_MIN;
  for (uint32_t i = 0; i < book_.event_count(); ++i) {
    const Event& e = book_.event(i);
    if (e.profile != book_.config.active) continue;
    if (e.date.known) carry = e.date.day;
    history_key_[i] = carry;
    if (e.link_kind == kVoids) continue;  // told on the record it voids
    if (history_item_) {
      const bool part = (history_item_ & kPartBit) != 0;
      if ((e.kind == kPartEvent) != part || e.item != (history_item_ & ~kPartBit)) continue;
    }
    if (history_kind_ == 1 && e.kind != kServiceEvent) continue;
    if (history_kind_ == 2 && e.kind != kPartEvent) continue;
    if (history_kind_ == 3 && book_.current(i)) continue;
    if (history_action_ && e.action != history_action_ - 1) continue;
    if (history_time_ == 3 && e.date.known) continue;
    if ((history_time_ == 1 || history_time_ == 2) &&
        (!e.date.known || !today_.known ||
         e.date.day < today_.day - (history_time_ == 1 ? 30 : 365)))
      continue;
    history_[history_count_++] = static_cast<uint16_t>(i);
  }
  const Later later = {history_key_};
  std::sort(history_, history_ + history_count_, later);
}

const char* Notebook::event_name(const Event& e, char* out, size_t size) const {
  const Part* p = e.kind == kPartEvent ? book_.part(e.item) : NULL;
  if (p) return fmt_part(*p, out, size);
  snprintf(out, size, "%s", e.kind == kPartEvent ? "Part" : item_name(e.item));
  return out;
}

const char* Notebook::date_text(const Date& d, char* out, size_t size) const {
  return fmt_date(d, book_.config.settings.date_format, out, size);
}

// --- The frame around every page ---

void Notebook::build() {
  View& v = view_;
  memset(&v, 0, sizeof(v));
  v.accent = book_.config.settings.accent;
  v.section = static_cast<int8_t>(depth_ > 1 ? section_of(stack_[1].page) : -1);
  v.tabs = tabs_;
  v.locked = motion_ != kStandingStill || !store_.writable();
  char where[48];
  if (motion_ == kMoving)
    PUT(where, "Car is moving");
  else if (!store_.writable())
    PUT(where, "Read only");
  else if (motion_ == kMotionUnknown)
    PUT(where, "No car speed: read only");
  else
    PUT(where, "Standing still");
  PUT(v.footer, "Car %u  |  %s", book_.config.active + 1u, where);
  PUT(v.keys, "%s",
      tabs_          ? "Turn: page  |  Press: open  |  BACK: dashboard"
      : on_section() ? "Turn to choose  |  Press  |  BACK: pages"
                     : "Turn to choose  |  Press  |  BACK");
  focus_command_ = kNoCommand;
  focus_arg_ = 0;

  if (top().page == kHome) {
    build_home();
  } else if (top().page == kPicker) {
    build_picker();
  } else {
    v.layout = kRowsLayout;
    Frame& f = top();
    for (int pass = 0; pass < 2; ++pass) {
      if (f.focus < f.first) f.first = f.focus;
      if (f.focus >= f.first + visible_) f.first = f.focus - visible_ + 1;
      Rows r(v, f, visible_);
      build_rows(r);
      const uint32_t most_first = r.n > visible_ ? r.n - visible_ : 0;
      if (r.n && (f.focus >= r.n || f.first > most_first)) {  // the list got shorter
        if (f.focus >= r.n) f.focus = r.n - 1;
        if (f.first > most_first) f.first = most_first;
        memset(v.rows, 0, sizeof(v.rows));
        continue;
      }
      v.row_total = r.n;
      v.row_first = f.first;
      v.row_count = std::min(r.n - f.first, static_cast<uint32_t>(visible_));
      v.focus = f.focus;
      if (!tabs_) {
        focus_command_ = r.command;
        focus_arg_ = r.arg;
        char* line = v.note[0] ? v.note2 : v.note;
        if (!line[0] && v.row_count)
          snprintf(line, sizeof(v.note), "%s", v.rows[f.focus - f.first].detail);
      }
      break;
    }
  }
  if (dialog_ != kNoDialog) {
    v.dialog.shown = true;
    PUT(v.dialog.title, "%s", dialog_title_);
    PUT(v.dialog.text, "%s", dialog_text_);
    v.dialog.button_count = dialog_buttons_;
    PUT(v.dialog.buttons[0], "%s", dialog_buttons_ == 1 ? "OK" : "Cancel");
    if (dialog_buttons_ > 1) PUT(v.dialog.buttons[1], "%s", dialog_yes_);
    v.dialog.focus = dialog_focus_;
  }
  if (pending_ != kNothing) {
    PUT(v.toast, "%s", pending_ == kReadBackup ? "Reading..." : "Saving...");
    v.toast_tone = kPlain;
  } else if (toast_[0]) {
    PUT(v.toast, "%s", toast_);
    v.toast_tone = toast_tone_;
  }
  built_ = true;
}

/* The nearer of a job's two limits, for the gauge: the number, its unit and
 * how much of the interval is left. */
static void gauge(const DueRow& row, Unit unit, View* v) {
  const DueInfo& d = row.due;
  const Schedule& s = *row.schedule;
  double miles = 2, days = 2;  // shares of the interval; 2: not known
  if (d.has_distance && s.every) miles = static_cast<double>(d.left) / static_cast<double>(s.every);
  if (d.has_days && s.months) days = d.days_left / (s.months * 30.4375);
  const bool by_distance = miles <= days;
  const double share = by_distance ? miles : days;
  if (share > 1.5) return;
  const bool over = share < 0;
  if (by_distance) {
    const Mm left = d.left < 0 ? -d.left : d.left;
    fmt_number(to_units_down(left, unit), v->home.big, sizeof(v->home.big));
    if (left && left < mm_per(unit)) PUT(v->home.big, "<1");
    PUT(v->home.unit, "%s %s", unit_name(unit), over ? "over" : "left");
  } else {
    const int n = d.days_left < 0 ? -d.days_left : d.days_left;
    PUT(v->home.big, "%d", n);
    PUT(v->home.unit, "day%s %s", n == 1 ? "" : "s", over ? "over" : "left");
  }
  const int ticks = static_cast<int>(share * kGaugeTicks + 0.5);
  v->home.ticks = ticks < 0 ? 0 : ticks > kGaugeTicks ? kGaugeTicks : ticks;
}

void Notebook::build_home() {
  View& v = view_;
  v.layout = kHomeLayout;
  PUT(v.title, "GarageBook");
  v.focus = top().focus;
  refresh_due();
  refresh_parts();
  const Settings& set = book_.config.settings;
  const Profile& car = book_.config.profiles[book_.config.active];

  // The next job is one that can be told: jobs with nothing recorded are counted.
  const DueRow* next = NULL;
  unsigned due = 0, soon = 0, unknown = 0;
  for (size_t i = 0; i < due_count_; ++i) {
    const Status s = due_[i].due.status;
    if (s <= kDueNow)
      ++due;
    else if (s == kSoon)
      ++soon;
    else if (s == kUnknown)
      ++unknown;
    if (!next && (s <= kSoon || s == kNotDue)) next = &due_[i];
  }
  if (next) {
    PUT(v.home.name, "%s", item_name(next->schedule->item));
    PUT(v.home.state, "%s", status_name(next->due.status));
    v.home.tone = status_tone(next->due.status);
    gauge(*next, unit(), &v);
    char at[72];
    fmt_threshold(next->due, set, at, sizeof(at));
    if (at[0]) PUT(v.status, "%s", at);
  } else {
    PUT(v.home.big, "--");
    PUT(v.home.state, "%s", due_count_ ? "Nothing to tell yet" : "Nothing tracked yet");
    PUT(v.home.name, "%s",
        !due_count_ ? "See Settings"
        : unknown   ? "Log the last jobs"
                    : "Set intervals");
    v.home.tone = kMuted;
  }
  fmt_reading(car.odo, unit(), v.home.odo, sizeof(v.home.odo));
  if (!car.odo.known) PUT(v.home.odo, "--");
  if (!car.odo.known)
    PUT(v.home.odo_line, "Not entered");
  else
    date_text(car.odo_date, v.home.odo_line, sizeof(v.home.odo_line));
  unsigned fitted = 0;
  for (uint32_t i = 0; i < book_.config.part_count; ++i)
    fitted += book_.config.parts[i].profile == book_.config.active && fitted_[i];
  const unsigned counts[4] = {due, soon, unknown, fitted};
  for (int i = 0; i < 4; ++i) PUT(v.home.counts[i], "%u", counts[i]);
  v.home.count_tones[0] = due ? kBad : kPlain;
  v.home.count_tones[1] = soon ? kWarn : kPlain;

  static const struct {
    const char* name;
    Command command;
    uint32_t arg;
  } kButtons[kHomeButtons] = {{"Log job", kGo, kLog},      {"Schedule", kGo, kSchedule},
                              {"Parts", kGo, kParts},      {"History", kGo, kHistory},
                              {"Mileage", kMileageNow, 0}, {"Settings", kGo, kSettings}};
  v.home.passive = motion_ == kMoving;
  for (unsigned i = 0; i < kHomeButtons; ++i) {
    PUT(v.home.buttons[i], "%s", kButtons[i].name);
    v.home.enabled[i] = !v.home.passive && (kButtons[i].command < kFirstEdit || !v.locked);
  }
#if defined(__QNXNTO__) && defined(__X86__)
  PUT(v.keys, "BACK: CLOSE");  // the original NBT keeps OPTION for iDrive
#else
  PUT(v.keys, "%s", v.home.passive ? "BACK: CLOSE" : "OPTION: SETTINGS");
#endif
  if (!v.home.passive) {
    focus_command_ = kButtons[v.focus].command;
    focus_arg_ = kButtons[v.focus].arg;
  }
}

void Notebook::build_picker() {
  View& v = view_;
  const Picker& p = picker_;
  v.layout = kPickerLayout;
  static const char* const kTitles[] = {
      "Mileage now",     "Mileage of the job", "Date of the job", "Distance interval",
      "Months interval", "Remind before",      "Remind before"};
  PUT(v.title, "%s", kTitles[p.use]);
  if (p.date) {
    PUT(v.picker.label, "The day the work was done");
  } else if (p.use == kPickOdoNow || p.use == kPickJobOdo) {
    const Reading& last = book_.config.profiles[book_.config.active].odo;
    char odo[32];
    if (last.known)
      PUT(v.picker.label, "Last confirmed: %s", fmt_reading(last, unit(), odo, sizeof(odo)));
    else
      PUT(v.picker.label, "Read it from the instrument cluster");
  } else {
    PUT(v.picker.label, "%s",
        p.use == kPickLead || p.use == kPickLeadDays ? "Shown as Soon from this much before"
                                                     : "From the owner's manual or your own plan");
  }
  if (p.date) {
    for (int i = 0; i < 3; ++i) {
      const int part = date_part(book_.config.settings.date_format, i);
      char* text = v.picker.segments[i].text;
      const size_t size = sizeof(v.picker.segments[i].text);
      if (part == 1)
        snprintf(text, size, "%s", month_short(p.day.month));
      else
        snprintf(text, size, "%d", part == 0 ? p.day.day : p.day.year);
      v.picker.segments[i].state = p.button < 0 && p.field == i ? 1 : 0;
    }
    v.picker.segment_count = 3;
  } else {
    // Digits up to the one being turned are always there, so it has a place.
    char digits[16];
    int n = p.button < 0 ? p.step + 1 : 1;
    for (int32_t x = p.value / 10, have = 1; x; x /= 10) n = std::max(n, static_cast<int>(++have));
    const int sure = snprintf(digits, sizeof(digits), "%d", static_cast<int>(p.value));
    n = std::max(n, sure);
    uint32_t k = 0;
    for (int i = 0; i < n; ++i) {
      const int place = n - 1 - i;
      const bool lead = place >= sure;
      v.picker.segments[k].text[0] = lead ? '0' : digits[sure - 1 - place];
      v.picker.segments[k].state = p.button < 0 && place == p.step ? 1 : lead ? 2 : 0;
      ++k;
      if (place && place % 3 == 0) {
        v.picker.segments[k].text[0] = ',';
        v.picker.segments[k].state = lead ? 2 : 0;
        ++k;
      }
    }
    v.picker.segment_count = k;
    PUT(v.picker.unit, "%s",
        p.use == kPickMonths     ? "months"
        : p.use == kPickLeadDays ? "days"
                                 : unit_name(unit()));
  }
  v.picker.button = p.button;
  v.picker.button_count = p.unsure ? 3 : 2;
  PUT(v.picker.buttons[0], "Confirm");
  PUT(v.picker.buttons[1], "Adjust");
  if (p.unsure) PUT(v.picker.buttons[2], "Not sure");
  PUT(v.keys, "%s",
      p.button >= 0 ? "Turn to choose  |  BACK cancels"
      : p.date      ? "Turn  |  Press: next part  |  BACK cancels"
                    : "Turn  |  Press: next digit  |  BACK cancels");
}

void Notebook::build_rows(Rows& r) {
  switch (top().page) {
    case kSetup:
      page_setup(r);
      break;
    case kRecovery:
      page_recovery(r);
      break;
    case kSchedule:
      page_schedule(r);
      break;
    case kItem:
      page_item(r);
      break;
    case kChoose:
      page_choose(r);
      break;
    case kLog:
      page_log(r);
      break;
    case kTick:
      page_tick(r);
      break;
    case kJob:
      page_job(r);
      break;
    case kReview:
      page_review(r);
      break;
    case kParts:
      page_parts(r);
      break;
    case kPart:
      page_part(r);
      break;
    case kPartGroupsPage:
      page_part_groups(r);
      break;
    case kPartPresets:
      page_part_presets(r);
      break;
    case kHistory:
      page_history(r);
      break;
    case kRecord:
      page_record(r);
      break;
    case kSettings:
      page_settings(r);
      break;
    case kItems:
      page_items(r);
      break;
    case kCars:
      page_cars(r);
      break;
    case kBackup:
      page_backup(r);
      break;
    case kHelp:
      page_help(r);
      break;
    default:
      break;
  }
}

// --- First run and repair ---

void Notebook::page_setup(Rows& r) {
  View& v = view_;
  const Settings& set = book_.config.settings;
  const Profile& car = book_.config.profiles[book_.config.active];
  unsigned tracked = 0;
  for (uint32_t i = 0; i < book_.config.schedule_count; ++i)
    tracked += book_.config.schedules[i].profile == book_.config.active &&
               book_.config.schedules[i].tracked;
  PUT(v.title, "Welcome to GarageBook");
  PUT(v.note, "Your own service notebook. It knows only what you enter,");
  PUT(v.note2, "and it recommends no intervals.");
  PUT(r.add(kCycleUnit, 0, "Units").value, "%s", set.unit == kMiles ? "Miles" : "Kilometres");
  PUT(r.add(kCycleDateFormat, 0, "Date format").value, "%s", kFormatNames[set.date_format]);
  fmt_reading(car.odo, unit(), r.add(kMileageNow, 0, "Mileage now").value, sizeof(ViewRow().value));
  PUT(r.add(kGoItems, 0, "Items to track").value, "%u chosen", tracked);
  r.add(kFinishSetup, 0, "Done").action = true;
}

void Notebook::page_recovery(Rows& r) {
  View& v = view_;
  PUT(v.title, "Your book needs attention");
  if (loaded_ == kUsePrevious) {
    PUT(v.note, "The book is damaged. The copy from the save before it is");
    PUT(v.note2, "fine, and is shown read only until you choose.");
  } else if (loaded_ == kDamaged) {
    PUT(v.note, "The book and the copy before it are damaged.");
    PUT(v.note2, "Nothing has been deleted.");
  } else if (loaded_ == kWrittenByNewer) {
    PUT(v.note, "A newer GarageBook wrote this book. It is left as it is.");
    PUT(v.note2, "Update the app to open it.");
  } else {
    PUT(v.note, "The book cannot be read right now. It is left as it is.");
  }
  if (loaded_ == kUsePrevious) {
    ViewRow& row = r.add(kUsePreviousCopy, 0, "Use the copy");
    PUT(row.value, "%u records", static_cast<unsigned>(book_.event_count()));
  }
  if (loaded_ == kUsePrevious || loaded_ == kDamaged) {
    PUT(r.add(kUseBackupInstead, 0, "Use your backup").value, "Made in Settings");
    PUT(r.add(kStartNew, 0, "Start a new book").value, "Damaged file kept");
  }
  r.add(kReload, 0, "Try to read it again");
}

// --- Schedule ---

void Notebook::page_schedule(Rows& r) {
  View& v = view_;
  static const char* const kNames[] = {"All", "Due and soon", "Favorites", "Unknown",
                                       "Not tracked"};
  PUT(v.title, "Schedule");
  const Settings& set = book_.config.settings;
  PUT(r.add(kCycleSchedule, 0, "Show").value, "%s", kNames[schedule_filter_]);
  const uint32_t before = r.n;
  if (schedule_filter_ == 4) {
    for (uint32_t i = 0; i < book_.config.schedule_count; ++i) {
      const Schedule& s = book_.config.schedules[i];
      if (s.profile == book_.config.active && !s.tracked)
        PUT(r.add(kGoItem, s.item, item_name(s.item)).value, "History kept");
    }
  } else {
    refresh_due();
    for (size_t i = 0; i < due_count_; ++i) {
      const Schedule& s = *due_[i].schedule;
      const DueInfo& d = due_[i].due;
      if ((schedule_filter_ == 1 && d.status > kSoon) || (schedule_filter_ == 2 && !s.favorite) ||
          (schedule_filter_ == 3 && d.status != kUnknown))
        continue;
      if (!r.wanted()) {
        r.skip();
        continue;
      }
      ViewRow& row = r.add(kGoItem, s.item, item_name(s.item));
      if (d.status == kSoon)
        fmt_state(d, set, row.value, sizeof(row.value));
      else
        fmt_due(d, set, row.value, sizeof(row.value));
      fmt_threshold(d, set, row.detail, sizeof(row.detail));
      row.tone = status_tone(d.status);
    }
  }
  if (r.n == before) {
    if (!due_count_ && !schedule_filter_)
      r.add(kGoItems, 0, "Choose items to track");
    else
      r.add(kNoCommand, 0, "Nothing here");
  }
}

void Notebook::page_item(Rows& r) {
  View& v = view_;
  const uint32_t id = top().arg;
  const Settings& set = book_.config.settings;
  const Schedule* s = book_.schedule(book_.config.active, static_cast<uint16_t>(id));
  PUT(v.title, "%s", item_name(id));
  if (!s || !s->tracked) {
    PUT(v.note, "Not tracked. Its history is kept.");
    r.add(kToggleItem, id, "Track it");
    r.add(kHistoryOfItem, id, "History");
    return;
  }
  const DueInfo d = book_.due(*s, today_);
  char a[96], b[32], c[24];
  fmt_threshold(d, set, a, sizeof(a));
  fmt_state(d, set, v.note, sizeof(v.note));
  PUT(v.note2, "%s", a);
  v.note_tone = status_tone(d.status);
  r.add(kLogItem, id, "Log this job").action = true;
  {
    ViewRow& row = r.add(d.last ? kGoRecord : kNoCommand, d.last ? d.last->id : 0, "Last job");
    if (d.last) {
      PUT(row.value, "%s, %s", date_text(d.last->date, c, sizeof(c)),
          fmt_reading(d.last->odo, unit(), b, sizeof(b)));
    } else {
      PUT(row.value, "None recorded");
    }
  }
  if (s->every)
    PUT(r.add(kChooseEvery, 0, "Every distance").value, "%s",
        fmt_reading(Reading::at(s->every), unit(), b, sizeof(b)));
  else
    PUT(r.add(kChooseEvery, 0, "Every distance").value, "None");
  PUT(r.add(kChooseMonths, 0, "Every months").value, "%s", months_text(s->months, b, sizeof(b)));
  PUT(r.add(kCycleResets, 0, "Restarts when").value, "%s", resets_text(s->resets, a, sizeof(a)));
  PUT(r.add(kToggleFavorite, 0, "Favorite").value, "%s", s->favorite ? "Yes" : "No");
  PUT(r.add(kToggleOwnLead, 0, "Reminder").value, "%s", s->own_lead ? "Its own" : "As in Settings");
  if (s->own_lead) {
    PUT(r.add(kChooseLead, 0, "Remind before, distance").value, "%s",
        fmt_reading(Reading::at(s->lead), unit(), b, sizeof(b)));
    PUT(r.add(kChooseLeadDays, 0, "Remind before, days").value, "%u days", s->lead_days);
  }
  r.add(kHistoryOfItem, id, "History");
  r.add(kStopTracking, id, "Stop tracking");
}

void Notebook::page_choose(Rows& r) {
  View& v = view_;
  const uint32_t what = top().arg;
  const Settings& set = book_.config.settings;
  const Frame& from = stack_[depth_ - 2];
  const Schedule* s = from.page == kItem
                          ? book_.schedule(book_.config.active, static_cast<uint16_t>(from.arg))
                          : NULL;
  static const char* const kTitles[] = {"Every distance", "Every months", "Remind before, distance",
                                        "Remind before, days"};
  PUT(v.title, "%s", kTitles[what]);
  if (what <= kMonthsChoice) PUT(v.note, "Take it from the owner's manual or your own plan.");
  const int32_t* steps = what == kEveryChoice    ? kEverySteps
                         : what == kMonthsChoice ? kMonthSteps
                         : what == kLeadChoice   ? kLeadSteps
                                                 : kLeadDaySteps;
  const size_t count = what == kEveryChoice    ? sizeof(kEverySteps) / 4
                       : what == kMonthsChoice ? sizeof(kMonthSteps) / 4
                       : what == kLeadChoice   ? sizeof(kLeadSteps) / 4
                                               : sizeof(kLeadDaySteps) / 4;
  const int32_t now = what == kEveryChoice    ? (s ? to_units(s->every, unit()) : 0)
                      : what == kMonthsChoice ? (s ? s->months : 0)
                      : what == kLeadChoice   ? to_units(s ? s->lead : set.lead, unit())
                                              : (s ? s->lead_days : set.lead_days);
  bool found = !now;
  r.add(kPickChoice, 0, what <= kMonthsChoice ? "None" : "Only when due").tick = !now ? 2 : 1;
  for (size_t i = 0; i < count; ++i) {
    char text[64], n[16];
    if (what == kMonthsChoice)
      months_text(static_cast<unsigned>(steps[i]), text, sizeof(text));
    else
      PUT(text, "%s %s", fmt_number(steps[i], n, sizeof(n)),
          what == kLeadDaysChoice ? "days" : unit_name(unit()));
    r.add(kPickChoice, static_cast<uint32_t>(steps[i]), text).tick = steps[i] == now ? 2 : 1;
    found = found || steps[i] == now;
  }
  ViewRow& row = r.add(kPickCustom, 0, "Another value");
  if (!found) {
    char n[16];
    PUT(row.value, "%s %s", fmt_number(now, n, sizeof(n)),
        what == kMonthsChoice     ? "months"
        : what == kLeadDaysChoice ? "days"
                                  : unit_name(unit()));
  }
}

// --- Logging ---

void Notebook::page_log(Rows& r) {
  View& v = view_;
  PUT(v.title, "Log service");
  PUT(v.note, "Press the job that was done.");
  refresh_due();
  for (int favorite = 1; favorite >= 0; --favorite)
    for (size_t i = 0; i < due_count_; ++i) {
      const Schedule& s = *due_[i].schedule;
      if (s.favorite != (favorite == 1)) continue;
      if (!r.wanted()) {
        r.skip();
        continue;
      }
      ViewRow& row = r.add(kLogItem, s.item, item_name(s.item));
      PUT(row.value, "%s", status_name(due_[i].due.status));
      row.tone = status_tone(due_[i].due.status);
      if (favorite) PUT(row.detail, "Favorite");
    }
  for (size_t i = 0; i < bundle_count(); ++i)
    PUT(r.add(kLogBundle, static_cast<uint32_t>(i) + 1, bundle_at(i).name).value, "Together");
  PUT(r.add(kLogBundle, 0, "Several jobs").value, "Choose");
  for (size_t i = 0; i < catalog_count(); ++i) {
    const CatalogEntry& c = catalog_at(i);
    const Schedule* s = book_.schedule(book_.config.active, c.id);
    if (s && s->tracked) continue;
    ViewRow& row = r.add(kLogItem, c.id, c.name);
    PUT(row.value, "%s", group_name(c.group));
    row.tone = kMuted;
  }
}

void Notebook::page_tick(Rows& r) {
  View& v = view_;
  const uint32_t bundle = top().arg;
  PUT(v.title, "%s", bundle ? bundle_at(bundle - 1).name : "Several jobs");
  PUT(v.note, "Tick only what was really done.");
  ViewRow& go = r.add(kTicksDone, 0, "Continue", draft_.count > 0);
  go.action = true;
  PUT(go.value, "%u ticked", draft_.count);
  for (size_t i = 0; i < (bundle ? 4 : catalog_count()); ++i) {
    const uint32_t id = bundle ? bundle_at(bundle - 1).items[i] : catalog_at(i).id;
    if (!id) break;
    ViewRow& row = r.add(kToggleTick, id, item_name(id));
    row.tick = 1;
    for (unsigned k = 0; k < draft_.count; ++k)
      if (draft_.items[k] == id) row.tick = 2;
  }
}

/* The last three rows are the date, the mileage and Review: take_picker()
 * counts on it. */
void Notebook::page_job(Rows& r) {
  View& v = view_;
  const Draft& d = draft_;
  static const char* const kTitles[] = {
      "Log service",     "Part inspected or serviced", "Add a part",        "Replace the part",
      "Remove the part", "Fit the part again",         "Correct the record"};
  PUT(v.title, "%s", kTitles[d.kind]);
  if (d.kind == Draft::kFit || d.kind == Draft::kReplacePart) {
    const PartPreset* p = part_preset_find(d.part.preset);
    PUT(v.note, "%s", p ? p->name : "Part");
    if (d.kind == Draft::kReplacePart)
      PUT(v.note2, "Records the old one removed and the new one installed.");
    PUT(r.add(kCycleOrigin, 0, "Kind").value, "%s", kOriginNames[d.part.origin]);
    PUT(r.add(kCyclePosition, 0, "Position").value, "%s", kPositionNames[d.part.position]);
  } else {
    for (unsigned i = 0; i < d.count; ++i) {
      char name[64];
      const Part* p = d.event_kind == kPartEvent ? book_.part(d.items[i]) : NULL;
      if (p)
        fmt_part(*p, name, sizeof(name));
      else
        PUT(name, "%s", item_name(d.items[i]));
      const CatalogEntry* c = p ? NULL : catalog_find(static_cast<uint16_t>(d.items[i]));
      // Fitting and removing are what they are; the other jobs can be changed.
      const bool fixed = p ? d.actions[i] >= kReplaced : !c || !(c->actions & (c->actions - 1));
      PUT(r.add(fixed ? kNoCommand : kCycleJobAction, i, name).value, "%s",
          action_name(d.actions[i]));
    }
  }
  char text[56];
  ViewRow& date = r.add(kEditDate, 0, "Date");
  PUT(date.value, "%s", d.date_set ? date_text(d.date, text, sizeof(text)) : "Set");
  if (!d.date_set) date.tone = kAccent;
  ViewRow& odo = r.add(kEditMileage, 0, "Mileage then");
  PUT(odo.value, "%s", d.odo_set ? fmt_reading(d.odo, unit(), text, sizeof(text)) : "Set");
  if (!d.odo_set) odo.tone = kAccent;
  ViewRow& go = r.add(kToReview, 0, "Review", d.date_set && d.odo_set);
  go.action = true;
  if (!d.date_set || !d.odo_set) PUT(go.detail, "Set the date and the mileage first");
  if (d.odo_set) {
    char doubt[sizeof(v.note)];
    doubts(doubt, sizeof(doubt));
    if (doubt[0]) {
      PUT(v.note2, "%s", doubt);
      v.note2_tone = kWarn;
    }
  }
}

void Notebook::page_review(Rows& r) {
  View& v = view_;
  const Draft& d = draft_;
  const bool adds = d.kind == Draft::kFit || d.kind == Draft::kReplacePart;
  const unsigned records = d.count + adds;
  PUT(v.title, "%s", d.kind == Draft::kCorrection ? "Review the correction" : "Review");
  char date[24], odo[32];
  date_text(d.date, date, sizeof(date));
  fmt_reading(d.odo, unit(), odo, sizeof(odo));
  const Reading& last = book_.config.profiles[book_.config.active].odo;
  PUT(v.note, "%s, %s", date, odo);
  doubts(v.note2, sizeof(v.note2));
  if (v.note2[0])
    v.note2_tone = kWarn;
  else if (d.odo.known && (!last.known || d.odo.mm > last.mm))
    PUT(v.note2, "The car's mileage becomes %s.", odo);
  else if (d.kind == Draft::kCorrection)
    PUT(v.note2, "The original stays in the history, marked as corrected.");
  else
    PUT(v.note2, "The car's mileage stays as it is.");
  for (unsigned i = 0; i < records; ++i) {
    char name[64];
    const Part* p =
        i < d.count ? (d.event_kind == kPartEvent ? book_.part(d.items[i]) : NULL) : &d.part;
    if (p)
      fmt_part(*p, name, sizeof(name));
    else
      PUT(name, "%s", item_name(d.items[i]));
    ViewRow& row = r.add(kNoCommand, 0, name);
    PUT(row.value, "%s",
        action_name(i < d.count ? d.actions[i] : static_cast<unsigned>(kInstalled)));
  }
  r.add(kSave, 0, "Save").action = true;
}

// --- Parts ---

void Notebook::page_parts(Rows& r) {
  View& v = view_;
  static const char* const kNames[] = {"Fitted now", "Removed", "All"};
  PUT(v.title, "Parts");
  refresh_parts();
  PUT(r.add(kCyclePartFilter, 0, "Show").value, "%s", kNames[part_filter_]);
  r.add(kGoPartGroups, 0, "Add a part").action = true;
  const uint32_t before = r.n;
  for (uint32_t i = book_.config.part_count; i-- > 0;) {
    const Part& p = book_.config.parts[i];
    if (p.profile != book_.config.active || (part_filter_ == 0 && !fitted_[i]) ||
        (part_filter_ == 1 && fitted_[i]))
      continue;
    if (!r.wanted()) {
      r.skip();
      continue;
    }
    const Usage u = book_.usage(p);
    char name[64], use[48], day[24];
    ViewRow& row = r.add(kGoPart, p.id, fmt_part(p, name, sizeof(name)));
    fmt_usage(u, unit(), use, sizeof(use));
    PUT(row.value, "%s%s", u.fitted ? "" : "Removed, ",
        u.any_distance ? use
        : u.fitted     ? "Fitted"
                       : "use unknown");
    PUT(row.detail, "Installed %s", date_text(u.since, day, sizeof(day)));
  }
  if (r.n == before) r.add(kNoCommand, 0, "No parts here yet");
}

void Notebook::page_part(Rows& r) {
  View& v = view_;
  const uint32_t id = top().arg;
  const Part* p = book_.part(id);
  if (!p) {
    r.add(kNoCommand, 0, "This part is not in the book");
    return;
  }
  const Usage u = book_.usage(*p);
  char text[64];
  PUT(v.title, "%s", fmt_part(*p, text, sizeof(text)));
  PUT(v.note, "%s. Used: %s", u.fitted ? "Fitted now" : "Not fitted",
      fmt_usage(u, unit(), text, sizeof(text)));
  if (u.fitted && !u.complete) PUT(v.note2, "A mileage is missing or not confirmed yet.");
  if (u.fitted) {
    r.add(kPartWork, id, "Log inspection or service");
    r.add(kPartReplace, id, "Replace it");
    r.add(kPartRemove, id, "Remove it");
  } else {
    r.add(kPartRefit, id, "Fit it again");
  }
  r.add(kHistoryOfPart, id, "History");
  if (u.ever) {
    char day[24];
    char odo[32];
    PUT(r.add(kNoCommand, 0, "Installed").value, "%s, %s", date_text(u.since, day, sizeof(day)),
        fmt_reading(u.since_odo, unit(), odo, sizeof(odo)));
    if (!u.fitted)
      PUT(r.add(kNoCommand, 0, "Removed").value, "%s", date_text(u.removed, day, sizeof(day)));
  }
  PUT(r.add(kPartOrigin, id, "Kind").value, "%s", kOriginNames[p->origin]);
  PUT(r.add(kPartPosition, id, "Position").value, "%s", kPositionNames[p->position]);
}

void Notebook::page_part_groups(Rows& r) {
  PUT(view_.title, "Add a part");
  for (unsigned g = 0; g < kPartGroups; ++g) r.add(kPickGroup, g, part_group_name(g));
}

void Notebook::page_part_presets(Rows& r) {
  PUT(view_.title, "%s", part_group_name(top().arg));
  for (size_t i = 0; i < part_preset_count(); ++i)
    if (part_preset_at(i).group == top().arg)
      r.add(kPickPreset, part_preset_at(i).id, part_preset_at(i).name);
}

// --- History ---

void Notebook::page_history(Rows& r) {
  View& v = view_;
  static const char* const kKinds[] = {"Everything", "Service", "Parts", "Corrected or voided"};
  static const char* const kTimes[] = {"Any time", "Last 30 days", "Last 12 months",
                                       "Unknown date"};
  char text[64], day[24], odo[32];
  if (history_item_) {
    const Part* p = history_item_ & kPartBit ? book_.part(history_item_ & ~kPartBit) : NULL;
    PUT(v.title, "%s", p ? fmt_part(*p, text, sizeof(text)) : item_name(history_item_));
  } else {
    PUT(v.title, "History");
  }
  refresh_history();
  PUT(v.note, "%u record%s", static_cast<unsigned>(history_count_), history_count_ == 1 ? "" : "s");
  if ((history_time_ == 1 || history_time_ == 2) && !today_.known)
    PUT(v.note, "Today's date is not known: nothing to show.");
  PUT(r.add(kCycleHistoryKind, 0, "Show").value, "%s", kKinds[history_kind_]);
  PUT(r.add(kCycleHistoryAction, 0, "Job").value, "%s",
      history_action_ ? action_name(history_action_ - 1u) : "Any");
  PUT(r.add(kCycleHistoryTime, 0, "When").value, "%s", kTimes[history_time_]);
  if (!history_count_) r.add(kNoCommand, 0, "Nothing here");
  // Thousands of records: only the ones in sight are looked at.
  const uint32_t start = r.n;
  uint32_t from = r.first > start ? r.first - start : 0;
  const uint32_t to =
      std::min(history_count_, r.first + r.visible > start ? r.first + r.visible - start : 0);
  if (from > history_count_) from = history_count_;
  r.n = start + from;
  for (uint32_t i = from; i < to; ++i) {
    const uint32_t at = history_[i];
    const Event& e = book_.event(at);
    ViewRow& row = r.add(kGoRecord, e.id, event_name(e, text, sizeof(text)));
    uint8_t how = 0;
    const bool replaced = book_.replaced(at, &how);
    PUT(row.detail, "%s%s", fmt_reading(e.odo, unit(), odo, sizeof(odo)),
        replaced                   ? (how == kVoids ? ", voided" : ", corrected later")
        : e.link_kind == kCorrects ? ", correction"
                                   : "");
    PUT(row.value, "%s, %s",
        replaced ? (how == kVoids ? "Voided" : "Corrected") : action_name(e.action),
        date_text(e.date, day, sizeof(day)));
    row.tone = replaced ? kMuted : kPlain;
  }
  if (history_count_) r.n = start + history_count_;
}

void Notebook::page_record(Rows& r) {
  View& v = view_;
  const Event* e = book_.find_event(top().arg);
  if (!e) {
    r.add(kNoCommand, 0, "This record is not in the book");
    return;
  }
  const uint32_t at = book_.index_of(*e);
  char text[64];
  PUT(v.title, "%s", event_name(*e, text, sizeof(text)));
  uint8_t how = 0;
  const bool replaced = book_.replaced(at, &how);
  if (replaced) {
    PUT(v.note, how == kVoids ? "Voided: it no longer counts."
                              : "Corrected by a later record: no longer counts.");
    v.note_tone = kWarn;
  } else if (e->link_kind == kCorrects) {
    PUT(v.note, "This record corrects an earlier one.");
  }
  PUT(r.add(kNoCommand, 0, "Job").value, "%s", action_name(e->action));
  PUT(r.add(kNoCommand, 0, "Date").value, "%s", date_text(e->date, text, sizeof(text)));
  fmt_reading(e->odo, unit(), r.add(kNoCommand, 0, "Mileage").value, sizeof(ViewRow().value));
  PUT(r.add(kNoCommand, 0, "Source").value, "Entered by you");
  if (replaced && how == kCorrects) r.add(kGoRecord, book_.replaced_by(at)->id, "The correction");
  if (e->link_kind == kCorrects) r.add(kGoRecord, e->link, "What it corrects");
  if (!replaced) {
    r.add(kCorrect, e->id, "Correct it");
    const bool may = book_.may_void(at);
    ViewRow& row = r.add(kVoid, e->id, "Void it", may);
    if (!may) PUT(row.detail, "Later records of this part build on it");
  }
}

// --- Settings ---

void Notebook::page_settings(Rows& r) {
  View& v = view_;
  const Settings& set = book_.config.settings;
  char b[32];
  PUT(v.title, "Settings");
  if (!store_.writable()) r.add(kGo, kRecovery, "Repair the book").action = true;
  PUT(r.add(kGoItems, 0, "Items to track").value, "%u", static_cast<unsigned>(due_count()));
  PUT(r.add(kCycleUnit, 0, "Units").value, "%s", set.unit == kMiles ? "Miles" : "Kilometres");
  PUT(r.add(kCycleDateFormat, 0, "Date format").value, "%s", kFormatNames[set.date_format]);
  ViewRow& accent = r.add(kCycleAccent, 0, "Accent color");
  PUT(accent.value, "%s", kAccentNames[set.accent]);
  accent.tone = kAccent;
  PUT(r.add(kToggleReminders, 0, "Show Soon before due").value, "%s", set.reminders ? "On" : "Off");
  if (set.reminders) {
    PUT(r.add(kChooseLead, 0, "Remind before, distance").value, "%s",
        fmt_reading(Reading::at(set.lead), unit(), b, sizeof(b)));
    PUT(r.add(kChooseLeadDays, 0, "Remind before, days").value, "%u days", set.lead_days);
  }
  {
    ViewRow& row = r.add(kNoCommand, 0, "Today");
    PUT(row.value, "%s", today_.known ? date_text(today_, b, sizeof(b)) : "Not known");
    PUT(row.detail, "%s",
        today_.known ? "From the car's clock"
                     : "The car's clock is not set, or a record is dated later");
  }
  PUT(r.add(kGo, kCars, "Vehicles").value, "Car %u", book_.config.active + 1u);
  PUT(r.add(kGo, kBackup, "Backup").value, "%u records",
      static_cast<unsigned>(book_.event_count()));
  PUT(r.add(kGo, kHelp, "Help and about").value, "%s", GARAGE_VERSION);
}

void Notebook::page_items(Rows& r) {
  PUT(view_.title, "Items to track");
  PUT(view_.note, "Track only what your car has. History is always kept.");
  for (size_t i = 0; i < catalog_count(); ++i) {
    const CatalogEntry& c = catalog_at(i);
    const Schedule* s = book_.schedule(book_.config.active, c.id);
    ViewRow& row = r.add(kToggleItem, c.id, c.name);
    row.tick = s && s->tracked ? 2 : 1;
    PUT(row.value, "%s", group_name(c.group));
    row.tone = kMuted;
  }
}

void Notebook::page_cars(Rows& r) {
  PUT(view_.title, "Vehicles");
  PUT(view_.note, "Each has its own mileage, schedule, parts and history.");
  bool offered = false;
  for (uint32_t i = 0; i < kMaxProfiles; ++i) {
    const Profile& p = book_.config.profiles[i];
    char name[16];
    PUT(name, "Car %u", static_cast<unsigned>(i) + 1);
    if (p.used) {
      const bool active = i == book_.config.active;
      ViewRow& row = r.add(active ? kNoCommand : kSwitchCar, i, name);
      row.tick = active ? 2 : 1;
      fmt_reading(p.odo, unit(), row.value, sizeof(row.value));
    } else if (!offered) {
      offered = true;
      r.add(kAddCar, i, "Add a vehicle").action = true;
    }
  }
}

void Notebook::page_backup(Rows& r) {
  PUT(view_.title, "Backup");
  PUT(view_.note, "One copy, kept on this head unit. Uninstalling the app or");
  PUT(view_.note2, "replacing the unit loses it, together with the book.");
  PUT(r.add(kMakeBackup, 0, "Back up now").value, "Replaces the last one");
  PUT(r.add(kRestoreBackup, 0, "Go back to the backup").value, "Asks first");
}

void Notebook::page_help(Rows& r) {
  static const char* const kLines[][2] = {
      {"Your entries only", "GarageBook reads no service data from the car"},
      {"No recommendations", "Intervals are the ones you set"},
      {"Editing", "Only with the car standing still and parked"},
      {"Unknown", "A date or mileage nobody entered, never a zero"},
      {"Records", "Corrected or voided, never deleted"},
      {"Reminders", "Shown in the app; nothing pops up while you drive"},
      {"Hold BACK", "Closes GarageBook from any page"},
      {"Licence", "MPL-2.0, notices are in the package"},
  };
  PUT(view_.title, "Help and about");
  PUT(view_.note, "GarageBook %s. Not made or approved by BMW.", GARAGE_VERSION);
  for (size_t i = 0; i < sizeof(kLines) / sizeof(kLines[0]); ++i)
    PUT(r.add(kNoCommand, 0, kLines[i][0]).detail, "%s", kLines[i][1]);
}

}  // namespace garage
