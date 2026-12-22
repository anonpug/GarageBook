// SPDX-License-Identifier: MPL-2.0
#include "store/store.hpp"

#include <stdio.h>
#include <stdlib.h>

#include "core/codec.hpp"

namespace garage {
namespace {
const char kMain[] = "garagebook.dat";
const char kPrevious[] = "garagebook-previous.dat";
const char kNew[] = "garagebook-new.dat";
const char kBackup[] = "garagebook-backup.dat";
}  // namespace

Store::Store(Disk& disk)
    : disk_(disk),
      state_(kWaiting),
      main_there_(false),
      main_damaged_(false),
      previous_damaged_(false),
      buffer_(static_cast<uint8_t*>(malloc(kMaxFile))) {}
Store::~Store() {
  free(buffer_);
}

Loaded Store::read(const char* name, Book* book) {
  size_t size = 0;
  if (!buffer_) return kUnreadable;
  const DiskResult r = disk_.read(name, buffer_, kMaxFile, &size);
  if (r == kDiskMissing) return kFirstRun;
  if (r == kDiskError) return kUnreadable;
  const Decoded d = decode(buffer_, size, book);
  return d == kDecoded ? kLoadedBook : d == kNewer ? kWrittenByNewer : kDamaged;
}

Loaded Store::load(Book* book) {
  state_ = kWaiting;
  main_there_ = main_damaged_ = previous_damaged_ = false;
  const Loaded main = read(kMain, book);
  main_there_ = main != kFirstRun;
  if (main == kLoadedBook) {
    state_ = kReady;
    return main;
  }
  if (main == kWrittenByNewer || main == kUnreadable) return main;
  main_damaged_ = main == kDamaged;
  const Loaded previous = read(kPrevious, book);
  if (previous == kWrittenByNewer || previous == kUnreadable) return previous;
  previous_damaged_ = previous == kDamaged;
  if (main == kFirstRun) {
    if (previous == kLoadedBook) {
      /* The power went between a save's two renames: that save was never
       * reported, and this is the last one that was. */
      state_ = kReady;
      return previous;
    }
    if (previous == kFirstRun) state_ = kReady;
    return previous;
  }
  return previous == kLoadedBook ? kUsePrevious : kDamaged;
}

/* Damaged files keep their bytes under a name of their own. */
bool Store::move_damaged() {
  const char* const from[] = {main_damaged_ ? kMain : NULL, previous_damaged_ ? kPrevious : NULL};
  for (unsigned i = 0; i < 2; ++i) {
    if (!from[i]) continue;
    char to[40];
    unsigned n = 1;
    do snprintf(to, sizeof(to), "garagebook-damaged-%u.dat", n);
    while (disk_.exists(to) && ++n <= 99);
    if (n > 99 || disk_.rename(from[i], to) != kDiskOk) return false;
    if (i == 0)
      main_damaged_ = main_there_ = false;
    else
      previous_damaged_ = false;
  }
  return true;
}

Saved Store::save(Book* book) {
  if (state_ != kReady || !buffer_) return kNotSaved;
  ++book->config.generation;
  const size_t size = encode(*book, buffer_, kMaxFile);
  if (!size || disk_.write(kNew, buffer_, size) != kDiskOk || !move_damaged()) {
    --book->config.generation;
    return kNotSaved;
  }
  bool moved = false;
  if (main_there_) {
    if (disk_.rename(kMain, kPrevious) != kDiskOk) {
      disk_.settle();
      --book->config.generation;
      return kNotSaved;
    }
    moved = true;
  }
  if (disk_.rename(kNew, kMain) != kDiskOk) {
    // Back as it was. If even that fails, load() takes the previous copy.
    if (moved && disk_.rename(kPrevious, kMain) != kDiskOk) main_there_ = false;
    disk_.settle();
    --book->config.generation;
    return kNotSaved;
  }
  main_there_ = true;
  return disk_.settle() == kDiskOk ? kSaved : kNotConfirmed;
}

Saved Store::back_up(const Book& book) {
  if (!buffer_) return kNotSaved;
  const size_t size = encode(book, buffer_, kMaxFile);
  if (!size || disk_.write(kNew, buffer_, size) != kDiskOk) return kNotSaved;
  if (disk_.rename(kNew, kBackup) != kDiskOk) {
    disk_.settle();
    return kNotSaved;
  }
  return disk_.settle() == kDiskOk ? kSaved : kNotConfirmed;
}

Loaded Store::read_backup(Book* book) {
  return read(kBackup, book);
}

}  // namespace garage
