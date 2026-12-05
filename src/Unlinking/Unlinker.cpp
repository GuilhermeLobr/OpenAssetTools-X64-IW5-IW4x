#include "Unlinker.h"

#include "ContentLister/ContentPrinter.h"
#include "Diag/TechsetInfo.h"
#include "Game/IW5/ZoneArchIW5.h"
#include "GscDecompile/GscDecompileIW5x64.h"
#include "Game/AutoSearchPaths.h"
#include "IObjLoader.h"
#include "ObjWriter.h"
#include "ObjWriting.h"
#include "SearchPath/OutputPathFilesystem.h"
#include "SearchPath/SharedSearchPaths.h"
#include "UnlinkerArgs.h"
#include "Utils/Logging/Log.h"
#include "Zone/Definition/ZoneDefWriter.h"
#include "Zone/LoadedZoneInformation.h"
#include "ZoneLoading.h"

#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <ranges>

namespace fs = std::filesystem;

namespace
{
    class ReferencedSearchPaths
    {
    public:
        ReferencedSearchPaths()
            : m_shared_search_paths(nullptr)
        {
        }

        ReferencedSearchPaths(SharedSearchPaths& sharedSearchPaths, std::vector<std::string> searchPaths)
            : m_shared_search_paths(&sharedSearchPaths),
              m_search_paths(std::move(searchPaths))
        {
        }

        ~ReferencedSearchPaths()
        {
            Clear();
        }

        ReferencedSearchPaths(const ReferencedSearchPaths& other) = delete;

        ReferencedSearchPaths(ReferencedSearchPaths&& other) noexcept
            : m_shared_search_paths(other.m_shared_search_paths),
              m_search_paths(std::move(other.m_search_paths))
        {
            other.m_shared_search_paths = nullptr;
        }

        ReferencedSearchPaths& operator=(const ReferencedSearchPaths& other) = delete;

        ReferencedSearchPaths& operator=(ReferencedSearchPaths&& other) noexcept
        {
            m_shared_search_paths = other.m_shared_search_paths;
            other.m_shared_search_paths = nullptr;
            m_search_paths = std::move(other.m_search_paths);

            return *this;
        }

        void Clear()
        {
            if (m_shared_search_paths)
            {
                for (const auto& searchPath : m_search_paths)
                    m_shared_search_paths->UnrefSearchPath(searchPath);
            }
            m_shared_search_paths = nullptr;
        }

    private:
        SharedSearchPaths* m_shared_search_paths;
        std::vector<std::string> m_search_paths;
    };

    [[nodiscard]] std::vector<std::string> GetSearchPathsForZone(const std::string& zonePath, const GameId gameId)
    {
        return AutoSearchPaths::GetForGame(gameId)->GetSearchPathsForZonePath(zonePath);
    }

    void LogLoadedZone(const Zone& zone)
    {
        const auto* game = IGame::GetGameById(zone.m_game_id);

        con::info("Loaded zone \"{}\" ({})", zone.m_name, game->GetShortName());
    }

    class UnlinkerImpl : public Unlinker
    {
    public:
        explicit UnlinkerImpl(UnlinkerArgs args)
            : m_args(std::move(args))
        {
        }

        bool Start() override
        {
            SharedSearchPaths paths;
            for (const auto& userPath : m_args.m_user_search_paths)
                paths.RefSearchPath(userPath);

            if (!LoadZones(paths))
                return false;

            const auto result = UnlinkZones(paths);

            UnloadZones(paths);

            paths.Clear();

            Summarize(result);

            return result;
        }

    private:
        [[nodiscard]] bool ShouldLoadObj() const
        {
            return m_args.m_task != UnlinkerArgs::ProcessingTask::LIST && !m_args.m_skip_obj;
        }

