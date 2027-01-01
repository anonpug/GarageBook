// SPDX-License-Identifier: MPL-2.0
/* What each page shows. */
#include <algorithm>
#include <stdarg.h>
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

const char* const kAccentNames[kAccents] = {"Orange",      "Electric Blue", "Neon Green",
                                            "Ultraviolet", "Race Red",      "Racing Yellow"};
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

uint8_t item_icon(uint32_t id) {
  const CatalogEntry* c = catalog_find(static_cast<uint16_t>(id));
  return static_cast<uint8_t>(c ? kEngineIcon + c->group : kGeneralIcon);
}

/* How much of a job's interval is used, by the limit that comes first; -1. */
int16_t used_share(const Schedule& s, const DueInfo& d) {
  double used = -1;
  if (d.has_distance && s.every)
    used = 1 - static_cast<double>(d.left) / static_cast<double>(s.every);
  if (d.has_days && s.months)
    used = std::max(used, 1 - static_cast<double>(d.days_left) / (d.due_day - d.base->date.day));
  if (used < 0) return static_cast<int16_t>(d.has_distance || d.has_days ? 0 : -1);
  return static_cast<int16_t>(std::min(used, 1.0) * 1000 + 0.5);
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
  snprintf(out, size, "%s",
           e.kind == kPartEvent       ? "Part"
           : e.kind == kOdometerEvent ? "Odometer"
                                      : item_name(e.item));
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
  fmt_reading(book_.config.profiles[book_.config.active].odo, unit(), v.odo, sizeof(v.odo));
  if (!book_.config.profiles[book_.config.active].odo.known) v.odo[0] = 0;
  v.locked = !store_.writable();
  PUT(v.footer, "Car %u%s", book_.config.active + 1u, v.locked ? "  |  Read only" : "");
  PUT(v.keys, "%s",
      on_section() ? "Tilt: next page  |  BACK: dashboard" : "Turn to choose  |  Press  |  BACK");
  focus_command_ = kNoCommand;
  focus_arg_ = 0;

  if (top().page == kHome) {
    build_home();
  } else if (top().page == kPicker) {
    build_picker();
  } else {
    v.layout = kRowsLayout;
    Frame& f = top();
    uint32_t follow = f.on != kNoCommand && f.on_focus == f.focus && f.on_revision != data_revision_
                          ? f.on
                          : static_cast<uint32_t>(kNoCommand);
    for (int pass = 0; pass < 3; ++pass) {
      if (f.focus < f.first) f.first = f.focus;
      if (f.focus >= f.first + visible_) f.first = f.focus - visible_ + 1;
      Rows r(v, f, visible_);
      r.follow = static_cast<Command>(follow);
      r.follow_arg = f.on_arg;
      build_rows(r);
      const bool moved = follow != kNoCommand && r.found != f.focus && r.found < r.n;
      follow = kNoCommand;
      const uint32_t most_first = r.n > visible_ ? r.n - visible_ : 0;
      if (moved || (r.n && (f.focus >= r.n || f.first > most_first))) {
        if (moved) f.focus = r.found;  // sorted anew; else the list got shorter
        if (f.focus >= r.n) f.focus = r.n - 1;
        if (f.first > most_first) f.first = most_first;
        memset(v.rows, 0, sizeof(v.rows));
        memset(&v.card, 0, sizeof(v.card));
        v.note[0] = v.note2[0] = 0;
        continue;
      }
      v.row_total = r.n;
      v.row_first = f.first;
      v.row_count = std::min(r.n - f.first, static_cast<uint32_t>(visible_));
      v.focus = f.focus;
      focus_command_ = r.command;
      focus_arg_ = r.arg;
      f.on = static_cast<uint8_t>(r.command);
      f.on_arg = r.arg;
      f.on_focus = f.focus;
      f.on_revision = data_revision_;
      const char* detail = v.row_count ? v.rows[f.focus - f.first].detail : "";
      if (v.card.shown) {
        if (detail[0] && v.card.text_tone != kWarn) PUT(v.card.text, "%s", detail);
      } else {
        char* line = v.note[0] ? v.note2 : v.note;
        if (!line[0]) snprintf(line, sizeof(v.note), "%s", detail);
      }
      break;
    }
  }
  if (dialog_ != kNoDialog) {
    v.dialog.shown = true;
    PUT(v.dialog.title, "%s", dialog_title_);
    PUT(v.dialog.text, "%s", dialog_text_);
    v.dialog.button_count = dialog_buttons_;
    PUT(v.dialog.buttons[0], "%s", dialog_no_);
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

// --- The card beside the rows ---

void Notebook::card_line(const char* label, const char* format, ...) {
  ViewCard& c = view_.card;
  if (c.line_count == sizeof(c.lines) / sizeof(c.lines[0])) return;
  ViewCard::Line& line = c.lines[c.line_count++];
  PUT(line.label, "%s", label);
  va_list args;
  va_start(args, format);
  vsnprintf(line.value, sizeof(line.value), format, args);
  va_end(args);
}

void Notebook::card_item(uint16_t item, const DueInfo* due) {
  ViewCard& c = view_.card;
  const Settings& set = book_.config.settings;
  const Schedule* s = book_.schedule(book_.config.active, item);
  char text[48];
  c.shown = true;
  c.icon = item_icon(item);
  c.used = -1;
  PUT(c.title, "%s", item_name(item));
  const Event* last = due ? due->last : book_.last_service(book_.config.active, item, 0xff);
  if (due && s && due->status != kTrackOnly) {
    const DueInfo& d = *due;
    c.tone = status_tone(d.status);
    c.used = used_share(*s, d);
    PUT(c.big, "%s", status_name(d.status));
    if (d.has_distance)
      card_line(d.left < 0 ? "Over by" : "Left", "%s",
                fmt_span(d.left, unit(), text, sizeof(text)));
    if (d.has_days)
      card_line(d.days_left < 0                 ? "Over by"
                : d.has_distance && d.left >= 0 ? ""
                                                : "Left",
                "%s", fmt_days(d.days_left, text, sizeof(text)));
    if (d.has_due_at)
      card_line("Due at", "%s", fmt_reading(Reading::at(d.due_at), unit(), text, sizeof(text)));
    if (d.has_due_day)
      card_line(d.has_due_at ? "or on" : "Due on", "%s",
                date_text(Date::at(d.due_day), text, sizeof(text)));
    if (d.status == kUnknown) {
      fmt_due(d, set, c.text, sizeof(c.text));
      c.text_tone = kMuted;
    }
    char odo[80];
    if (d.unsure)
      PUT(c.text, "Incomplete records may be newer. See History.");
    else if (d.uncompared)
      PUT(c.text, "The car's mileage then was never compared. See Mileage.");
    else if (d.replaced)
      PUT(c.text, "The odometer was replaced since. The next job starts a new count.");
    else if (d.has_distance && as_of(odo, sizeof(odo))[0])
      PUT(c.text, "Distance as of %s.", odo);
    if (c.text[0]) c.text_tone = kMuted;
  }
  const bool unsure = due && due->last_unsure;
  if (last) {
    card_line(unsure ? "Last known" : "Last done", "%s",
              last->date.known ? date_text(last->date, text, sizeof(text)) : "No date");
    if (!c.big[0]) card_line("at", "%s", fmt_reading(last->odo, unit(), text, sizeof(text)));
  } else if (!c.text[0]) {
    PUT(c.text, "No job recorded yet.");
  }
  if (!c.big[0] && s && s->tracked && last) PUT(c.text, "No interval set.");
}

void Notebook::card_part(const Part& p, const Usage& u) {
  ViewCard& c = view_.card;
  char text[64];
  c.shown = true;
  c.icon = kPartIcon;
  c.used = -1;
  fmt_part(p, c.title, sizeof(c.title));
  fmt_usage(u, unit(), c.big, sizeof(c.big));
  if (u.ever) {
    card_line("Installed", "%s", date_text(u.since, text, sizeof(text)));
    card_line("at", "%s", fmt_reading(u.since_odo, unit(), text, sizeof(text)));
    if (!u.fitted) card_line("Removed", "%s", date_text(u.removed, text, sizeof(text)));
  }
  if (p.origin) card_line("Kind", "%s", kOriginNames[p.origin]);
  if (u.clash)
    PUT(c.text, "A record lies before the one it follows, so the total is not certain.");
  else if (u.fitted && !u.complete)
    PUT(c.text, "A mileage is missing or cannot be compared, so the total is not certain.");
  char odo[80];
  if (!c.text[0] && u.fitted && u.any_distance && as_of(odo, sizeof(odo))[0]) {
    PUT(c.text, "Distance as of %s.", odo);
    c.text_tone = kMuted;
  }
}

void Notebook::card_event(const Event& e) {
  ViewCard& c = view_.card;
  char text[64];
  c.shown = true;
  c.icon = e.kind == kPartEvent ? static_cast<uint8_t>(kPartIcon) : item_icon(e.item);
  c.used = -1;
  event_name(e, c.title, sizeof(c.title));
  uint8_t how = 0;
  const bool replaced = book_.replaced(book_.index_of(e), &how);
  PUT(c.big, "%s", replaced ? (how == kVoids ? "Voided" : "Corrected") : action_name(e.action));
  c.tone = replaced ? kWarn : kPlain;
  if (replaced) card_line("Job", "%s", action_name(e.action));
  card_line("Date", "%s", date_text(e.date, text, sizeof(text)));
  card_line("Mileage", "%s",
            e.odo.known ? fmt_reading(e.odo, unit(), text, sizeof(text)) : "Unknown");
  if (e.odo.known) card_line("Read by", "%s", e.source == kFromCar ? "The car" : "You");
  if (replaced)
    PUT(c.text, "%s", how == kVoids ? "It no longer counts." : "A later record counts instead.");
  else if (e.link_kind == kCorrects)
    PUT(c.text, "Corrects an earlier record.");
}

/* The slip of what is being entered. */
void Notebook::card_draft() {
  ViewCard& c = view_.card;
  const Draft& d = draft_;
  char text[64];
  c.shown = true;
  c.icon = d.event_kind == kPartEvent ? static_cast<uint8_t>(kPartIcon)
           : d.count == 1             ? item_icon(d.items[0])
                                      : static_cast<uint8_t>(kGeneralIcon);
  c.used = -1;
  PUT(c.title, "%s", d.kind == Draft::kCorrection ? "Correction" : "New record");
  card_line("Date", "%s", d.date_set ? date_text(d.date, text, sizeof(text)) : "Not set");
  card_line("Mileage", "%s",
            !d.odo_set     ? "Not set"
            : !d.odo.known ? "Unknown"
                           : fmt_reading(d.odo, unit(), text, sizeof(text)));
  if (d.odo_set && d.odo.known) card_line("Read by", "%s", d.odo_read ? "The car" : "You");
  if (d.odo_set) doubts(c.text, sizeof(c.text));
  if (c.text[0]) c.text_tone = kWarn;
}

// --- The dashboard ---

void Notebook::build_home() {
  View& v = view_;
  v.layout = kHomeLayout;
  PUT(v.title, "GarageBook");
  refresh_due();
  const Settings& set = book_.config.settings;
  const Profile& car = book_.config.profiles[book_.config.active];

  // A list sorted anew keeps the knob on the same job, or lets go of it.
  Frame& f = top();
  const bool on_job = f.on == kGoItem && f.on_focus == f.focus;
  unsigned due = 0, soon = 0, told = 0, unknown = 0, partly = 0, logged = 0;
  bool by_distance = false;
  for (size_t i = 0; i < due_count_; ++i) {
    const Status s = due_[i].due.status;
    due += s <= kDueNow;
    soon += s == kSoon;
    partly += s == kSoon && due_[i].due.partial;
    told += s == kNotDue;
    unknown += s == kUnknown;
    logged += s == kUnknown && due_[i].due.last;
    by_distance = by_distance || (s == kNotDue && due_[i].due.has_distance);
  }
  char day_text[32];
  // What can be told first, then what cannot, then what is only tracked.
  static const uint8_t kOrder[3] = {kNotDue, kUnknown, kTrackOnly};
  home_jobs_ = 0;
  for (unsigned round = 0; round < 3; ++round)
    for (size_t i = 0; i < due_count_ && home_jobs_ < kHomeJobs; ++i) {
      const DueRow& row = due_[i];
      const Status s = row.due.status;
      if (s != kOrder[round] && !(round == 0 && s <= kSoon)) continue;
      ViewJob& j = v.home.jobs[home_jobs_];
      home_items_[home_jobs_++] = row.schedule->item;
      PUT(j.name, "%s", item_name(row.schedule->item));
      if (s == kTrackOnly && row.due.last) {
        PUT(j.left, "Tracking only");
        PUT(j.brief, "Tracking only");
      } else {
        fmt_due(row.due, set, j.left, sizeof(j.left));
        fmt_due_brief(row.due, set, j.brief, sizeof(j.brief));
      }
      j.icon = item_icon(row.schedule->item);
      j.tone = status_tone(s);
      j.used = used_share(*row.schedule, row.due);
    }
  v.home.job_count = home_jobs_;
  if (!home_jobs_) {
    PUT(v.home.empty[0], "No jobs are tracked yet.");
    PUT(v.home.empty[1], "Choose them in Settings, Items to track.");
  }
  if (due) PUT(v.status, "%u due%s", due, soon || unknown ? "" : " now");
  if (soon) {
    const size_t n = strlen(v.status);
    snprintf(v.status + n, sizeof(v.status) - n, "%s%u due soon", n ? ", " : "", soon);
  }
  if (!due && !soon && told) {
    // Only what is known for every job is said for all of them.
    // And of a mileage that is not the car's of now it is said which one.
    const char* const what = unknown ? "No known job is due" : "Nothing due";
    if (!by_distance || live())
      PUT(v.status, "%s", what);
    else if (!unchecked() && car.odo_date.known && today_.known && car.odo_date.day < today_.day)
      PUT(v.status, "%s as of %s", what, date_text(car.odo_date, day_text, sizeof(day_text)));
    else
      PUT(v.status, "%s at %s", what, fmt_reading(car.odo, unit(), day_text, sizeof(day_text)));
  } else if (!due && !soon && due_count_) {
    PUT(v.status, "%s",
        !unknown  ? "Set intervals to see what is due"
        : !logged ? "Log jobs to see what is due"
                  : "Not known what is due: press a job to see why");
  }
  if (unknown && (due || soon || told)) {
    const size_t n = strlen(v.status);
    snprintf(v.status + n, sizeof(v.status) - n, ", %u unknown", unknown);
  }
  if (partly) {  // soon by one limit, and the other cannot be told
    const size_t n = strlen(v.status);
    snprintf(v.status + n, sizeof(v.status) - n, ", %u may be sooner", partly);
  }
  v.status_tone = due ? kBad : soon ? kWarn : kMuted;

  if (car.odo.known) PUT(v.home.digits, "%d", static_cast<int>(to_units(car.odo.mm, unit())));
  if (unchecked()) {
    PUT(v.home.odo_line, "Press to check it");
  } else if (car.odo.known) {
    char day[24];
    date_text(car.odo_date, day, sizeof(day));
    if (live())
      PUT(v.home.odo_line, "Read from the car");
    else
      PUT(v.home.odo_line, "%s %s", car.odo_source == kFromCar ? "From the car," : "Entered,",
          car.odo_date.known ? day : "no date");
  } else {
    PUT(v.home.odo_line, "%s",
        book_.config.here == book_.config.active ? "Waiting for the car" : "Press to enter it");
  }
  PUT(v.home.unit, "%s", unit_name(unit()));

  Latest latest(book_);
  for (size_t i = 0; i < due_count_; ++i)
    if (due_[i].due.last) latest.add(book_.index_of(*due_[i].due.last));
  unsigned doubt;
  const int newest = latest.get(&doubt);
  v.home.last_unsure = doubt != 0;
  const Event* last = newest < 0 ? NULL : &book_.event(static_cast<uint32_t>(newest));
  for (size_t i = 0; i < due_count_ && !v.home.last_unsure; ++i)
    v.home.last_unsure = due_[i].due.last_unsure;
  for (size_t i = 0; last && i < due_count_; ++i) {  // of jobs done together, the first
    const Event* e = due_[i].due.last;
    if (e && e->txn == last->txn && e->id < last->id) last = e;
  }
  if (last) {
    char day[24], odo[32], ago[40];
    v.home.last_icon = item_icon(last->item);
    PUT(v.home.last[0], "%s", item_name(last->item));
    // Side by side on one line: short where something is not known.
    PUT(v.home.last[1], "%s",
        last->date.known ? date_text(last->date, day, sizeof(day)) : "No date");
    Mm since;
    if (book_.driven_since(book_.index_of(*last), &since))
      PUT(v.home.last[2], "%s ago", fmt_span(since, unit(), ago, sizeof(ago)));
    else
      PUT(v.home.last[2], "%s",
          last->odo.known ? fmt_reading(last->odo, unit(), odo, sizeof(odo)) : "No mileage");
  } else {
    PUT(v.home.last[0], "Nothing logged yet");
  }

  static const struct {
    const char* name;
    PageId page;
  } kButtons[kHomeButtons] = {{"Log a job", kLog},
                              {"Schedule", kSchedule},
                              {"Parts", kParts},
                              {"History", kHistory},
                              {"Settings", kSettings}};
  for (unsigned i = 0; i < kHomeButtons; ++i) {
    PUT(v.home.buttons[i], "%s", kButtons[i].name);
    v.home.enabled[i] = true;
  }
#if defined(__QNXNTO__) && defined(__X86__)
  PUT(v.keys, "BACK: close");  // the original NBT keeps OPTION for iDrive
#else
  PUT(v.keys, "BACK: close  |  OPTION: settings");
#endif
  if (on_job) {
    uint32_t i = 0;
    while (i < home_jobs_ && home_items_[i] != f.on_arg) ++i;
    f.focus = i < home_jobs_ ? kFirstJobSlot + i : 0;
  }
  if (f.focus >= kFirstJobSlot + home_jobs_) f.focus = 0;
  const uint32_t at = v.focus = f.focus;
  f.on = kNoCommand;
  if (at >= kFirstJobSlot) {
    f.on = kGoItem;
    f.on_arg = home_items_[at - kFirstJobSlot];
    f.on_focus = at;
  }
  if (at >= kFirstJobSlot) {
    focus_command_ = kGoItem;
    focus_arg_ = home_items_[at - kFirstJobSlot];
  } else {
    focus_command_ = kGo;
    focus_arg_ = at == kOdometerSlot ? kMileage : kButtons[at].page;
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
      PUT(v.picker.label, "Last known: %s", fmt_reading(last, unit(), odo, sizeof(odo)));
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
    case kMileage:
      page_mileage(r);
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
  PUT(v.note,
      "Your own service notebook. The mileage comes from the car, the jobs and intervals from "
      "you.");
  PUT(v.note2, "%s",
      live()        ? "The mileage is read from the car."
      : unchecked() ? "Compare the mileage with the cluster once."
                    : "If the car gives no mileage, enter it by hand.");
  PUT(r.add(kCycleUnit, 0, "Units").value, "%s", set.unit == kMiles ? "Miles" : "Kilometres");
  PUT(r.add(kCycleDateFormat, 0, "Date format").value, "%s", kFormatNames[set.date_format]);
  fmt_reading(unchecked() ? live_ : car.odo, unit(), r.add(kGo, kMileage, "Mileage").value,
              sizeof(ViewRow().value));
  PUT(r.add(kGoItems, 0, "Items to track").value, "%u chosen", tracked);
  r.add(kFinishSetup, 0, "Done").action = true;
}

void Notebook::page_recovery(Rows& r) {
  View& v = view_;
  PUT(v.title, "Your book needs attention");
  if (loaded_ == kUsePrevious) {
    PUT(v.note,
        "The book is damaged. The copy from the save before it is fine, and is shown read only "
        "until you choose.");
  } else if (loaded_ == kDamaged) {
    PUT(v.note, "The book and the copy before it are damaged. Nothing has been deleted.");
  } else if (loaded_ == kWrittenByNewer) {
    PUT(v.note,
        "A newer GarageBook wrote this book. It is left as it is. Update the app to open it.");
  } else {
    PUT(v.note, "The book cannot be read right now. It is left as it is.");
  }
  if (loaded_ == kUsePrevious) {
    ViewRow& row = r.add(kUsePreviousCopy, 0, "Use the copy");
    fmt_records(book_.event_count(), row.value, sizeof(row.value));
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
  char odo[80];
  if (mileage_of(odo, sizeof(odo))[0])
    PUT(v.note, "What comes first is at the top. Distances are worked out from %s.", odo);
  else
    PUT(v.note, "What comes first is at the top. Press a job for its intervals and history.");
  const Settings& set = book_.config.settings;
  PUT(r.add(kCycleSchedule, 0, "Show").value, "%s", kNames[schedule_filter_]);
  const uint32_t before = r.n;
  if (schedule_filter_ == 4) {
    for (uint32_t i = 0; i < book_.config.schedule_count; ++i) {
      const Schedule& s = book_.config.schedules[i];
      if (s.profile == book_.config.active && !s.tracked) {
        const bool here = r.n == r.focus;
        ViewRow& row = r.add(kGoItem, s.item, item_name(s.item));
        PUT(row.value, "History kept");
        row.icon = item_icon(s.item);
        if (here) card_item(s.item, NULL);
      }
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
        r.skip(kGoItem, s.item);
        continue;
      }
      if (r.n == r.focus) card_item(s.item, &d);
      ViewRow& row = r.add(kGoItem, s.item, item_name(s.item));
      fmt_due(d, set, row.value, sizeof(row.value));
      fmt_due_brief(d, set, row.brief, sizeof(row.brief));
      row.icon = item_icon(s.item);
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
    card_item(static_cast<uint16_t>(id), NULL);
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
  card_item(s->item, &d);
  r.add(kLogItem, id, "Log this job").action = true;
  {
    ViewRow& row = r.add(d.last ? kGoRecord : kNoCommand, d.last ? d.last->id : 0,
                         d.last_unsure ? "Last known job" : "Last job");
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
    PUT(r.add(kChooseLeadDays, 0, "Remind before, days").value, "%u day%s", s->lead_days,
        s->lead_days == 1 ? "" : "s");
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
  PUT(v.note, "%s",
      what <= kMonthsChoice ? "Take it from the owner's manual or your own plan."
                            : "How early a job is marked as Soon.");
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
        what == kMonthsChoice     ? (now == 1 ? "month" : "months")
        : what == kLeadDaysChoice ? (now == 1 ? "day" : "days")
                                  : unit_name(unit()));
  }
}

// --- Logging ---

void Notebook::page_log(Rows& r) {
  View& v = view_;
  PUT(v.title, "What was done?");
  PUT(v.note, "Pick one job, or several that were done together.");
  refresh_due();
  for (int favorite = 1; favorite >= 0; --favorite)
    for (size_t i = 0; i < due_count_; ++i) {
      const Schedule& s = *due_[i].schedule;
      if (s.favorite != (favorite == 1)) continue;
      if (!r.wanted()) {
        r.skip(kLogItem, s.item);
        continue;
      }
      if (r.n == r.focus) card_item(s.item, &due_[i].due);
      ViewRow& row = r.add(kLogItem, s.item, item_name(s.item));
      row.icon = item_icon(s.item);
      PUT(row.value, "%s%s", status_name(due_[i].due.status), favorite ? ", favorite" : "");
      PUT(row.brief, "%s", status_name(due_[i].due.status));
      row.tone = status_tone(due_[i].due.status);
    }
  for (size_t i = 0; i < bundle_count(); ++i) {
    ViewRow& row = r.add(kLogBundle, static_cast<uint32_t>(i) + 1, bundle_at(i).name);
    PUT(row.value, "Together");
    row.icon = item_icon(bundle_at(i).items[0]);
  }
  {
    ViewRow& row = r.add(kLogBundle, 0, "Several jobs");
    PUT(row.value, "Choose");
    row.icon = kGeneralIcon;
  }
  for (size_t i = 0; i < catalog_count(); ++i) {
    const CatalogEntry& c = catalog_at(i);
    const Schedule* s = book_.schedule(book_.config.active, c.id);
    if (s && s->tracked) continue;
    if (r.n == r.focus) card_item(c.id, NULL);
    ViewRow& row = r.add(kLogItem, c.id, c.name);
    row.icon = item_icon(c.id);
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
  card_draft();
  if (d.kind == Draft::kFit || d.kind == Draft::kReplacePart) {
    const PartPreset* p = part_preset_find(d.part.preset);
    PUT(v.card.title, "%s", p ? p->name : "Part");
    if (d.kind == Draft::kReplacePart && !v.card.text[0])
      PUT(v.card.text, "Records the old one removed and the new one installed.");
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
  if ((!d.date_set || !d.odo_set) && !v.card.text[0])
    PUT(v.card.text, "Set the date and the mileage, then review.");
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
  const uint8_t car = book_.config.active;
  const Reading& last = book_.config.profiles[car].odo;
  const bool further = !live() && d.odo.known && (!last.known || d.odo.mm > last.mm);
  const Event* old = d.link ? book_.find_event(d.link) : NULL;
  PUT(v.note, "%s, %s", date, odo);
  card_draft();
  char* text = v.card.text;
  if (text[0]) {
    // The doubt comes first.
  } else if (further && last.known && old && !book_.may_raise(book_.index_of(*old))) {
    PUT(v.card.text, "The car's mileage stays %s. If that is wrong, enter it on the Mileage page.",
        fmt_reading(last, unit(), odo, sizeof(odo)));
  } else if (d.kind == Draft::kCorrection) {
    PUT(v.card.text, "The original stays in the history, marked as corrected.");
  } else if (further && book_.odometer_at(car, d.date) == book_.odometer_now(car)) {
    PUT(v.card.text, "The car's mileage becomes %s.", odo);
  } else {
    PUT(v.card.text, "Nothing is saved until you press Save.");
  }
  for (unsigned i = 0; i < records; ++i) {
    char name[64];
    const Part* p =
        i < d.count ? (d.event_kind == kPartEvent ? book_.part(d.items[i]) : NULL) : &d.part;
    if (p)
      fmt_part(*p, name, sizeof(name));
    else
      PUT(name, "%s", item_name(d.items[i]));
    ViewRow& row = r.add(kNoCommand, 0, name);
    row.icon = p ? static_cast<uint8_t>(kPartIcon) : item_icon(d.items[i]);
    PUT(row.value, "%s",
        action_name(i < d.count ? d.actions[i] : static_cast<unsigned>(kInstalled)));
  }
  r.add(kSave, 0, "Save").action = true;
}

// --- Parts ---

void Notebook::page_parts(Rows& r) {
  View& v = view_;
  static const char* const kNames[] = {"Fitted now", "Not fitted", "All"};
  PUT(v.title, "Parts");
  refresh_parts();
  char odo[80];
  if (mileage_of(odo, sizeof(odo))[0])
    PUT(v.note, "A part collects distance while it is fitted, here up to %s.", odo);
  else
    PUT(v.note, "A part collects distance while it is fitted.");
  PUT(r.add(kCyclePartFilter, 0, "Show").value, "%s", kNames[part_filter_]);
  r.add(kGoPartGroups, 0, "Add a part").action = true;
  const uint32_t before = r.n;
  for (uint32_t i = book_.config.part_count; i-- > 0;) {
    const Part& p = book_.config.parts[i];
    if (p.profile != book_.config.active || (part_filter_ == 0 && !fitted_[i]) ||
        (part_filter_ == 1 && fitted_[i]))
      continue;
    if (!r.wanted()) {
      r.skip(kGoPart, p.id);
      continue;
    }
    const Usage u = book_.usage(p);
    if (r.n == r.focus) card_part(p, u);
    char name[64];
    ViewRow& row = r.add(kGoPart, p.id, fmt_part(p, name, sizeof(name)));
    if (u.fitted && has_usage(u, unit())) {
      fmt_usage(u, unit(), row.value, sizeof(row.value));
      fmt_usage_brief(u, unit(), row.brief, sizeof(row.brief));
    } else {
      PUT(row.value, "%s", fit_name(u));
    }
    row.icon = kPartIcon;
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
  PUT(v.note, "%s. Used: %s", u.fitted ? "Fitted now" : fit_name(u),
      fmt_usage(u, unit(), text, sizeof(text)));
  card_part(*p, u);
  if (u.fitted) {
    r.add(kPartWork, id, "Log inspection or service");
    r.add(kPartReplace, id, "Replace it");
    r.add(kPartRemove, id, "Remove it");
  } else {
    r.add(kPartRefit, id, "Fit it again");
  }
  if (u.clash) r.add(kGoRecord, u.clash, "Check this record").tone = kWarn;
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
  PUT(view_.note, "Choose the group the part belongs to.");
  for (unsigned g = 0; g < kPartGroups; ++g) r.add(kPickGroup, g, part_group_name(g));
}

void Notebook::page_part_presets(Rows& r) {
  PUT(view_.title, "%s", part_group_name(top().arg));
  PUT(view_.note, "Choose the part. Kind, position, date and mileage come next.");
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
  char text[64], day[24];
  if (history_item_) {
    const Part* p = history_item_ & kPartBit ? book_.part(history_item_ & ~kPartBit) : NULL;
    PUT(v.title, "%s", p ? fmt_part(*p, text, sizeof(text)) : item_name(history_item_));
  } else {
    PUT(v.title, "History");
  }
  refresh_history();
  PUT(v.note, "%s, newest first. Nothing here is ever deleted.",
      fmt_records(history_count_, text, sizeof(text)));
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
    if (r.n == r.focus) card_event(e);
    ViewRow& row = r.add(kGoRecord, e.id, event_name(e, text, sizeof(text)));
    row.icon = e.kind == kPartEvent ? static_cast<uint8_t>(kPartIcon) : item_icon(e.item);
    uint8_t how = 0;
    const bool replaced = book_.replaced(at, &how);
    PUT(row.value, "%s, %s",
        replaced ? (how == kVoids ? "Voided" : "Corrected") : action_name(e.action),
        date_text(e.date, day, sizeof(day)));
    PUT(row.brief, "%s", day);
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
  card_event(*e);
  uint8_t how = 0;
  const bool replaced = book_.replaced(at, &how);
  if (replaced) {
    PUT(v.note, how == kVoids ? "Voided: it no longer counts."
                              : "Corrected by a later record: no longer counts.");
    v.note_tone = kWarn;
  } else if (e->kind == kOdometerEvent) {
    PUT(v.note, "Mileages from before are not compared with those after it.");
  } else if (e->link_kind == kCorrects) {
    PUT(v.note, "This record corrects an earlier one.");
  }
  PUT(r.add(kNoCommand, 0, "Job").value, "%s", action_name(e->action));
  PUT(r.add(kNoCommand, 0, "Date").value, "%s", date_text(e->date, text, sizeof(text)));
  fmt_reading(e->odo, unit(), r.add(kNoCommand, 0, "Mileage").value, sizeof(ViewRow().value));
  PUT(r.add(kNoCommand, 0, "Mileage read by").value, "%s",
      !e->odo.known           ? "Nobody"
      : e->source == kFromCar ? "The car"
                              : "You");
  if (replaced && how == kCorrects) r.add(kGoRecord, book_.replaced_by(at)->id, "The correction");
  if (e->link_kind == kCorrects) r.add(kGoRecord, e->link, "What it corrects");
  if (!replaced) {
    if (e->kind != kOdometerEvent) r.add(kCorrect, e->id, "Correct it");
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
  struct Say {
    static void it(ViewRow& row, const char* value, const char* help) {
      PUT(row.value, "%s", value);
      PUT(row.detail, "%s", help);
    }
  };
  if (!store_.writable()) r.add(kGo, kRecovery, "Repair the book").action = true;
  snprintf(b, sizeof(b), "%u", static_cast<unsigned>(due_count()));
  Say::it(r.add(kGoItems, 0, "Items to track"), b, "The jobs on your schedule and dashboard.");
  Say::it(r.add(kGo, kMileage, "Mileage"),
          book_.config.here == book_.config.active ? "From the car" : "By hand",
          "Where the mileage of this car comes from.");
  Say::it(r.add(kCycleUnit, 0, "Units"), set.unit == kMiles ? "Miles" : "Kilometres",
          "Only how distances are shown. Records stay as they are.");
  Say::it(r.add(kCycleDateFormat, 0, "Date format"), kFormatNames[set.date_format],
          "How dates are shown.");
  ViewRow& accent = r.add(kCycleAccent, 0, "Accent color");
  Say::it(accent, kAccentNames[set.accent], "The color of titles and highlights.");
  accent.tone = kAccent;
  Say::it(r.add(kToggleReminders, 0, "Show Soon before due"), set.reminders ? "On" : "Off",
          "Marks a job as Soon some time before it is due.");
  if (set.reminders) {
    Say::it(r.add(kChooseLead, 0, "Remind before, distance"),
            fmt_reading(Reading::at(set.lead), unit(), b, sizeof(b)),
            "Soon starts this far before. A job can have its own.");
    snprintf(b, sizeof(b), "%u day%s", set.lead_days, set.lead_days == 1 ? "" : "s");
    Say::it(r.add(kChooseLeadDays, 0, "Remind before, days"), b,
            "Soon starts this many days before. A job can have its own.");
  }
  Say::it(r.add(kNoCommand, 0, "Today"),
          today_.known ? date_text(today_, b, sizeof(b)) : "Not known",
          today_.known ? "From the car's clock."
                       : "The car's clock is not set, or a record is dated later.");
  snprintf(b, sizeof(b), "Car %u", book_.config.active + 1u);
  Say::it(r.add(kGo, kCars, "Vehicles"), b, "Up to 4 cars, each with its own book.");
  fmt_records(book_.event_count(), b, sizeof(b));
  Say::it(r.add(kGo, kBackup, "Backup"), b, "Make a copy of the book, or go back to it.");
  Say::it(r.add(kGo, kHelp, "Help and about"), GARAGE_VERSION,
          "What GarageBook does and does not.");
}

void Notebook::page_mileage(Rows& r) {
  View& v = view_;
  const Profile& car = book_.config.profiles[book_.config.active];
  const bool automatic = book_.config.here == book_.config.active;
  char text[48];
  PUT(v.title, "Mileage");
  ViewCard& c = v.card;
  c.shown = true;
  c.icon = kGeneralIcon;
  c.used = -1;
  PUT(c.title, "Car %u", book_.config.active + 1u);
  const Reading shown = unchecked() ? live_ : car.odo;
  PUT(c.big, "%s", shown.known ? fmt_reading(shown, unit(), text, sizeof(text)) : "Not known");
  if (unchecked()) {
    card_line("Status", "Not checked yet");
    if (car.odo.known)
      card_line("The book has", "%s", fmt_reading(car.odo, unit(), text, sizeof(text)));
  } else if (car.odo.known) {
    card_line("Read by", "%s", car.odo_source == kFromCar ? "The car" : "You");
    card_line("On", "%s", date_text(car.odo_date, text, sizeof(text)));
  }
  if (live())
    PUT(c.text, "Compared with the cluster. In miles it can differ by 1.");
  else if (unchecked() && book_.config.checked)
    PUT(c.text, "This does not follow from what the book has. Compare it with the cluster.");
  else if (unchecked())
    PUT(c.text, "Compare it with the cluster. It is not used until you say that it matches.");
  else if (automatic && car.odo.known && car.odo_source == kFromCar)
    PUT(c.text, "The car gives no mileage right now. This is the last one it gave.");
  else if (automatic)
    PUT(c.text, "The car has not given a mileage yet. Until it does, enter it by hand.");
  else
    PUT(c.text, "By hand from now on. Turn on Read from the car if this is the car you sit in.");
  if (unchecked()) r.add(kMatches, live_km(), "It matches the cluster").action = true;
  PUT(r.add(kToggleFromCar, 0, "Read from the car").value, "%s", automatic ? "On" : "Off");
  PUT(r.add(kMileageNow, 0, "Enter it by hand", !live()).value, "%s", live() ? "Not needed" : "");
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
  PUT(view_.note,
      "One copy, kept on this head unit. Uninstalling the app or replacing the unit loses it, "
      "together with the book.");
  PUT(r.add(kMakeBackup, 0, "Back up now").value, "Replaces the last one");
  PUT(r.add(kRestoreBackup, 0, "Go back to the backup").value, "Asks first");
}

void Notebook::page_help(Rows& r) {
  static const char* const kLines[][2] = {
      {"Mileage", "Read from the car's odometer, or by hand if it gives none"},
      {"Your entries only", "The jobs are yours: no service data is read from the car"},
      {"No recommendations", "Intervals are the ones you set"},
      {"Unknown", "A date or mileage nobody entered, never a zero"},
      {"Records", "Corrected or voided, never deleted"},
      {"Reminders", "Shown in the app; nothing pops up while you drive"},
      {"BACK", "One page back; on the dashboard it closes GarageBook"},
      {"Licence", "MPL-2.0, notices are in the package"},
  };
  PUT(view_.title, "Help and about");
  PUT(view_.note, "GarageBook %s. Not made or approved by BMW.", GARAGE_VERSION);
  for (size_t i = 0; i < sizeof(kLines) / sizeof(kLines[0]); ++i)
    PUT(r.add(kNoCommand, 0, kLines[i][0]).detail, "%s", kLines[i][1]);
}

}  // namespace garage
