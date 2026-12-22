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
  /* `clock_minute`: of the day by the system clock; -1 when not known.
   * Takes the phone's choices and writes the page when it changed. Cheap when
   * nothing did; at most one write a second. False when a write failed:
   * it is tried again. Once a minute it is written anyway, so that the time
   * on it is close to the last moment GarageBook ran. */
  bool update(Notebook& book, uint64_t now, int32_t clock_minute);

 private:
  Phone(const Phone&);
  Phone& operator=(const Phone&);
  enum View { kHome, kSchedule, kParts, kHistory, kStatus, kViews };
  bool build(Notebook& book);
  void as_of(const Notebook& book);
  void mileage(const Notebook& book);
  void home(Notebook& book);
  /* False when the rows asked for are past the end of the list. */
  bool schedule(Notebook& book);
  bool parts(Notebook& book);
  bool history(const Book& book);
  void status(Notebook& book);

  nbt::app::Companion page_;
  unsigned view_, filter_, first_;
  bool changed_, written_;
  unsigned failed_;  // writes in a row
  int32_t minute_;
  uint8_t car_;
  uint32_t revision_;
  Motion motion_;
  uint64_t at_;
};

}  // namespace garage

#endif
