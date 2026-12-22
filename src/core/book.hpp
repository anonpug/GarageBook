// SPDX-License-Identifier: MPL-2.0
/* The owner's book: settings, vehicles, schedules, parts and the history.
 *
 * The history is append-only and is the source of truth. A correction or a
 * void is a new event that points at the one it replaces, which stays in the
 * book as it was written. Everything else about a job or a part (the last
 * service, whether a part is fitted, miles on it) is worked out from the
 * events, never stored. No I/O and no clock here: the date is passed in. */
#ifndef GARAGE_CORE_BOOK_HPP
#define GARAGE_CORE_BOOK_HPP

#include <stddef.h>
#include <stdint.h>

#include "core/catalog.hpp"
#include "core/date.hpp"
#include "core/distance.hpp"

namespace garage {

static const uint32_t kMaxEvents = 6000;
static const uint32_t kWarnEvents = 5500;  // the owner is told from here on
static const unsigned kMaxProfiles = 4;
static const unsigned kMaxSchedules = 160;
static const unsigned kMaxParts = 400;
static const unsigned kMaxTxnEvents = 8;
static const unsigned kMaxMonths = 240;

/* Where a mileage came from. Stored: never renumber. */
enum Source { kFromOwner = 1, kFromCar = 2 };
static const uint8_t kNoCar = 0xff;
/* The car counts whole kilometres and the owner may type miles: the same
 * moment can differ by this much. */
static const Mm kSameMm = 2 * kMmPerKm;

/* An odometer event says that the odometer itself was replaced or set anew: its
 * mileage is the first of the new count. Mileages from before and after it are
 * never compared with each other. */
enum EventKind { kServiceEvent = 1, kPartEvent = 2, kOdometerEvent = 3 };
static const unsigned kMaxSwaps = 16;  // of those in a book
enum LinkKind { kNoLink = 0, kCorrects = 1, kVoids = 2 };

struct Event {
  uint32_t id;    // rises through the book
  uint32_t txn;   // events saved together share it
  uint32_t item;  // a catalog id, a part's id, or 0 for the odometer
  uint32_t link;  // the event corrected or voided; 0 without one
  Reading odo;
  Date date;
  uint8_t profile;
  uint8_t kind;
  uint8_t action;
  uint8_t source;
  uint8_t link_kind;
};

struct Profile {
  bool used;
  /* The last mileage known for this car: worked out from the four below and
   * the records (Book::work_out_odometer), never stored. */
  Reading odo;
  Date odo_date;
  uint8_t odo_source;  // a Source
  /* The last mileage given for itself, by the owner or the car. A record from
   * the event `own_from` on that says more, and still counts, raises it: when
   * such a record is corrected or voided, what it raised goes with it. A
   * correction is as old as what it corrects. */
  Reading own;
  Date own_date;
  uint8_t own_source;
  uint32_t own_from;
  /* Mileages the car gave before this event were never compared with the
   * instrument cluster: they are shown, and nothing is worked out from them. */
  uint32_t car_from;
};

struct Schedule {
  uint16_t item;  // a catalog id
  uint8_t profile;
  bool tracked;  // false: hidden by the owner; its history stays
  bool favorite;
  uint8_t resets;   // actions that restart the interval, bits of Action
  Mm every;         // 0: no distance interval
  uint16_t months;  // 0: no calendar interval
  bool own_lead;    // the two below instead of the settings'
  Mm lead;
  uint16_t lead_days;
};

enum Origin { kOriginUnset = 0, kStock = 1, kAftermarket = 2 };
enum Position { kNoPosition = 0, kFront = 1, kRear = 2 };

struct Part {
  uint32_t id;
  uint8_t profile;
  uint8_t preset;
  uint8_t origin;
  uint8_t position;
};

enum DateFormat { kMonthFirst = 0, kDayFirst = 1, kIsoDate = 2 };
static const unsigned kAccents = 6;  // the book keeps the index: add at the end

struct Settings {
  uint8_t unit;  // a Unit
  uint8_t accent;
  uint8_t date_format;
  bool reminders;  // "Soon" is shown
  Mm lead;
  uint16_t lead_days;
  bool setup_done;
};

struct Config {
  uint64_t generation;  // raised by each save
  uint32_t next_event, next_txn, next_part;
  uint8_t active;  // a profile's index
  uint8_t here;    // the one this head unit is in, whose mileage it reads; kNoCar: by hand
  bool checked;    // the owner compared what the car says with the instrument cluster
  Settings settings;
  Profile profiles[kMaxProfiles];
  uint32_t schedule_count, part_count;
  Schedule schedules[kMaxSchedules];
  Part parts[kMaxParts];
};

/* One save: all of it or none. */
struct Txn {
  struct Item {
    uint8_t kind, action, link_kind;
    uint8_t source;  // of the mileage; 0: the owner
    uint32_t item;   // a catalog id or a part's id
    uint32_t link;
    bool new_part;  // `item` is the part this transaction adds
    Reading odo;
    Date date;
  };
  uint32_t id;
  uint8_t profile;
  Item items[kMaxTxnEvents];
  unsigned count;
  bool has_part;
  Part part;  // its id is given when it is applied
};

enum Applied { kApplied, kAlreadyApplied, kBookFull, kRefused };

/* What the schedule says about a job. In order of urgency. */
enum Status { kOverdue, kDueNow, kSoon, kUnknown, kNotDue, kTrackOnly };

/* Why the last job may not be the last, as bits. */
enum Doubt {
  kOrderDoubt = 1,  // a record that cannot be placed may be of a later one
  kSameDayDoubt =
      2  // one of the same day has no mileage: the date is right, the mileage may not be
};

struct DueInfo {
  Status status;
  bool partial;       // one of two thresholds could not be worked out
  bool unsure;        // a record without a date or mileage may be of a later job than `base`
  bool last_unsure;   // ...than `last`
  bool uncompared;    // the mileage of `base` came from the car before it was compared
  bool replaced;      // the odometer was replaced since `base`
  const Event* last;  // the newest job of any kind; NULL when none is recorded
  const Event* base;  // the one the interval runs from; NULL when none
  bool has_distance;  // due_at and left hold
  Mm due_at, left;    // left < 0: overdue by that much
  bool has_due_at;    // due_at holds though the mileage now is not known
  bool has_days;
  int32_t due_day, days_left;
  bool has_due_day;
};

/* Distance and time a part has been fitted, over each time it was fitted. */
struct Usage {
  bool fitted;        // now
  bool ever;          // a fitting is on record
  Mm distance;        // the sum of what is known
  bool any_distance;  // `distance` counts at least one fitting
  bool complete;      // every fitting's distance is known
  uint32_t clash;     // the first record that lies before the one it follows; 0
  Date since;         // the current fitting's date, or the last one's
  Reading since_odo;
  Date removed;
  unsigned fittings;
};

class Book {
 public:
  Book();
  ~Book();
  /* Room for the events; false without memory. Then a new, empty book. */
  bool init();
  void clear();
  void swap(Book& other);

