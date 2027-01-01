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
static const unsigned kTabs = 5;       // the sections, along the top
static const uint32_t kTabSlot = 100;  // tap() slots of the tabs

/* The dashboard's places for the knob, and tap()'s slots there: the buttons
 * first, then the odometer, then the jobs. */
static const unsigned kHomeButtons = 5;
static const uint32_t kOdometerSlot = kHomeButtons;
static const uint32_t kFirstJobSlot = kHomeButtons + 1;
static const unsigned kHomeJobs = 4;

enum Layout { kHomeLayout, kRowsLayout, kPickerLayout };
enum Tone { kPlain, kMuted, kAccent, kGood, kWarn, kBad };
/* The small drawings: one for each group of jobs (kEngine...), in its order. */
enum Icon {
  kNoIcon,
  kEngineIcon,
  kDrivetrainIcon,
  kBrakesIcon,
  kTiresIcon,
  kElectricalIcon,
  kGeneralIcon,
  kPartIcon
};

struct ViewRow {
  char text[64];
  char detail[96];
  char value[56];
  char brief[48];  // for a value that does not fit beside the text; may be empty
  uint8_t tone;    // the value's
  uint8_t icon;
  bool enabled;  // false: greyed, a press does nothing
  bool action;   // something done at once: drawn as a button
  uint8_t tick;  // 0 none, 1 empty box, 2 ticked
};

struct ViewJob {
  char name[40];
  char left[48];
  char brief[48];  // the same in fewer words, for beside a long name
  uint8_t icon, tone;
  int16_t used;  // of the interval, in thousandths; -1: not known
};

/* The panel beside the rows: a record card of what the knob is on. */
struct ViewCard {
  bool shown;
  uint8_t icon, tone;  // the tone of `big` and its bar
  char title[64];
  char big[24];
  int16_t used;  // as ViewJob's
  struct Line {
    char label[16], value[40];
  } lines[5];
  uint32_t line_count;
  char text[200];
  uint8_t text_tone;
};

struct View {
  uint8_t layout;
  uint8_t accent;
  char title[48];
  char status[80];  // the dashboard's top right
  uint8_t status_tone;
  char odo[32];                // over every page
  char note[200], note2[200];  // on the panel when there is no card
  uint8_t note_tone, note2_tone;
  int8_t section;  // the tab of what is shown; -1: none
  char footer[96];
  char keys[64];
  bool locked;  // the book is read only

  uint32_t row_total, row_first, row_count, focus;
  ViewRow rows[kViewRows];
  ViewCard card;

  struct Home {
    ViewJob jobs[kHomeJobs];
    uint32_t job_count;
    char empty[2][64];  // instead of jobs
    char digits[12];    // the odometer's; empty: not known
    char unit[8];
    char odo_line[48];
    uint8_t last_icon;  // the job done last
    bool last_unsure;   // the last one known: another may be later
    char last[3][56];
    char buttons[kHomeButtons][20];
    bool enabled[kHomeButtons];
  } home;

  struct {
    char label[96];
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
