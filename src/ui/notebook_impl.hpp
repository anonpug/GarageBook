// SPDX-License-Identifier: MPL-2.0
/* Shared by notebook.cpp and pages.cpp only. */
#ifndef GARAGE_UI_NOTEBOOK_IMPL_HPP
#define GARAGE_UI_NOTEBOOK_IMPL_HPP

#include <stdio.h>
#include <string.h>

#include "ui/notebook.hpp"

namespace garage {

static const uint32_t kPartBit = 0x80000000u;
int date_part(uint8_t format, int field);

/* A page's rows as they are made: only those in sight are kept, and the
 * command of the focused one. */
struct Notebook::Rows {
  View& v;
  uint32_t focus, first, visible, n;
  Command command;
  uint32_t arg;
  ViewRow spare;

  Rows(View& view, const Frame& f, uint32_t shown)
      : v(view),
        focus(f.focus),
        first(f.first),
        visible(shown),
        n(0),
        command(kNoCommand),
        arg(0) {}
  bool wanted() const { return n == focus || (n >= first && n - first < visible); }
  void skip() { ++n; }
  ViewRow& add(Command c, uint32_t a, const char* text, bool enabled = true) {
    ViewRow& r = n >= first && n - first < visible ? v.rows[n - first] : spare;
    memset(&r, 0, sizeof(r));
    snprintf(r.text, sizeof(r.text), "%s", text);
    r.enabled = enabled;
    r.opens = c != kNoCommand && enabled;
    if (n == focus) {
      command = enabled ? c : kNoCommand;
      arg = a;
    }
    ++n;
    return r;
  }

 private:
  Rows(const Rows&);
  Rows& operator=(const Rows&);
};

}  // namespace garage

#endif