        [[nodiscard]] bool WriteZoneDefinitionFile(const Zone& zone, const fs::path& zoneDefinitionFileFolder) const
        {
            auto zoneDefinitionFilePath(zoneDefinitionFileFolder);
            zoneDefinitionFilePath.append(zone.m_name);
            zoneDefinitionFilePath.replace_extension(".zone");

            std::ofstream zoneDefinitionFile(zoneDefinitionFilePath, std::fstream::out | std::fstream::binary);
            if (!zoneDefinitionFile.is_open())
            {
                con::error("Failed to open file for zone definition file of zone \"{}\".", zone.m_name);
                return false;
            }

            const auto* zoneDefWriter = IZoneDefWriter::GetZoneDefWriterForGame(zone.m_game_id);
            zoneDefWriter->WriteZoneDef(zoneDefinitionFile, zone, m_args.m_use_gdt, m_args.m_minimal_zone_def);

            zoneDefinitionFile.close();

            return true;
        }

        // MW3 x64 fork: if the Linker stored the user's .zone in the fastfile, it becomes the dumped .zone (comments and order
        // kept) and the generated list of every asset is kept next to it as <zone>_all_assets.zone
        static void RestoreOriginalZoneDefinition(const Zone& zone, const fs::path& outputFolder)
        {
            std::error_code ec;
            const auto storedFolder = outputFolder / "oat_zone_source";
            fs::path stored = storedFolder / std::format("{}.zone", zone.m_name);
            if (!fs::is_regular_file(stored, ec))
            {
                // the fastfile may have been renamed after it was built
                stored.clear();
                for (const auto& entry : fs::directory_iterator(storedFolder, ec))
                    stored = entry.path();
                if (stored.empty())
                    return;
            }

            const auto sourceFolder = outputFolder / "zone_source";
            const auto zoneFile = sourceFolder / std::format("{}.zone", zone.m_name);
            const auto allAssetsFile = sourceFolder / std::format("{}_all_assets.zone", zone.m_name);

            std::ifstream generated(zoneFile, std::ios::binary);
            std::string line;
            std::string filtered;
            while (std::getline(generated, line))
            {
                if (line.find(",oat_zone_source/") == std::string::npos)
                    filtered.append(line).append("\n");
            }
            generated.close();
            std::ofstream(allAssetsFile, std::ios::binary) << filtered;

            fs::copy_file(stored, zoneFile, fs::copy_options::overwrite_existing, ec);
            if (ec)
            {
                con::error("Could not restore the original .zone of \"{}\": {}", zone.m_name, ec.message());
                return;
            }
            fs::remove_all(storedFolder, ec);
            con::info("Restored the original .zone of \"{}\" (every asset is listed in {})", zone.m_name, allAssetsFile.filename().string());
        }

        static bool OpenGdtFile(const Zone& zone, const fs::path& outputFolder, std::ofstream& stream)
        {
            auto gdtFilePath(outputFolder);
            gdtFilePath.append("source_data");

            fs::create_directories(gdtFilePath);

            gdtFilePath.append(zone.m_name);
            gdtFilePath.replace_extension(".gdt");

            stream = std::ofstream(gdtFilePath, std::fstream::out | std::fstream::binary);
            if (!stream.is_open())
            {
                con::error("Failed to open file for zone definition file of zone \"{}\".", zone.m_name);
                return false;
            }

            return true;
        }

