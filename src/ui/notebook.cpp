// SPDX-License-Identifier: MPL-2.0
/* What a press does. The pages are in pages.cpp. */
#include "ui/notebook.hpp"

#include <algorithm>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "app/today.hpp"
#include "ui/format.hpp"
#include "ui/notebook_impl.hpp"

namespace garage {

const uint64_t Notebook::kReviewMs;

/* What BACK answers to a question: neither of its buttons. */
const uint32_t kNoAnswer = 2;

const Mm kJump = 50000 * kMmPerKm;  // a leap worth asking about

Notebook::Notebook(Store& store)
    : store_(store),
      loaded_(kFirstRun),
      usable_(false),
      now_(0),
      motion_(kMotionUnknown),
      clock_day_(0),
      today_(Date::none()),
      here_today_(Date::none()),
      parked_(false),
      gear_(kGearUnknown),
      has_park_(false),
      live_(Reading::none()),
      odd_told_(false),
      saved_odo_(-1),
      depth_(0),
      home_jobs_(0),
      history_item_(0),
      schedule_filter_(0),
      part_filter_(0),
      history_kind_(0),
      history_action_(0),
      history_time_(0),
      dialog_(kNoDialog),
      dialog_arg_(0),
      dialog_focus_(0),
      dialog_buttons_(0),
      dialog_typed_(false),
      held_(kNoCommand),
      held_arg_(0),
      toast_tone_(kPlain),
      toast_until_(0),
      pending_(kNothing),
      dirty_(false),
      mileage_back_(false),
      closing_(false),
      before_events_(0),
      visible_(6),
      revision_(1),
      epoch_(1),
      shown_revision_(0),
      shown_epoch_(0),
      data_revision_(1),
      shown_at_(0),
      built_(false),
      focus_command_(kNoCommand),
      focus_arg_(0),
      due_revision_(0),
      history_revision_(0),
      parts_revision_(0),
      due_count_(0),
      history_count_(0) {
  memset(&draft_, 0, sizeof(draft_));
  memset(&picker_, 0, sizeof(picker_));
  memset(&view_, 0, sizeof(view_));
  memset(&before_, 0, sizeof(before_));
  dialog_title_[0] = dialog_text_[0] = dialog_yes_[0] = dialog_no_[0] = toast_[0] = 0;
}

bool Notebook::start(bool load) {
  if (!book_.init()) return false;
  loaded_ = load ? store_.load(&book_) : kFirstRun;
  usable_ = loaded_ == kLoadedBook || loaded_ == kFirstRun || loaded_ == kUsePrevious;
  depth_ = 0;
  dialog_ = kNoDialog;
  pending_ = kNothing;
  dirty_ = false;
  push(kHome);
  if (load && loaded_ != kLoadedBook && loaded_ != kFirstRun)
    push(kRecovery);
  else if (load && !book_.config.settings.setup_done)
    push(kSetup);
  data_changed();
  saved_mileage();
  return true;
}

void Notebook::saved_mileage() {
  const Profile& p = book_.config.profiles[book_.config.here == kNoCar ? 0 : book_.config.here];
  saved_odo_ = p.odo.known ? p.odo.mm : -1;
}

void Notebook::car(Gear gear, Reading odometer) {
  if (gear == kInPark && motion_ == kStandingStill) has_park_ = true;
  if (gear != gear_) {
    gear_ = gear;
    changed(false);
    if (in_gear()) parked_ = false;
    if (gear != kInPark && !parked_ && pending_ == kNothing && motion_ == kStandingStill &&
        (editing() || dialog_ != kNoDialog)) {
      stop_editing();
      say(kWarn, "Editing stopped: %s", has_park_ ? "not in Park" : "not parked");
    }
  }
  if (!store_.writable()) odometer = Reading::none();  // the book cannot take it
  const bool given = odometer.known != live_.known, moved = odometer.mm != live_.mm;
  live_ = odometer;
  if (given) data_changed();  // the phone tells it too
  take_reading();
  if (moved && unchecked()) changed(false);
  if (odd_told_ == (book_.config.checked && unchecked())) return;
  odd_told_ = !odd_told_;
  data_changed();
  if (odd_told_) {
    char now[32];
    say(kWarn, "The car says %s: check the mileage", fmt_reading(live_, unit(), now, sizeof(now)));
  }
}

/* The car's word goes into the book, once the owner has checked it. */
void Notebook::take_reading() {
  const Config& c = book_.config;
  if (!live_.known || !c.checked || c.here == kNoCar || pending_ != kNothing) return;
  const Profile was = c.profiles[c.here];
  if (!book_.car_odometer(live_.mm, here_today_)) return;
  data_changed();
  const Mm apart = was.odo.mm - live_.mm;
  if (offered() && was.odo.known && was.odo_source == kFromOwner &&
      (apart > kSameMm || (apart < 0 && was.odo_date.known && today_.known &&
                           was.odo_date.day == today_.day && -apart > 100 * kMmPerKm))) {
    char now[32], before[32];
    say(kWarn, "The car says %s, you had %s", fmt_reading(live_, unit(), now, sizeof(now)),
        fmt_reading(was.odo, unit(), before, sizeof(before)));
  }
}

/* Typed from the cluster. While the car's own word waits for a check this is
 * one: the same number confirms it, another one turns the reading off. */
void Notebook::own_mileage(Mm mm) {
  edit_config();
  Config& c = book_.config;
  if (unchecked()) {
    const Mm apart = mm - live_.mm;
    if (apart <= kSameMm && apart >= -kSameMm) {
      c.checked = true;
      c.profiles[c.here].car_from = 1;
      say(kGood, "That is what the car says: read from it now");
    } else {
      char now[32];
      c.here = kNoCar;
      say(kWarn, "The car says %s: not read from it", fmt_reading(live_, unit(), now, sizeof(now)));
    }
  }
  book_.confirm_odometer(mm, today_);
  data_changed();
}

/* The owner compared the car's mileage while it was `km`: it is right. */
void Notebook::compared(uint32_t km, bool replaced) {
  if (!unchecked()) return;
  const Mm shown = static_cast<Mm>(km) * kMmPerKm;
  if (live_.mm - shown > kSameMm || shown - live_.mm > kSameMm) {
    say(kWarn, "The mileage changed: compare it again");
    return;
  }
  edit_config();
  if (replaced && !new_odometer(live_.mm, kFromCar)) return;
  book_.check_odometer(live_.mm, today_);
  data_changed();
  say(kGood, "The mileage is read from the car now");
  if (top().page == kMileage) pop();
  changed(true);
}

/* Typed, and the owner has answered what there was to ask. */
void Notebook::entered(Mm mm, bool replaced) {
  edit_config();
  if (replaced && !new_odometer(mm, kFromOwner)) return;
  own_mileage(mm);
  pop();
}

/* Written at once: it is a record. */
bool Notebook::new_odometer(Mm mm, uint8_t source) {
  const Applied a = book_.replace_odometer(mm, today_, source);
  if (a == kApplied) {
    pending_ = kWriteConfig;
    return true;
  }
  say(kBad, a == kBookFull ? "Not saved: the book is full" : "Not saved: too many replacements");
  return false;
}

/* A mileage that does not follow from the last one, though it is right. */
void Notebook::ask_replaced(uint32_t value, bool typed) {
  ask(kReplacedDialog, value, "Was the odometer replaced?", "Replaced",
      "After a new instrument cluster the older records cannot be compared with its mileage. "
      "Choose No if only the old number was wrong.");
  snprintf(dialog_no_, sizeof(dialog_no_), "No");
  dialog_typed_ = typed;
}

/* The same in few words, for a card. */
const char* Notebook::as_of(char* out, size_t size) const {
  const Profile& car = book_.config.profiles[book_.config.active];
  char odo[32], day[24];
  out[0] = 0;
  if (car.odo.known && !live())
    snprintf(out, size, "%s, %s", fmt_reading(car.odo, unit(), odo, sizeof(odo)),
             date_text(car.odo_date, day, sizeof(day)));
  return out;
}

const char* Notebook::mileage_of(char* out, size_t size) const {
  const Profile& car = book_.config.profiles[book_.config.active];
  char odo[32], day[24];
  out[0] = 0;
  if (!car.odo.known || live()) return out;
  snprintf(out, size, "%s, %s %s", fmt_reading(car.odo, unit(), odo, sizeof(odo)),
           car.odo_source == kFromCar ? "read from the car" : "entered",
           car.odo_date.known ? date_text(car.odo_date, day, sizeof(day)) : "on an unknown date");
  return out;
}

// --- The state behind the screen ---

void Notebook::changed(bool new_page) {
  built_ = false;
  ++revision_;
  if (new_page) ++epoch_;
}

void Notebook::data_changed() {
  ++data_revision_;
  work_out_today();
  changed(false);
}

/* What is wrong in the book that is shown says nothing about the car itself. */
void Notebook::work_out_today() {
  const Config& c = book_.config;
  today_ = believe_today(clock_day_, book_, c.active);
  here_today_ = c.here == c.active ? today_
                : c.here == kNoCar ? Date::none()
                                   : believe_today(clock_day_, book_, c.here);
}

void Notebook::push(PageId page, uint32_t arg, uint32_t focus) {
  after_page_change();
  if (depth_ == sizeof(stack_) / sizeof(stack_[0])) --depth_;
  Frame& f = stack_[depth_++];
  f.page = static_cast<uint8_t>(page);
  f.arg = arg;
  f.focus = focus;
  f.first = 0;
  f.on = kNoCommand;
  changed(true);
}

void Notebook::pop() {
  if (depth_ > 1) cut(depth_ - 1);
}

void Notebook::cut(uint32_t depth) {
  if (depth < 1) depth = 1;
  if (depth < depth_) {
    after_page_change();
    depth_ = depth;
  }
  changed(true);
}

/* Settings turned on a page are written when it is left. */
void Notebook::after_page_change() {
  if (dirty_ && pending_ == kNothing) pending_ = kWriteConfig;
}

void Notebook::edit_config() {
  if (!dirty_) {
    before_ = book_.config;
    before_events_ = book_.event_count();
  }
  dirty_ = true;
}

void Notebook::say(uint8_t tone, const char* format, ...) {
  va_list args;
  va_start(args, format);
  vsnprintf(toast_, sizeof(toast_), format, args);
  va_end(args);
  toast_tone_ = tone;
  toast_until_ = now_ + 3500;
  changed(false);
}

void Notebook::ask(DialogId id, uint32_t arg, const char* title, const char* yes,
                   const char* format, ...) {
  va_list args;
  va_start(args, format);
  vsnprintf(dialog_text_, sizeof(dialog_text_), format, args);
  va_end(args);
  snprintf(dialog_title_, sizeof(dialog_title_), "%s", title);
  snprintf(dialog_yes_, sizeof(dialog_yes_), "%s", yes);
  snprintf(dialog_no_, sizeof(dialog_no_), "%s", id == kMessageDialog ? "OK" : "Cancel");
  dialog_ = id;
  dialog_arg_ = arg;
  dialog_buttons_ = id == kMessageDialog ? 1 : 2;
  dialog_focus_ = 0;  // the answer that changes nothing
  changed(true);
}

void Notebook::tick(uint64_t now, Motion motion, int32_t clock_day) {
  now_ = now;
  if (toast_[0] && now >= toast_until_) {
    toast_[0] = 0;
    changed(false);
  }
  if (clock_day != clock_day_) {
    clock_day_ = clock_day;
    const Date before = today_;
    work_out_today();
    if (before.known != today_.known || before.day != today_.day) ++data_revision_;
    changed(false);
  }
  if (motion == motion_) return;
  motion_ = motion;
  changed(false);
  if (motion == kStandingStill) return;
  const bool was = editing() || dialog_ != kNoDialog;
  parked_ = false;
  if (pending_ == kNothing) stop_editing();
  if (motion == kMoving && depth_ > 1 && usable_) {
    cut(1);
    top().focus = 0;
  }
  if (was)
    say(kWarn, motion == kMoving ? "Editing stopped: the car is moving"
                                 : "Editing stopped: no speed from the car");
}

void Notebook::resumed() {
  parked_ = false;
  if (pending_ == kNothing) stop_editing();
  changed(true);
}

/* A page where something is being entered. */
static bool edits(uint8_t page, uint8_t first, uint8_t last) {
  return page >= first && page <= last;
}

bool Notebook::editing() const {
  const uint8_t p = top().page;
  return p == kPicker || p == kChoose || edits(p, kTick, kReview) || p == kPartGroupsPage ||
         p == kPartPresets;
}

void Notebook::stop_editing() {
  held_ = kNoCommand;
  if (dialog_ != kNoDialog) {
    dialog_ = kNoDialog;
    changed(true);
  }
  while (editing()) pop();
}

void Notebook::presented() {
  if (shown_epoch_ != epoch_) shown_at_ = now_;
  shown_epoch_ = epoch_;
  shown_revision_ = revision_;
}

void Notebook::set_rows(unsigned visible) {
  if (visible < 1) visible = 1;
  if (visible > kViewRows) visible = kViewRows;
  if (visible == visible_) return;
  visible_ = visible;
  changed(false);
}

const View& Notebook::view() {
  if (!built_) build();
  return view_;
}

// --- Input ---

int Notebook::section_of(uint8_t page) {
  static const uint8_t kPages[kTabs] = {kLog, kSchedule, kParts, kHistory, kSettings};
  for (unsigned i = 0; i < kTabs; ++i)
    if (kPages[i] == page) return static_cast<int>(i);
  return -1;
}

void Notebook::open_section(unsigned section) {
  cut(1);
  history_item_ = 0;
  history_revision_ = 0;
  static const PageId kPages[kTabs] = {kLog, kSchedule, kParts, kHistory, kSettings};
  push(kPages[section]);
}

void Notebook::tap(uint32_t slot) {
  if (pending_ != kNothing || motion_ == kMoving) return;
  view();
  if (slot >= kTabSlot && dialog_ == kNoDialog) {
    if (slot - kTabSlot >= kTabs || depth_ < 2 || view_.section < 0 || editing() ||
        shown_epoch_ != epoch_)
      return;
    open_section(slot - kTabSlot);
    return;
  }
  if (dialog_ != kNoDialog) {
    if (slot >= dialog_buttons_) return;
    dialog_focus_ = slot;
  } else if (top().page == kPicker) {
    if (slot >= view_.picker.button_count) return;
    picker_.button = static_cast<int>(slot);
  } else {
    if (slot >= (top().page == kHome ? kFirstJobSlot + home_jobs_ : view_.row_total)) return;
    top().focus = slot;
  }
  // The finger saw what it touched: the focus moving there is not news.
  const uint32_t seen = shown_revision_ == revision_;
  changed(false);
  if (seen) shown_revision_ = revision_;
  key(kPress);
}

void Notebook::key(Key key) {
  if (pending_ != kNothing || !depth_) return;
  if (motion_ == kMoving && usable_) {  // the summary only
    if (key == kBackKey) closing_ = true;
    return;
  }
  view();
  if (key ==
      kOptionKey) {  // between the dashboard and the settings; never out of something half entered
    if (dialog_ != kNoDialog || editing() || !usable_) return;
    if (depth_ == 1)
      open_section(kTabs - 1);
    else
      cut(1);
    return;
  }
  const bool plain = dialog_ == kNoDialog && top().page != kPicker && depth_ > 1;
  if (plain && (key == kTiltLeft || key == kTiltRight)) {
    if (on_section())
      open_section(
          (static_cast<unsigned>(section_of(top().page)) + (key == kTiltRight ? 1 : kTabs - 1)) %
          kTabs);
    return;
  }
  if (key == kTiltLeft) key = kTurnLeft;
  if (key == kTiltRight) key = kTurnRight;
  if (key == kPress && (shown_epoch_ != epoch_ || shown_revision_ != revision_))
    return;  // of a screen not seen yet
  if (dialog_ != kNoDialog) {
    if (key == kPress)
      answer(dialog_focus_);
    else if (key == kBackKey)
      answer(kNoAnswer);
    else {
      const uint32_t next = key == kTurnRight ? dialog_focus_ + 1 : dialog_focus_ - 1;
      if (next < dialog_buttons_) dialog_focus_ = next, changed(false);
    }
    return;
  }
  if (top().page == kPicker) {
    if (key == kBackKey)
      pop();
    else if (key == kPress)
      press_picker();
    else
      turn_picker(key == kTurnRight ? 1 : -1);
    return;
  }
  if (key == kBackKey) {
    if (depth_ == 1 || !usable_) {
      closing_ = true;
    } else if ((top().page == kTick || (top().page == kJob && stack_[depth_ - 2].page != kTick)) &&
               ((draft_.odo_set && !draft_.odo_read) || (top().page == kTick && draft_.count))) {
      ask(kLeaveDialog, 0, "Leave without saving?", "Leave",
          "What you entered here is not saved yet.");
    } else {
      pop();
    }
    return;
  }
  if (key == kPress) {
    if (focus_command_ != kNoCommand) run(focus_command_, focus_arg_);
    return;
  }
  const uint32_t total = view_.row_total;
  Frame& f = top();
  if (f.page == kHome) {
    // As they stand on the screen: the jobs, the odometer, the buttons.
    const uint32_t places = home_jobs_ + 1 + kHomeButtons;
    uint32_t at = f.focus >= kFirstJobSlot   ? f.focus - kFirstJobSlot
                  : f.focus == kOdometerSlot ? home_jobs_
                                             : home_jobs_ + 1 + f.focus;
    at = (at + (key == kTurnRight ? 1 : places - 1)) % places;
    f.focus = at < home_jobs_    ? kFirstJobSlot + at
              : at == home_jobs_ ? kOdometerSlot
                                 : at - home_jobs_ - 1;
    changed(false);
    return;
  }
  if (key == kTurnRight ? f.focus + 1 < total : f.focus > 0) {
    f.focus += key == kTurnRight ? 1 : static_cast<uint32_t>(-1);
    changed(false);
  }
}

bool Notebook::gate(Command command, uint32_t arg) {
  if (command < kFirstEdit) return true;
  const bool repair =
      command == kUsePreviousCopy || command == kStartNew || command == kUseBackupInstead;
  if (!repair && !store_.writable()) {
    say(kWarn,
        loaded_ == kUsePrevious ? "Read only until the book is repaired: Settings" : "Read only");
    return false;
  }
  if (motion_ != kStandingStill) {
    say(kWarn, motion_ == kMoving ? "Locked: the car is moving" : "Locked: no speed from the car");
    return false;
  }
  if (in_gear()) {
    say(kWarn, has_park_ ? "Locked: put the car in Park" : "Locked: a gear is engaged");
    return false;
  }
  if (parked_ || gear_ == kInPark) return true;
  held_ = command;
  held_arg_ = arg;
  ask(kParkedDialog, 0, "Is the car parked?", "It is parked",
      "GarageBook can only be edited in a parked car.");
  dialog_focus_ = 1;
  return false;
}

void Notebook::answer(uint32_t button) {
  const DialogId id = dialog_;
  const uint32_t arg = dialog_arg_;
  dialog_ = kNoDialog;
  changed(true);
  const bool yes = button == 1;
  if (id == kReplacedDialog) {
    if (button == kNoAnswer) return;
    Mm mm;
    if (!dialog_typed_) {
      compared(arg, yes);
      if (top().page == kSetup && !unchecked()) run(kFinishSetup, 0);
    } else if (to_mm(static_cast<int32_t>(arg), unit(), &mm)) {
      entered(mm, yes);
    }
    return;
  }
  if (id == kParkedDialog) {
    const Command command = held_;
    held_ = kNoCommand;
    if (!yes) return;
    parked_ = true;
    run(command, held_arg_);
    return;
  }
  if (!yes) {
    if (id == kMatchesDialog && button != kNoAnswer) push(kMileage);  // to turn it off, or enter it
    return;
  }
  switch (id) {
    case kLeaveDialog:
      pop();
      break;
    case kStopTrackingDialog:
      if (Schedule* s = book_.schedule(book_.config.active, static_cast<uint16_t>(arg))) {
        edit_config();
        s->tracked = s->favorite = false;
        data_changed();
        pop();
      }
      break;
    case kVoidDialog:
      void_record(arg);
      break;
    case kLowMileageDialog: {
      Mm mm;
      if (!to_mm(static_cast<int32_t>(arg), unit(), &mm)) break;
      if (book_.has_mileages())
        ask_replaced(arg, true);
      else
        entered(mm, false);
      break;
    }
    case kMatchesDialog:
      run(kMatches, arg);
      if (dialog_ == kNoDialog && !unchecked()) run(kFinishSetup, 0);
      break;
    case kSwitchDialog:
      edit_config();
      book_.config.active = static_cast<uint8_t>(arg);
      history_item_ = 0;
      data_changed();
      cut(1);
      break;
    case kAddCarDialog:
      edit_config();
      book_.config.profiles[arg].used = true;
      book_.config.active = static_cast<uint8_t>(arg);
      history_item_ = 0;
      data_changed();
      cut(1);
      break;
    case kRestoreDialog:
      pending_ = kWriteRestored;
      break;
    case kPreviousDialog:
      store_.accept();
      edit_config();
      pending_ = kWriteConfig;
      break;
    case kStartNewDialog:
      store_.accept();
      book_.clear();
      dirty_ = false;
      edit_config();
      data_changed();
      pending_ = kWriteConfig;
      break;
    default:
      break;
  }
}

// --- Commands ---

void Notebook::begin_draft(Draft::Kind kind) {
  memset(&draft_, 0, sizeof(draft_));
  draft_.kind = kind;
  draft_.base = depth_;
  draft_.event_kind = kind == Draft::kJobs ? kServiceEvent : kPartEvent;
  draft_.date = today_;
  draft_.date_set = today_.known;
  if (kind != Draft::kCorrection) fill_mileage();
}

/* The car's own reading, for a job done now. */
void Notebook::fill_mileage() {
  if (!live()) return;
  draft_.odo = book_.config.profiles[book_.config.active].odo;
  draft_.odo_set = draft_.odo_read = draft_.odo.known;
}

/* The form's row to start on: what is still open, else Review. */
uint32_t Notebook::first_open(uint32_t date_row) const {
  return !draft_.date_set ? date_row : !draft_.odo_set ? date_row + 1 : date_row + 2;
}

template <class T>
static T next_of(T value, unsigned count) {
  return static_cast<T>((value + 1u) % count);
}

void Notebook::run(Command command, uint32_t arg) {
  if (!gate(command, arg)) return;
  const uint8_t car = book_.config.active;
  Settings& set = book_.config.settings;
  Schedule* schedule =
      top().page == kItem ? book_.schedule(car, static_cast<uint16_t>(top().arg)) : NULL;
  switch (command) {
    case kNoCommand:
    case kFirstEdit:
      break;
    case kGo:
      if (section_of(static_cast<uint8_t>(arg)) >= 0)
        open_section(static_cast<unsigned>(section_of(static_cast<uint8_t>(arg))));
      else
        push(static_cast<PageId>(arg));
      break;
    case kGoItem:
      push(kItem, arg);
      break;
    case kGoPart:
      push(kPart, arg);
      break;
    case kGoRecord:
      // From a record to its correction and back: one page, however often.
      if (top().page == kRecord) {
        top().arg = arg;
        top().focus = top().first = 0;
        top().on = kNoCommand;
        changed(true);
      } else {
        push(kRecord, arg);
      }
      break;
    case kCycleSchedule:
      schedule_filter_ = next_of(schedule_filter_, 5), changed(true);
      break;
    case kCyclePartFilter:
      part_filter_ = next_of(part_filter_, 3), changed(true);
      break;
    case kCycleHistoryKind:
      history_kind_ = next_of(history_kind_, 4), history_revision_ = 0, changed(true);
      break;
    case kCycleHistoryAction:
      history_action_ = next_of(history_action_, kActions + 1), history_revision_ = 0,
      changed(true);
      break;
    case kCycleHistoryTime:
      history_time_ = next_of(history_time_, 4), history_revision_ = 0, changed(true);
      break;
    case kHistoryOfItem:
    case kHistoryOfPart:
      history_item_ = command == kHistoryOfPart ? arg | kPartBit : arg;
      history_kind_ = history_action_ = history_time_ = 0;
      history_revision_ = 0;
      push(kHistory);
      break;
    case kReload:
      start(true);
      if (loaded_ == kUnreadable) say(kBad, "Still cannot be read");
      break;

    case kGoItems:
      push(kItems);
      break;
    case kGoPartGroups:
      push(kPartGroupsPage);
      break;
    case kLogItem: {
      begin_draft(Draft::kJobs);
      const CatalogEntry* c = catalog_find(static_cast<uint16_t>(arg));
      if (!c) break;
      draft_.count = 1;
      draft_.items[0] = c->id;
      draft_.actions[0] = c->first;
      push(kJob, 0, first_open(1));
      break;
    }
    case kLogBundle:
      begin_draft(Draft::kJobs);
      push(kTick, arg, 1);
      break;
    case kToggleTick: {
      unsigned i = 0;
      while (i < draft_.count && draft_.items[i] != arg) ++i;
      if (i < draft_.count) {
        for (--draft_.count; i < draft_.count; ++i) {
          draft_.items[i] = draft_.items[i + 1];
          draft_.actions[i] = draft_.actions[i + 1];
        }
      } else if (draft_.count == kMaxTxnEvents) {
        say(kWarn, "At most %u jobs at once", kMaxTxnEvents);
      } else if (const CatalogEntry* c = catalog_find(static_cast<uint16_t>(arg))) {
        draft_.items[draft_.count] = arg;
        draft_.actions[draft_.count++] = c->first;
      }
      changed(true);
      break;
    }
    case kTicksDone:
      push(kJob, 0, first_open(draft_.count));
      break;
    case kCycleJobAction: {
      const CatalogEntry* c = draft_.event_kind == kServiceEvent
                                  ? catalog_find(static_cast<uint16_t>(draft_.items[arg]))
                                  : NULL;
      const uint8_t offered =
          c ? c->actions : static_cast<uint8_t>(bit(kInspected) | bit(kServiced));
      do draft_.actions[arg] = next_of(draft_.actions[arg], kActions);
      while (!(offered & (1u << draft_.actions[arg])));
      changed(true);
      break;
    }
    case kEditDate:
      open_picker(kPickJobDate);
      break;
    case kEditMileage:
      open_picker(kPickJobOdo);
      break;
    case kCycleOrigin:
      draft_.part.origin = next_of(draft_.part.origin, 3), changed(true);
      break;
    case kCyclePosition:
      draft_.part.position = next_of(draft_.part.position, 3), changed(true);
      break;
    case kToReview: {
      const uint32_t records =
          draft_.count + (draft_.kind == Draft::kFit || draft_.kind == Draft::kReplacePart);
      push(kReview, 0,
           records < visible_ ? records : 0);  // on Save only when every record is in sight
      break;
    }
    case kSave:
      if (now_ - shown_at_ >= kReviewMs) save_draft();
      break;

    case kChooseEvery:
      push(kChoose, kEveryChoice);
      break;
    case kChooseMonths:
      push(kChoose, kMonthsChoice);
      break;
    case kChooseLead:
      push(kChoose, kLeadChoice);
      break;
    case kChooseLeadDays:
      push(kChoose, kLeadDaysChoice);
      break;
    case kPickChoice: {
      const uint32_t what = top().arg;
      Schedule* s =
          book_.schedule(car, static_cast<uint16_t>(depth_ > 1 ? stack_[depth_ - 2].arg : 0));
      const bool item = depth_ > 1 && stack_[depth_ - 2].page == kItem;
      if (item && !s) break;
      Mm mm = 0;
      if ((what == kEveryChoice || what == kLeadChoice) &&
          !to_mm(static_cast<int32_t>(arg), unit(), &mm))
        break;
      edit_config();
      if (what == kEveryChoice)
        s->every = mm;
      else if (what == kMonthsChoice)
        s->months = static_cast<uint16_t>(arg);
      else if (what == kLeadChoice)
        (item ? s->lead : set.lead) = mm;
      else
        (item ? s->lead_days : set.lead_days) = static_cast<uint16_t>(arg);
      data_changed();
      pop();
      break;
    }
    case kPickCustom:
      open_picker(top().arg == kEveryChoice    ? kPickEvery
                  : top().arg == kMonthsChoice ? kPickMonths
                  : top().arg == kLeadChoice   ? kPickLead
                                               : kPickLeadDays);
      break;
    case kCycleResets:
      if (schedule) {
        const CatalogEntry* c = catalog_find(schedule->item);
        edit_config();
        do ++schedule->resets;
        while (!schedule->resets || (schedule->resets & ~c->actions));
        data_changed();
        changed(true);
      }
      break;
    case kToggleFavorite:
      if (schedule)
        edit_config(), schedule->favorite = !schedule->favorite, data_changed(), changed(true);
      break;
    case kToggleOwnLead:
      if (schedule) {
        edit_config();
        schedule->own_lead = !schedule->own_lead;
        if (schedule->own_lead) schedule->lead = set.lead, schedule->lead_days = set.lead_days;
        data_changed();
        changed(true);
      }
      break;
    case kStopTracking:
      ask(kStopTrackingDialog, arg, "Stop tracking?", "Stop tracking",
          "It leaves the schedule. Its history stays, and you can track it again in Settings.");
      break;
    case kToggleItem: {
      edit_config();
      Schedule* s = book_.schedule(car, static_cast<uint16_t>(arg));
      if (s && s->tracked)
        s->tracked = false;
      else if (!book_.track(car, static_cast<uint16_t>(arg)))
        say(kWarn, "No room for more items");
      data_changed();
      changed(true);
      break;
    }

    case kPickGroup:
      push(kPartPresets, arg);
      break;
    case kPickPreset: {
      begin_draft(Draft::kFit);
      draft_.base = depth_ >= 3 ? depth_ - 2 : 1;  // past the preset and its group: the parts
      draft_.part.preset = static_cast<uint8_t>(arg);
      push(kJob, 0, first_open(2));
      break;
    }
    case kPartWork:
    case kPartReplace:
    case kPartRemove:
    case kPartRefit: {
      const Part* p = book_.part(arg);
      if (!p) break;
      begin_draft(command == kPartWork      ? Draft::kPartJob
                  : command == kPartReplace ? Draft::kReplacePart
                  : command == kPartRemove  ? Draft::kRemovePart
                                            : Draft::kRefitPart);
      draft_.count = 1;
      draft_.items[0] = arg;
      draft_.actions[0] = command == kPartWork    ? kInspected
                          : command == kPartRefit ? kInstalled
                                                  : kRemoved;
      if (command == kPartReplace) draft_.part = *p;
      push(kJob, 0, first_open(command == kPartReplace ? 2 : 1));
      break;
    }
    case kPartOrigin:
    case kPartPosition:
      if (Part* p = book_.part(arg)) {
        edit_config();
        if (command == kPartOrigin)
          p->origin = next_of(p->origin, 3);
        else
          p->position = next_of(p->position, 3);
        data_changed();
        changed(true);
      }
      break;
    case kCorrect:
      if (const Event* e = book_.find_event(arg)) {
        begin_draft(Draft::kCorrection);
        draft_.count = 1;
        draft_.items[0] = e->item;
        draft_.actions[0] = e->action;
        draft_.event_kind = e->kind;
        draft_.link = arg;
        draft_.odo = e->odo;
        draft_.date = e->date;
        draft_.odo_set = draft_.date_set = true;
        draft_.odo_read = e->source == kFromCar;
        push(kJob, 0, 1);
      }
      break;
    case kVoid:
      ask(kVoidDialog, arg, "Void this record?", "Void it",
          "It no longer counts. The original stays in the history, marked as voided.");
      break;

    case kCycleUnit:
      edit_config(), set.unit = next_of(set.unit, 2), data_changed(), changed(true);
      break;
    case kCycleAccent:
      edit_config(), set.accent = next_of(set.accent, kAccents), data_changed(), changed(true);
      break;
    case kCycleDateFormat:
      edit_config(), set.date_format = next_of(set.date_format, 3), data_changed(), changed(true);
      break;
    case kToggleReminders:
      edit_config(), set.reminders = !set.reminders, data_changed(), changed(true);
      break;
    case kMileageNow:
      open_picker(kPickOdoNow);
      break;
    case kToggleFromCar:
      edit_config();
      book_.config.here = book_.config.here == car ? kNoCar : car;
      book_.config.checked = false;  // turned on again: compared again
      data_changed();
      changed(true);
      break;
    case kMatches:
      // Only the number that was on the screen has been compared.
      if (unchecked() && odd() && book_.has_mileages())
        ask_replaced(arg, false);
      else
        compared(arg, false);
      break;
    case kSwitchCar:
      ask(kSwitchDialog, arg, "Switch vehicle?", "Switch",
          "Car %u has its own mileage, schedule, parts and history. Nothing is mixed.",
          static_cast<unsigned>(arg) + 1);
      break;
    case kAddCar:
      ask(kAddCarDialog, arg, "Add a vehicle?", "Add it",
          "Car %u starts empty, with its own mileage, schedule, parts and history.",
          static_cast<unsigned>(arg) + 1);
      break;
    case kMakeBackup:
      pending_ = kWriteBackup, changed(true);
      break;
    case kUseBackupInstead:
    case kRestoreBackup:
      pending_ = kReadBackup, changed(true);
      break;
    case kFinishSetup:
      if (unchecked()) {
        char says[32];
        ask(kMatchesDialog, live_km(), "Does the mileage match?", "It matches",
            "The car says %s. Compare it with the instrument cluster.",
            fmt_reading(live_, unit(), says, sizeof(says)));
        snprintf(dialog_no_, sizeof(dialog_no_), "No");
        break;
      }
      edit_config();
      set.setup_done = true;
      data_changed();
      cut(1);
      break;
    case kUsePreviousCopy:
      ask(kPreviousDialog, 0, "Use the copy?", "Use it",
          "The last thing you saved may be missing from it. The damaged file is kept.");
      break;
    case kStartNew:
      ask(kStartNewDialog, 0, "Start a new book?", "Start new",
          "The book starts empty. The damaged file is kept.");
      break;
  }
}

// --- Numbers and dates by the knob ---

int32_t Notebook::picker_step(int index) const {
  int32_t step = 1;
  while (index-- > 0) step *= 10;
  return step;
}

void Notebook::open_picker(PickerUse use) {
  Picker& p = picker_;
  memset(&p, 0, sizeof(p));
  p.use = use;
  p.button = -1;
  p.most = kMaxUnits;
  const Profile& car = book_.config.profiles[book_.config.active];
  const Settings& set = book_.config.settings;
  const Frame* item = depth_ > 1 && stack_[depth_ - 2].page == kItem ? &stack_[depth_ - 2] : NULL;
  const Schedule* s =
      item ? book_.schedule(book_.config.active, static_cast<uint16_t>(item->arg)) : NULL;
  p.step = 3;
  switch (use) {
    case kPickOdoNow:
      if (car.odo.known) p.value = to_units(car.odo.mm, unit());
      break;
    case kPickJobOdo: {
      const Reading& from = draft_.odo_set && draft_.odo.known ? draft_.odo : car.odo;
      if (from.known) p.value = to_units(from.mm, unit());
      p.unsure = true;
      break;
    }
    case kPickJobDate: {
      p.date = p.unsure = true;
      const Civil fallback = {2026, 1, 1};
      p.day = draft_.date.known    ? civil_from_days(draft_.date.day)
              : today_.known       ? civil_from_days(today_.day)
              : car.odo_date.known ? civil_from_days(car.odo_date.day)
                                   : fallback;
      break;
    }
    case kPickEvery:
      p.least = 1;
      p.value = s && s->every ? to_units(s->every, unit()) : 5000;
      break;
    case kPickMonths:
      p.least = p.step = 1;
      p.most = kMaxMonths;
      p.value = s && s->months ? s->months : 12;
      break;
    case kPickLead:
      p.value = to_units(s ? s->lead : set.lead, unit());
      break;
    case kPickLeadDays:
      p.step = 1;
      p.most = 3660;
      p.value = s ? s->lead_days : set.lead_days;
      break;
  }
  if (!p.date && p.most == kMaxUnits && !p.value) p.step = 4;
  if (p.value > p.most) p.value = p.most;
  push(kPicker);
}

/* The date's parts in the order the owner reads them: 0 day, 1 month, 2 year. */
int date_part(uint8_t format, int field) {
  static const int kOrder[3][3] = {{1, 0, 2}, {0, 1, 2}, {2, 1, 0}};
  return kOrder[format][field];
}

void Notebook::turn_picker(int by) {
  Picker& p = picker_;
  if (p.button >= 0) {
    const int next = p.button + by;
    if (next >= 0 && next < (p.unsure ? 3 : 2)) p.button = next, changed(false);
    return;
  }
  if (!p.date) {
    // From 1 up in thousands: 1000, 2000... and never past an end.
    int64_t v = static_cast<int64_t>(p.value) + static_cast<int64_t>(by) * picker_step(p.step);
    if (v < p.least) v = p.least;
    if (v > p.most) v = p.most;
    p.value = static_cast<int32_t>(v);
  } else {
    const int part = date_part(book_.config.settings.date_format, p.field);
    if (part == 2) {
      const int last = today_.known ? civil_from_days(today_.day).year : kMaxYear;
      p.day.year = std::min(std::max(p.day.year + by, kMinYear), last);
    } else if (part == 1) {
      p.day.month = (p.day.month - 1 + by + 12) % 12 + 1;
    } else {
      const int days = days_in_month(p.day.year, p.day.month);
      p.day.day = (p.day.day - 1 + by + days) % days + 1;
    }
    const int days = days_in_month(p.day.year, p.day.month);
    if (p.day.day > days) p.day.day = days;
  }
  changed(false);
}

void Notebook::press_picker() {
  Picker& p = picker_;
  if (p.button < 0) {
    if (p.date ? p.field < 2 : p.step > 0)
      p.date ? ++p.field : --p.step;
    else
      p.button = 0;
    changed(true);
  } else if (p.button == 1) {
    p.button = -1;
    p.field = 0;
    p.step = p.most == kMaxUnits ? (p.value ? 3 : 4) : 1;
    changed(true);
  } else {
    take_picker(p.button == 0);
  }
}

void Notebook::take_picker(bool known) {
  const Picker p = picker_;
  Mm mm = 0;
  if (!p.date && !to_mm(p.value, unit(), &mm)) return;
  // The number shown is a rounded one: left as it was, so is the mileage.
  const Reading had = book_.config.profiles[book_.config.active].odo;
  const Reading& from =
      p.use == kPickJobOdo && draft_.odo_set && draft_.odo.known ? draft_.odo : had;
  if ((p.use == kPickJobOdo || p.use == kPickOdoNow) && from.known &&
      to_units(from.mm, unit()) == p.value)
    mm = from.mm;
  const Frame* choose = depth_ > 1 ? &stack_[depth_ - 2] : NULL;
  if (p.use == kPickJobOdo) {
    draft_.odo = known ? Reading::at(mm) : Reading::none();
    draft_.odo_set = true;
    draft_.odo_read = false;
    pop();
  } else if (p.use == kPickJobDate) {
    const Date d = Date::at(days_from_civil(p.day));
    if (known && today_.known && d.day > today_.day + 1) {
      say(kWarn, "That date is in the future");
      return;
    }
    draft_.date = known ? d : Date::none();
    draft_.date_set = true;
    // The car's reading is of now: not for a job of another day.
    if (draft_.kind != Draft::kCorrection) {
      const bool now = today_.known && draft_.date.known && draft_.date.day == today_.day;
      if (now && !draft_.odo_set)
        fill_mileage();
      else if (!now && draft_.odo_read)
        draft_.odo_set = draft_.odo_read = false;
    }
    pop();
  } else if (p.use == kPickOdoNow) {
    if (had.known && (mm < had.mm || mm - had.mm > kJump)) {
      char was[32], now[32];
      ask(kLowMileageDialog, static_cast<uint32_t>(p.value),
          mm < had.mm ? "Lower than before?" : "Much higher than before?", "Use it",
          "It was %s, now %s. Records already saved are not changed.",
          fmt_reading(had, unit(), was, sizeof(was)),
          fmt_reading(Reading::at(mm), unit(), now, sizeof(now)));
      return;
    }
    own_mileage(mm);
    pop();
  } else if (choose && choose->page == kChoose) {
    pop();
    run(kPickChoice, static_cast<uint32_t>(p.value));
    return;
  }
  // Back on the form, on what is still open.
  if (top().page == kJob) {
    view();
    const uint32_t review = view_.row_total - 1;
    const uint32_t date = review - 2;
    top().focus = !draft_.date_set ? date : !draft_.odo_set ? date + 1 : review;
    changed(false);
  }
}

// --- Saving ---

bool Notebook::commit(const Txn& txn) {
  const bool was_dirty = dirty_, was_live = live();
  const Reading was = book_.config.profiles[book_.config.active].odo;
  edit_config();
  const Applied a = book_.apply(txn);
  if (a != kApplied) {
    dirty_ = was_dirty;
    say(kBad, a == kBookFull         ? "Not saved: the book is full"
              : a == kAlreadyApplied ? "Already saved"
                                     : "Not saved: these entries do not fit the history");
    return false;
  }
  const Reading& now = book_.config.profiles[book_.config.active].odo;
  // Not past what the car itself says.
  if (was_live && now.mm - was.mm > kSameMm) book_.keep_odometer();
  // The mileage came from the record that no longer counts.
  mileage_back_ = !was_live && txn.items[0].link && was.known && (!now.known || now.mm < was.mm);
  data_changed();
  pending_ = kWriteTxn;
  changed(true);
  return true;
}

void Notebook::save_draft() {
  Txn t = book_.begin();
  const Draft& d = draft_;
  const bool adds = d.kind == Draft::kFit || d.kind == Draft::kReplacePart;
  for (unsigned i = 0; i < d.count; ++i) {
    Txn::Item& x = t.items[t.count++];
    x.kind = d.event_kind;
    x.item = d.items[i];
    x.action = d.actions[i];
    x.odo = d.odo;
    x.date = d.date;
    x.source = d.odo_read ? kFromCar : kFromOwner;
    if (d.kind == Draft::kCorrection) x.link_kind = kCorrects, x.link = d.link;
  }
  if (adds) {
    t.has_part = true;
    t.part = d.part;
    Txn::Item& x = t.items[t.count++];
    x.kind = kPartEvent;
    x.new_part = true;
    x.action = kInstalled;
    x.odo = d.odo;
    x.date = d.date;
    x.source = d.odo_read ? kFromCar : kFromOwner;
  }
  commit(t);
}

void Notebook::void_record(uint32_t id) {
  const Event* e = book_.find_event(id);
  if (!e) return;
  Txn t = book_.begin();
  t.count = 1;
  t.items[0].kind = e->kind;
  t.items[0].item = e->item;
  t.items[0].action = e->action;
  t.items[0].link = id;
  t.items[0].link_kind = kVoids;
  t.items[0].source = e->source;
  t.items[0].odo = e->odo;
  t.items[0].date = e->date;
  draft_.base = depth_ - 1;
  commit(t);
}

/* What about the entered values does not fit the rest of the book. */
void Notebook::doubts(char* out, size_t size) const {
  out[0] = 0;
  const Draft& d = draft_;
  const Reading last = book_.config.profiles[book_.config.active].odo;
  char a[32], b[24];
  if (!d.odo.known) return;
  if (d.odo_read && d.kind != Draft::kCorrection && !live()) {
    snprintf(out, size, "The car gives no mileage any more: check this one.");
    return;
  }
  const uint8_t car = book_.config.active;
  const Event* old = d.link ? book_.find_event(d.link) : NULL;
  const unsigned odometer = old && !d.date.known ? book_.odometer_at(book_.index_of(*old))
                                                 : book_.odometer_at(car, d.date);
  for (uint32_t i = book_.event_count(); i-- > 0;) {
    const Event& e = book_.event(i);
    if (!book_.current(i) || e.profile != book_.config.active || e.id == d.link || !e.odo.known ||
        !e.date.known || !d.date.known || e.date.day == d.date.day ||
        (e.odo.mm - d.odo.mm <= kSameMm && d.odo.mm - e.odo.mm <= kSameMm) ||
        book_.odometer_at(i) != odometer)
      continue;
    if ((e.date.day < d.date.day) != (e.odo.mm < d.odo.mm)) {
      snprintf(out, size, "Check this: a record of %s has %s.", date_text(e.date, b, sizeof(b)),
               fmt_reading(e.odo, unit(), a, sizeof(a)));
      return;
    }
  }
  if (d.kind == Draft::kReplacePart || d.kind == Draft::kRemovePart ||
      d.kind == Draft::kRefitPart) {
    const Event* e = book_.last_move_of(d.items[0]);
    if (e && e->odo.known && d.odo.mm + kSameMm < e->odo.mm &&
        book_.odometer_at(book_.index_of(*e)) == odometer) {
      snprintf(out, size, "Check this: it was %s at %s.",
               e->action == kInstalled ? "fitted" : "removed",
               fmt_reading(e->odo, unit(), a, sizeof(a)));
      return;
    }
  }
  if (last.known && odometer == book_.odometer_now(car) && d.odo.mm > last.mm &&
      d.odo.mm - last.mm > (live() ? kSameMm : kJump))
    snprintf(out, size,
             live() ? "Check this: the car itself says %s."
                    : "Check this: much higher than the last known %s.",
             fmt_reading(last, unit(), a, sizeof(a)));
}

bool Notebook::flush(bool ending) {
  const Config& c = book_.config;
  if (ending && pending_ == kNothing && !dirty_ && c.here != kNoCar && store_.writable() &&
      c.settings.setup_done && c.profiles[c.here].odo.known &&
      c.profiles[c.here].odo.mm != saved_odo_)
    edit_config();
  if (pending_ == kNothing && dirty_) pending_ = kWriteConfig;
  return pending_ == kWriteConfig || pending_ == kWriteTxn || pending_ == kWriteRestored;
}

void Notebook::work() {
  const Pending what = pending_;
  pending_ = kNothing;
  if (what == kNothing) return;
  changed(true);
  if (what == kWriteBackup) {
    const Saved s = store_.back_up(book_);
    say(s == kSaved ? kGood : kBad, s == kSaved ? "Backup made"
                                    : s == kNotSaved
                                        ? "No backup made: the disk refused it"
                                        : "Backup made, but the disk did not confirm it");
    return;
  }
  if (what == kReadBackup) {
    const Loaded l = spare_.init() ? store_.read_backup(&spare_) : kUnreadable;
    if (l != kLoadedBook) {
      say(kBad, l == kFirstRun ? "There is no backup" : "The backup cannot be read");
      return;
    }
    if (motion_ != kStandingStill || !(parked_ || gear_ == kInPark))
      return;  // the car moved off meanwhile
    ask(kRestoreDialog, 0, "Go back to the backup?", "Replace the book",
        "The backup has %u records, the book now %u. What was added since the backup is lost from "
        "the book.",
        static_cast<unsigned>(spare_.event_count()), static_cast<unsigned>(book_.event_count()));
    return;
  }
  Saved s;
  if (what == kWriteRestored) {
    if (!store_.writable()) store_.accept();
    const uint64_t newest = std::max(book_.config.generation, spare_.config.generation);
    book_.swap(spare_);
    const uint64_t own = book_.config.generation;
    book_.config.generation = newest;
    s = store_.save(&book_);
    if (s == kNotSaved) {
      book_.config.generation = own;
      book_.swap(spare_);
    }
  } else {
    s = store_.save(&book_);
    if (s == kNotSaved) book_.roll_back(before_, before_events_);
  }
  dirty_ = false;
  if (s == kNotSaved) {
    // A repair that failed: what is on the disk, and the choice, once more.
    if (loaded_ == kUsePrevious || loaded_ == kDamaged) start(true);
    data_changed();
    say(kBad, "Not saved: the disk refused it. Nothing was changed.");
    return;
  }
  const bool repaired = loaded_ == kUsePrevious || loaded_ == kDamaged;
  loaded_ = kLoadedBook;
  usable_ = true;
  saved_mileage();
  history_item_ = what == kWriteRestored ? 0 : history_item_;
  data_changed();
  if (what == kWriteTxn) cut(draft_.base);
  if (repaired || what == kWriteRestored) {
    cut(1);
    if (!book_.config.settings.setup_done) push(kSetup);
  }
  if (s == kNotConfirmed)
    say(kWarn, "Saved, but the disk did not confirm it");
  else if (what == kWriteTxn && mileage_back_) {
    const Reading& now = book_.config.profiles[book_.config.active].odo;
    char odo[32];
    if (now.known)
      say(kWarn, "Saved. The mileage is now %s: check it",
          fmt_reading(now, unit(), odo, sizeof(odo)));
    else
      say(kWarn, "Saved. The mileage is not known any more: enter it");
  } else if (what != kWriteConfig || repaired)
    say(kGood, what == kWriteRestored ? "Backup restored" : "Saved");
  if (s == kSaved && what == kWriteTxn && book_.event_count() >= kWarnEvents)
    say(kWarn, "Saved. The book is nearly full: %u of %u records",
        static_cast<unsigned>(book_.event_count()), static_cast<unsigned>(kMaxEvents));
}

}  // namespace garage
