// SPDX-License-Identifier: MPL-2.0
/* Saves with the power cut, the disk full or a file damaged at every step
 * (plan G14, G15, G16, G25), on a pretend disk and then on a real folder. */
#include <map>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "check.hpp"
#include "core/codec.hpp"
#include "store/store.hpp"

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

static void service(Book& b) {
  Txn t = b.begin();
  t.count = 1;
  t.items[0].kind = kServiceEvent, t.items[0].item = 1, t.items[0].action = kServiced;
  t.items[0].odo = Reading::at((1000 + b.event_count()) * kMmPerMile);
  CHECK(b.apply(t) == kApplied);
}
static uint32_t stored(Disk& d, Loaded want) {
  Store s(d);
  Book b;
  CHECK(b.init() && s.load(&b) == want);
  return b.event_count();
}

static void cuts() {
  unsigned outcomes[3] = {0, 0, 0};
  for (int damaged = 0; damaged < 3; ++damaged)
    for (int cut = 0; cut < 2; ++cut)
      for (int stop = 0; stop < 8; ++stop) {
        FakeDisk d;
        Book b;
        CHECK(b.init());
        {
          Store s(d);
          CHECK(s.load(&b) == kFirstRun);
          service(b);
          CHECK(s.save(&b) == kSaved);
          service(b);
          CHECK(s.save(&b) == kSaved);
        }
        if (damaged >= 1) d.files["garagebook.dat"][40] ^= 1;
        if (damaged == 2) d.files["garagebook-previous.dat"][40] ^= 1;
        const std::vector<uint8_t> bad = d.files["garagebook.dat"];
        Store s(d);
        const Loaded l = s.load(&b);
        CHECK(l == (damaged == 0 ? kLoadedBook : damaged == 1 ? kUsePrevious : kDamaged));
        const uint32_t before = b.event_count();
        CHECK(before == (damaged == 0 ? 2u : damaged == 1 ? 1u : 0u));
        if (damaged) {
          CHECK(!s.writable() && s.save(&b) == kNotSaved);  // until the owner says so
          CHECK(d.files["garagebook.dat"] == bad);
          s.accept();
        }
        const uint64_t generation = b.config.generation;
        service(b);
        d.step = 0, d.stop = stop, d.power_cut = cut != 0;
        const Saved r = s.save(&b);
        ++outcomes[r];
        CHECK(b.config.generation == generation + (r == kNotSaved ? 0 : 1));
        d.stop = -1;
        // Whatever happened, a restart finds the old book or the new one.
        Store again(d);
        Book c;
        CHECK(c.init());
        const Loaded l2 = again.load(&c);
        if (r != kNotSaved) CHECK(l2 == kLoadedBook && c.event_count() == before + 1);
        else if (damaged == 0) CHECK(l2 == kLoadedBook && c.event_count() == before);
        else if (damaged == 1) CHECK((l2 == kUsePrevious || l2 == kLoadedBook) && c.event_count() == before);
        else CHECK(l2 == kDamaged || l2 == kFirstRun);
        // The damaged bytes are still there, under one name or another.
        if (damaged) {
          bool kept = false;
          for (Files::iterator i = d.files.begin(); i != d.files.end(); ++i) kept |= i->second == bad;
          CHECK(kept);
        }
        // After a refused save the same save works.
        if (r == kNotSaved && !cut) CHECK(s.save(&b) == kSaved && stored(d, kLoadedBook) == before + 1);
      }
  CHECK(outcomes[kSaved] && outcomes[kNotSaved] && outcomes[kNotConfirmed]);
}

static void newer_and_backup() {
  FakeDisk d;
  Book b, c;
  CHECK(b.init() && c.init());
  Store s(d);
  CHECK(s.load(&b) == kFirstRun && !s.has_backup());
  service(b);
  CHECK(s.save(&b) == kSaved && s.back_up(b) == kSaved && s.has_backup());
  service(b);
  CHECK(s.save(&b) == kSaved);
  CHECK(s.read_backup(&c) == kLoadedBook && c.event_count() == 1 && stored(d, kLoadedBook) == 2);
  // A backup that fails leaves the one before it.
  for (int stop = 0; stop < 2; ++stop) {
    d.step = 0, d.stop = stop;
    CHECK(s.back_up(b) == kNotSaved);
    d.stop = -1;
    CHECK(s.read_backup(&c) == kLoadedBook && c.event_count() == 1);
  }
  d.files["garagebook-backup.dat"][50] ^= 4;
  CHECK(s.read_backup(&c) == kDamaged && stored(d, kLoadedBook) == 2);
  // G16: a newer book is neither read nor written.
  std::vector<uint8_t>& f = d.files["garagebook.dat"];
  f[8] = kSchema + 1;
  const uint32_t crc = crc32(&f[0], f.size() - 4);
  for (int i = 0; i < 4; ++i) f[f.size() - 4 + i] = static_cast<uint8_t>(crc >> (8 * i));
  const Files all = d.files;
  Store t(d);
  CHECK(t.load(&c) == kWrittenByNewer && !t.writable() && t.save(&c) == kNotSaved && d.files == all);
  // An endless file is damage, not a crash.
  f.assign(kMaxFile + 100, 0);
  CHECK(t.load(&c) == kUsePrevious);
}

static void real_folder() {
  char dir[] = "/tmp/garagebook-test-XXXXXX";
  CHECK(mkdtemp(dir));
  DataDir d;
  CHECK(!d.open("relative") && !d.open("/nonexistent/folder") && d.open(dir));
  Book b;
  CHECK(b.init());
  {
    Store s(d);
    CHECK(s.load(&b) == kFirstRun);
    for (int i = 0; i < 3; ++i) {
      service(b);
      CHECK(s.save(&b) == kSaved);
    }
    CHECK(s.back_up(b) == kSaved);
  }
  CHECK(stored(d, kLoadedBook) == 3);
  const std::string base(dir);
  struct stat st;
  CHECK(!stat((base + "/garagebook.dat").c_str(), &st) && (st.st_mode & 0777) == 0600);
  CHECK(stat((base + "/garagebook-new.dat").c_str(), &st) != 0);
  CHECK(!truncate((base + "/garagebook.dat").c_str(), 30));
  CHECK(stored(d, kUsePrevious) == 2);
  // A folder in the file's place is not a first run.
  CHECK(!unlink((base + "/garagebook.dat").c_str()) && !mkdir((base + "/garagebook.dat").c_str(), 0700));
  stored(d, kUnreadable);
  CHECK(!rmdir((base + "/garagebook.dat").c_str()));
  static const char* const names[] = {"garagebook-previous.dat", "garagebook-backup.dat"};
  for (unsigned i = 0; i < 2; ++i) CHECK(d.remove(names[i]) == kDiskOk);
  CHECK(!rmdir(dir));
}

int main() {
  cuts();
  newer_and_backup();
  real_folder();
  printf("store: %u checks passed\n", checks_made);
  return 0;
}
