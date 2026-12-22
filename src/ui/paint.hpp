// SPDX-License-Identifier: MPL-2.0
/* Draws a View in MEthanol's look (github.com/anonpug/MEthanol-NBT-Manager,
 * src/dashboard.hpp and src/fuel_menu.hpp): its colours, fonts, panels and
 * buttons on 1280 x 480 units, scaled to the screen the same way. The layouts
 * are a service book's. */
#ifndef GARAGE_UI_PAINT_HPP
#define GARAGE_UI_PAINT_HPP

#include "nbt/ui/page.hpp"
#include "nbt/ui/renderer.hpp"
#include "ui/view.hpp"

namespace garage {

/* Rows that fit the list panel, on every screen. */
static const unsigned kPanelRows = 7;

class Painter {
 public:
  Painter();
  /* A page that shows `view` (kept by the caller until the next call). */
  nbt::ui::Page& page(const View& view);
  /* What is at pixel (x, y) of a `width` x `height` screen that shows `view`:
   * a slot for Notebook::tap(), or -1. */
  static int hit(const View& view, int width, int height, int x, int y);
  static uint32_t accent(unsigned index);

  /* For the tests: told of each text wider than its place. */
  void (*cut)(const char* text, int32_t width, int32_t room);

 private:
  Painter(const Painter&);
  Painter& operator=(const Painter&);
  static int draw(void* self, const nbt::ui::DrawContext& where);

  const View* view_;
  nbt::ui::Custom custom_;
  nbt::ui::Page page_;
};

}  // namespace garage

#endif
