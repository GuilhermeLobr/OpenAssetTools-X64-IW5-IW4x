#pragma once

#include "Asset/AssetCreatorCollection.h"
#include "Utils/MemoryManager.h"

namespace IW5::mw2
{
    // MW3 x64 fork: MW2 -> MW3 converters for fx and tracer.
    void ConfigureMw2FxConverters(AssetCreatorCollection& collection, MemoryManager& memory);

    // MW3 -> MW2 fx and tracer converters, used when building an IW4 zone with MW3 zones given with -l.
    void ConfigureMw3ToMw2FxConverters(AssetCreatorCollection& collection, MemoryManager& memory);
} // namespace IW5::mw2