        void UpdateAssetIncludesAndExcludes(const AssetDumpingContext& context) const
        {
            const auto gameId = context.m_zone.m_game_id;
            const auto* game = IGame::GetGameById(gameId);
            const auto assetTypeCount = game->GetAssetTypeCount();

            const auto initialValue = m_args.m_asset_type_handling == UnlinkerArgs::AssetTypeHandling::EXCLUDE;
            ObjWriting::Configuration.AssetTypesToHandleBitfield = std::vector(assetTypeCount, initialValue);

            std::vector<bool> handledSpecifiedAssets(m_args.m_specified_asset_types.size());
            auto anySpecifiedValueInvalid = false;
            for (const auto& specifiedValue : m_args.m_specified_asset_types)
            {
                const auto maybeAssetType = game->FindAssetTypeByName(specifiedValue);
                if (!maybeAssetType)
                {
                    con::error("Unknown asset type \"{}\"", specifiedValue);
                    anySpecifiedValueInvalid = true;
                    continue;
                }

                ObjWriting::Configuration.AssetTypesToHandleBitfield[*maybeAssetType] = !initialValue;
            }

            if (anySpecifiedValueInvalid)
            {
                con::error("Valid asset types are:");

                auto first = true;
                std::ostringstream ss;
                for (auto i = 0u; i < assetTypeCount; i++)
                {
                    const auto assetTypeName = std::string(*game->GetAssetTypeName(i));

                    if (first)
                        first = false;
                    else
                        ss << ", ";
                    ss << assetTypeName;
                }
                con::error(ss.str());
            }
        }

        /**
         * \brief Performs the tasks specified by the command line arguments on the specified zone.
         * \param searchPath The search path for obj data.
         * \param zone The zone to handle.
         * \return \c true if handling the zone was successful, otherwise \c false
         */
        bool HandleZone(ISearchPath& searchPath, Zone& zone) const
        {
            if (m_args.m_task == UnlinkerArgs::ProcessingTask::LIST)
            {
                const ContentPrinter printer(zone);
                printer.PrintContent();
            }
            else if (m_args.m_task == UnlinkerArgs::ProcessingTask::DUMP)
            {
                const auto outputFolderPathStr = m_args.GetOutputFolderPathForZone(zone);
                const fs::path outputFolderPath(outputFolderPathStr);
                fs::create_directories(outputFolderPath);

                fs::path zoneDefinitionFileFolder(outputFolderPath);
                zoneDefinitionFileFolder.append("zone_source");
                fs::create_directories(zoneDefinitionFileFolder);

                if (!WriteZoneDefinitionFile(zone, zoneDefinitionFileFolder))
                    return false;

                OutputPathFilesystem outputFolderOutputPath(outputFolderPath);
                AssetDumpingContext context(zone, outputFolderPathStr, outputFolderOutputPath, searchPath, std::nullopt);

                std::ofstream gdtStream;
                if (m_args.m_use_gdt)
                {
                    if (!OpenGdtFile(zone, outputFolderPath, gdtStream))
                        return false;
                    auto gdt = std::make_unique<GdtOutputStream>(gdtStream);
                    gdt->BeginStream();

                    const auto* game = IGame::GetGameById(zone.m_game_id);
                    gdt->WriteVersion(GdtVersion(game->GetShortName(), 1));

                    context.m_gdt = std::move(gdt);
                }

                UpdateAssetIncludesAndExcludes(context);

                auto* objWriter = IObjWriter::GetObjWriterForGame(zone.m_game_id);

                con::info("Dumping zone {} into folder \"{}\"", zone.m_name, outputFolderPath.string());
                auto result = objWriter->DumpZone(context);

                if (m_args.m_use_gdt)
                {
                    context.m_gdt->EndStream();
                    gdtStream.close();
                }

                if (!result)
                {
                    con::error("Dumping zone failed!");
                    return false;
                }

                RestoreOriginalZoneDefinition(zone, outputFolderPath);

                // MW3 x64 fork: also write decompiled .gsc files to <dump>/decompiled/<zone>, and tell the Linker
                // which MW3 build the dump came from
                if (zone.m_game_id == GameId::IW5)
                {
#ifdef ARCH_x64
                    constexpr auto isX64 = true;
#else
                    constexpr auto isX64 = false;
#endif
                    if (!m_args.m_skip_gsc_decompile)
                        gsc_decompile::DecompileZoneScripts(outputFolderPath, zone.m_name, isX64);
                    WriteOriginMarker(outputFolderPath, isX64 ? IW5::zone_arch::FastFileKind::MW3_X64 : IW5::zone_arch::FastFileKind::MW3_X86);
                }
            }

            return true;
        }

