// SPDX-License-Identifier: MPL-2.0
/* What one screen shows, as plain text and numbers: the notebook fills it, the
 * painter draws it. No LVGL, so the screens are tested without a display.
 * Zeroed before it is filled: two equal screens are equal bytes. */
#ifndef GARAGE_UI_VIEW_HPP
#define GARAGE_UI_VIEW_HPP

#include <stddef.h>
#include <stdint.h>

namespace garage {

static const unsigned kViewRows = 10;
static const unsigned kHomeButtons = 6;
static const unsigned kTabs = 5;       // the sections, left of the rows
static const uint32_t kTabSlot = 100;  // tap() slots of the tabs
static const int kGaugeTicks = 42;

enum Layout { kHomeLayout, kRowsLayout, kPickerLayout };
enum Tone { kPlain, kMuted, kAccent, kGood, kWarn, kBad };

struct ViewRow {
  char text[64];
  char detail[96];
  char value[56];
  uint8_t tone;  // the value's
  bool enabled;  // false: greyed, a press does nothing
  bool opens;    // a chevron: a press opens or changes something
  bool action;   // something done at once: drawn as a button
  uint8_t tick;  // 0 none, 1 empty box, 2 ticked
};

struct View {
  uint8_t layout;
  uint8_t accent;
  char title[48];
  char status[80];  // the dashboard's top right
  char note[96];    // the two lines over the rows; a message takes the second
  char note2[96];
  uint8_t note_tone, note2_tone;
  int8_t section;  // the tab of what is shown; -1: none
  bool tabs;       // the knob is on the tabs, not on the rows
  char footer[96];
  char keys[64];
  bool locked;  // the footer starts with a lock

  uint32_t row_total, row_first, row_count, focus;
  ViewRow rows[kViewRows];

  struct {
    char name[48];  // the next job
    char big[16];   // in the gauge: how much is left or over
    char unit[16];
    char state[32];
    uint8_t tone;
    int32_t ticks;  // of kGaugeTicks: what is left of the interval
    char odo[32];
    char odo_line[40];
    char counts[4][8];
    uint8_t count_tones[4];
    char buttons[kHomeButtons][20];
    bool enabled[kHomeButtons];
    bool passive;  // no button at all: the car moves
  } home;

  struct {
    char label[96];
    char help[96];
    struct Segment {
      char text[8];
      uint8_t state;  // 0 plain, 1 being turned, 2 leading zero
    } segments[12];
    uint32_t segment_count;
    char unit[8];
    char buttons[3][20];
    uint32_t button_count;
    int32_t button;  // the focused one; -1 while a segment is turned
  } picker;

  struct {
    bool shown;
    char title[64];
    char text[240];
    char buttons[3][24];
    uint32_t button_count;
    uint32_t focus;
  } dialog;

  char toast[80];
  uint8_t toast_tone;
};

}  // namespace garage

#endif
