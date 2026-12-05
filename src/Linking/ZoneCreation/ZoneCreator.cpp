#include "Utils/Logging/Log.h"
#include "ZoneCreator.h"

#include "Game/IW5/IW5.h"
#include "Gdt/GdtLookup.h"
#include "IObjCompiler.h"
#include "IObjLoader.h"
#include "Localize/LocalizeCommon.h"
#include "SearchPath/OutputPathFilesystem.h"

#include <cassert>
#include <format>
#include <sstream>

namespace
{
    std::unique_ptr<Zone> CreateZone(const ZoneCreationContext& context, const GameId gameId)
    {
        return std::make_unique<Zone>(context.m_definition->m_name, 0, gameId, GamePlatform::PC);
    }

    std::vector<Gdt*> CreateGdtList(const ZoneCreationContext& context)
    {
        std::vector<Gdt*> gdtList;
        gdtList.reserve(context.m_gdt_files.size());
        for (const auto& gdt : context.m_gdt_files)
            gdtList.push_back(gdt.get());

        return gdtList;
    }

    void IgnoreReferencesFromAssets(ZoneCreationContext& context)
    {
        for (const auto& assetEntry : context.m_definition->m_assets)
        {
            if (!assetEntry.m_is_reference)
                continue;

            context.m_ignored_assets.m_entries.emplace_back(assetEntry.m_asset_type, assetEntry.m_asset_name, assetEntry.m_is_reference);
        }
    }

    // MW3 x64 fork: the user's .zone file is kept in the fastfile as a rawfile, so the Unlinker can restore comments and order
    constexpr auto ZONE_SOURCE_PREFIX = "oat_zone_source/";

    class ZoneSourceSearchPath final : public ISearchPath
    {
    public:
        ZoneSourceSearchPath(ISearchPath& base, std::string fileName, const std::string& content)
            : m_base(base),
              m_file_name(std::move(fileName)),
              m_content(content)
        {
        }

        SearchPathOpenFile Open(const std::string& fileName) override
        {
            if (!m_content.empty() && fileName == m_file_name)
                return SearchPathOpenFile(std::make_unique<std::istringstream>(m_content, std::ios::in | std::ios::binary),
                                          static_cast<int64_t>(m_content.size()));
            return m_base.Open(fileName);
        }

        const std::string& GetPath() override
        {
            return m_base.GetPath();
        }

        void Find(const SearchPathSearchOptions& options, const std::function<void(const std::string&)>& callback) override
        {
            m_base.Find(options, callback);
        }

    private:
        ISearchPath& m_base;
        std::string m_file_name;
        const std::string& m_content;
    };
} // namespace

namespace zone_creator
{
    void InitLookup(const ZoneCreationContext& context, GdtLookup& lookup)
    {
        std::vector<const Gdt*> gdtFiles;
        gdtFiles.reserve(context.m_gdt_files.size());

        for (const auto& gdt : context.m_gdt_files)
        {
            gdtFiles.emplace_back(gdt.get());
        }

        lookup.Initialize(gdtFiles);
    }

    std::unique_ptr<Zone> CreateZoneForDefinition(GameId gameId, ZoneCreationContext& context)
    {
        auto zone = CreateZone(context, gameId);

        IgnoreReferencesFromAssets(context);
        IgnoredAssetLookup ignoredAssetLookup(context.m_ignored_assets);

        GdtLookup lookup;
        InitLookup(context, lookup);

        const auto* objCompiler = IObjCompiler::GetObjCompilerForGame(gameId);
        const auto* objLoader = IObjLoader::GetObjLoaderForGame(gameId);

        AssetCreatorCollection creatorCollection(*zone);
        ZoneDefinitionContext zoneDefinitionContext(*context.m_definition);
        AssetCreationContext creationContext(*zone, &creatorCollection, &ignoredAssetLookup);

        OutputPathFilesystem outDir(context.m_out_dir);
        OutputPathFilesystem cacheDir(context.m_cache_dir);
        const auto zoneSourceName = std::format("{}{}.zone", ZONE_SOURCE_PREFIX, context.m_definition->m_name);
        ZoneSourceSearchPath searchPath(*context.m_asset_search_path, zoneSourceName, context.m_zone_source);

        objCompiler->ConfigureCreatorCollection(
            creatorCollection, *zone, zoneDefinitionContext, searchPath, lookup, creationContext, outDir, cacheDir);
        objLoader->ConfigureCreatorCollection(creatorCollection, *zone, searchPath, lookup);

        for (const auto& assetEntry : context.m_definition->m_assets)
        {
            // MW3 x64 fork: the dumper lists "xmodelsurfs" on their own lines, but they can only be loaded together with the
            // model that owns them, so a line that cannot be satisfied on its own is skipped.
            const auto* game = IGame::GetGameById(zone->m_game_id);
            const auto optional = game->GetAssetTypeName(assetEntry.m_asset_type).value_or("") == std::string("xmodelsurfs");
            // a stored .zone from an older build is replaced by the current one
            if (assetEntry.m_asset_name.starts_with(ZONE_SOURCE_PREFIX))
            {
                ++zoneDefinitionContext.m_asset_index_in_definition;
                continue;
            }
            // MW3 x64 fork: "localize,<zone>" without a .str on disk takes the texts of the original zone
            if (gameId == GameId::IW5 && assetEntry.m_asset_type == IW5::ASSET_TYPE_LOCALIZE_ENTRY
                && assetEntry.m_asset_name == context.m_definition->m_name && !context.m_original_localize.empty()
                && !searchPath
                        .Open(std::format("{}/localizedstrings/{}.str", LocalizeCommon::GetNameOfLanguage(zone->m_language), assetEntry.m_asset_name))
                        .IsOpen())
            {
                for (const auto& [key, value] : context.m_original_localize)
                {
                    auto* entry = zone->Memory().Alloc<IW5::LocalizeEntry>();
                    entry->name = zone->Memory().Dup(key.c_str());
                    entry->value = zone->Memory().Dup(value.c_str());
                    creationContext.AddAsset<IW5::AssetLocalize>(key, entry);
                }
                con::info("Took {} texts of \"{}\" from the original zone", context.m_original_localize.size(), assetEntry.m_asset_name);
                ++zoneDefinitionContext.m_asset_index_in_definition;
                continue;
            }
            const auto* createdAsset = creationContext.LoadDependencyGeneric(assetEntry.m_asset_type, assetEntry.m_asset_name, !optional);

            if (!createdAsset)
            {
                if (!optional)
                    return nullptr;

                con::warn("Skipped \"xmodelsurfs,{}\": it is added by the xmodel that uses it", assetEntry.m_asset_name);
            }

            ++zoneDefinitionContext.m_asset_index_in_definition;
        }

        if (!context.m_zone_source.empty())
        {
            const auto rawFileType = IGame::GetGameById(gameId)->FindAssetTypeByName("rawfile");
            if (!rawFileType || !creationContext.LoadDependencyGeneric(*rawFileType, zoneSourceName, true))
                con::warn("Could not store the .zone file in the fastfile, a dump will not restore its comments");
        }

        creatorCollection.FinalizeZone(creationContext);

        return zone;
    }
} // namespace zone_creator