        // MW3 x64 fork: tells the Linker which game/architecture this dump came from ("x86", "x64" or "mw2")
        static void WriteOriginMarker(const fs::path& outputFolder, const IW5::zone_arch::FastFileKind kind)
        {
            std::ofstream marker(outputFolder / IW5::zone_arch::DUMP_MARKER_FILE_NAME, std::ios::binary);
            marker << IW5::zone_arch::ToString(kind) << std::endl;
        }

        // MW3 x64 fork: MW3 x86 and MW2 zones are handed to the 32-bit build of this fork (x86/Unlinker.exe)
        bool UnlinkX86Zone(const std::string& zonePath, const IW5::zone_arch::FastFileKind kind) const
        {
            auto args = m_args.m_passthrough_args;
            args.emplace_back(zonePath);
            const auto result = gsc_decompile::RunBundledX86Tool("Unlinker.exe", args);
            if (result != 0)
            {
                con::error("The 32-bit OAT could not handle \"{}\"", zonePath);
                return false;
            }

            if (m_args.m_task == UnlinkerArgs::ProcessingTask::DUMP && !m_args.m_skip_gsc_decompile)
            {
                const auto zoneName = fs::path(zonePath).stem().string();
                const fs::path outputFolder(m_args.GetOutputFolderPathForZoneName(zoneName, kind == IW5::zone_arch::FastFileKind::MW2 ? "iw4" : "iw5"));
                if (fs::is_directory(outputFolder))
                    WriteOriginMarker(outputFolder, kind == IW5::zone_arch::FastFileKind::UNKNOWN ? IW5::zone_arch::FastFileKind::MW3_X86 : kind);
            }
            return true;
        }

        bool LoadZones(SharedSearchPaths& paths)
        {
            for (const auto& zonePath : m_args.m_zones_to_load)
            {
                if (!fs::is_regular_file(zonePath))
                {
                    con::error("Could not find file \"{}\".", zonePath);
                    continue;
                }

                auto absoluteZoneDirectory = absolute(std::filesystem::path(zonePath).remove_filename()).string();

                auto maybeZone = ZoneLoading::LoadZone(zonePath, std::nullopt);
                if (!maybeZone)
                {
                    con::error("Failed to load zone \"{}\": {}", zonePath, maybeZone.error());
                    return false;
                }

                auto zone = std::move(*maybeZone);

                LogLoadedZone(*zone);

                auto searchPathsForZone = GetSearchPathsForZone(absoluteZoneDirectory, zone->m_game_id);
                for (const auto& searchPath : searchPathsForZone)
                    paths.RefSearchPath(searchPath);

                if (ShouldLoadObj())
                {
                    const auto* objLoader = IObjLoader::GetObjLoaderForGame(zone->m_game_id);
                    objLoader->LoadReferencedContainersForZone(paths.GetSearchPath(), *zone);
                }

                m_loaded_zones.emplace_back(
                    std::make_unique<LoadedZoneInformation>(std::move(zone), std::move(absoluteZoneDirectory), std::move(searchPathsForZone)));
            }

            return true;
        }

        void UnloadZones(SharedSearchPaths& paths)
        {
            for (auto& loadedZone : std::ranges::reverse_view(m_loaded_zones))
            {
                // Copy zone name since we deallocate before logging
                const auto zoneName = loadedZone->GetZone().m_name;

                if (ShouldLoadObj())
                {
                    const auto* objLoader = IObjLoader::GetObjLoaderForGame(loadedZone->GetZone().m_game_id);
                    objLoader->UnloadContainersOfZone(loadedZone->GetZone());
                }

                for (const auto& searchPath : loadedZone->GetSearchPaths())
                    paths.UnrefSearchPath(searchPath);

                loadedZone.reset();

                con::info("Unloaded zone \"{}\"", zoneName);
            }

            m_loaded_zones.clear();
        }

