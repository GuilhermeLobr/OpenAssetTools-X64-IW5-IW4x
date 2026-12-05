#pragma once

#include "Asset/AssetCreatorCollection.h"
#include "Utils/MemoryManager.h"

namespace IW5::mw2
{
    // MW3 x64 fork: MW2 -> MW3 converters for sound, loaded_sound and sndcurve.
    void ConfigureMw2SoundConverters(AssetCreatorCollection& collection, MemoryManager& memory);

    // The reverse direction: MW3 -> MW2 converters, used when building an IW4 zone with MW3 zones given with -l.
    void ConfigureMw3ToMw2SoundConverters(AssetCreatorCollection& collection, MemoryManager& memory);
} // namespace IW5::mw2
