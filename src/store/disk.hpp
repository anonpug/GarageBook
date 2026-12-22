// SPDX-License-Identifier: MPL-2.0
/* The few file operations the store needs, on one folder, so that the tests
 * can cut the power between any two of them. */
#ifndef GARAGE_STORE_DISK_HPP
#define GARAGE_STORE_DISK_HPP

#include <stddef.h>
#include <stdint.h>

namespace garage {

enum DiskResult { kDiskOk, kDiskMissing, kDiskError };

class Disk {
 public:
  /* The whole file into `out` (`room` bytes); a longer one is an error with
   * *size = room + 1. */
  virtual DiskResult read(const char* name, uint8_t* out, size_t room, size_t* size) = 0;
  /* A new file with `data`, on the disk before it returns, and kept open for
   * settle(). An older one of that name goes first. */
  virtual DiskResult write(const char* name, const uint8_t* data, size_t size) = 0;
  /* `from` takes the place of `to` in one step. */
  virtual DiskResult rename(const char* from, const char* to) = 0;
  /* The renames since write() are on the disk too. Closes what write() left
   * open. */
  virtual DiskResult settle() = 0;
  virtual DiskResult remove(const char* name) = 0;
  virtual bool exists(const char* name) = 0;

 protected:
  ~Disk() {}
};

/* The application's own folder (NBT_DATA_DIR). */
class DataDir : public Disk {
 public:
  DataDir();
  ~DataDir();
  /* False when `path` is not an absolute path to a folder. */
  bool open(const char* path);
  int last_error() const { return error_; }

  DiskResult read(const char* name, uint8_t* out, size_t room, size_t* size);
  DiskResult write(const char* name, const uint8_t* data, size_t size);
  DiskResult rename(const char* from, const char* to);
  DiskResult settle();
  DiskResult remove(const char* name);
  bool exists(const char* name);

 private:
  DataDir(const DataDir&);
  DataDir& operator=(const DataDir&);
  bool path(const char* name, char* out) const;
  DiskResult fail();

  char dir_[512];
  int fd_, error_;
};

}  // namespace garage

#endif
