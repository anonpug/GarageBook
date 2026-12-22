// SPDX-License-Identifier: MPL-2.0
#include "core/codec.hpp"

#include <string.h>

namespace garage {
namespace {

const uint8_t kMagic[8] = {'G', 'B', 'O', 'O', 'K', '\r', '\n', 0x1a};
/* Magic, schema, a zero word, the file's length, the generation. */
const size_t kHeader = 8 + 2 + 2 + 4 + 8;
const size_t kFixed = 4 * 3 + 3 + (1 + 1 + 1 + 1 + 8 + 2 + 1);
const size_t kProfileBytes = 1 + 9 + 5 + 1 + 4 + 4;
const size_t kScheduleBytes = 2 + 1 + 1 + 1 + 8 + 2 + 8 + 2;
const size_t kPartBytes = 4 + 1 + 1 + 1 + 1;
const size_t kEventBytes = 4 * 4 + 9 + 5 + 5;

struct Writer {
  uint8_t* p;
  void u8(uint8_t v) { *p++ = v; }
  void u16(uint16_t v) { u8(static_cast<uint8_t>(v)), u8(static_cast<uint8_t>(v >> 8)); }
  void u32(uint32_t v) { u16(static_cast<uint16_t>(v)), u16(static_cast<uint16_t>(v >> 16)); }
  void u64(uint64_t v) { u32(static_cast<uint32_t>(v)), u32(static_cast<uint32_t>(v >> 32)); }
  void reading(const Reading& r) { u8(r.known), u64(r.known ? static_cast<uint64_t>(r.mm) : 0); }
  void date(const Date& d) { u8(d.known), u32(d.known ? static_cast<uint32_t>(d.day) : 0); }
};

struct Reader {
  const uint8_t* p;
  const uint8_t* end;
  bool ok;
  uint8_t u8() {
    if (p == end) {
      ok = false;
      return 0;
    }
    return *p++;
  }
  uint16_t u16() {
    const uint16_t low = u8();
    return static_cast<uint16_t>(low | (u8() << 8));
  }
  uint32_t u32() {
    const uint32_t low = u16();
    return low | (static_cast<uint32_t>(u16()) << 16);
  }
  uint64_t u64() {
    const uint64_t low = u32();
    return low | (static_cast<uint64_t>(u32()) << 32);
  }
  bool flag() {
    const uint8_t v = u8();
    if (v > 1) ok = false;
    return v == 1;
  }
  /* A distance above INT64_MAX turns negative and fails reading_ok(). */
  Mm mm() { return static_cast<Mm>(u64()); }
  Reading reading() {
    Reading r;
    r.known = flag();
    r.mm = mm();
    if (!r.known && r.mm) ok = false;
    return r;
  }
  Date date() {
    Date d;
    d.known = flag();
    d.day = static_cast<int32_t>(u32());
    if (!d.known && d.day) ok = false;
    return d;
  }
};

/* Schema 1 knew only mileages entered by hand. Schema 2 took the car's without
 * the owner's check: such a mileage is dropped, the car gives it again. Before
 * schema 4 a book did not say which record raised a mileage: what it says then
 * stands for itself. Before schema 5 it did not say which of the car's mileages
 * were compared with the cluster: all of them, if the owner has done that. */
bool body(Reader& r, uint16_t schema, Book* book) {
  Config& c = book->config;
  c.next_event = r.u32();
  c.next_txn = r.u32();
  c.next_part = r.u32();
  c.active = r.u8();
  if (schema >= 2) c.here = r.u8();
  if (schema >= 3) c.checked = r.flag();
  Settings& s = c.settings;
  s.unit = r.u8();
  s.accent = r.u8();
  s.date_format = r.u8();
  s.reminders = r.flag();
  s.lead = r.mm();
  s.lead_days = r.u16();
  s.setup_done = r.flag();
  if (r.u8() != kMaxProfiles) return false;
  for (unsigned i = 0; i < kMaxProfiles; ++i) {
    Profile& p = c.profiles[i];
    p.used = r.flag();
    p.own = r.reading();
    p.own_date = r.date();
    if (schema >= 2) p.own_source = r.u8();
    p.own_from = schema >= 4 ? r.u32() : c.next_event;
    p.car_from = schema >= 5 ? r.u32() : c.checked ? 1 : c.next_event;
    if (schema == 2 && p.own_source == kFromCar) {
      p.own = Reading::none();
      p.own_date = Date::none();
      p.own_source = kFromOwner;
    }
  }
  const uint32_t schedules = r.u32();
  if (!r.ok || schedules > kMaxSchedules) return false;
  for (c.schedule_count = 0; c.schedule_count < schedules; ++c.schedule_count) {
    Schedule& x = c.schedules[c.schedule_count];
    x.item = r.u16();
    x.profile = r.u8();
    const uint8_t flags = r.u8();
    if (flags > 7) return false;
    x.tracked = (flags & 1) != 0;
    x.favorite = (flags & 2) != 0;
    x.own_lead = (flags & 4) != 0;
    x.resets = r.u8();
    x.every = r.mm();
    x.months = r.u16();
    x.lead = r.mm();
    x.lead_days = r.u16();
  }
  const uint32_t parts = r.u32();
  if (!r.ok || parts > kMaxParts) return false;
  for (c.part_count = 0; c.part_count < parts; ++c.part_count) {
    Part& x = c.parts[c.part_count];
    x.id = r.u32();
    x.profile = r.u8();
    x.preset = r.u8();
    x.origin = r.u8();
    x.position = r.u8();
  }
  const uint32_t events = r.u32();
  if (!r.ok || events > kMaxEvents || !book->consistent()) return false;
  if (static_cast<size_t>(r.end - r.p) != events * kEventBytes) return false;
  for (uint32_t i = 0; i < events; ++i) {
    Event e;
    e.id = r.u32();
    e.txn = r.u32();
    e.item = r.u32();
    e.link = r.u32();
    e.odo = r.reading();
    e.date = r.date();
    e.profile = r.u8();
    e.kind = r.u8();
    e.action = r.u8();
    e.source = r.u8();
    e.link_kind = r.u8();
    if (!r.ok || (schema < 5 && e.kind == kOdometerEvent) || !book->append_stored(e)) return false;
  }
  for (unsigned i = 0; i < kMaxProfiles; ++i) book->work_out_odometer(static_cast<uint8_t>(i));
  return r.ok && r.p == r.end;
}

}  // namespace

uint32_t crc32(const void* data, size_t size) {
  uint32_t table[256];
  for (uint32_t i = 0; i < 256; ++i) {
    uint32_t c = i;
    for (int k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
    table[i] = c;
  }
  const uint8_t* p = static_cast<const uint8_t*>(data);
  uint32_t crc = 0xffffffffu;
  while (size--) crc = table[(crc ^ *p++) & 0xff] ^ (crc >> 8);
  return crc ^ 0xffffffffu;
}

size_t encoded_size(const Book& book) {
  return kHeader + kFixed + 1 + kMaxProfiles * kProfileBytes + 4 +
         book.config.schedule_count * kScheduleBytes + 4 + book.config.part_count * kPartBytes + 4 +
         book.event_count() * kEventBytes + 4;
}

size_t encode(const Book& book, uint8_t* out, size_t room) {
  const size_t size = encoded_size(book);
  if (room < size) return 0;
  const Config& c = book.config;
  Writer w = {out};
  memcpy(w.p, kMagic, sizeof(kMagic));
  w.p += sizeof(kMagic);
  w.u16(kSchema);
  w.u16(0);
  w.u32(static_cast<uint32_t>(size));
  w.u64(c.generation);
  w.u32(c.next_event);
  w.u32(c.next_txn);
  w.u32(c.next_part);
  w.u8(c.active);
  w.u8(c.here);
  w.u8(c.checked);
  w.u8(c.settings.unit);
  w.u8(c.settings.accent);
  w.u8(c.settings.date_format);
  w.u8(c.settings.reminders);
  w.u64(static_cast<uint64_t>(c.settings.lead));
  w.u16(c.settings.lead_days);
  w.u8(c.settings.setup_done);
  w.u8(kMaxProfiles);
  for (unsigned i = 0; i < kMaxProfiles; ++i) {
    w.u8(c.profiles[i].used);
    w.reading(c.profiles[i].own);
    w.date(c.profiles[i].own_date);
    w.u8(c.profiles[i].own_source);
    w.u32(c.profiles[i].own_from);
    w.u32(c.profiles[i].car_from);
  }
  w.u32(c.schedule_count);
  for (uint32_t i = 0; i < c.schedule_count; ++i) {
    const Schedule& s = c.schedules[i];
    w.u16(s.item);
    w.u8(s.profile);
    w.u8(static_cast<uint8_t>((s.tracked ? 1 : 0) | (s.favorite ? 2 : 0) | (s.own_lead ? 4 : 0)));
    w.u8(s.resets);
    w.u64(static_cast<uint64_t>(s.every));
    w.u16(s.months);
    w.u64(static_cast<uint64_t>(s.lead));
    w.u16(s.lead_days);
  }
  w.u32(c.part_count);
  for (uint32_t i = 0; i < c.part_count; ++i) {
    const Part& p = c.parts[i];
    w.u32(p.id);
    w.u8(p.profile);
    w.u8(p.preset);
    w.u8(p.origin);
    w.u8(p.position);
  }
  w.u32(book.event_count());
  for (uint32_t i = 0; i < book.event_count(); ++i) {
    const Event& e = book.event(i);
    w.u32(e.id);
    w.u32(e.txn);
    w.u32(e.item);
    w.u32(e.link);
    w.reading(e.odo);
    w.date(e.date);
    w.u8(e.profile);
    w.u8(e.kind);
    w.u8(e.action);
    w.u8(e.source);
    w.u8(e.link_kind);
  }
  w.u32(crc32(out, size - 4));
  return size;
}

Decoded decode(const uint8_t* data, size_t size, Book* book) {
  book->clear();
  if (size < kHeader + 4 || size > kMaxFile || memcmp(data, kMagic, sizeof(kMagic)))
    return kCorrupt;
  Reader head = {data + sizeof(kMagic), data + kHeader, true};
  const uint16_t schema = head.u16();
  const uint16_t zero = head.u16();
  const uint32_t length = head.u32();
  const uint64_t generation = head.u64();
  Reader tail = {data + size - 4, data + size, true};
  // The frame (magic, schema, length, checksum last) is the same in every version.
  if (length != size || tail.u32() != crc32(data, size - 4) || !schema) return kCorrupt;
  if (schema > kSchema) return kNewer;
  Reader r = {data + kHeader, data + size - 4, true};
  book->config.generation = generation;
  if (zero || !body(r, schema, book)) {
    book->clear();
    return kCorrupt;
  }
  return kDecoded;
}

}  // namespace garage
