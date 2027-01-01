// SPDX-License-Identifier: MPL-2.0
/* GarageBook as NBT Manager starts it: the bridge, the window, the first
 * frame, READY, then the loop. A health check draws an empty book off screen
 * and touches neither the data folder nor car data. */
#include <errno.h>
#include <string.h>
#include <time.h>

#include "app/back_link.hpp"
#include "app/car.hpp"
#include "app/car_clock.hpp"
#include "app/feed.hpp"
#include "app/phone.hpp"
#include "app/repaint.hpp"
#include "nbt/app/car_data.hpp"
#include "nbt/app/clock.hpp"
#include "nbt/app/lifecycle.hpp"
#include "nbt/app/log.hpp"
#include "nbt/ui/window.hpp"
#include "store/disk.hpp"
#include "ui/notebook.hpp"
#include "ui/paint.hpp"

namespace {

using garage::Notebook;
using nbt::app::log_info;
using nbt::app::monotonic_ms;

const uint64_t kSpeedMs = 250;      // between two looks at the speed
const uint64_t kOdometerMs = 1000;  // the odometer, once it is known
const uint64_t kGapMs = 3000;       // a loop that stood still this long was set aside
const uint64_t kSettleMs = 5000;    // settings are written after this long without input
// An entry in iDrive is often pushed twice. A push this soon after the page is
// up, or back, was made for iDrive, not for what the knob is on here.
const uint64_t kPushMs = 500;

void rest(unsigned ms) {
  const timespec delay = {0, static_cast<long>(ms) * 1000000L};
  nanosleep(&delay, NULL);  // cut short by a signal: only sooner
}

void apply_settings(const nbt::app::Lifecycle& lifecycle) {
  nbt::app::log_set_debug(!strcmp(lifecycle.settings().get("debug_log", "off"), "on"));
}

/* The date by the head unit's clock, in its own time zone when it has one, set
 * right by the car's, and the minute of that day; 0 and -1 when not known. */
int32_t clock_day(const garage::CarClock& car, uint64_t now, int32_t* minute = NULL) {
  const time_t t = time(NULL);
  struct tm local;
  if (minute) *minute = -1;
  if (t == static_cast<time_t>(-1) || !localtime_r(&t, &local)) return 0;
  const garage::Civil c = {local.tm_year + 1900, local.tm_mon + 1, local.tm_mday};
  if (!garage::civil_valid(c)) return 0;
  const int64_t seconds = car.time(garage::days_from_civil(c) * garage::kDaySeconds +
                                       local.tm_hour * 3600 + local.tm_min * 60 + local.tm_sec,
                                   now);
  if (minute) *minute = static_cast<int32_t>(seconds % garage::kDaySeconds / 60);
  return static_cast<int32_t>(seconds / garage::kDaySeconds);
}

/* What GarageBook reads of the car: the odometer, its clock, and the speed only
 * to tell that values still come. */
class Car {
 public:
  Car() : granted_(false), looked_(false), at_(0), odometer_at_(0) {}
  void start() {
    granted_ = car_.init();
    log_info("car data %s", granted_ ? "available" : "not granted: mileage by hand");
  }
  void look(uint64_t now) {
    if (!granted_ || (looked_ && now - at_ < kSpeedMs)) return;
    char value[201];
    uint64_t sequence = 0;
    if (car_.read("driving.speedActual", value, sizeof(value), &sequence))
      feed_.sample(value, sequence, now);
    const bool known = odometer_.reading().known;
    if (car_.read("vehicle.time", value, sizeof(value), &sequence))
      clock_.sample(value, sequence, now);
    if (!known || now - odometer_at_ >= kOdometerMs) {
      odometer_at_ = now;
      odometer_.sample(car_.read("driving.odometer", value, sizeof(value), NULL) ? value : NULL);
      if (known != odometer_.reading().known)
        log_info("the car %s", known ? "no longer gives its mileage" : "gives its mileage");
    }
    looked_ = true;
    at_ = now;
  }
  garage::Reading odometer(uint64_t now) const {
    return feed_.silent(now) ? garage::Reading::none() : odometer_.reading();
  }
  const garage::CarClock& clock() const { return clock_; }
  void forget() {
    feed_.forget();
    clock_.forget();
    odometer_.forget();
  }

