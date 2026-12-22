// SPDX-License-Identifier: MPL-2.0
#include "store/disk.hpp"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace garage {

namespace {
const size_t kPath = 640;

int sync_fd(int fd) {
  int rc;
  do rc = fsync(fd);
  while (rc && errno == EINTR);
  return rc;
}
}  // namespace

DataDir::DataDir() : fd_(-1), error_(0) {
  dir_[0] = 0;
}
DataDir::~DataDir() {
  if (fd_ >= 0) close(fd_);
}

bool DataDir::open(const char* path) {
  struct stat st;
  dir_[0] = 0;
  if (!path || path[0] != '/' || strlen(path) >= sizeof(dir_) || strstr(path, "/../") ||
      stat(path, &st) || !S_ISDIR(st.st_mode))
    return false;
  memcpy(dir_, path, strlen(path) + 1);
  return true;
}

bool DataDir::path(const char* name, char* out) const {
  const int n = snprintf(out, kPath, "%s/%s", dir_, name);
  return dir_[0] && n > 0 && static_cast<size_t>(n) < kPath;
}

DiskResult DataDir::fail() {
  error_ = errno ? errno : EIO;
  return kDiskError;
}

bool DataDir::exists(const char* name) {
  char p[kPath];
  struct stat st;
  return path(name, p) && !stat(p, &st);
}

DiskResult DataDir::read(const char* name, uint8_t* out, size_t room, size_t* size) {
  char p[kPath];
  *size = 0;
  errno = 0;
  if (!path(name, p)) return fail();
  const int fd = ::open(p, O_RDONLY
#ifdef O_NOFOLLOW
                               | O_NOFOLLOW
#endif
  );
  if (fd < 0) return errno == ENOENT ? kDiskMissing : fail();
  struct stat st;
  DiskResult out_result = kDiskOk;
  if (fstat(fd, &st) || !S_ISREG(st.st_mode)) out_result = fail();
  while (out_result == kDiskOk) {
    uint8_t extra;
    const bool full = *size == room;
    const ssize_t n = ::read(fd, full ? &extra : out + *size, full ? 1 : room - *size);
    if (n < 0 && errno == EINTR) continue;
    if (n < 0) out_result = fail();
    if (n <= 0) break;
    *size += static_cast<size_t>(n);
    if (full) break;
  }
  close(fd);
  return out_result;
}

DiskResult DataDir::write(const char* name, const uint8_t* data, size_t size) {
  char p[kPath];
  errno = 0;
  if (fd_ >= 0) close(fd_);
  fd_ = -1;
  if (!path(name, p)) return fail();
  if (unlink(p) && errno != ENOENT) return fail();
  errno = 0;
  fd_ = ::open(p, O_WRONLY | O_CREAT | O_EXCL, 0600);
  if (fd_ < 0) return fail();
  while (size) {
    const ssize_t n = ::write(fd_, data, size);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0 || static_cast<size_t>(n) > size) break;
    data += n;
    size -= static_cast<size_t>(n);
  }
  if (!size && !sync_fd(fd_)) return kDiskOk;
  const DiskResult out = fail();
  close(fd_);
  fd_ = -1;
  unlink(p);
  return out;
}

DiskResult DataDir::rename(const char* from, const char* to) {
  char a[kPath], b[kPath];
  errno = 0;
  if (!path(from, a) || !path(to, b)) return fail();
  if (!::rename(a, b)) return kDiskOk;
  return errno == ENOENT ? kDiskMissing : fail();
}

DiskResult DataDir::settle() {
  errno = 0;
  if (fd_ < 0) return kDiskOk;
  /* QNX's Power-Safe file system takes a snapshot of the whole file system on
   * an fsync of any regular file: the renamed file's own, still open, covers
   * the rename. A module has no way to sync a folder. */
  const bool synced = !sync_fd(fd_);
  DiskResult out = synced ? kDiskOk : fail();
  const bool closed = !close(fd_);
  fd_ = -1;
#if defined(__linux__)
  if (out == kDiskOk) {
    const int dir = ::open(dir_, O_RDONLY | O_DIRECTORY);
    const bool kept = dir >= 0 && !sync_fd(dir);
    if (!kept) out = fail();
    if (dir >= 0) close(dir);
  }
#endif
  return out == kDiskOk && !closed ? fail() : out;
}

DiskResult DataDir::remove(const char* name) {
  char p[kPath];
  errno = 0;
  if (!path(name, p)) return fail();
  if (!unlink(p)) return kDiskOk;
  return errno == ENOENT ? kDiskMissing : fail();
}

}  // namespace garage
