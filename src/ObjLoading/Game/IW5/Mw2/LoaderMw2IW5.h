#pragma once

#include "Asset/AssetCreatorCollection.h"
#include "Utils/MemoryManager.h"
#include "Zone/Zone.h"

namespace IW5::mw2
{
    // MW3 x64 fork: asset creators that convert MW2 (IW4) assets from zones loaded with -l into MW3 (IW5) assets.
    // They run after the MW3 sources (project files and MW3 zones from -l), so an asset that exists in MW3 always
    // wins. Dependencies go through the normal creator chain: a material of MW2 uses the MW3 technique set of the
    // same name when there is one, which keeps MW3 lighting and shadows.
    void ConfigureMw2Converters(AssetCreatorCollection& collection, Zone& zone, MemoryManager& memory);

    // The Linker registers the "main" folder of every MW2 install whose zones are given with -l. MW2 keeps most
    // texture pixels in main/*.iwd (images/<name>.iwi); they are embedded in the MW3 zone.
    void AddMw2MainFolder(const std::string& folder);

    // MW3 -> MW2 material and image converters, used when building an IW4 zone with MW3 zones given with -l.
    void ConfigureMw3ToMw2MaterialConverters(AssetCreatorCollection& collection, MemoryManager& memory);
} // namespace IW5::mw2
