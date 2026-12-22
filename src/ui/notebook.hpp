// SPDX-License-Identifier: MPL-2.0
/* GarageBook's screens: what each shows and what a turn, a press or BACK does.
 *
 *  - The knob is enough for everything: turn, press, BACK.
 *  - Nothing is written before a review the owner has seen and pressed Save on.
 *  - Editing needs the car known to stand still, and Park. Where the gearbox
 *    says nothing, or Neutral without ever having said Park (a manual one), the
 *    owner's word that it is parked does; in a gear nothing does. While the car
 *    moves only the summary shows.
 *  - The disk is only touched in work(), which main.cpp calls once the screen
 *    that says so is up. "Saved" is said after the store said so. */
#ifndef GARAGE_UI_NOTEBOOK_HPP
#define GARAGE_UI_NOTEBOOK_HPP

#include "app/car.hpp"
#include "app/standstill.hpp"
#include "core/book.hpp"
#include "store/store.hpp"
#include "ui/view.hpp"

namespace garage {

/* A tilt goes to the next section, OPTION to the settings and back. */
enum Key { kTurnLeft, kTurnRight, kPress, kBackKey, kTiltLeft, kTiltRight, kOptionKey };

struct DueRow {
  const Schedule* schedule;
  DueInfo due;
};

class Notebook {
 public:
  /* How long a review must have been on the screen before Save counts. */
  static const uint64_t kReviewMs = 400;

  explicit Notebook(Store& store);
  /* False without memory. Reads the book when `load` (never in a health
   * check: an empty book then, and nothing touches the disk). */
  bool start(bool load);

  /* Before anything else in each pass. `clock_day`: the system clock's date. */
  void tick(uint64_t now, Motion motion, int32_t clock_day);
  /* What the car says of itself, in each pass before tick(): its gearbox
   * and its odometer (Reading::none() without one). */
  void car(Gear gear, Reading odometer);
  /* Rows that fit the screen. */
  void set_rows(unsigned visible);
  const View& view();
  /* Changes with every change of what the screen shows... */
  uint32_t revision() const { return revision_; }
  /* ...and this when a press would mean something else (not for the focus). */
  uint32_t epoch() const { return epoch_; }
  /* view() of this moment is on the screen. */
  void presented();

  void key(Key key);
  /* A finger on focus slot `slot` of what is shown. */
  void tap(uint32_t slot);
  /* The application comes back to the front: nothing half done is kept. */
  void resumed();

  bool busy() const { return pending_ != kNothing; }
  void work();
  bool closing() const { return closing_; }
  /* True when settings still have to be written; `ending` also for a mileage
   * the car moved on to since the last save. */
  bool flush(bool ending = false);

  // For the phone's page.
  const Book& book() const { return book_; }
  Date today() const { return today_; }
  Motion motion() const { return motion_; }
  /* Which mileage the distances come from when it is not the car's of now:
   * "86,433 mi, read from the car 12/22/2026". Empty while it is. */
  const char* mileage_of(char* out, size_t size) const;
  bool usable() const { return usable_; }
  size_t due_count();
  const DueRow& due_at(size_t index) { return due_[index]; }
  /* Counts every change of the book or the date. */
  uint32_t data_revision() const { return data_revision_; }
  Loaded loaded() const { return loaded_; }
  /* The active car's mileage is being read from the car itself. */
  bool live() const { return book_.config.checked && offered() && !odd(); }
  /* The car gives a mileage, and the owner has not compared it yet, or it does
   * not follow from the last one. */
  bool unchecked() const { return offered() && (!book_.config.checked || odd()); }

 private:
  Notebook(const Notebook&);
  Notebook& operator=(const Notebook&);

