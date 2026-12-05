#pragma once

#include "Game/IW4/IW4.h"
#include "Game/IW5/IW5.h"
#include "Pool/GlobalAssetPool.h"

#include <string>

// MW3 x64 fork: OAT v0.34 replaced the per-struct GlobalAssetPool<T> with GameGlobalAssetPools, which is indexed by
// game and asset definition. The MW2 -> MW3 converters look assets up by struct type (an MW2 asset from the zones
// given with -l, or an MW3 asset that already exists), so this maps each struct type they use to its game and asset.
namespace IW5::mw2
{
    template<typename T> struct GlobalAssetOf;

#define OAT_MW2_GLOBAL_ASSET(GameNs, StructType, AssetType)                                                                                                    \
    template<> struct GlobalAssetOf<GameNs::StructType>                                                                                                        \
    {                                                                                                                                                          \
        using Asset = GameNs::AssetType;                                                                                                                       \
        static constexpr auto GAME = GameId::GameNs;                                                                                                           \
    };

    OAT_MW2_GLOBAL_ASSET(IW4, PhysPreset, AssetPhysPreset)
    OAT_MW2_GLOBAL_ASSET(IW4, PhysCollmap, AssetPhysCollMap)
    OAT_MW2_GLOBAL_ASSET(IW4, XAnimParts, AssetXAnim)
    OAT_MW2_GLOBAL_ASSET(IW4, XModelSurfs, AssetXModelSurfs)
    OAT_MW2_GLOBAL_ASSET(IW4, XModel, AssetXModel)
    OAT_MW2_GLOBAL_ASSET(IW4, Material, AssetMaterial)
    OAT_MW2_GLOBAL_ASSET(IW4, MaterialPixelShader, AssetPixelShader)
    OAT_MW2_GLOBAL_ASSET(IW4, MaterialVertexShader, AssetVertexShader)
    OAT_MW2_GLOBAL_ASSET(IW4, MaterialVertexDeclaration, AssetVertexDecl)
    OAT_MW2_GLOBAL_ASSET(IW4, MaterialTechniqueSet, AssetTechniqueSet)
    OAT_MW2_GLOBAL_ASSET(IW4, GfxImage, AssetImage)
    OAT_MW2_GLOBAL_ASSET(IW4, snd_alias_list_t, AssetSound)
    OAT_MW2_GLOBAL_ASSET(IW4, SndCurve, AssetSoundCurve)
    OAT_MW2_GLOBAL_ASSET(IW4, LoadedSound, AssetLoadedSound)
    OAT_MW2_GLOBAL_ASSET(IW4, WeaponCompleteDef, AssetWeapon)
    OAT_MW2_GLOBAL_ASSET(IW4, FxEffectDef, AssetFx)
    OAT_MW2_GLOBAL_ASSET(IW4, TracerDef, AssetTracer)

    OAT_MW2_GLOBAL_ASSET(IW5, GfxImage, AssetImage)
    OAT_MW2_GLOBAL_ASSET(IW5, MaterialTechniqueSet, AssetTechniqueSet)
    OAT_MW2_GLOBAL_ASSET(IW5, XModelSurfs, AssetXModelSurfs)
    OAT_MW2_GLOBAL_ASSET(IW5, LoadedSound, AssetLoadedSound)
    OAT_MW2_GLOBAL_ASSET(IW5, snd_alias_list_t, AssetSound)
    OAT_MW2_GLOBAL_ASSET(IW5, SndCurve, AssetSoundCurve)
    OAT_MW2_GLOBAL_ASSET(IW5, XAnimParts, AssetXAnim)
    OAT_MW2_GLOBAL_ASSET(IW5, Material, AssetMaterial)
    OAT_MW2_GLOBAL_ASSET(IW5, XModel, AssetXModel)
    OAT_MW2_GLOBAL_ASSET(IW5, PhysPreset, AssetPhysPreset)
    OAT_MW2_GLOBAL_ASSET(IW5, PhysCollmap, AssetPhysCollMap)
    OAT_MW2_GLOBAL_ASSET(IW5, FxEffectDef, AssetFx)
    OAT_MW2_GLOBAL_ASSET(IW5, TracerDef, AssetTracer)
    OAT_MW2_GLOBAL_ASSET(IW5, WeaponCompleteDef, AssetWeapon)

#undef OAT_MW2_GLOBAL_ASSET

    // The asset of this name in the zones loaded with -l (complete asset or reference), or nullptr
    template<typename T> XAssetInfo<T>* GetGlobalAsset(const std::string& name)
    {
        using Def = GlobalAssetOf<T>;
        return GameGlobalAssetPools::GetGlobalPoolsForGame(Def::GAME)->template GetAsset<typename Def::Asset>(name);
    }
} // namespace IW5::mw2
