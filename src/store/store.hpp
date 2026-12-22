// SPDX-License-Identifier: MPL-2.0
/* Where the book is kept (docs/storage.md). A save writes a whole new file and
 * renames it into place; the file it replaces stays as the copy before. A
 * file that cannot be read is never taken for a first run and never written
 * over: it is moved aside, and only once the owner has chosen what to do. */
#ifndef GARAGE_STORE_STORE_HPP
#define GARAGE_STORE_STORE_HPP

#include "core/book.hpp"
#include "store/disk.hpp"

namespace garage {

enum Loaded {
  kLoadedBook,      // the book
  kFirstRun,        // no file at all: an empty book
  kUsePrevious,     // the book is damaged; the copy before it is loaded, not in use until accepted
  kDamaged,         // neither can be read
  kWrittenByNewer,  // left alone
  kUnreadable,      // the disk or folder failed: left alone
};

enum Saved {
  kSaved,
  kNotSaved,      // nothing changed on the disk
  kNotConfirmed,  // the new book is in place; the disk did not confirm it
};

class Store {
 public:
  explicit Store(Disk& disk);
  ~Store();

  Loaded load(Book* book);
  /* Raises the generation. Refused (kNotSaved) while what is on the disk
   * waits for the owner's decision. */
  Saved save(Book* book);
  /* After kUsePrevious or kDamaged: the owner takes the book as loaded (or a
   * new one). The next save moves the damaged file aside first. */
  void accept() { state_ = kReady; }
  bool writable() const { return state_ == kReady; }

  /* One copy the owner makes and can go back to. */
  bool has_backup() { return disk_.exists("garagebook-backup.dat"); }
  Saved back_up(const Book& book);
  /* The backup into `book`, checked whole; nothing on the disk changes. */
  Loaded read_backup(Book* book);

 private:
  Store(const Store&);
  Store& operator=(const Store&);
  enum State { kReady, kWaiting };
  Loaded read(const char* name, Book* book);
  bool move_damaged();

  Disk& disk_;
  State state_;
  bool main_there_, main_damaged_, previous_damaged_;
  uint8_t* buffer_;
};

}  // namespace garage

#endif
