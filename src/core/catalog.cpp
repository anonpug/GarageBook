// SPDX-License-Identifier: MPL-2.0
#include "core/catalog.hpp"

namespace garage {
namespace {

const uint8_t I = 1u << kInspected, S = 1u << kServiced, R = 1u << kReplaced, T = 1u << kRotated;

const CatalogEntry kCatalog[] = {
    {1, kEngine, "Engine oil", S | I, kServiced, S},
    {2, kEngine, "Oil filter", R | I, kReplaced, R},
    {3, kEngine, "Engine air filter", R | S | I, kReplaced, R | S},
    {4, kGeneral, "Cabin air filter", R | I, kReplaced, R},
    {5, kEngine, "Fuel filter", R | I, kReplaced, R},
    {6, kEngine, "Spark plugs", R | I, kReplaced, R},
    {7, kEngine, "Ignition coils", R | I, kReplaced, R},
    {8, kBrakes, "Brake fluid", S | I, kServiced, S},
    {9, kBrakes, "Front brake pads", R | I, kReplaced, R},
    {10, kBrakes, "Rear brake pads", R | I, kReplaced, R},
    {11, kBrakes, "Front rotors", R | S | I, kReplaced, R},
    {12, kBrakes, "Rear rotors", R | S | I, kReplaced, R},
    {13, kEngine, "Coolant", S | I, kServiced, S},
    {14, kEngine, "Belts and pulleys", I | R, kInspected, I | R},
    {15, kElectrical, "Battery", R | I, kReplaced, R},
    {16, kDrivetrain, "Transmission service", S | I, kServiced, S},
    {17, kDrivetrain, "Front differential", S | I, kServiced, S},
    {18, kDrivetrain, "Rear differential", S | I, kServiced, S},
    {19, kDrivetrain, "Transfer case", S | I, kServiced, S},
    {20, kTires, "Tires", R | I, kReplaced, R},
    {21, kTires, "Tire rotation", T, kRotated, T},
    {22, kTires, "Wheel alignment", S | I, kServiced, S},
    {23, kGeneral, "Wiper blades", R | I, kReplaced, R},
    {24, kGeneral, "General inspection", I, kInspected, I},
    {200, kGeneral, "Custom 1", S | R | I, kServiced, S | R},
    {201, kGeneral, "Custom 2", S | R | I, kServiced, S | R},
    {202, kGeneral, "Custom 3", S | R | I, kServiced, S | R},
    {203, kGeneral, "Custom 4", S | R | I, kServiced, S | R},
    {204, kGeneral, "Custom 5", S | R | I, kServiced, S | R},
    {205, kGeneral, "Custom 6", S | R | I, kServiced, S | R},
    {206, kGeneral, "Custom 7", S | R | I, kServiced, S | R},
    {207, kGeneral, "Custom 8", S | R | I, kServiced, S | R},
};

const PartPreset kParts[] = {
    {1, kIntake, "Air intake"},
    {2, kIntake, "Air filter"},
    {3, kIntake, "Charge pipe"},
    {4, kIntake, "Intake manifold"},
    {5, kIntake, "Turbocharger"},
    {10, kFueling, "Flex-fuel kit"},
    {11, kFueling, "Low-pressure fuel pump"},
    {12, kFueling, "High-pressure fuel pump"},
    {13, kFueling, "Injectors"},
    {14, kFueling, "Port injection kit"},
    {20, kCooling, "Intercooler"},
    {21, kCooling, "Radiator"},
    {22, kCooling, "Oil cooler"},
    {23, kCooling, "Water pump"},
    {30, kExhaust, "Downpipe"},
    {31, kExhaust, "Exhaust system"},
    {40, kSuspension, "Coilovers"},
    {41, kSuspension, "Lowering springs"},
    {42, kSuspension, "Sway bars"},
    {43, kSuspension, "Control arms"},
    {50, kPartBrakes, "Brake pad set"},
    {51, kPartBrakes, "Rotor set"},
    {52, kPartBrakes, "Big brake kit"},
    {53, kPartBrakes, "Brake lines"},
    {60, kWheels, "Wheel set"},
    {61, kWheels, "Tire set"},
    {62, kWheels, "Winter wheel set"},
    {63, kWheels, "Spacers"},
    {70, kPartDrivetrain, "Clutch"},
    {71, kPartDrivetrain, "Limited-slip differential"},
    {72, kPartDrivetrain, "Driveshaft"},
    {80, kPartElectrical, "Spark plug set"},
    {81, kPartElectrical, "Ignition coil set"},
    {82, kPartElectrical, "Battery"},
    {83, kPartElectrical, "Lighting"},
    {200, kCustomPart, "Custom part 1"},
    {201, kCustomPart, "Custom part 2"},
    {202, kCustomPart, "Custom part 3"},
    {203, kCustomPart, "Custom part 4"},
    {204, kCustomPart, "Custom part 5"},
    {205, kCustomPart, "Custom part 6"},
    {206, kCustomPart, "Custom part 7"},
    {207, kCustomPart, "Custom part 8"},
};

const Bundle kBundles[] = {
    {"Oil and filter", {1, 2, 0, 0}},
    {"Plugs and coils", {6, 7, 0, 0}},
    {"Front pads and rotors", {9, 11, 0, 0}},
    {"Rear pads and rotors", {10, 12, 0, 0}},
    {"Filters", {2, 3, 4, 5}},
};

template <class T, size_t N>
size_t count_of(const T (&)[N]) {
  return N;
}

}  // namespace

size_t catalog_count() {
  return count_of(kCatalog);
}
const CatalogEntry& catalog_at(size_t index) {
  return kCatalog[index];
}
const CatalogEntry* catalog_find(uint16_t id) {
  for (size_t i = 0; i < count_of(kCatalog); ++i)
    if (kCatalog[i].id == id) return &kCatalog[i];
  return NULL;
}

size_t part_preset_count() {
  return count_of(kParts);
}
const PartPreset& part_preset_at(size_t index) {
  return kParts[index];
}
const PartPreset* part_preset_find(uint8_t id) {
  for (size_t i = 0; i < count_of(kParts); ++i)
    if (kParts[i].id == id) return &kParts[i];
  return NULL;
}

size_t bundle_count() {
  return count_of(kBundles);
}
const Bundle& bundle_at(size_t index) {
  return kBundles[index];
}

const char* group_name(unsigned group) {
  static const char* const kNames[] = {"Engine", "Drivetrain", "Brakes",
                                       "Tires",  "Electrical", "General"};
  return group < kGroups ? kNames[group] : "Other";
}
const char* part_group_name(unsigned group) {
  static const char* const kNames[] = {"Intake",     "Fueling", "Cooling",          "Exhaust",
                                       "Suspension", "Brakes",  "Wheels and tires", "Drivetrain",
                                       "Electrical", "Custom"};
  return group < kPartGroups ? kNames[group] : "Other";
}
const char* action_name(unsigned action) {
  static const char* const kNames[] = {"Inspected", "Serviced", "Replaced",
                                       "Installed", "Removed",  "Rotated"};
  return action < kActions ? kNames[action] : "Unknown";
}

}  // namespace garage