  enum PageId {
    kHome,
    kSetup,
    kRecovery,
    kSchedule,
    kItem,
    kChoose,
    kLog,
    kTick,
    kJob,
    kReview,
    kParts,
    kPart,
    kPartGroupsPage,
    kPartPresets,
    kHistory,
    kRecord,
    kSettings,
    kItems,
    kCars,
    kMileage,
    kBackup,
    kHelp,
    kPicker
  };
  struct Frame {
    uint8_t page;
    uint32_t arg, focus, first;
    /* What the focus was on when it was last drawn: a list that is sorted anew
     * keeps the knob on the same job. */
    uint8_t on;  // a Command; kNoCommand: nothing to follow
    uint32_t on_arg, on_focus, on_revision;
  };
  enum Command {
    kNoCommand,
    // Looking
    kGo,
    kGoItem,
    kGoPart,
    kGoRecord,
    kCycleSchedule,
    kCyclePartFilter,
    kCycleHistoryKind,
    kCycleHistoryAction,
    kCycleHistoryTime,
    kHistoryOfItem,
    kHistoryOfPart,
    kReload,
    // Editing: gated
    kFirstEdit,
    kLogItem,
    kLogBundle,
    kToggleTick,
    kTicksDone,
    kCycleJobAction,
    kEditDate,
    kEditMileage,
    kCycleOrigin,
    kCyclePosition,
    kToReview,
    kSave,
    kChooseEvery,
    kChooseMonths,
    kChooseLead,
    kChooseLeadDays,
    kPickChoice,
    kPickCustom,
    kCycleResets,
    kToggleFavorite,
    kToggleOwnLead,
    kStopTracking,
    kToggleItem,
    kPickGroup,
    kPickPreset,
    kPartWork,
    kPartReplace,
    kPartRemove,
    kPartRefit,
    kPartOrigin,
    kPartPosition,
    kCorrect,
    kVoid,
    kCycleUnit,
    kCycleAccent,
    kCycleDateFormat,
    kToggleReminders,
    kMileageNow,
    kToggleFromCar,
    kMatches,
    kSwitchCar,
    kAddCar,
    kMakeBackup,
    kRestoreBackup,
    kFinishSetup,
    kUsePreviousCopy,
    kStartNew,
    kUseBackupInstead,
    kGoItems,
    kGoPartGroups
  };
  enum Choice { kEveryChoice, kMonthsChoice, kLeadChoice, kLeadDaysChoice };
  enum DialogId {
    kNoDialog,
    kParkedDialog,
    kMessageDialog,
    kLeaveDialog,
    kStopTrackingDialog,
    kVoidDialog,
    kLowMileageDialog,
    kMatchesDialog,
    kReplacedDialog,
    kSwitchDialog,
    kAddCarDialog,
    kRestoreDialog,
    kPreviousDialog,
    kStartNewDialog
  };
  enum Pending { kNothing, kWriteTxn, kWriteConfig, kWriteBackup, kReadBackup, kWriteRestored };
  enum PickerUse {
    kPickOdoNow,
    kPickJobOdo,
    kPickJobDate,
    kPickEvery,
    kPickMonths,
    kPickLead,
    kPickLeadDays
  };

  struct Draft {
    enum Kind { kJobs, kPartJob, kFit, kReplacePart, kRemovePart, kRefitPart, kCorrection } kind;
    uint32_t base;  // the stack's depth to go back to
    unsigned count;
    uint32_t items[kMaxTxnEvents];  // catalog ids, or one part's id
    uint8_t actions[kMaxTxnEvents];
    Part part;
    uint32_t link;  // the event corrected
    uint8_t event_kind;
    Reading odo;
    Date date;
    bool odo_set, date_set;
    bool odo_read;  // the mileage is the car's own reading
  };
  struct Picker {
    PickerUse use;
    bool date;
    int32_t value, least, most, step;
    Civil day;
    int field;    // the date's part, 0-2 in the order shown
    int button;   // -1: turning
    bool unsure;  // "Not sure" is offered
  };
  struct Rows;

  Frame& top() { return stack_[depth_ - 1]; }
  const Frame& top() const { return stack_[depth_ - 1]; }
  void push(PageId page, uint32_t arg = 0, uint32_t focus = 0);
  void pop();
  void cut(uint32_t depth);
  void changed(bool new_page);
  void data_changed();
  void saved_mileage();
  bool offered() const { return live_.known && book_.config.here == book_.config.active; }
  /* What the car says cannot have come from what the book has. */
  bool odd() const { return live_.known && !book_.car_odometer_fits(live_.mm, here_today_); }
  uint32_t live_km() const { return static_cast<uint32_t>(live_.mm / kMmPerKm); }
  void work_out_today();
  void take_reading();
  void compared(uint32_t km, bool replaced);
  void own_mileage(Mm mm);
  void entered(Mm mm, bool replaced);
  bool new_odometer(Mm mm, uint8_t source);
  void ask_replaced(uint32_t value, bool typed);
  /* The gearbox says that this is not parked. */
  bool in_gear() const { return gear_ == kInGear || (gear_ == kInNeutral && has_park_); }
  void say(uint8_t tone, const char* format, ...) __attribute__((format(printf, 3, 4)));
  void ask(DialogId id, uint32_t arg, const char* title, const char* yes, const char* format, ...)
      __attribute__((format(printf, 6, 7)));
  void answer(uint32_t button);

