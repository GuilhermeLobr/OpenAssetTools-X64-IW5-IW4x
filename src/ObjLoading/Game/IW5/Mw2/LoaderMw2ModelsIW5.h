#pragma once

#include "Asset/AssetCreatorCollection.h"
#include "Utils/MemoryManager.h"
#include "Zone/Zone.h"

namespace IW5::mw2
{
    // MW3 x64 fork: MW2 -> MW3 converters for xmodel, xmodelsurfs, xanim, physcollmap and physpreset.
    void ConfigureMw2ModelConverters(AssetCreatorCollection& collection, Zone& zone, MemoryManager& memory);

    // MW3 -> MW2 xanim converter, used when building an IW4 zone with MW3 zones given with -l.
    void ConfigureMw3ToMw2ModelConverters(AssetCreatorCollection& collection, Zone& zone, MemoryManager& memory);
    void ConfigureMw3ToMw2AnimConverter(AssetCreatorCollection& collection, Zone& zone, MemoryManager& memory);
} // namespace IW5::mw2