  Config config;

  uint32_t event_count() const { return count_; }
  const Event& event(uint32_t index) const { return events_[index]; }
  /* NULL when there is none. */
  const Event* find_event(uint32_t id) const;
  /* Not corrected, voided, or itself a void. */
  bool current(uint32_t index) const { return state_[index].current; }
  bool replaced(uint32_t index, uint8_t* how) const;
  /* The event that corrected or voided this one; NULL. */
  const Event* replaced_by(uint32_t index) const;
  uint32_t index_of(const Event& e) const { return static_cast<uint32_t>(&e - events_); }

  Txn begin() const;  // an empty transaction for the active car
  Applied apply(const Txn& txn);
  /* Takes back everything after `count` events with the configuration as it
   * was: only for a save that failed. */
  void roll_back(const Config& before, uint32_t count);
  /* For the codec: one stored event, in order; false when it breaks a rule. */
  bool append_stored(const Event& e);
  /* For the codec: the rules that need the whole book. */
  bool consistent() const;

  Schedule* schedule(uint8_t profile, uint16_t item);
  const Schedule* schedule(uint8_t profile, uint16_t item) const;
  /* The existing one or a new one that only tracks; NULL when full. */
  Schedule* track(uint8_t profile, uint16_t item);
  const Part* part(uint32_t id) const;
  Part* part(uint32_t id);