 private:
  nbt::app::CarData car_;
  garage::Feed feed_;
  garage::CarClock clock_;
  garage::Odometer odometer_;
  bool granted_, looked_;
  uint64_t at_, odometer_at_;
};

/* False for a move GarageBook has no use for. */
bool to_key(nbt::ui::NavKey from, garage::Key* to) {
  switch (from) {
    case nbt::ui::kNavPrev:
    case nbt::ui::kNavUp:
    case nbt::ui::kNavPageUp:
      *to = garage::kTurnLeft;
      return true;
    case nbt::ui::kNavNext:
    case nbt::ui::kNavDown:
    case nbt::ui::kNavPageDown:
      *to = garage::kTurnRight;
      return true;
    case nbt::ui::kNavLeft:
      *to = garage::kTiltLeft;
      return true;
    case nbt::ui::kNavRight:
      *to = garage::kTiltRight;
      return true;
    case nbt::ui::kNavSelect:
      *to = garage::kPress;
      return true;
    case nbt::ui::kNavBack:
      *to = garage::kBackKey;
      return true;
    case nbt::ui::kNavOption:
      *to = garage::kOptionKey;
      return true;
    default:
      return false;
  }
}

class App {
 public:
  App(nbt::app::Lifecycle& lifecycle, nbt::ui::Window& window, garage::Disk& disk)
      : lifecycle_(lifecycle),
        window_(window),
        back_(window),
        store_(disk),
        book_(store_),
        phone_on_(false),
        drawn_(0),
        up_(0),
        due_(true),
        refused_(garage::RefusedFrames::kTries) {}

  bool start(bool load) {
    if (!book_.start(load)) return false;
    book_.set_rows(garage::kPanelRows);
    if (load) {
      log_info("book: %s, %u records", loaded_name(),
               static_cast<unsigned>(book_.book().event_count()));
      car_.start();
      phone_on_ = phone_.start();
      log_info("phone page %s", phone_on_ ? "on" : "off");
    }
    const uint64_t now = monotonic_ms();
    book_.tick(now, clock_day(car_.clock(), now));
    return true;
  }
  /* Draws what the book shows now. */
  bool draw(uint64_t now) {
    const garage::View& v = book_.view();
    if (!garage::repaint(window_, painter_.page(v), now)) return false;
    drawn_ = book_.revision();
    due_ = false;
    book_.presented();
    return true;
  }
  int run();

 private:
  const char* loaded_name() const {
    static const char* const kNames[] = {
        "loaded",    "first run", "damaged, copy loaded", "damaged", "from a newer version",
        "unreadable"};
    return kNames[book_.loaded()];
  }
  void input(const nbt::ui::NavEvent& event, uint32_t epoch, uint64_t now);
  void write();
  /* What is drawn is not what the book shows, or the display lost it. */
  bool stale() const { return due_ || drawn_ != book_.revision(); }

