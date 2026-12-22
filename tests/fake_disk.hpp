// SPDX-License-Identifier: MPL-2.0
#ifndef GARAGE_TESTS_FAKE_DISK_HPP
#define GARAGE_TESTS_FAKE_DISK_HPP

#include <map>
#include <string.h>
#include <string>
#include <vector>

#include "store/disk.hpp"

using namespace garage;

typedef std::map<std::string, std::vector<uint8_t> > Files;

/* Every call is a step; at `stop` it fails and, with `power_cut`, all after it
 * do too. A write stopped by the power leaves half a file. */
class FakeDisk : public Disk {
 public:
  Files files;
  int step, stop;
  bool power_cut;
  FakeDisk() : step(0), stop(-1), power_cut(false) {}
  bool ok() {
    const int now = step++;
    return stop < 0 || (power_cut ? now < stop : now != stop);
  }
  DiskResult read(const char* name, uint8_t* out, size_t room, size_t* size) {
    if (!files.count(name)) return kDiskMissing;
    const std::vector<uint8_t>& f = files[name];
    *size = f.size() > room ? room + 1 : f.size();
    if (!f.empty()) memcpy(out, &f[0], *size > room ? room : *size);
    return kDiskOk;
  }
  DiskResult write(const char* name, const uint8_t* data, size_t size) {
    const bool first = stop < 0 || step <= stop || !power_cut;
    if (ok()) {
      files[name] = std::vector<uint8_t>(data, data + size);
      return kDiskOk;
    }
    if (first && power_cut) files[name] = std::vector<uint8_t>(data, data + size / 2);
    return kDiskError;
  }
  DiskResult rename(const char* from, const char* to) {
    if (!ok()) return kDiskError;
    if (!files.count(from)) return kDiskMissing;
    files[to] = files[from];
    files.erase(from);
    return kDiskOk;
  }
  DiskResult settle() { return ok() ? kDiskOk : kDiskError; }
  DiskResult remove(const char* name) { return files.erase(name) ? kDiskOk : kDiskMissing; }
  bool exists(const char* name) { return files.count(name) != 0; }
};

#endif
