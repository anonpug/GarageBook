// SPDX-License-Identifier: MPL-2.0
#include "app/phone.hpp"

#include <stdio.h>
#include <string.h>

#include "ui/format.hpp"

namespace garage {
namespace {

const char* const kNames[] = {"Home", "Schedule", "Parts", "History", "Status"};
const char* const kFilters[] = {"All", "Due and soon", "Favorites", "Unknown"};
const unsigned kRows = 12;  // of a list at a time: well inside the page's 4 KiB

const char* name_of(uint32_t item) {
  const CatalogEntry* c = catalog_find(static_cast<uint16_t>(item));
  return c ? c->name : "Item";
}

/* The window of a list that is written, filled row by row. */
struct Window {
  char keys[kRows][16], texts[kRows][121];
  nbt::app::Companion::Row rows[kRows];
  unsigned first, total, count;
  explicit Window(unsigned from) : first(from), total(0), count(0) {}
  bool reached() const { return count || !total; }
  /* The next row's text, or NULL when it is outside the window. */
  char* next(uint32_t key) {
    const unsigned at = total++;
    if (at < first || count == kRows) return NULL;
    snprintf(keys[count], sizeof(keys[count]), "%u", static_cast<unsigned>(key));
    rows[count].key = keys[count];
    rows[count].text = texts[count];
    return texts[count++];
  }
};

}  // namespace

Phone::Phone()
    : view_(0),
      filter_(0),
      first_(0),
      changed_(true),
      written_(false),
      revision_(0),
      motion_(kMotionUnknown),
      at_(0) {}

bool Phone::update(Notebook& book, uint64_t now) {
  if (!page_.available()) return true;
  for (nbt::app::Companion::Event e; page_.next(&e);) {
    unsigned first;
    if (!strcmp(e.id, "view")) {
      for (unsigned i = 0; i < kViews; ++i)
        if (!strcmp(e.value, kNames[i]) && view_ != i) view_ = i, first_ = 0, changed_ = true;
    } else if (!strcmp(e.id, "filter")) {
      for (unsigned i = 0; i < 4; ++i)
        if (!strcmp(e.value, kFilters[i]) && filter_ != i) filter_ = i, first_ = 0, changed_ = true;
    } else if (!strcmp(e.id, "rows") && nbt::app::Companion::window(e, &first)) {
      first_ = first;
      changed_ = true;
    }
  }
  if (book.data_revision() != revision_ || (view_ == kStatus && book.motion() != motion_))
    changed_ = true;
  if (!changed_ || (written_ && now - at_ < 1000)) return true;
  changed_ = false;
  written_ = true;
  at_ = now;
  revision_ = book.data_revision();
  motion_ = book.motion();
  if (!build(book)) {  // the list got shorter: from its start again
    first_ = 0;
    build(book);
  }
  return page_.publish();
}

bool Phone::build(Notebook& book) {
  page_.begin();
  page_.title("GarageBook");
  if (!book.usable()) {
    page_.text("The book needs attention: open GarageBook in the car.");
    return true;
  }
  page_.choice("view", "Show", kNames[view_], kNames, kViews);
  switch (view_) {
    case kSchedule:
      return schedule(book);
    case kParts:
      return parts(book.book());
    case kHistory:
      return history(book.book());
    case kStatus:
      status(book);
      break;
    default:
      home(book);
      break;
  }
  return true;
}

void Phone::home(Notebook& n) {
  const Book& b = n.book();
  const Settings& set = b.config.settings;
  const Profile& car = b.config.profiles[b.config.active];
  char text[121], odo[32], day[24], left[64];
  if (!car.odo.known)
    snprintf(text, sizeof(text), "Car %u, %s", b.config.active + 1u,
             n.unchecked() ? "mileage not checked with the cluster yet" : "mileage not known");
  else
    snprintf(text, sizeof(text), "Car %u, %s, %s %s", b.config.active + 1u,
             fmt_reading(car.odo, static_cast<Unit>(set.unit), odo, sizeof(odo)),
             car.odo_source == kFromCar ? "read from the car" : "entered",
             car.odo_date.known ? fmt_date(car.odo_date, set.date_format, day, sizeof(day))
                                : "on an unknown date");
  page_.text(text);
  unsigned counts[3] = {0, 0, 0}, shown = 0;
  for (size_t i = 0; i < n.due_count(); ++i) {
    const DueRow& r = n.due_at(i);
    const Status s = r.due.status;
    if (s <= kDueNow)
      ++counts[0];
    else if (s == kSoon)
      ++counts[1];
    else if (s == kUnknown)
      ++counts[2];
    if (shown >= 5 || (s > kSoon && s != kNotDue)) continue;
    ++shown;
    snprintf(text, sizeof(text), "%s: %s", name_of(r.schedule->item),
             fmt_state(r.due, set, left, sizeof(left)));
    page_.text(text);
  }
  if (!shown)
    page_.text(n.due_count() ? "No service can be worked out yet." : "Nothing is tracked yet.");
  snprintf(text, sizeof(text), "%u due or overdue, %u due soon, %u not known", counts[0], counts[1],
           counts[2]);
  page_.text(text);
}

bool Phone::schedule(Notebook& n) {
  const Settings& set = n.book().config.settings;
  page_.choice("filter", "Which", kFilters[filter_], kFilters, 4);
  Window w(first_);
  for (size_t i = 0; i < n.due_count(); ++i) {
    const DueRow& r = n.due_at(i);
    const Status s = r.due.status;
    if ((filter_ == 1 && s > kSoon) || (filter_ == 2 && !r.schedule->favorite) ||
        (filter_ == 3 && s != kUnknown))
      continue;
    char* text = w.next(r.schedule->item);
    if (!text) continue;
    char left[64];
    snprintf(text, sizeof(w.texts[0]), "%s: %s", name_of(r.schedule->item),
             fmt_state(r.due, set, left, sizeof(left)));
  }
  if (!w.total)
    page_.text(n.due_count() ? "Nothing here." : "Nothing is tracked yet.");
  else
    page_.list("rows", "Schedule", w.total, w.first, w.rows, w.count);
  return w.reached();
}

bool Phone::parts(const Book& b) {
  const Unit unit = static_cast<Unit>(b.config.settings.unit);
  Window w(first_);
  for (uint32_t i = b.config.part_count; i-- > 0;) {
    const Part& p = b.config.parts[i];
    if (p.profile != b.config.active) continue;
    char* text = w.next(p.id);
    if (!text) continue;
    const Usage u = b.usage(p);
    char name[64], use[48], day[24];
    snprintf(text, sizeof(w.texts[0]), "%s: %s, installed %s, use %s",
             fmt_part(p, name, sizeof(name)), u.fitted ? "fitted" : "removed",
             fmt_date(u.since, b.config.settings.date_format, day, sizeof(day)),
             fmt_usage(u, unit, use, sizeof(use)));
  }
  if (!w.total)
    page_.text("No parts yet.");
  else
    page_.list("rows", "Parts, newest first", w.total, w.first, w.rows, w.count);
  return w.reached();
}

bool Phone::history(const Book& b) {
  const Unit unit = static_cast<Unit>(b.config.settings.unit);
  Window w(first_);
  for (uint32_t i = b.event_count(); i-- > 0;) {
    const Event& e = b.event(i);
    if (e.profile != b.config.active || e.link_kind == kVoids) continue;
    char* text = w.next(e.id);
    if (!text) continue;
    const Part* p = e.kind == kPartEvent ? b.part(e.item) : NULL;
    char name[64], day[24], odo[32];
    uint8_t how = 0;
    const bool replaced = b.replaced(i, &how);
    snprintf(text, sizeof(w.texts[0]), "%s: %s, %s, %s%s",
             p ? fmt_part(*p, name, sizeof(name)) : name_of(e.item), action_name(e.action),
             fmt_date(e.date, b.config.settings.date_format, day, sizeof(day)),
             fmt_reading(e.odo, unit, odo, sizeof(odo)),
             replaced                   ? (how == kVoids ? " (voided)" : " (corrected later)")
             : e.link_kind == kCorrects ? " (correction)"
                                        : "");
  }
  if (!w.total)
    page_.text("No records yet.");
  else
    page_.list("rows", "Records, last saved first", w.total, w.first, w.rows, w.count);
  return w.reached();
}

void Phone::status(Notebook& n) {
  char text[121];
  snprintf(text, sizeof(text), "%u of %u records", static_cast<unsigned>(n.book().event_count()),
           static_cast<unsigned>(kMaxEvents));
  page_.text(text);
  page_.text(n.loaded() == kUsePrevious ? "The book needs attention: open GarageBook in the car."
             : n.motion() == kMoving    ? "The car is moving: the car shows the summary only."
             : n.motion() == kStandingStill ? "The car is standing still."
                                            : "No speed from the car.");
  const Settings& set = n.book().config.settings;
  char lead[32];
  if (set.reminders)
    snprintf(text, sizeof(text), "Shown as Soon from %s or %u days before.",
             fmt_reading(Reading::at(set.lead), static_cast<Unit>(set.unit), lead, sizeof(lead)),
             set.lead_days);
  else
    snprintf(text, sizeof(text), "Soon before due is off.");
  page_.text(text);
  page_.text("This page only shows the book. Changes are made in the parked car.");
  page_.text("It is up to date while GarageBook is open in the car.");
}

}  // namespace garage
