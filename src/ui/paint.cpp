// SPDX-License-Identifier: MPL-2.0
#include "ui/paint.hpp"

#include <algorithm>
#include <stdio.h>
#include <string.h>

#include "core/book.hpp"
#include "nbt/ui/draw.hpp"
#include "nbt/ui/fonts.hpp"

namespace garage {
namespace {

using nbt::ui::Fonts;
namespace draw = nbt::ui::draw;

const uint32_t kBg = 0x0d1013, kPanel = 0x1a1f23, kInset = 0x22282c, kField = 0x23292e,
               kStroke = 0x3f484f, kWhite = 0xeff3f7, kGrey = 0xa6b0b9, kCyan = 0x74cdef,
               kGreen = 0x9ee0a3, kAmber = 0xffb454, kRed = 0xef7777;
const lv_text_align_t kLeft = LV_TEXT_ALIGN_LEFT, kRight = LV_TEXT_ALIGN_RIGHT,
                      kCenter = LV_TEXT_ALIGN_CENTER;

struct Box {
  int x, y, w, h;
  bool has(double px, double py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// Where a finger can land, on the 1280 x 480 layout.
Box home_button(unsigned i) {
  const Box b = {36 + 244 * static_cast<int>(i), 368, 232, 56};
  return b;
}
const Box kJobs = {36, 60, 770, 300}, kOdometer = {822, 60, 422, 142}, kLast = {822, 214, 422, 146};
Box home_job(unsigned i) {
  const Box b = {44, 108 + 61 * static_cast<int>(i), 754, 59};
  return b;
}
Box tab(unsigned i) {
  const Box b = {36 + 188 * static_cast<int>(i), 10, 184, 42};
  return b;
}
const Box kList = {36, 60, 776, 364}, kCard = {824, 60, 420, 364}, kWide = {36, 60, 1208, 364};
const int kFirstRow = 134, kRowStep = 42;
Box row(unsigned i) {
  const Box b = {44, kFirstRow - 20 + kRowStep * static_cast<int>(i), 752, 40};
  return b;
}
Box picker_button(unsigned i) {
  const Box b = {66 + 264 * static_cast<int>(i), 350, 250, 54};
  return b;
}
const Box kDialog = {290, 96, 700, 288};
Box dialog_button(unsigned i, unsigned count) {
  const Box b = {count == 1 ? 510 : 320 + 330 * static_cast<int>(i), 316, count == 1 ? 260 : 310,
                 54};
  return b;
}

/* MEthanol's scaling: one factor, but the full height on a panel that is
 * less wide than the layout. */
struct Fit {
  double x, y;
  int ox, oy;
  bool compact;
  Fit(int width, int height) {
    const double sx = width / 1280.0, sy = height / 480.0;
    x = std::min(sx, sy);
    compact = width >= height && width * 10 < height * 24;
    y = compact ? sy : x;
    ox = (width - static_cast<int>(1280 * x)) / 2;
    oy = (height - static_cast<int>(480 * y)) / 2;
  }
  int px(double v) const { return static_cast<int>(v * x + 0.5); }
  int py(double v) const { return static_cast<int>(v * y + 0.5); }
};

Fonts fonts_for(const Fit& fit, const Fonts& given) {
  if (!fit.compact) return given;
  const Fonts small = nbt::ui::fonts(nbt::ui::language(), 1),
              large = nbt::ui::fonts(nbt::ui::language(), 2);
  Fonts out = small;
  out.line = small.item;
  out.item = small.title;
  out.title = large.item;
  return out;
}

/* The small drawings, on a field of 28 x 28 units. */
class Pen {
 public:
  Pen(lv_layer_t* layer, lv_obj_t* obj, const lv_area_t& area, lv_color_t color)
      : layer_(layer),
        obj_(obj),
        x_(area.x1),
        y_(area.y1),
        unit_((area.x2 - area.x1 + 1) / 28.0),
        color_(color) {}
  void line(double x1, double y1, double x2, double y2, double width = 2.2) {
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.base.obj = obj_;
    d.color = color_;
    d.width = size(width);
    d.round_start = d.round_end = 1;
    d.p1.x = x_ + static_cast<lv_value_precise_t>(x1 * unit_);
    d.p1.y = y_ + static_cast<lv_value_precise_t>(y1 * unit_);
    d.p2.x = x_ + static_cast<lv_value_precise_t>(x2 * unit_);
    d.p2.y = y_ + static_cast<lv_value_precise_t>(y2 * unit_);
    lv_draw_line(layer_, &d);
  }
  void arc(double x, double y, double radius, double width = 2.2, int from = 0, int to = 360) {
    lv_draw_arc_dsc_t d;
    lv_draw_arc_dsc_init(&d);
    d.base.obj = obj_;
    d.color = color_;
    d.width = size(width);
    d.center.x = x_ + static_cast<int>(x * unit_ + 0.5);
    d.center.y = y_ + static_cast<int>(y * unit_ + 0.5);
    d.radius = static_cast<uint16_t>(size(radius));
    d.start_angle = from;
    d.end_angle = to;
    lv_draw_arc(layer_, &d);
  }
  void frame(double x1, double y1, double x2, double y2) {
    line(x1, y1, x2, y1), line(x2, y1, x2, y2), line(x2, y2, x1, y2), line(x1, y2, x1, y1);
  }

 private:
  int size(double v) const { return std::max(static_cast<int>(v * unit_ + 0.5), 1); }
  lv_layer_t* layer_;
  lv_obj_t* obj_;
  int x_, y_;
  double unit_;
  lv_color_t color_;
};

void paint_icon(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_current_target_obj(e);
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  Pen pen(lv_event_get_layer(e), obj, area, lv_obj_get_style_text_color(obj, LV_PART_MAIN));
  switch (*static_cast<const uint8_t*>(lv_event_get_user_data(e))) {
    case kEngineIcon:  // a drop of oil
      pen.arc(14, 17.5, 8.5, 2.2, 330, 210);
      pen.line(14, 3, 7.3, 13.4), pen.line(14, 3, 20.7, 13.4);
      pen.arc(14, 17.5, 5, 1.6, 30, 90);
      break;
    case kDrivetrainIcon: {  // a gear wheel
      static const double kTeeth[8][2] = {{1, 0},  {.707, .707},   {0, 1},  {-.707, .707},
                                          {-1, 0}, {-.707, -.707}, {0, -1}, {.707, -.707}};
      for (int i = 0; i < 8; ++i)
        pen.line(14 + 8.5 * kTeeth[i][0], 14 + 8.5 * kTeeth[i][1], 14 + 11 * kTeeth[i][0],
                 14 + 11 * kTeeth[i][1], 3.4);
      pen.arc(14, 14, 9);
      pen.arc(14, 14, 3.8);
      break;
    }
    case kBrakesIcon:  // a disc and its caliper
      pen.arc(14, 14, 10);
      pen.arc(14, 14, 4);
      pen.arc(14, 14, 13, 5, 305, 55);
      break;
    case kTiresIcon:
      pen.arc(14, 14, 12.5, 5);
      pen.arc(14, 14, 3);
      break;
    case kElectricalIcon:  // a battery
      pen.frame(3, 8, 25, 23);
      pen.line(8, 5, 10, 5, 3), pen.line(18, 5, 20, 5, 3);
      pen.line(7, 15.5, 11, 15.5), pen.line(17, 15.5, 21, 15.5), pen.line(19, 13.5, 19, 17.5);
      break;
    case kPartIcon:  // a nut
      pen.line(8, 3.6, 20, 3.6), pen.line(20, 3.6, 26, 14), pen.line(26, 14, 20, 24.4);
      pen.line(20, 24.4, 8, 24.4), pen.line(8, 24.4, 2, 14), pen.line(2, 14, 8, 3.6);
      pen.arc(14, 14, 5.5);
      break;
    default:  // a page of the book
      pen.frame(5, 3, 23, 25);
      pen.line(10, 10, 18, 10), pen.line(10, 15, 18, 15), pen.line(10, 20, 15, 20);
      break;
  }
}

/* GarageBook's own mark, the one of release/icon.png: a service book with a
 * wrench on its cover, on the orange tile. */
const Box kLogo = {36, 9, 34, 34};
void paint_logo(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_current_target_obj(e);
  lv_layer_t* layer = lv_event_get_layer(e);
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  const double unit = (area.x2 - area.x1 + 1) / 28.0;
  const lv_color_t orange = lv_color_hex(0xe05a13);
  lv_draw_fill_dsc_t fill;
  lv_draw_fill_dsc_init(&fill);
  fill.base.obj = obj;
  fill.color = orange;
  fill.radius = static_cast<int32_t>(5.6 * unit + 0.5);
  lv_draw_fill(layer, &fill, &area);
  const lv_area_t book = {area.x1 + static_cast<int>(6.5 * unit + 0.5),
                          area.y1 + static_cast<int>(4 * unit + 0.5),
                          area.x1 + static_cast<int>(21.5 * unit + 0.5) - 1,
                          area.y1 + static_cast<int>(24 * unit + 0.5) - 1};
  fill.color = lv_color_hex(kWhite);
  fill.radius = static_cast<int32_t>(1.5 * unit + 0.5);
  lv_draw_fill(layer, &fill, &book);
  Pen pen(layer, obj, area, orange);
  pen.line(9.4, 4.6, 9.4, 23.4, 1);  // the spine
  pen.line(13.2, 17.4, 16.6, 12, 2);
  pen.arc(12.8, 18, 2.2, 1.6);
  pen.arc(17.2, 10.6, 3, 1.9, 350, 250);  // the jaw, open to the upper right
}

class Canvas {
 public:
  bool ok;
  const Fit fit;
  const Fonts fonts;

  Canvas(lv_obj_t* screen, int width, int height, const Fonts& given,
         void (*cut)(const char*, int32_t, int32_t))
      : ok(true), fit(width, height), fonts(fonts_for(fit, given)), screen_(screen), cut_(cut) {
    ok = draw::box(screen, 0, 0, width, height, kBg, LV_OPA_COVER, 0) != NULL;
  }

  void box(int x, int y, int w, int h, uint32_t color, int radius) {
    const int ww = fit.px(x + w) - fit.px(x), hh = fit.py(y + h) - fit.py(y);
    if (ww < 1 || hh < 1) return;
    ok = draw::box(screen_, fit.ox + fit.px(x), fit.oy + fit.py(y), ww, hh, color, LV_OPA_COVER,
                   fit.px(radius)) &&
         ok;
  }
  void outlined(const Box& b, uint32_t fill, uint32_t stroke, int edge) {
    box(b.x, b.y, b.w, b.h, stroke, edge > 2 ? 3 : 5);
    box(b.x + edge, b.y + edge, b.w - 2 * edge, b.h - 2 * edge, fill, edge > 2 ? 3 : 4);
  }
  /* One line centred on `y`; the x and width in pixels of the scaled layout. */
  void text_px(int x, int y, int width, const char* text, uint32_t color, const lv_font_t* font,
               lv_text_align_t align) {
    if (!text[0]) return;
    // A few pixels too long: its letters stand one closer, before it ends in dots.
    const int needs = draw::text_width(text, font), between = static_cast<int>(strlen(text)) - 1;
    const bool closer = needs > width && needs - between <= width;
    if (cut_ && needs > width && !closer) cut_(text, needs, width);
    lv_obj_t* label = draw::label(screen_, text, font, color, fit.ox + x,
                                  fit.oy + fit.py(y) - lv_font_get_line_height(font) / 2, width);
    if (!label) {
      ok = false;
      return;
    }
    lv_obj_set_style_text_align(label, align, 0);
    if (closer) lv_obj_set_style_text_letter_space(label, -1, 0);
  }
  void text(int x, int y, int w, const char* s, uint32_t color, const lv_font_t* font,
            lv_text_align_t align) {
    text_px(fit.px(x), y, fit.px(w), s, color, font, align);
  }
  int width(const char* s, const lv_font_t* font) const { return draw::text_width(s, font); }
  /* `s` with its lines ended at spaces only. LVGL breaks a line after a comma, a
   * dot or a hyphen as well, and so inside a number or a date: "86," "433 mi". */
  struct Lines {
    char text[256];
    int count;
    Lines(const Canvas& c, const char* s, int room) : count(1) {
      snprintf(text, sizeof(text), "%s", s);
      char *line = text, *space = NULL;
      for (char* p = text;; ++p) {
        const char end = *p;
        if (end && end != ' ') continue;
        *p = 0;
        const bool over = c.width(line, c.fonts.line) > room;
        *p = end;
        if (over && space) {
          *space = '\n';
          line = space + 1;
          ++count;
        }
        if (!end) break;
        space = p;
      }
    }
  };
  int lines(const char* s, int w) const { return Lines(*this, s, fit.px(w)).count; }
  void paragraph(int x, int y, int w, const char* s, uint32_t color, int lines) {
    const Lines wrapped(*this, s, fit.px(w));
    if (cut_ && wrapped.count > lines) cut_(s, wrapped.count, lines);
    ok = draw::paragraph(screen_, wrapped.text, fonts.line, color, fit.ox + fit.px(x),
                         fit.oy + fit.py(y), fit.px(w), lines) &&
         ok;
  }
  /* The box to tick, centred on `y`: as high as it is wide on every screen. */
  void tick_box(int x, int y, bool ticked, uint32_t accent) {
    const int size = fit.px(18), edge = std::max(fit.px(2), 1);
    const int left = fit.ox + fit.px(x), top = fit.oy + fit.py(y) - size / 2;
    ok = draw::box(screen_, left, top, size, size, ticked ? accent : kGrey, LV_OPA_COVER,
                   fit.px(3)) &&
         ok;
    if (ticked) return;
    ok = draw::box(screen_, left + edge, top + edge, size - 2 * edge, size - 2 * edge, kPanel,
                   LV_OPA_COVER, fit.px(2)) &&
         ok;
  }
  void logo() { art(kLogo, paint_logo, NULL, 0); }
  /* Centred on `y`; the left edge at `x`, `size` across. */
  void icon(int x, int y, int size, uint8_t which, uint32_t color) {
    static const uint8_t kWhich[] = {kNoIcon,    kEngineIcon,     kDrivetrainIcon, kBrakesIcon,
                                     kTiresIcon, kElectricalIcon, kGeneralIcon,    kPartIcon};
    if (!which || which >= sizeof(kWhich)) return;
    const Box b = {x, y - size / 2, size, size};
    // LVGL keeps the pointer: a constant, never something of the view's.
    art(b, paint_icon, &kWhich[which], color);
  }
  /* How much of an interval is used. */
  void bar(int x, int y, int w, int h, int used, uint32_t color) {
    box(x, y, w, h, kStroke, h / 2);
    if (used > 0) box(x, y, std::max(w * used / 1000, h), h, color, h / 2);
  }
  /* The larger font where the text fits it. */
  const lv_font_t* fitting(const char* s, int w, const lv_font_t* large, const lv_font_t* small) {
    return width(s, large) <= fit.px(w) ? large : small;
  }
  void button(const Box& b, const char* label, bool focus, bool enabled,
              uint32_t stroke = kStroke) {
    outlined(b, kField, stroke, 2);
    if (focus) {
      box(b.x + 4, b.y + 4, b.w - 8, b.h - 8, enabled ? kCyan : kGrey, 4);
      box(b.x + 7, b.y + 7, b.w - 14, b.h - 14, kField, 3);
    }
    text(b.x, b.y + b.h / 2, b.w, label, enabled ? kWhite : kGrey,
         fitting(label, b.w - 24, fonts.item, fonts.line), kCenter);
  }

 private:
  /* Something painted in one call, as high as it is wide on every screen. */
  void art(const Box& b, lv_event_cb_t paint, const uint8_t* what, uint32_t color) {
    const int w = fit.px(b.x + b.w) - fit.px(b.x), h = fit.px(b.y + b.h) - fit.px(b.y);
    if (w < 1 || h < 1) return;
    const int y = fit.py(b.y + b.h * 0.5) - h / 2;
    lv_obj_t* obj = draw::box(screen_, fit.ox + fit.px(b.x), fit.oy + y, w, h, 0, LV_OPA_TRANSP, 0);
    if (!obj) {
      ok = false;
      return;
    }
    lv_obj_set_clickable(obj, false);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    ok = lv_obj_add_event_cb(obj, paint, LV_EVENT_DRAW_MAIN, const_cast<uint8_t*>(what)) != NULL &&
         ok;
  }
  Canvas(const Canvas&);
  Canvas& operator=(const Canvas&);
  lv_obj_t* screen_;
  void (*cut_)(const char*, int32_t, int32_t);
};

uint32_t tone_color(uint8_t tone, uint32_t accent, uint32_t plain) {
  switch (tone) {
    case kMuted:
      return kGrey;
    case kAccent:
      return accent;
    case kGood:
      return kGreen;
    case kWarn:
      return kAmber;
    case kBad:
      return kRed;
    default:
      return plain;
  }
}

/* The mileage as the cluster shows it: a drum for each digit. */
void draw_odometer(Canvas& c, const View& v, uint32_t accent) {
  const Fonts& f = c.fonts;
  const bool focus = v.focus == kOdometerSlot;
  c.outlined(kOdometer, kPanel, focus ? kCyan : kStroke, focus ? 3 : 2);
  c.text(842, 82, 382, "ODOMETER", kGrey, f.line, kLeft);
  const int count = static_cast<int>(strlen(v.home.digits)), step = 44, y = 101;
  if (count) {
    for (int i = 0; i < count; ++i) {
      const Box drum = {842 + step * i, y, step - 4, 54};
      c.outlined(drum, kInset, kStroke, 2);
      const char digit[2] = {v.home.digits[i], 0};
      c.text(drum.x, y + 27, drum.w, digit, i + 1 == count ? accent : kWhite, f.title, kCenter);
    }
    c.text(842 + step * count + 10, y + 28, 74, v.home.unit, kGrey, f.item, kLeft);
  } else {
    c.text(842, y + 27, 382, "Not known", kGrey, f.item, kLeft);
  }
  c.text(842, 178, 382, v.home.odo_line, kGrey, f.line, kLeft);
}

void draw_home(Canvas& c, const View& v, uint32_t accent) {
  const Fonts& f = c.fonts;
  c.logo();
  c.text(82, 27, 278, v.title, kWhite, f.item, kLeft);
  c.text(370, 27, 874, v.status, tone_color(v.status_tone, accent, kWhite), f.line, kRight);
  c.box(36, 51, 128, 2, accent, 0);
  c.box(164, 51, 1080, 2, kStroke, 0);

  c.outlined(kJobs, kPanel, kStroke, 2);
  c.text(60, 84, 722, "COMING UP", kGrey, f.line, kLeft);
  if (!v.home.job_count) {
    c.text(60, 180, 722, v.home.empty[0], kWhite, f.item, kCenter);
    c.text(60, 220, 722, v.home.empty[1], kGrey, f.line, kCenter);
  }
  // Each name and its state on one line: where that is too long the state has fewer words, or all
  // the names smaller letters.
  const int from = c.fit.px(112), edge = c.fit.px(780), gap = c.fit.px(16);
  const char* states[kHomeJobs];
  const lv_font_t* names = f.item;
  for (unsigned i = 0; i < v.home.job_count; ++i) {
    const ViewJob& j = v.home.jobs[i];
    const int room = edge - from - gap - c.width(j.name, f.line);
    states[i] = c.width(j.left, f.line) <= room ? j.left : j.brief;
    if (c.width(j.name, f.item) + gap + c.width(states[i], f.line) > edge - from) names = f.line;
  }
  for (unsigned i = 0; i < v.home.job_count; ++i) {
    const ViewJob& j = v.home.jobs[i];
    const Box b = home_job(i);
    const uint32_t color = tone_color(j.tone, accent, kWhite);
    if (v.focus == kFirstJobSlot + i) c.outlined(b, kField, kCyan, 3);
    c.icon(62, b.y + 29, 32, j.icon, j.used < 0 ? kGrey : color);
    const int room = std::min(c.width(j.name, names), edge - from);
    c.text_px(from, b.y + 21, room, j.name, kWhite, names, kLeft);
    c.text_px(from + room + gap, b.y + 21, edge - from - room - gap, states[i], color, f.line,
              kRight);
    c.bar(112, b.y + 46, 668, 6, j.used, color);
  }

  draw_odometer(c, v, accent);

  c.outlined(kLast, kPanel, kStroke, 2);
  c.text(842, 238, 382, v.home.last_unsure ? "LAST KNOWN JOB" : "LAST JOB", kGrey, f.line, kLeft);
  c.icon(842, 283, 32, v.home.last_icon, accent);
  const int x = v.home.last_icon ? 890 : 842;
  c.text(x, 283, 1224 - x, v.home.last[0], kWhite,
         c.fitting(v.home.last[0], 1224 - x, f.item, f.line), kLeft);
  const int left = c.fit.px(842), day = c.width(v.home.last[1], f.line);
  c.text_px(left, 331, day, v.home.last[1], kGrey, f.line, kLeft);
  c.text_px(left + day, 331, c.fit.px(1224) - left - day, v.home.last[2], kGrey, f.line, kRight);

  for (unsigned i = 0; i < kHomeButtons; ++i)
    c.button(home_button(i), v.home.buttons[i], i == v.focus, v.home.enabled[i],
             i ? kStroke : accent);
}

void draw_frame(Canvas& c, const View& v, uint32_t accent) {
  static const char* const kNames[kTabs] = {"Log", "Schedule", "Parts", "History", "Settings"};
  const Fonts& f = c.fonts;
  c.box(36, 53, 1208, 2, kStroke, 0);
  if (v.section < 0) {
    c.logo();
    c.text(82, 27, 518, "GarageBook", kWhite, f.item, kLeft);
    c.box(36, 53, 128, 2, accent, 0);
  }
  for (unsigned i = 0; i < kTabs && v.section >= 0; ++i) {
    const bool here = v.section == static_cast<int>(i);
    const Box b = tab(i);
    c.text(b.x, 30, b.w, kNames[i], here ? kWhite : kGrey, f.item, kCenter);
    if (here) c.box(b.x, 51, b.w, 4, accent, 0);
  }
  c.text(984, 30, 260, v.odo, kGrey, f.line, kRight);
}

/* The record card of what the knob is on; without one, the page's own words. */
void draw_card(Canvas& c, const View& v, uint32_t accent) {
  const Fonts& f = c.fonts;
  const int x = kCard.x + 20, w = kCard.w - 40, bottom = kCard.y + kCard.h - 10;
  c.outlined(kCard, kPanel, kStroke, 2);
  c.box(kCard.x + 2, kCard.y + 2, kCard.w - 4, 4, accent, 0);
  int y = kCard.y + 20;
  // How many lines of text fit from `y` down.
  struct Room {
    static int lines(const Canvas& c, int from, int to) {
      return (c.fit.py(to) - c.fit.py(from)) / lv_font_get_line_height(c.fonts.line);
    }
  };
  if (!v.card.shown) {
    const char* const notes[2] = {v.note, v.note2};
    const uint8_t tones[2] = {v.note_tone, v.note2_tone};
    for (int i = 0; i < 2; ++i) {
      if (!notes[i][0]) continue;
      const int lines = c.lines(notes[i], w);
      c.paragraph(x, y, w, notes[i], tone_color(tones[i], accent, i ? kGrey : kWhite),
                  std::max(std::min(lines, Room::lines(c, y, bottom)), 1));
      y += static_cast<int>(lines * lv_font_get_line_height(f.line) / c.fit.y) + 16;
    }
    return;
  }
  const ViewCard& card = v.card;
  y = kCard.y + 34;
  c.icon(x, y, 32, card.icon, accent);
  const int tx = card.icon ? x + 44 : x;
  if (c.width(card.title, f.line) > c.fit.px(x + w - tx))
    c.paragraph(tx, kCard.y + 10, x + w - tx, card.title, kWhite, 2);
  else
    c.text(tx, y, x + w - tx, card.title, kWhite, c.fitting(card.title, x + w - tx, f.item, f.line),
           kLeft);
  y += 28;
  if (card.big[0]) {
    y += 20;
    c.text(x, y, w, card.big, tone_color(card.tone, accent, kWhite),
           c.fitting(card.big, w, f.title, c.fitting(card.big, w, f.item, f.line)), kLeft);
    y += 26;
  }
  if (card.used >= 0) {
    c.bar(x, y, w, 8, card.used, tone_color(card.tone, accent, kWhite));
    y += 12;
  }
  y += 16;
  for (uint32_t i = 0; i < card.line_count; ++i, y += 31) {
    const int label = c.fit.px(x), room = c.width(card.lines[i].label, f.line);
    const int from = label + room + c.fit.px(12);
    c.text_px(label, y, room, card.lines[i].label, kGrey, f.line, kLeft);
    c.text_px(from, y, c.fit.px(x + w) - from, card.lines[i].value, kWhite, f.line, kRight);
  }
  if (card.text[0])
    c.paragraph(x, y - 8, w, card.text, tone_color(card.text_tone, accent, kGrey),
                std::max(std::min(c.lines(card.text, w), Room::lines(c, y - 8, bottom)), 1));
}

void draw_rows(Canvas& c, const View& v, uint32_t accent) {
  const Fonts& f = c.fonts;
  c.outlined(kList, kPanel, kStroke, 2);
  c.text(60, 87, 728, v.title, kWhite, f.item, kLeft);
  const unsigned shown = std::min(v.row_count, static_cast<uint32_t>(kPanelRows));
  if (v.row_total > v.row_count && v.row_count) {
    const int top = kFirstRow - 18, height = 414 - top;
    const int thumb = std::max(static_cast<int>(v.row_count * height / v.row_total), 8);
    const int at = top + static_cast<int>(static_cast<uint64_t>(v.row_first) * (height - thumb) /
                                          (v.row_total - v.row_count));
    c.box(801, top, 3, height, kStroke, 3);
    c.box(801, at, 3, thumb, kGrey, 3);
  }
  bool icons = false;
  for (unsigned i = 0; i < shown; ++i) icons = icons || v.rows[i].icon;
  for (unsigned i = 0; i < shown; ++i) {
    const ViewRow& r = v.rows[i];
    const int y = kFirstRow + kRowStep * static_cast<int>(i);
    if (v.row_first + i == v.focus) c.outlined(row(i), kField, r.enabled ? kCyan : kGrey, 3);
    int x = 60;
    if (r.tick) {
      c.tick_box(x, y, r.tick == 2, accent);
      x += 32;
    }
    c.icon(x, y, 26, r.icon,
           r.tone && r.tone != kMuted ? tone_color(r.tone, accent, kGrey) : kGrey);
    if (icons) x += 40;
    const int edge = c.fit.px(784), from = c.fit.px(x), gap = c.fit.px(16);
    const int spare = edge - from - gap - c.width(r.text, f.line);
    const char* const value = r.brief[0] && c.width(r.value, f.line) > spare ? r.brief : r.value;
    const int needs = c.width(value, f.line);
    const int room = value[0] ? std::min(needs, std::max(spare, c.fit.px(300))) : -gap;
    c.text_px(from, y, edge - from - gap - room, r.text,
              !r.enabled ? kGrey
              : r.action ? accent
                         : kWhite,
              f.line, kLeft);
    if (value[0])
      c.text_px(edge - room, y, room, value, tone_color(r.tone, accent, kGrey), f.line, kRight);
  }
  draw_card(c, v, accent);
}

void draw_picker(Canvas& c, const View& v, uint32_t accent) {
  const Fonts& f = c.fonts;
  c.outlined(kWide, kPanel, kStroke, 2);
  c.text(66, 91, 1148, v.title, kWhite, f.item, kLeft);
  c.text(66, 127, 1148, v.picker.label, kGrey, f.line, kLeft);
  const Box field = {66, 160, 1148, 160};
  c.outlined(field, kInset, kStroke, 2);
  const int pad = c.fit.px(7), gap = c.fit.px(18), between = c.fit.px(5);
  int widths[12], total = 0;
  const unsigned count = std::min(v.picker.segment_count, 12u);
  const bool words = !v.picker.unit[0];  // a date: its parts stand apart
  for (unsigned i = 0; i < count; ++i) {
    widths[i] = c.width(v.picker.segments[i].text, f.title) +
                (v.picker.segments[i].text[0] == ',' ? 0 : 2 * pad);
    total += widths[i] + (i ? (words ? gap : between) : 0);
  }
  const int unit = v.picker.unit[0] ? c.width(v.picker.unit, f.item) + gap : 0;
  int x = c.fit.px(640) - (total + unit) / 2;
  const double s = c.fit.x;
  for (unsigned i = 0; i < count; ++i) {
    if (i) x += words ? gap : between;
    const bool turned = v.picker.segments[i].state == 1;
    if (v.picker.segments[i].text[0] != ',') {
      const Box drum = {static_cast<int>(x / s + 0.5), 204, static_cast<int>(widths[i] / s + 0.5),
                        72};
      c.outlined(drum, kPanel, turned ? accent : kStroke, turned ? 3 : 2);
    }
    c.text_px(x, 240, widths[i], v.picker.segments[i].text,
              turned                            ? accent
              : v.picker.segments[i].state == 2 ? kStroke
                                                : kWhite,
              f.title, kCenter);
    x += widths[i];
  }
  if (unit) c.text_px(x + gap, 242, unit - gap + pad, v.picker.unit, kGrey, f.item, kLeft);
  for (unsigned i = 0; i < v.picker.button_count; ++i)
    c.button(picker_button(i), v.picker.buttons[i], v.picker.button == static_cast<int>(i), true);
}

void draw_dialog(Canvas& c, const View& v, uint32_t accent) {
  const Fonts& f = c.fonts;
  c.outlined(kDialog, kPanel, accent, 3);
  c.text(kDialog.x + 30, 132, kDialog.w - 60, v.dialog.title, kWhite, f.item, kLeft);
  c.paragraph(kDialog.x + 30, 164, kDialog.w - 60, v.dialog.text, kGrey, 4);
  for (unsigned i = 0; i < v.dialog.button_count; ++i)
    c.button(dialog_button(i, v.dialog.button_count), v.dialog.buttons[i], i == v.dialog.focus,
             true);
}

}  // namespace

uint32_t Painter::accent(unsigned index) {
  static const uint32_t kColors[kAccents] = {0xff5500, 0x00a3ff, 0x39ff14,
                                             0xa033ff, 0xff1435, 0xf2ff00};
  return kColors[index < kAccents ? index : 0];
}

Painter::Painter() : cut(NULL), view_(NULL) {
  custom_.draw = &Painter::draw;
  custom_.hit = NULL;
  custom_.context = this;
  custom_.key = 0;
}

nbt::ui::Page& Painter::page(const View& view) {
  view_ = &view;
  uint32_t key = 2166136261u;
  const unsigned char* p = reinterpret_cast<const unsigned char*>(&view);
  for (size_t i = 0; i < sizeof(view); ++i) key = (key ^ p[i]) * 16777619u;
  custom_.key = key;
  page_.custom = &custom_;
  page_.backdrop = nbt::ui::kBackdropDim;
  return page_;
}

int Painter::draw(void* self, const nbt::ui::DrawContext& where) {
  const Painter& p = *static_cast<const Painter*>(self);
  lv_display_t* display = lv_obj_get_display(where.screen);
  if (!display || !p.view_) return -1;
  const int width = lv_display_get_horizontal_resolution(display),
            height = lv_display_get_vertical_resolution(display);
  if (width <= 0 || height <= 0) return -1;
  const View& v = *p.view_;
  const uint32_t color = accent(v.accent);
  Canvas c(where.screen, width, height, where.fonts, p.cut);
  if (v.layout == kHomeLayout) {
    draw_home(c, v, color);
  } else {
    draw_frame(c, v, color);
    if (v.layout == kPickerLayout)
      draw_picker(c, v, color);
    else
      draw_rows(c, v, color);
  }
  c.box(0, 433, 1280, 2, kStroke, 0);
  // What the keys do gives way to a message that needs the room.
  const char* const said = v.toast[0] ? v.toast : v.footer;
  c.text(36, 457, 1208, said,
         v.toast[0] ? tone_color(v.toast_tone, color, color)
         : v.locked ? kWhite
                    : kGrey,
         c.fonts.line, kLeft);
  if (c.width(said, c.fonts.line) + c.fit.px(24) + c.width(v.keys, c.fonts.line) <= c.fit.px(1208))
    c.text(36, 457, 1208, v.keys, kGrey, c.fonts.line, kRight);
  if (v.dialog.shown) draw_dialog(c, v, color);
  return c.ok ? 0 : -1;
}

int Painter::hit(const View& v, int width, int height, int px, int py) {
  if (width <= 0 || height <= 0) return -1;
  const Fit fit(width, height);
  const double x = (px - fit.ox) / fit.x, y = (py - fit.oy) / fit.y;
  if (v.dialog.shown) {
    for (unsigned i = 0; i < v.dialog.button_count; ++i)
      if (dialog_button(i, v.dialog.button_count).has(x, y)) return static_cast<int>(i);
    return -1;
  }
  if (v.layout == kHomeLayout) {
    for (unsigned i = 0; i < kHomeButtons; ++i)
      if (home_button(i).has(x, y)) return static_cast<int>(i);
    for (unsigned i = 0; i < v.home.job_count; ++i)
      if (home_job(i).has(x, y)) return static_cast<int>(kFirstJobSlot + i);
    if (kOdometer.has(x, y)) return static_cast<int>(kOdometerSlot);
    return -1;
  }
  for (unsigned i = 0; i < kTabs && v.section >= 0; ++i)
    if (tab(i).has(x, y)) return static_cast<int>(kTabSlot + i);
  if (v.layout == kPickerLayout) {
    for (unsigned i = 0; i < v.picker.button_count; ++i)
      if (picker_button(i).has(x, y)) return static_cast<int>(i);
    return -1;
  }
  for (unsigned i = 0; i < v.row_count && i < kPanelRows; ++i)
    if (row(i).has(x, y)) return static_cast<int>(v.row_first + i);
  return -1;
}

}  // namespace garage