  /* The last job that has one of `actions`; NULL. `doubt`, when given: bits of
   * Doubt (see Latest). */
  const Event* last_service(uint8_t profile, uint16_t item, uint8_t actions,
                            unsigned* doubt = NULL) const;
  DueInfo due(const Schedule& s, Date today) const;
  Usage usage(const Part& p) const;
  /* The part's newest fitting or removal that counts; NULL. */
  const Event* last_move_of(uint32_t part) const;
  /* For each part, in the order of config.parts, whether it is fitted now. */
  void fitted(bool* out) const;
  /* Whether voiding or correcting `e` leaves a history that makes sense. */
  bool may_void(uint32_t index) const;

  /* The active car's reading. False when `mm` is out of range. */
  bool confirm_odometer(Mm mm, Date date);
  /* What the car's own odometer says now, for the car it belongs to. True
   * when that changed the book. Records are never touched. */
  bool car_odometer(Mm mm, Date today);
  /* Whether the car's odometer can have gone from what the book knows to `mm`.
   * If not, one of the two is wrong and only the owner can tell which. */
  bool car_odometer_fits(Mm mm, Date today) const;
  /* The owner found `mm` on the instrument cluster too: it is taken, however
   * far it is from what was known, and the car is believed from now on. */
  bool check_odometer(Mm mm, Date today);
  /* The active car's odometer was replaced and starts at `mm`: a record of its
   * own, and the mileage from now on. */
  Applied replace_odometer(Mm mm, Date date, uint8_t source);
  /* Whether the active car has a record with a mileage. */
  bool has_mileages() const;
  /* How often the odometer had been replaced at a record, or at a new one of
   * `date`. Only mileages of the same count are comparable. */
  unsigned odometer_at(uint32_t index) const;
  unsigned odometer_at(uint8_t profile, Date date) const;
  unsigned odometer_now(uint8_t profile) const;
  /* Whether the mileage of a record, or of its correction, can still raise the
   * car's (see Profile). */
  bool may_raise(uint32_t index) const;
  /* The distance from a record to now; false when it cannot be told. */
  bool driven_since(uint32_t index, Mm* out) const;
  /* The records so far no longer raise the active car's mileage. */
  void keep_odometer();
  void work_out_odometer(uint8_t profile);

 private:
  friend class Latest;
  Book(const Book&);
  Book& operator=(const Book&);
  /* A record's mileage, when it may be worked with. */
  Reading usable(uint32_t index) const;
  unsigned count_swaps(uint8_t profile, Date date, uint32_t root, Reading* start) const;
  void set_odometer(uint8_t profile, Reading odo, Date date, uint8_t source);
  struct State {
    uint32_t root;         // index of the event first written
    uint32_t replaced_by;  // index + 1; 0: none
    bool current;
  };
  int find_index(uint32_t id) const;
  bool link_ok(const Event& e) const;
  bool event_ok(const Event& e) const;
  void push(const Event& e);
  /* The part's newest fitting or removal that counts; -1. */
  int last_move(uint32_t part) const;

  Event* events_;
  State* state_;
  uint32_t* order_;  // room for usage()
  uint32_t count_;
  uint32_t swaps_[kMaxSwaps];  // where the odometer events are, voided ones too
  unsigned swap_count_;
};

/* Finds the last of some jobs among records of which a date, a mileage or both
 * may be missing. Those with a date are in its order, those of one day in the
 * order of their mileage. One with only a mileage is later than all of them
 * when it says more than all of them; if the last of those has no mileage the
 * two cannot be compared, and it is unsure. A record with neither is taken as
 * older than what was written down after it; written down after the last job
 * known, it leaves that one unsure. */
class Latest {
 public:
  explicit Latest(const Book& book)
      : book_(book), dated_(-1), driven_(-1), bare_(-1), most_(-1), blank_(false) {}
  void add(uint32_t index);
  /* An event's index; -1 when there was none. */
  int get(unsigned* doubt) const;

 private:
  const Book& book_;
  bool further(int a, int b) const;  // by their mileages
  int dated_, driven_, bare_;        // the last of each kind of record
  int most_;                         // with a date, the one with the highest mileage
  bool blank_;                       // one of the day of dated_ has no mileage
};

bool reading_ok(const Reading& r);
bool date_ok(const Date& d);
bool schedule_ok(const Schedule& s);
bool settings_ok(const Settings& s);
void default_settings(Settings* s);

}  // namespace garage

#endif
