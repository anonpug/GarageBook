// SPDX-License-Identifier: MPL-2.0
/* A lost controller link releases every key. The SDK's Nav would take that
 * for a BACK the driver let go of, so BACK held then is dropped first. */
#ifndef GARAGE_APP_BACK_LINK_HPP
#define GARAGE_APP_BACK_LINK_HPP

#include "nbt/ui/window.hpp"

namespace garage {

class BackLink : public nbt::ui::InputObserver {
 public:
  explicit BackLink(nbt::ui::Window& window) : window_(window) {}
  /* Called before Nav sees the same event. */
  void on_controller(const nbt_controller_wire_state& state,
                     const nbt::controller::Event& event) override {
    if (!state.connected && (event.released & NBT_CONTROLLER_BACK)) window_.nav().drop();
  }

 private:
  nbt::ui::Window& window_;
};

}  // namespace garage

#endif  // GARAGE_APP_BACK_LINK_HPP