        bool UnlinkZones(SharedSearchPaths& paths) const
        {
            ReferencedSearchPaths previousSearchPaths;

            for (const auto& zonePath : m_args.m_zones_to_unlink)
            {
                if (!fs::is_regular_file(zonePath))
                {
                    con::error("Could not find file \"{}\".", zonePath);
                    continue;
                }

                auto zoneDirectory = fs::path(zonePath).remove_filename();
                if (zoneDirectory.empty())
                    zoneDirectory = fs::current_path();
                auto absoluteZoneDirectory = absolute(zoneDirectory).string();

                // MW3 x64 fork: MW3 x86 and MW2 zones are handled by the bundled 32-bit build
                const auto kind = IW5::zone_arch::Detect(zonePath);
#ifdef ARCH_x64
                if (!diag::IsTechsetInfoRequested() && (kind == IW5::zone_arch::FastFileKind::MW3_X86 || kind == IW5::zone_arch::FastFileKind::MW2))
                {
                    con::info("\"{}\" is a {} zone, using the 32-bit OAT",
                              zonePath,
                              kind == IW5::zone_arch::FastFileKind::MW2 ? "MW2 (IW4)" : "32-bit (x86) MW3");
                    if (!UnlinkX86Zone(zonePath, kind))
                        return false;
                    continue;
                }
#else
                // 32-bit build: handles MW3 x86 and MW2 itself, cannot read MW3 x64 zones
                if (kind == IW5::zone_arch::FastFileKind::MW3_X64)
                {
                    con::error("\"{}\" is an MW3 x64 zone, use the 64-bit Unlinker.exe", zonePath);
                    return false;
                }
#endif

                auto maybeZone = ZoneLoading::LoadZone(zonePath, std::nullopt);
                if (!maybeZone)
                {
#ifdef ARCH_x64
                    if (kind == IW5::zone_arch::FastFileKind::UNKNOWN)
                    {
                        con::info("Could not load \"{}\" as an x64 zone ({}), trying the 32-bit OAT", zonePath, maybeZone.error());
                        if (UnlinkX86Zone(zonePath, kind))
                            continue;
                    }
#endif
                    con::error("Failed to load zone \"{}\": {}", zonePath, maybeZone.error());
                    return false;
                }

                auto zone = std::move(*maybeZone);

                LogLoadedZone(*zone);

                auto searchPathsForZone = GetSearchPathsForZone(absoluteZoneDirectory, zone->m_game_id);
                for (const auto& searchPath : searchPathsForZone)
                    paths.RefSearchPath(searchPath);

                previousSearchPaths.Clear();
                previousSearchPaths = ReferencedSearchPaths(paths, std::move(searchPathsForZone));

                if (diag::IsTechsetInfoRequested())
                {
                    diag::PrintTechsetInfo(*zone);
                    continue;
                }

                const auto* objLoader = IObjLoader::GetObjLoaderForGame(zone->m_game_id);
                if (ShouldLoadObj())
                    objLoader->LoadReferencedContainersForZone(paths.GetSearchPath(), *zone);

                if (!HandleZone(paths.GetSearchPath(), *zone))
                    return false;

                if (ShouldLoadObj())
                    objLoader->UnloadContainersOfZone(*zone);

                // Copy zone name for using it after freeing the zone
                std::string zoneName = zone->m_name;
                zone.reset();
                con::info("Unloaded zone \"{}\"", zoneName);
            }

            previousSearchPaths.Clear();

            return true;
        }

        static void Summarize(const bool result)
        {
            const char* resultStr = result ? "Finished" : "Failed";
            con::info("{} with {} warnings, {} errors", resultStr, con::warning_count(), con::error_count());
        }

        UnlinkerArgs m_args;
        std::vector<std::unique_ptr<LoadedZoneInformation>> m_loaded_zones;
    };
} // namespace

std::unique_ptr<Unlinker> Unlinker::Create(UnlinkerArgs args)
{
    return std::make_unique<UnlinkerImpl>(std::move(args));
}
