// SPDX-License-Identifier: MPL-2.0
/* Whether the car is known to stand still: NBT Manager's own rule for the
 * things it only does parked (its src/diag/standstill.cpp). iDrive's speed is
 * published with a sequence number about once a second. Standing still is a 0
 * whose sequence is new since the last look, at most kFreshMs ago, with no
 * other speed since. A value left from before, a stopped feed or no feed at
 * all is "not known", never "standing still". */
#ifndef GARAGE_APP_STANDSTILL_HPP
#define GARAGE_APP_STANDSTILL_HPP

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace garage {

enum Motion { kMotionUnknown, kStandingStill, kMoving };

class Standstill {
 public:
  static const uint64_t kFreshMs = 3000;
  static const uint64_t kSilentMs = 10000;
  Standstill() : sequence_(0), at_(0), sequenced_(false), known_(false), moving_(false) {}

  /* One look at the feed: `value` is NULL when nothing could be read. */
  void sample(const char* value, uint64_t sequence, uint64_t now) {
    if (!value) return;
    const bool fresh = sequenced_ && sequence != sequence_;
    sequenced_ = true;
    sequence_ = sequence;
    unsigned speed;
    if (!parse(value, &speed)) return;  // iDrive's "unknown": the last 0 ages
    if (speed) {
      known_ = moving_ = true;
      at_ = now;
    } else if (fresh) {
      known_ = true;
      moving_ = false;
      at_ = now;
    }
  }
  Motion motion(uint64_t now) const {
    if (!known_ || now < at_ || now - at_ > kFreshMs) return kMotionUnknown;
    return moving_ ? kMoving : kStandingStill;
  }
  /* The feed was heard, and has been silent for a while: iDrive has stopped
   * giving values, and those left behind are from before. False when no speed
   * ever came, which says nothing about the others. */
  bool silent(uint64_t now) const { return known_ && now >= at_ && now - at_ > kSilentMs; }
  /* The application stood aside: nothing seen before counts any more. */
  void forget() { *this = Standstill(); }

  /* {"speedActual":<0-65535>} and nothing else. */
  static bool parse(const char* value, unsigned* speed) {
    static const char kKey[] = "{\"speedActual\":";
    if (strncmp(value, kKey, sizeof(kKey) - 1)) return false;
    const char* p = value + sizeof(kKey) - 1;
    if (*p < '0' || *p > '9' || (*p == '0' && p[1] != '}')) return false;
    unsigned v = 0;
    for (; *p >= '0' && *p <= '9'; ++p) {
      v = v * 10 + static_cast<unsigned>(*p - '0');
      if (v > 65535) return false;
    }
    if (p[0] != '}' || p[1]) return false;
    *speed = v;
    return true;
  }

 private:
  uint64_t sequence_, at_;
  bool sequenced_, known_, moving_;
};

}  // namespace garage

#endif
