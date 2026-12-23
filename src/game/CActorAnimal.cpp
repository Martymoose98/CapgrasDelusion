#include "game/CActorAnimal.h"

static constexpr int32_t kChannels = 8;

// 0x400 bytes, all of them for its main function.
static constexpr size_t kSmallStackSize = 256;
static constexpr int32_t kSmallStackStart = 0;

// 0xA00 bytes, of which the first 0x600 are for three functions that go with a motion.
static constexpr size_t kLargeStackSize = 640;
static constexpr int32_t kLargeStackStart = 384;

CActorAnimal::CActorAnimal(void) : CActorHasScript(kChannels, kSmallStackSize, kSmallStackStart) {}

CActorAnimalHasTwoSequencer::CActorAnimalHasTwoSequencer(void) : CActorHasScript(kChannels, kLargeStackSize, kLargeStackStart) {}
