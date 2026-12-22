// SPDX-License-Identifier: MPL-2.0
/* The page in the NBT Manager phone app: what the book says, read only. The
 * phone chooses what it looks at and pages through lists; nothing it sends
 * reaches the book. */
#ifndef GARAGE_APP_PHONE_HPP
#define GARAGE_APP_PHONE_HPP

#include "nbt/app/companion.hpp"
#include "ui/notebook.hpp"

namespace garage {

class Phone {
 public:
  Phone();
  /* False when NBT Manager gives no page. */
  bool start() { return page_.init(); }
  /* Takes the phone's choices and writes the page when it changed. Cheap when
   * nothing did; at most one write a second. False when a write failed. */
  bool update(Notebook& book, uint64_t now);

 private:
  Phone(const Phone&);
  Phone& operator=(const Phone&);
  enum View { kHome, kSchedule, kParts, kHistory, kStatus, kViews };
  bool build(Notebook& book);
  void home(Notebook& book);
  /* False when the rows asked for are past the end of the list. */
  bool schedule(Notebook& book);
  bool parts(const Book& book);
  bool history(const Book& book);
  void status(Notebook& book);

  nbt::app::Companion page_;
  unsigned view_, filter_, first_;
  bool changed_, written_;
  uint32_t revision_;
  Motion motion_;
  uint64_t at_;
};

}  // namespace garage

#endif
