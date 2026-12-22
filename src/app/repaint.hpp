// SPDX-License-Identifier: MPL-2.0
/* A repaint that is true only for a frame that was shown, and what to do when
 * the display refuses one. From MEthanol (src/repaint.hpp), same author and
 * licence. */
#ifndef GARAGE_APP_REPAINT_HPP
#define GARAGE_APP_REPAINT_HPP

#include <stdint.h>

#include "nbt/ui/window.hpp"

namespace garage {

/* Only for a page that changed. The original NBT's window shows whole frames
 * drawn by the CPU, and Window::show does not tell what the display answered
 * there: the frame is drawn and posted here, and the answer counts. On NBT Evo
 * nobody can tell: NBT Manager's runner swaps the frame and returns nothing
 * (video_swap in the SDK's host_abi.h). There a drawn frame counts as shown. */
inline bool repaint(nbt::ui::Window& window, nbt::ui::Page& page, uint64_t now) {
  window.renderer().invalidate();
  const bool on_screen = window.has_window();
  if (on_screen && !window.video().cpu_only()) return window.show(page, now);
  if (on_screen) window.renderer().animate(page, now);
  nbt::ui::Area changed = {0, 0, 0, 0};
  if (!window.renderer().render(page, window.frame(), &changed) || changed.empty()) return false;
  if (!on_screen) return true;
  window.nav().configure_touch(window.renderer().row_height(), window.height() / 20,
                               window.width() / 4, 1000);
  return window.video().present_pixels(
      window.frame().pixels, static_cast<int>(window.frame().width),
      static_cast<int>(window.frame().height), window.frame().stride, nbt::app::kPixelsXrgb8888);
}

/* A display can refuse a frame for a moment (behind the reversing camera). It
 * is posted again a few times a second; after kTries in a row that is it. */
class RefusedFrames {
 public:
  static const uint64_t kGapMs = 250;
  static const unsigned kTries = 40;       // about 10 s
  static const unsigned kStartTries = 10;  // before READY, which has 5 s
  explicit RefusedFrames(unsigned tries) : limit_(tries), tries_(0), last_(0) {}
  /* After a refused frame: false once it is time to give up. */
  bool wait(uint64_t now) {
    if (!tries_ || now - last_ >= kGapMs) {
      ++tries_;
      last_ = now;
    }
    return tries_ < limit_;
  }
  bool due(uint64_t now) const { return tries_ && now - last_ >= kGapMs; }
  bool waiting() const { return tries_ != 0; }
  void shown() { tries_ = 0; }

 private:
  unsigned limit_, tries_;
  uint64_t last_;
};

/* Window::wait returns at once, each time, when a link was closed: a wait that
 * ended early and brought nothing is followed by a plain sleep. */
class InputWait {
 public:
  static const unsigned kWaitMs = 50, kNapMs = 25;
  InputWait() : early_(false) {}
  bool nap(bool input) {
    const bool rest = early_ && !input;
    early_ = false;
    return rest;
  }
  void waited(uint64_t start, uint64_t end) { early_ = end - start < kNapMs; }

 private:
  bool early_;
};

}  // namespace garage

#endif
