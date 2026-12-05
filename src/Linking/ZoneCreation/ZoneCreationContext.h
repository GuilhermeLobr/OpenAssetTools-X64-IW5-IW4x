#pragma once
#include "Obj/Gdt/Gdt.h"
#include "SearchPath/ISearchPath.h"
#include "Zone/AssetList/AssetList.h"
#include "Zone/Definition/ZoneDefinition.h"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

class ZoneCreationContext
{
public:
    ZoneDefinition* m_definition;
    ISearchPath* m_asset_search_path;
    std::filesystem::path m_out_dir;
    std::filesystem::path m_cache_dir;
    std::vector<std::unique_ptr<Gdt>> m_gdt_files;
    AssetList m_ignored_assets;
    // MW3 x64 fork: text of the .zone file, stored in the fastfile so a dump can restore it
    std::string m_zone_source;
    // MW3 x64 fork: texts (key, value) of the original zone with the same name given with -l, used when there is no .str
    std::vector<std::pair<std::string, std::string>> m_original_localize;

    ZoneCreationContext();
    ZoneCreationContext(ZoneDefinition* definition, ISearchPath* assetSearchPath, std::filesystem::path outDir, std::filesystem::path cacheDir);
};