  nbt::app::Lifecycle& lifecycle_;
  nbt::ui::Window& window_;
  garage::BackLink back_;
  garage::Store store_;
  Notebook book_;
  garage::Painter painter_;
  garage::Phone phone_;
  bool phone_on_;
  Car car_;
  uint32_t drawn_;
  uint64_t up_;  // since when the page is on screen: the start, or back from behind iDrive
  bool due_;
  garage::RefusedFrames refused_;
};

void App::input(const nbt::ui::NavEvent& event, uint32_t epoch, uint64_t now) {
  // Nobody sees what a move would do. Holding BACK still closes (run()).
  if (refused_.waiting()) return;
  const bool acts = event.key == nbt::ui::kNavSelect || event.key == nbt::ui::kNavTap ||
                    event.key == nbt::ui::kNavHold;
  if (acts && now - up_ < kPushMs) return;
  // A press right after a turn means what the turn chose: that is shown first.
  // On a page that came up in this same batch it is dropped (Notebook::key).
  if (acts && stale() && book_.epoch() == epoch) draw(now);
  if (event.key == nbt::ui::kNavTap || event.key == nbt::ui::kNavHold) {
    const int slot =
        garage::Painter::hit(book_.view(), window_.width(), window_.height(), event.x, event.y);
    if (slot >= 0) book_.tap(static_cast<uint32_t>(slot));
    return;
  }
  garage::Key key;
  if (to_key(event.key, &key)) book_.key(key);
}

/* The disk can take its time: the heartbeat goes on meanwhile. */
void App::write() {
  const nbt::app::Lifecycle::Beat beat(lifecycle_);
  const uint64_t from = monotonic_ms();
  book_.work();
  nbt::app::log_debug("disk work took %u ms", static_cast<unsigned>(monotonic_ms() - from));
}

int App::run() {
  window_.observe(&back_);
  garage::InputWait idle;
  uint64_t passed = monotonic_ms(), touched = passed;
  up_ = passed;
  bool phone_failed = false;
  while (!lifecycle_.stopping()) {
    const uint64_t now = monotonic_ms();
    bool changed = false;
    lifecycle_.tick(now, "Service book", &changed);
    if (lifecycle_.stopping()) break;
    if (changed) apply_settings(lifecycle_);
    // Back from behind iDrive: what was seen and said before does not count.
    const bool shown = lifecycle_.consume_show_requested();
    if (shown || now - passed > kGapMs) {
      car_.forget();
      book_.resumed();
      due_ = true;
      up_ = now;
    }
    passed = now;

    window_.poll(now);
    car_.look(now);
    book_.car(car_.odometer(now));
    int32_t minute;
    const int32_t today = clock_day(car_.clock(), now, &minute);
    book_.tick(now, today);
    bool input_came = false;
    const uint32_t epoch = book_.epoch();
    for (nbt::ui::NavEvent event; window_.next(now, &event);) {
      input_came = true;
      touched = now;
      if (event.key == nbt::ui::kNavQuit) {
        log_info("BACK held: closing");
        lifecycle_.request_stop();
        break;
      }
      input(event, epoch, now);
      if (book_.closing()) {
        log_info("BACK: closing");
        lifecycle_.request_stop();
        break;
      }
    }
    if (lifecycle_.stopping()) break;
    if (!book_.busy() && now - touched >= kSettleMs) book_.flush();

    if (refused_.waiting() ? refused_.due(now) : stale()) {
      if (draw(now)) {
        refused_.shown();
      } else if (!refused_.wait(now)) {
        log_info("the display refuses every frame: closing");
        break;
      }
    }
    if (book_.busy() && !refused_.waiting()) {
      write();
      passed = monotonic_ms();
      continue;  // what came of it is shown at once
    }
    if (phone_on_ && !phone_.update(book_, now, minute) && !phone_failed) {
      phone_failed = true;
      log_info("the phone page could not be written");
    }
    if (idle.nap(input_came)) {
      rest(garage::InputWait::kNapMs);
    } else {
      const uint64_t start = monotonic_ms();
      window_.wait(garage::InputWait::kWaitMs);
      idle.waited(start, monotonic_ms());
    }
  }
  if (book_.flush(true)) write();  // settings changed a moment ago, or the mileage
  window_.observe(NULL);
  return refused_.waiting() ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
  nbt::app::log_init("garagebook");
  nbt::app::Lifecycle lifecycle;
  const int started = lifecycle.init(argc, argv);
  if (started != 0) return started;
  nbt::app::log_install_crash_handlers();
  apply_settings(lifecycle);
  const bool check = lifecycle.is_check_mode();

  nbt::ui::Window window;
  const nbt::ui::WindowConfig look = {"GarageBook", 0, 0, false, NULL, 0};
  if (!window.open(lifecycle, look)) {
    log_info("no window");
    return 1;
  }
  garage::DataDir disk;
  if (!check && !disk.open(lifecycle.data_dir()))
    log_info("no data folder: the book cannot be read");
  App* app = new App(lifecycle, window, disk);  // large: not on the stack
  int result = 1;
  bool ok = app->start(!check);
  if (!ok) log_info("no memory for the book");
  garage::RefusedFrames first(garage::RefusedFrames::kStartTries);
  while (ok && !app->draw(monotonic_ms())) {
    ok = !check && first.wait(monotonic_ms()) && !lifecycle.stopping();
    if (ok)
      rest(garage::RefusedFrames::kGapMs);
    else
      log_info("the first frame could not be shown");
  }
  if (ok && lifecycle.send_ready()) {
    log_info("ready, %dx%d, caps %s", window.width(), window.height(), lifecycle.bridge_caps());
    if (check) {
      while (!lifecycle.stopping()) {
        lifecycle.tick(monotonic_ms(), "Service book", NULL);
        rest(250);
      }
      result = 0;
    } else {
      result = app->run();
    }
  }
  delete app;
  window.close();
  lifecycle.close_fds();
  return result;
}
