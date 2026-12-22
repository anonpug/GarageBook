// SPDX-License-Identifier: MPL-2.0
#include "ui/paint.hpp"

#include <algorithm>
#include <stdio.h>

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
  const Box b = {36 + 203 * static_cast<int>(i), 374, 192, 47};
  return b;
}
Box tab(unsigned i) {
  const Box b = {48, 79 + 64 * static_cast<int>(i), 276, 50};
  return b;
}
const int kFirstRow = 195, kRowStep = 40;
Box row(unsigned i) {
  const Box b = {368, kFirstRow - 18 + kRowStep * static_cast<int>(i), 852, 36};
  return b;
}
Box picker_button(unsigned i) {
  const Box b = {378 + 212 * static_cast<int>(i), 352, 200, 47};
  return b;
}
const Box kDialog = {290, 96, 700, 288};
Box dialog_button(unsigned i, unsigned count) {
  const Box b = {count == 1 ? 510 : 320 + 330 * static_cast<int>(i), 318, count == 1 ? 260 : 310,
                 47};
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

/* The three stripes and the gauge: one object each, painted in one call. */
const Box kLogo = {36, 14, 56, 24}, kGauge = {120, 96, 216, 184};
void paint_art(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_current_target_obj(e);
  lv_layer_t* layer = lv_event_get_layer(e);
  const uint8_t* ticks =
      static_cast<const uint8_t*>(lv_event_get_user_data(e));  // NULL: the stripes
  lv_display_t* display = lv_obj_get_display(obj);
  const Fit fit(lv_display_get_horizontal_resolution(display),
                lv_display_get_vertical_resolution(display));
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  const Box& b = ticks ? kGauge : kLogo;
  const int ox = area.x1 - fit.px(b.x), oy = area.y1 - fit.px(b.y);
  lv_draw_fill_dsc_t fill;
  lv_draw_fill_dsc_init(&fill);
  fill.base.obj = obj;
  struct Dot {
    static void put(lv_layer_t* to, lv_draw_fill_dsc_t* with, const Fit& f, int x0, int y0,
                    double x, double y, int w, int h) {
      const lv_area_t a = {x0 + f.px(x), y0 + f.px(y), x0 + f.px(x + w) - 1, y0 + f.px(y + h) - 1};
      if (a.x2 >= a.x1 && a.y2 >= a.y1) lv_draw_fill(to, with, &a);
    }
  };
  if (!ticks) {
    static const uint32_t kStripes[] = {0x63b8ed, 0x18539a, 0xed3638};
    for (int i = 0; i < 3; ++i) {
      fill.color = lv_color_hex(kStripes[i]);
      for (int r = 0; r < 24; r += 2)
        Dot::put(layer, &fill, fit, ox, oy, 49 + 15 * i - r / 2, 14 + r, 11, 2);
    }
    return;
  }
  // From 135 degrees on, turned by 270/41 degrees for each mark.
  const double dc = 0.993402089759675, ds = 0.11468342539840043;
  double c = -0.7071067811865476, s = 0.7071067811865476;
  fill.radius = fit.px(1);
  for (int i = 0; i < kGaugeTicks; ++i) {
    fill.color = lv_color_hex(i < *ticks ? kCyan : kStroke);
    for (int r = 89; r <= 101; r += 6)
      Dot::put(layer, &fill, fit, ox, oy, 225.0 + r * c, 200.0 + r * s, 5, 5);
    const double next = c * dc - s * ds;
    s = s * dc + c * ds;
    c = next;
  }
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
    if (cut_) {
      const int32_t needs = draw::text_width(text, font);
      if (needs > width) cut_(text, needs, width);
    }
    lv_obj_t* label = draw::label(screen_, text, font, color, fit.ox + x,
                                  fit.oy + fit.py(y) - lv_font_get_line_height(font) / 2, width);
    if (label)
      lv_obj_set_style_text_align(label, align, 0);
    else
      ok = false;
  }
  void text(int x, int y, int w, const char* s, uint32_t color, const lv_font_t* font,
            lv_text_align_t align) {
    text_px(fit.px(x), y, fit.px(w), s, color, font, align);
  }
  int width(const char* s, const lv_font_t* font) const { return draw::text_width(s, font); }
  void paragraph(int x, int y, int w, const char* s, uint32_t color, int lines) {
    if (cut_) {
      lv_point_t size;
      lv_text_get_size(&size, s, fonts.line, 0, 0, fit.px(w), LV_TEXT_FLAG_NONE);
      const int32_t room = lines * lv_font_get_line_height(fonts.line);
      if (size.y > room) cut_(s, size.y, room);
    }
    ok = draw::paragraph(screen_, s, fonts.line, color, fit.ox + fit.px(x), fit.oy + fit.py(y),
                         fit.px(w), lines) &&
         ok;
  }
  void art(const Box& b, int ticks) {
    static const uint8_t kCounts[] = {0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14,
                                      15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29,
                                      30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42};
    const int w = fit.px(b.x + b.w) - fit.px(b.x), h = fit.px(b.y + b.h) - fit.px(b.y);
    if (w < 1 || h < 1) return;
    const int y = fit.compact ? fit.py(b.y + b.h * 0.5) - fit.px(b.h * 0.5) : fit.px(b.y);
    lv_obj_t* obj = draw::box(screen_, fit.ox + fit.px(b.x), fit.oy + y, w, h, 0, LV_OPA_TRANSP, 0);
    if (!obj) {
      ok = false;
      return;
    }
    lv_obj_set_clickable(obj, false);
    lv_obj_set_scrollable(obj, false);
    // LVGL keeps the pointer: a constant, never something of the view's.
    ok = lv_obj_add_event_cb(
             obj, paint_art, LV_EVENT_DRAW_MAIN,
             ticks < 0 ? NULL : const_cast<uint8_t*>(&kCounts[std::min(ticks, kGaugeTicks)])) !=
             NULL &&
         ok;
  }
  void button(const Box& b, const char* label, bool focus, bool enabled) {
    outlined(b, kField, kStroke, 2);
    if (focus) {
      box(b.x + 4, b.y + 4, b.w - 8, b.h - 8, enabled ? kCyan : kGrey, 4);
      box(b.x + 7, b.y + 7, b.w - 14, b.h - 14, kField, 3);
    }
    text(b.x, b.y + 24, b.w, label, enabled ? kWhite : kGrey, fonts.item, kCenter);
  }

 private:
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

void draw_home(Canvas& c, const View& v, uint32_t accent) {
  const Fonts& f = c.fonts;
  const Box panels[] = {{36, 56, 384, 304}, {435, 56, 395, 304}, {845, 56, 399, 304}};
  for (int i = 0; i < 3; ++i) c.outlined(panels[i], kPanel, kStroke, 2);
  const Box inset = {475, 115, 315, 154};
  c.outlined(inset, kInset, kStroke, 2);
  c.art(kLogo, -1);
  c.text(100, 27, 260, v.title, kWhite, f.item, kLeft);
  c.text(370, 27, 874, v.status, kGrey, f.line, kRight);
  c.box(36, 51, 128, 2, accent, 0);
  c.box(164, 51, 1080, 2, kStroke, 0);

  c.text(36, 82, 384, "NEXT SERVICE", kGrey, f.line, kCenter);
  c.art(kGauge, v.home.ticks);
  const bool number = v.home.unit[0] != 0;
  // The gauge's inside is 160 wide: a long number takes the smaller font.
  const lv_font_t* big = c.width(v.home.big, f.title) <= c.fit.px(160) ? f.title : f.item;
  c.text(140, number ? 190 : 202, 176, v.home.big, kWhite, big, kCenter);
  if (number) c.text(140, 233, 176, v.home.unit, kGrey, f.line, kCenter);
  c.text(46, 293, 364, v.home.state, tone_color(v.home.tone, accent, kWhite), f.line, kCenter);
  c.text(46, 327, 364, v.home.name, kWhite, f.item, kCenter);

  c.text(435, 82, 395, "MILEAGE", kGrey, f.line, kCenter);
  c.text(480, 192, 305, v.home.odo, kWhite,
         c.width(v.home.odo, f.title) <= c.fit.px(305) ? f.title : f.item, kCenter);
  c.text(435, 308, 395, "LAST CONFIRMED", kGrey, f.line, kCenter);
  c.text(435, 337, 395, v.home.odo_line, kWhite, f.line, kCenter);

  c.text(845, 82, 399, "YOUR GARAGE", kGrey, f.line, kCenter);
  static const char* const kNames[] = {"DUE OR OVERDUE", "DUE SOON", "NOT KNOWN", "PARTS FITTED"};
  static const int kLines[] = {130, 176, 240, 286};
  for (int i = 0; i < 4; ++i) {
    c.text(870, kLines[i], 280, kNames[i], kGrey, f.line, kLeft);
    c.text(1150, kLines[i], 67, v.home.counts[i], tone_color(v.home.count_tones[i], accent, kWhite),
           f.item, kRight);
  }
  c.box(870, 207, 348, 2, kStroke, 0);
  c.text(870, 333, 348, v.home.passive ? "Summary while driving" : "Your own entries only", kGrey,
         f.line, kLeft);

  for (unsigned i = 0; i < kHomeButtons; ++i)
    c.button(home_button(i), v.home.buttons[i], !v.home.passive && i == v.focus, v.home.enabled[i]);
}

void draw_frame(Canvas& c, const View& v, uint32_t accent) {
  static const char* const kNames[kTabs] = {"Log service", "Schedule", "Parts", "History",
                                            "Settings"};
  const Fonts& f = c.fonts;
  c.text(36, 30, 700, "GarageBook   |   SERVICE BOOK", kWhite, f.item, kLeft);
  c.box(36, 53, 1208, 2, kStroke, 3);
  c.box(36, 53, 128, 2, accent, 3);
  const Box left = {36, 64, 300, 366}, right = {350, 64, 894, 366};
  c.outlined(left, kPanel, kStroke, 2);
  c.outlined(right, kPanel, kStroke, 2);
  for (unsigned i = 0; i < kTabs; ++i) {
    const bool here = v.section == static_cast<int>(i);
    if (here) c.outlined(tab(i), kField, v.tabs ? kCyan : accent, 3);
    c.text(66, tab(i).y + 25, 250, kNames[i],
           here            ? accent
           : v.section < 0 ? kGrey
                           : kWhite,
           f.item, kLeft);
  }
  c.text(378, 91, 840, v.title, kWhite, f.item, kLeft);
}

void draw_rows(Canvas& c, const View& v, uint32_t accent) {
  const Fonts& f = c.fonts;
  c.text(378, 127, 840, v.note, tone_color(v.note_tone, accent, kGrey), f.line, kLeft);
  if (v.toast[0])
    c.text(378, 157, 840, v.toast, tone_color(v.toast_tone, accent, accent), f.line, kLeft);
  else
    c.text(378, 157, 840, v.note2, tone_color(v.note2_tone, accent, kGrey), f.line, kLeft);
  const unsigned shown = std::min(v.row_count, static_cast<uint32_t>(kPanelRows));
  if (v.row_total > v.row_count && v.row_count) {
    const int top = kFirstRow - 15, height = 415 - top;
    const int thumb = std::max(static_cast<int>(v.row_count * height / v.row_total), 8);
    const int at = top + static_cast<int>(static_cast<uint64_t>(v.row_first) * (height - thumb) /
                                          (v.row_total - v.row_count));
    c.box(1228, top, 3, height, kStroke, 3);
    c.box(1228, at, 3, thumb, kGrey, 3);
  }
  for (unsigned i = 0; i < shown; ++i) {
    const ViewRow& r = v.rows[i];
    const int y = kFirstRow + kRowStep * static_cast<int>(i);
    if (!v.tabs && v.row_first + i == v.focus)
      c.outlined(row(i), kField, r.enabled ? kCyan : kGrey, 3);
    int x = 384;
    if (r.tick) {
      c.box(384, y - 9, 18, 18, r.tick == 2 ? accent : kGrey, 3);
      if (r.tick == 1) c.box(386, y - 7, 14, 14, kPanel, 2);
      x = 416;
    }
    // The value takes the room its label leaves, as in MEthanol.
    const int edge = c.fit.px(1204), from = c.fit.px(x), gap = c.fit.px(16);
    int room = c.fit.px(344);
    if (r.value[0]) {
      const int needs = c.width(r.value, f.line),
                spare = edge - from - gap - c.width(r.text, f.line);
      if (needs > room) room = std::max(room, std::min(needs, spare));
    } else {
      room = -gap;
    }
    c.text_px(from, y, edge - from - gap - room, r.text,
              !r.enabled ? kGrey
              : r.action ? accent
                         : kWhite,
              f.line, kLeft);
    if (r.value[0])
      c.text_px(edge - room, y, room, r.value, tone_color(r.tone, accent, kGrey), f.line, kRight);
  }
}

void draw_picker(Canvas& c, const View& v, uint32_t accent) {
  const Fonts& f = c.fonts;
  c.text(378, 127, 840, v.picker.label, kGrey, f.line, kLeft);
  const Box field = {378, 168, 840, 150};
  c.outlined(field, kInset, kStroke, 2);
  const int pad = c.fit.px(5), gap = c.fit.px(18);
  int widths[12], total = 0;
  const unsigned count = std::min(v.picker.segment_count, 12u);
  const bool words = !v.picker.unit[0];  // a date: its parts stand apart
  for (unsigned i = 0; i < count; ++i) {
    widths[i] = c.width(v.picker.segments[i].text, f.title) +
                (v.picker.segments[i].text[0] == ',' ? 0 : 2 * pad);
    total += widths[i] + (words && i ? gap : 0);
  }
  const int unit = v.picker.unit[0] ? c.width(v.picker.unit, f.item) + gap : 0;
  int x = c.fit.px(798) - (total + unit) / 2;
  for (unsigned i = 0; i < count; ++i) {
    if (words && i) x += gap;
    const bool turned = v.picker.segments[i].state == 1;
    c.text_px(x, 236, widths[i], v.picker.segments[i].text,
              turned                            ? accent
              : v.picker.segments[i].state == 2 ? kStroke
                                                : kWhite,
              f.title, kCenter);
    if (turned) {
      const double s = c.fit.x;
      c.box(static_cast<int>(x / s), 276, static_cast<int>(widths[i] / s), 4, accent, 2);
    }
    x += widths[i];
  }
  if (unit) c.text_px(x + gap, 240, unit - gap + pad, v.picker.unit, kGrey, f.item, kLeft);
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
  static const uint32_t kColors[] = {0xff5500, 0x60aaec, 0x9ee0a3, 0xc5b5ff, 0xef7777};
  return kColors[index < 5 ? index : 0];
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
  if (v.toast[0] && v.layout != kRowsLayout)
    c.text(36, 457, 660, v.toast, tone_color(v.toast_tone, color, color), c.fonts.line, kLeft);
  else
    c.text(36, 457, 540, v.footer, v.locked ? kWhite : kGrey, c.fonts.line, kLeft);
  c.text(590, 457, 654, v.keys, kGrey, c.fonts.line, kRight);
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
    for (unsigned i = 0; i < kHomeButtons && !v.home.passive; ++i)
      if (home_button(i).has(x, y)) return static_cast<int>(i);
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
