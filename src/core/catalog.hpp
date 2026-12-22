// SPDX-License-Identifier: MPL-2.0
/* What can be tracked. Ids are stored in the owner's book: never renumber or
 * reuse one. Nothing here is a recommendation: no entry has an interval, and
 * none says that a job applies to a given car. */
#ifndef GARAGE_CORE_CATALOG_HPP
#define GARAGE_CORE_CATALOG_HPP

#include <stddef.h>
#include <stdint.h>

namespace garage {

enum Group { kEngine, kDrivetrain, kBrakes, kTires, kElectrical, kGeneral, kGroups };

/* What was done. Stored: never renumber. */
enum Action {
  kInspected = 0,
  kServiced = 1,
  kReplaced = 2,
  kInstalled = 3,
  kRemoved = 4,
  kRotated = 5,
  kActions
};
inline uint8_t bit(Action a) {
  return static_cast<uint8_t>(1u << a);
}

struct CatalogEntry {
  uint16_t id;
  uint8_t group;
  const char* name;
  uint8_t actions;  // offered when logging, bits of Action
  uint8_t first;    // the one offered first
  uint8_t resets;   // those that restart the interval unless the owner changes it
};

/* What a part is. Stored ids, as above. */
enum PartGroup {
  kIntake,
  kFueling,
  kCooling,
  kExhaust,
  kSuspension,
  kPartBrakes,
  kWheels,
  kPartDrivetrain,
  kPartElectrical,
  kCustomPart,
  kPartGroups
};

struct PartPreset {
  uint8_t id;
  uint8_t group;
  const char* name;
};

static const uint16_t kFirstCustom = 200;  // Custom 1..8: 200..207
static const unsigned kCustomSlots = 8;

size_t catalog_count();
const CatalogEntry& catalog_at(size_t index);
/* NULL for an id this version does not know. */
const CatalogEntry* catalog_find(uint16_t id);

size_t part_preset_count();
const PartPreset& part_preset_at(size_t index);
const PartPreset* part_preset_find(uint8_t id);

/* Jobs often done together. A bundle only offers its items: none is ticked. */
struct Bundle {
  const char* name;
  uint16_t items[4];  // 0 ends the list
};
size_t bundle_count();
const Bundle& bundle_at(size_t index);

const char* group_name(unsigned group);
const char* part_group_name(unsigned group);
const char* action_name(unsigned action);

}  // namespace garage

#endif