  void run(Command command, uint32_t arg);
  bool gate(Command command, uint32_t arg);
  bool editing() const;
  uint32_t first_open(uint32_t date_row) const;
  void fill_mileage();
  /* The tab that `page` is; -1. */
  static int section_of(uint8_t page);
  void open_section(unsigned section);
  bool on_section() const { return depth_ == 2 && section_of(top().page) >= 0; }
  void stop_editing();
  void edit_config();
  void after_page_change();

  void begin_draft(Draft::Kind kind);
  void save_draft();
  void void_record(uint32_t id);
  bool commit(const Txn& txn);
  void doubts(char* out, size_t size) const;

  void open_picker(PickerUse use);
  void turn_picker(int by);
  void press_picker();
  void take_picker(bool known);
  int32_t picker_step(int index) const;

  // Pages.
  void build();
  void build_home();
  void build_picker();
  void build_rows(Rows& r);
  void page_setup(Rows& r);
  void page_recovery(Rows& r);
  void page_schedule(Rows& r);
  void page_item(Rows& r);
  void page_choose(Rows& r);
  void page_log(Rows& r);
  void page_tick(Rows& r);
  void page_job(Rows& r);
  void page_review(Rows& r);
  void page_parts(Rows& r);
  void page_part(Rows& r);
  void page_part_groups(Rows& r);
  void page_part_presets(Rows& r);
  void page_history(Rows& r);
  void page_record(Rows& r);
  void page_settings(Rows& r);
  void page_items(Rows& r);
  void page_cars(Rows& r);
  void page_mileage(Rows& r);
  void page_backup(Rows& r);
  void page_help(Rows& r);

  void refresh_due();
  void refresh_history();
  void refresh_parts();
  Unit unit() const { return static_cast<Unit>(book_.config.settings.unit); }
  const char* event_name(const Event& e, char* out, size_t size) const;
  void card_item(uint16_t item, const DueInfo* due);
  void card_part(const Part& p, const Usage& u);
  void card_event(const Event& e);
  void card_draft();
  void card_line(const char* label, const char* format, ...) __attribute__((format(printf, 3, 4)));
  const char* as_of(char* out, size_t size) const;
  const char* date_text(const Date& d, char* out, size_t size) const;

  Store& store_;
  Book book_, spare_;
  Loaded loaded_;
  bool usable_;  // the book may be shown as the owner's

  uint64_t now_;
  Motion motion_;
  int32_t clock_day_;
  Date today_, here_today_;  // as the active car's book allows, and as that of the car itself does
  bool parked_;              // the owner said so, since the car last moved or was lost
  Gear gear_;
  bool has_park_;  // the gearbox was in Park once: it says so when it is
  Reading live_;   // what the car says now
  bool odd_told_;
  Mm saved_odo_;  // the car's mileage on the disk

  Frame stack_[12];
  uint32_t depth_;
  Draft draft_;
  Picker picker_;
  uint16_t home_items_[kHomeJobs];
  uint32_t home_jobs_;     // on the dashboard now
  uint32_t history_item_;  // 0: every one; bit 31: a part
  uint8_t schedule_filter_, part_filter_, history_kind_, history_action_, history_time_;

  DialogId dialog_;
  uint32_t dialog_arg_, dialog_focus_, dialog_buttons_;
  bool dialog_typed_;  // kReplacedDialog: the mileage was typed
  char dialog_title_[64], dialog_text_[240], dialog_yes_[24], dialog_no_[24];
  Command held_;  // waits for "I am parked"
  uint32_t held_arg_;

  char toast_[80];
  uint8_t toast_tone_;
  uint64_t toast_until_;

  Pending pending_;
  bool dirty_, mileage_back_, closing_;
  Config before_;  // the book's configuration before what is being saved
  uint32_t before_events_;

  unsigned visible_;
  uint32_t revision_, epoch_, shown_revision_, shown_epoch_, data_revision_;
  uint64_t shown_at_;
  bool built_;
  View view_;
  Command focus_command_;
  uint32_t focus_arg_;

  uint32_t due_revision_, history_revision_, parts_revision_;
  bool fitted_[kMaxParts];
  size_t due_count_;
  DueRow due_[kMaxSchedules];
  uint32_t history_count_;
  uint16_t history_[kMaxEvents];
  int32_t history_key_[kMaxEvents];
};

}  // namespace garage

#endif
