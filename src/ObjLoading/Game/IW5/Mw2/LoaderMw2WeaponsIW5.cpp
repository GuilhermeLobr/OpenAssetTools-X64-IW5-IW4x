#include "LoaderMw2WeaponsIW5.h"

#include "Asset/AssetRegistration.h"
#include "Game/IW4/IW4.h"
#include "Game/IW5/IW5.h"
#include "Mw2GlobalPoolsIW5.h"
#include "Utils/Logging/Log.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <set>
#include <vector>
#include <string>
#include <type_traits>

// MW3 x64 fork: MW2 -> MW3 conversion of weapons.
// - 366 WeaponDef fields have the same name and type in both games: WeaponDefCommonFields.generated.h (genweapon.py).
// - Enums: only weapType_t differs (MW3 inserts WEAPTYPE_NONE = 0, confirmed by data: bullet weapons have type 1 in
//   63 of 83 MW3 weapons). Other enums have identical value tables in the OAT headers.
// - weapAnimFiles_t: 0..34 equal; MW3 inserts 4 blast anims at 35..38, so ADS_UP 35 -> 39, ADS_DOWN 36 -> 40.
// - stateTimers: 40 of 49 MW3 timers have the name of an MW2 WeaponDef field; overlay <- overlayMaterial* etc.
// - Fields without MW2 source, measured on 83 MW3 weapons (common_survival, common_specialops, so_survival_mp_dome):
//   riot shield health/mult 500/0.5 for bullet weapons (57/63), 0/0 for grenade/projectile, 2000/0.75 riot shield;
//   canHoldBreath for sniper class (4/5); blast times by class (sniper 600, rifle/mg/smg/pistol 660, others 1000,
//   turret 0); interruptable times 0 (58/83); turret/airburst/variable zoom/stick flags 0; adsIdleLerp 0 (47/83).
//   MW3 akimbo timers and *Akimbo times get the normal value (MW2 has no separate akimbo timing).

namespace
{
    std::string CleanName(const char* name)
    {
        std::string n(name ? name : "");
        if (!n.empty() && n[0] == ',')
            n.erase(0, 1);
        return n;
    }

    int Iw4ToIw5AnimIndex(const int i)
    {
        return i <= 34 ? i : i + 4; // ADS_UP / ADS_DOWN
    }

    class Helper
    {
    public:
        Helper(MemoryManager& memory, Zone& zone, const Zone& from, AssetCreationContext& context, GenericAssetRegistration& registration)
            : m_memory(memory),
              m_zone(zone),
              m_from(from),
              m_context(context),
              m_registration(registration)
        {
        }

        const char* Str(const char* s) const
        {
            return s ? m_memory.Dup(s) : nullptr;
        }

        IW5::Material* Material(const IW4::Material* m)
        {
            return m && m->info.name ? Dep<IW5::AssetMaterial>(m->info.name) : nullptr;
        }

        IW5::FxEffectDef* Fx(const IW4::FxEffectDef* fx)
        {
            return fx && fx->name ? Dep<IW5::AssetFx>(fx->name) : nullptr;
        }

        IW5::XModel* Model(const IW4::XModel* m)
        {
            return m && m->name ? Dep<IW5::AssetXModel>(m->name) : nullptr;
        }

        IW5::TracerDef* Tracer(const IW4::TracerDef* t)
        {
            return t && t->name ? Dep<IW5::AssetTracer>(t->name) : nullptr;
        }

        IW5::PhysCollmap* Collmap(const IW4::PhysCollmap* c)
        {
            return c && c->name ? Dep<IW5::AssetPhysCollMap>(c->name) : nullptr;
        }

        IW5::SndAliasCustom Sound(const IW4::SndAliasCustom& s)
        {
            IW5::SndAliasCustom out{};
            if (s.sound && s.sound->aliasName)
                out.sound = Dep<IW5::AssetSound>(s.sound->aliasName);
            return out;
        }

        IW5::ScriptString Remap(const IW4::ScriptString value) const
        {
            const auto result = m_zone.m_script_strings.AddOrGetScriptString(m_from.m_script_strings.Value(value));
            m_registration.AddScriptString(result);
            return static_cast<IW5::ScriptString>(result);
        }

        bool m_failed = false;

    private:
        template<typename Asset> typename Asset::Type* Dep(const char* name)
        {
            auto* info = m_context.LoadDependency<Asset>(CleanName(name));
            if (!info)
            {
                con::warn("Weapon dependency \"{}\" not found, left empty", CleanName(name));
                return nullptr;
            }
            m_registration.AddDependency(info);
            return info->Asset();
        }

        MemoryManager& m_memory;
        Zone& m_zone;
        const Zone& m_from;
        AssetCreationContext& m_context;
        GenericAssetRegistration& m_registration;
    };

#include "WeaponDefCommonFields.generated.h"

    class WeaponConverter final : public AssetCreator<IW5::AssetWeapon>
    {
    public:
        WeaponConverter(MemoryManager& memory, Zone& zone)
            : m_memory(memory),
              m_zone(zone)
        {
        }

        AssetCreationResult CreateAsset(const std::string& assetName, AssetCreationContext& context) override
        {
            const auto* info = IW5::mw2::GetGlobalAsset<IW4::WeaponCompleteDef>(assetName);
            if (!info || info->IsReference())
                return AssetCreationResult::NoAction();
            const auto* src = info->Asset();

            auto* w = m_memory.Alloc<IW5::WeaponCompleteDef>();
            AssetRegistration<IW5::AssetWeapon> registration(assetName, w);
            Helper h(m_memory, m_zone, *info->m_zone, context, registration);

            w->szInternalName = m_memory.Dup(assetName.c_str());
            w->szDisplayName = h.Str(src->szDisplayName);
            if (src->hideTags)
            {
                w->hideTags = m_memory.Alloc<IW5::ScriptString>(32);
                for (auto i = 0; i < 32; i++)
                    w->hideTags[i] = h.Remap(src->hideTags[i]);
            }
            w->scopes = m_memory.Alloc<IW5::WeaponAttachment*>(6);
            w->underBarrels = m_memory.Alloc<IW5::WeaponAttachment*>(3);
            w->others = m_memory.Alloc<IW5::WeaponAttachment*>(4);
            w->szXAnims = ConvertAnims(src->szXAnims, h);

            w->fAdsZoomFov = src->fAdsZoomFov;
            w->iAdsTransInTime = src->iAdsTransInTime;
            w->iAdsTransOutTime = src->iAdsTransOutTime;
            w->iClipSize = src->iClipSize;
            w->impactType = static_cast<IW5::ImpactType>(src->impactType);
            w->iFireTime = src->iFireTime;
            w->iFireTimeAkimbo = src->iFireTime;
            w->dpadIconRatio = static_cast<IW5::weaponIconRatioType_t>(src->dpadIconRatio);
            w->penetrateMultiplier = src->penetrateMultiplier;
            w->fAdsViewKickCenterSpeed = src->fAdsViewKickCenterSpeed;
            w->fHipViewKickCenterSpeed = src->fHipViewKickCenterSpeed;
            w->szAltWeaponName = h.Str(src->szAltWeaponName);
            w->altWeapon = 0; // 0 in all 83 MW3 weapons, resolved by name at runtime
            w->iAltRaiseTime = src->iAltRaiseTime;
            w->iAltRaiseTimeAkimbo = src->iAltRaiseTime;
            w->killIcon = h.Material(src->killIcon);
            w->dpadIcon = h.Material(src->dpadIcon);
            w->fireAnimLength = src->fireAnimLength;
            w->fireAnimLengthAkimbo = src->fireAnimLength;
            w->iFirstRaiseTime = src->iFirstRaiseTime;
            w->iFirstRaiseTimeAkimbo = src->iFirstRaiseTime;
            w->ammoDropStockMax = src->ammoDropStockMax;
            w->adsDofStart = src->adsDofStart;
            w->adsDofEnd = src->adsDofEnd;
            w->aiVsAiAccuracyGraphKnotCount = src->aiVsAiAccuracyGraphKnotCount;
            w->aiVsPlayerAccuracyGraphKnotCount = src->aiVsPlayerAccuracyGraphKnotCount;
            w->aiVsAiAccuracyGraphKnots = reinterpret_cast<decltype(w->aiVsAiAccuracyGraphKnots)>(src->aiVsAiAccuracyGraphKnots);
            w->aiVsPlayerAccuracyGraphKnots = reinterpret_cast<decltype(w->aiVsPlayerAccuracyGraphKnots)>(src->aiVsPlayerAccuracyGraphKnots);
            w->motionTracker = src->motionTracker;
            w->enhanced = src->enhanced;
            w->dpadIconShowsAmmo = src->dpadIconShowsAmmo;

            if (src->weapDef)
                w->weapDef = ConvertDef(*src->weapDef, h);

            return AssetCreationResult::Success(context.AddAsset(std::move(registration)));
        }

    private:
        const char** ConvertAnims(const char* const* src, Helper& h)
        {
            if (!src)
                return nullptr;
            auto* out = m_memory.Alloc<const char*>(IW5::WEAP_ANIM_COUNT);
            for (auto i = 0; i < IW4::NUM_WEAP_ANIMS; i++)
                out[Iw4ToIw5AnimIndex(i)] = h.Str(src[i]);
            return out;
        }

        IW5::ScriptString* ConvertScriptStrings(const uint16_t* src, const int srcCount, const int dstCount, Helper& h)
        {
            if (!src)
                return nullptr;
            auto* out = m_memory.Alloc<IW5::ScriptString>(static_cast<size_t>(dstCount));
            for (auto i = 0; i < srcCount && i < dstCount; i++)
                out[i] = h.Remap(src[i]);
            return out;
        }

        IW5::WeaponDef* ConvertDef(const IW4::WeaponDef& s, Helper& h)
        {
            auto* d = m_memory.Alloc<IW5::WeaponDef>();
            ConvertWeaponDefCommonFields(s, *d, h);

            // weapType: MW3 inserts WEAPTYPE_NONE = 0
            d->weapType = static_cast<IW5::weapType_t>(static_cast<int>(s.weapType) + 1);

            d->szXAnimsRightHanded = ConvertAnims(s.szXAnimsRightHanded, h);
            d->szXAnimsLeftHanded = ConvertAnims(s.szXAnimsLeftHanded, h);
            d->notetrackSoundMapKeys = ConvertScriptStrings(s.notetrackSoundMapKeys, 16, 24, h);
            d->notetrackSoundMapValues = ConvertScriptStrings(s.notetrackSoundMapValues, 16, 24, h);
            d->notetrackRumbleMapKeys = ConvertScriptStrings(s.notetrackRumbleMapKeys, 16, 16, h);
            d->notetrackRumbleMapValues = ConvertScriptStrings(s.notetrackRumbleMapValues, 16, 16, h);

            if (s.gunXModel)
            {
                d->gunXModel = m_memory.Alloc<IW5::XModel*>(16);
                for (auto i = 0; i < 16; i++)
                    d->gunXModel[i] = h.Model(s.gunXModel[i]);
            }
            if (s.worldModel)
            {
                d->worldModel = m_memory.Alloc<IW5::XModel*>(16);
                for (auto i = 0; i < 16; i++)
                    d->worldModel[i] = h.Model(s.worldModel[i]);
            }
            if (s.bounceSound)
            {
                d->bounceSound = m_memory.Alloc<IW5::SndAliasCustom>(IW5::SURF_TYPE_COUNT);
                for (auto i = 0; i < IW5::SURF_TYPE_COUNT; i++)
                    d->bounceSound[i] = h.Sound(s.bounceSound[i]);
            }
            d->rollingSound = nullptr;
            d->changeVariableZoomSound = {};

            d->originalAiVsAiAccuracyGraphKnotCount = s.originalAiVsAiAccuracyGraphKnotCount;
            d->originalAiVsPlayerAccuracyGraphKnotCount = s.originalAiVsPlayerAccuracyGraphKnotCount;

            auto& t = d->stateTimers;
            t.iFireDelay = s.iFireDelay;
            t.iMeleeDelay = s.iMeleeDelay;
            t.meleeChargeDelay = s.meleeChargeDelay;
            t.iDetonateDelay = s.iDetonateDelay;
            t.iRechamberTime = s.iRechamberTime;
            t.rechamberTimeOneHanded = s.rechamberTimeOneHanded;
            t.iRechamberBoltTime = s.iRechamberBoltTime;
            t.iHoldFireTime = s.iHoldFireTime;
            t.iDetonateTime = s.iDetonateTime;
            t.iMeleeTime = s.iMeleeTime;
            t.meleeChargeTime = s.meleeChargeTime;
            t.iReloadTime = s.iReloadTime;
            t.reloadShowRocketTime = s.reloadShowRocketTime;
            t.iReloadEmptyTime = s.iReloadEmptyTime;
            t.iReloadAddTime = s.iReloadAddTime;
            t.iReloadStartTime = s.iReloadStartTime;
            t.iReloadStartAddTime = s.iReloadStartAddTime;
            t.iReloadEndTime = s.iReloadEndTime;
            t.iDropTime = s.iDropTime;
            t.iRaiseTime = s.iRaiseTime;
            t.iAltDropTime = s.iAltDropTime;
            t.quickDropTime = s.quickDropTime;
            t.quickRaiseTime = s.quickRaiseTime;
            t.iBreachRaiseTime = s.iBreachRaiseTime;
            t.iEmptyRaiseTime = s.iEmptyRaiseTime;
            t.iEmptyDropTime = s.iEmptyDropTime;
            t.sprintInTime = s.sprintInTime;
            t.sprintLoopTime = s.sprintLoopTime;
            t.sprintOutTime = s.sprintOutTime;
            t.stunnedTimeBegin = s.stunnedTimeBegin;
            t.stunnedTimeLoop = s.stunnedTimeLoop;
            t.stunnedTimeEnd = s.stunnedTimeEnd;
            t.nightVisionWearTime = s.nightVisionWearTime;
            t.nightVisionWearTimeFadeOutEnd = s.nightVisionWearTimeFadeOutEnd;
            t.nightVisionWearTimePowerUp = s.nightVisionWearTimePowerUp;
            t.nightVisionRemoveTime = s.nightVisionRemoveTime;
            t.nightVisionRemoveTimePowerDown = s.nightVisionRemoveTimePowerDown;
            t.nightVisionRemoveTimeFadeInStart = s.nightVisionRemoveTimeFadeInStart;
            t.fuseTime = s.fuseTime;
            t.aiFuseTime = s.aiFuseTime;
            int blast = 1000;
            switch (s.weapClass)
            {
            case IW4::WEAPCLASS_SNIPER:
                blast = 600;
                break;
            case IW4::WEAPCLASS_RIFLE:
            case IW4::WEAPCLASS_MG:
            case IW4::WEAPCLASS_SMG:
            case IW4::WEAPCLASS_PISTOL:
                blast = 660;
                break;
            case IW4::WEAPCLASS_TURRET:
                blast = 0;
                break;
            default:
                break;
            }
            t.blastFrontTime = t.blastRightTime = t.blastBackTime = t.blastLeftTime = blast;
            d->akimboStateTimers = t;

            d->overlay.shader = h.Material(s.overlayMaterial);
            d->overlay.shaderLowRes = h.Material(s.overlayMaterialLowRes);
            d->overlay.shaderEMP = h.Material(s.overlayMaterialEMP);
            d->overlay.shaderEMPLowRes = h.Material(s.overlayMaterialEMPLowRes);
            d->overlay.reticle = static_cast<decltype(d->overlay.reticle)>(s.overlayReticle);
            d->overlay.width = s.overlayWidth;
            d->overlay.height = s.overlayHeight;
            d->overlay.widthSplitscreen = s.overlayWidthSplitscreen;
            d->overlay.heightSplitscreen = s.overlayHeightSplitscreen;

            const auto type = static_cast<int>(s.weapType) + 1;
            d->riotShieldEnableDamage = false;
            d->riotShieldHealth = type == IW5::WEAPTYPE_BULLET ? 500 : (type == IW5::WEAPTYPE_RIOTSHIELD ? 2000 : 0);
            d->riotShieldDamageMult = type == IW5::WEAPTYPE_BULLET ? 0.5f : (type == IW5::WEAPTYPE_RIOTSHIELD ? 0.75f : 0.0f);
            d->canHoldBreath = s.weapClass == IW4::WEAPCLASS_SNIPER;
            d->stowTag = 0;
            d->stowOffsetModel = nullptr;
            return d;
        }

        MemoryManager& m_memory;
        Zone& m_zone;
    };
} // namespace

// MW3 -> MW2 conversion of weapons (used when building an IW4 zone with MW3 zones given with -l). MW2 has no
// attachments, akimbo timers, per attachment overrides or blast anims: those are dropped, with a warning when the
// weapon uses them. Only the base weapon (its own models, anims, sounds and effects) is converted.
namespace
{
    class HelperToIw4
    {
    public:
        HelperToIw4(MemoryManager& memory, Zone& zone, const Zone& from, AssetCreationContext& context, GenericAssetRegistration& registration)
            : m_memory(memory),
              m_zone(zone),
              m_from(from),
              m_context(context),
              m_registration(registration)
        {
        }

        const char* Str(const char* s) const
        {
            return s ? m_memory.Dup(s) : nullptr;
        }

        IW4::Material* Material(const IW5::Material* m)
        {
            return m && m->info.name ? Dep<IW4::AssetMaterial>(m->info.name) : nullptr;
        }

        IW4::FxEffectDef* Fx(const IW5::FxEffectDef* fx)
        {
            return fx && fx->name ? Dep<IW4::AssetFx>(fx->name) : nullptr;
        }

        IW4::XModel* Model(const IW5::XModel* m)
        {
            return m && m->name ? Dep<IW4::AssetXModel>(m->name) : nullptr;
        }

        IW4::TracerDef* Tracer(const IW5::TracerDef* t)
        {
            return t && t->name ? Dep<IW4::AssetTracer>(t->name) : nullptr;
        }

        IW4::PhysCollmap* Collmap(const IW5::PhysCollmap* c)
        {
            return c && c->name ? Dep<IW4::AssetPhysCollMap>(c->name) : nullptr;
        }

        IW4::SndAliasCustom Sound(const IW5::SndAliasCustom& s)
        {
            IW4::SndAliasCustom out{};
            if (s.sound && s.sound->aliasName)
            {
                const std::string name = CleanName(s.sound->aliasName);
                out.sound = Dep<IW4::AssetSound>((HasMw3Sound(name) ? "mw3_" + name : name).c_str());
            }
            return out;
        }

        uint16_t Intern(const std::string& text) const
        {
            const auto result = m_zone.m_script_strings.AddOrGetScriptString(text);
            m_registration.AddScriptString(result);
            return static_cast<uint16_t>(result);
        }

        static bool HasMw3Sound(const std::string& name)
        {
            const auto* info = IW5::mw2::GetGlobalAsset<IW5::snd_alias_list_t>(name);
            return info && !info->IsReference();
        }

        // Value of a sound notetrack (reload foley etc.): only a name, so the sound is added as a dependency
        uint16_t NoteSound(const IW5::ScriptString value)
        {
            const auto text = m_from.m_script_strings.Value(value);
            const std::string name = text;
            if (name.empty() || !HasMw3Sound(name))
                return Remap(value);
            const auto renamed = "mw3_" + name;
            Dep<IW4::AssetSound>(renamed.c_str());
            const auto result = m_zone.m_script_strings.AddOrGetScriptString(renamed);
            m_registration.AddScriptString(result);
            return static_cast<uint16_t>(result);
        }

        // IW4 weapons only name their anims: the anims themselves must be added to the zone as dependencies
        const char* Anim(const char* name)
        {
            if (!name)
                return nullptr;
            if (name[0])
                Dep<IW4::AssetXAnim>(name);
            return m_memory.Dup(name);
        }

        uint16_t Remap(const IW5::ScriptString value) const
        {
            const auto result = m_zone.m_script_strings.AddOrGetScriptString(m_from.m_script_strings.Value(value));
            m_registration.AddScriptString(result);
            return static_cast<uint16_t>(result);
        }

    private:
        template<typename Asset> typename Asset::Type* Dep(const char* name)
        {
            auto* info = m_context.LoadDependency<Asset>(CleanName(name));
            if (!info)
            {
                con::warn("Weapon dependency \"{}\" not found, left empty", CleanName(name));
                return nullptr;
            }
            m_registration.AddDependency(info);
            return info->Asset();
        }

        MemoryManager& m_memory;
        Zone& m_zone;
        const Zone& m_from;
        AssetCreationContext& m_context;
        GenericAssetRegistration& m_registration;
    };

#include "WeaponDefCommonFieldsToIW4.generated.h"

    class Mw3WeaponConverter final : public AssetCreator<IW4::AssetWeapon>
    {
    public:
        Mw3WeaponConverter(MemoryManager& memory, Zone& zone)
            : m_memory(memory),
              m_zone(zone)
        {
        }

        AssetCreationResult CreateAsset(const std::string& assetName, AssetCreationContext& context) override
        {
            // "<base>__<attachment>[__<attachment>...]" is a new weapon: the base weapon showing only those attachments
            const auto split = assetName.find("__");
            const auto baseName = assetName.substr(0, split);
            const auto* info = IW5::mw2::GetGlobalAsset<IW5::WeaponCompleteDef>(baseName);
            if (!info || info->IsReference())
                return AssetCreationResult::NoAction();
            const auto* src = info->Asset();

            auto* w = m_memory.Alloc<IW4::WeaponCompleteDef>();
            AssetRegistration<IW4::AssetWeapon> registration(assetName, w);
            HelperToIw4 h(m_memory, m_zone, *info->m_zone, context, registration);

            if (HasAny(src->scopes, 6) || HasAny(src->underBarrels, 3) || HasAny(src->others, 4))
                con::warn("Weapon \"{}\": MW2 has no attachments, only the base weapon is converted", assetName);

            w->szInternalName = m_memory.Dup(assetName.c_str());
            w->szDisplayName = h.Str(src->szDisplayName);
            if (src->hideTags)
            {
                w->hideTags = m_memory.Alloc<uint16_t>(32);
                for (auto i = 0; i < 32; i++)
                    w->hideTags[i] = h.Remap(src->hideTags[i]);
            }
            if (split != std::string::npos && !ApplyVariant(assetName, assetName.substr(split), *info, *w, h))
                return AssetCreationResult::Failure();
            w->szXAnims = ConvertAnims(src->szXAnims, h);
            w->fAdsZoomFov = src->fAdsZoomFov;
            w->iAdsTransInTime = src->iAdsTransInTime;
            w->iAdsTransOutTime = src->iAdsTransOutTime;
            w->iClipSize = src->iClipSize;
            w->iFireTime = src->iFireTime;
            w->penetrateMultiplier = src->penetrateMultiplier;
            w->fAdsViewKickCenterSpeed = src->fAdsViewKickCenterSpeed;
            w->fHipViewKickCenterSpeed = src->fHipViewKickCenterSpeed;
            w->iAltRaiseTime = src->iAltRaiseTime;
            w->fireAnimLength = src->fireAnimLength;
            w->iFirstRaiseTime = src->iFirstRaiseTime;
            w->ammoDropStockMax = src->ammoDropStockMax;
            w->adsDofStart = src->adsDofStart;
            w->adsDofEnd = src->adsDofEnd;
            w->aiVsAiAccuracyGraphKnotCount = src->aiVsAiAccuracyGraphKnotCount;
            w->aiVsPlayerAccuracyGraphKnotCount = src->aiVsPlayerAccuracyGraphKnotCount;
            w->motionTracker = src->motionTracker;
            w->enhanced = src->enhanced;
            w->dpadIconShowsAmmo = src->dpadIconShowsAmmo;
            w->impactType = static_cast<IW4::ImpactType>(src->impactType);
            w->dpadIconRatio = static_cast<IW4::weaponIconRatioType_t>(src->dpadIconRatio);
            w->szAltWeaponName = h.Str(src->szAltWeaponName);
            w->altWeaponIndex = 0; // resolved by name at runtime
            w->killIcon = h.Material(src->killIcon);
            w->dpadIcon = h.Material(src->dpadIcon);
            w->aiVsAiAccuracyGraphKnots = reinterpret_cast<decltype(w->aiVsAiAccuracyGraphKnots)>(src->aiVsAiAccuracyGraphKnots);
            w->aiVsPlayerAccuracyGraphKnots = reinterpret_cast<decltype(w->aiVsPlayerAccuracyGraphKnots)>(src->aiVsPlayerAccuracyGraphKnots);

            if (src->weapDef)
                w->weapDef = ConvertDef(assetName, *src->weapDef, h);

            if (split != std::string::npos && w->weapDef)
                ApplyEffects(assetName, baseName, assetName.substr(split) + "__", *w, h);

            return AssetCreationResult::Success(context.AddAsset(std::move(registration)));
        }

    private:
        static bool HasAny(IW5::WeaponAttachment* const* list, const int count)
        {
            for (auto i = 0; list && i < count; i++)
                if (list[i])
                    return true;
            return false;
        }

        // The campaign view models have every attachment built in, each under its own tag; the weapon hides the unused
        // ones. This sets the looks; ApplyEffects sets the gameplay.
        bool ApplyVariant(const std::string& name, const std::string& options, const XAssetInfo<IW5::WeaponCompleteDef>& info,
                          IW4::WeaponCompleteDef& w, HelperToIw4& h)
        {
            static constexpr const char* ATTACHMENTS[]{"acog_2", "eotech", "red_dot", "hamr_hybrid", "magnifier", "thermal_scope",
                                                       "silencer", "heartbeat", "gp25", "m320", "shotgun"};
            const auto& src = *info.Asset();
            const auto& strings = info.m_zone->m_script_strings;
            std::set<std::string> wanted;
            for (size_t pos = 0; pos < options.size();)
            {
                pos += 2; // "__"
                const auto end = std::min(options.find("__", pos), options.size());
                const auto option = options.substr(pos, end - pos);
                if (std::ranges::find(ATTACHMENTS, option) == std::end(ATTACHMENTS))
                {
                    con::error("Weapon \"{}\": unknown attachment \"{}\" (acog_2, eotech, red_dot, hamr_hybrid, magnifier, thermal_scope, "
                               "silencer, heartbeat, gp25, m320, shotgun)",
                               name,
                               option);
                    return false;
                }
                wanted.emplace(option);
                pos = end;
            }

            const auto* model = src.weapDef && src.weapDef->gunXModel ? src.weapDef->gunXModel[0] : nullptr;
            for (const auto& option : wanted)
            {
                auto found = false;
                for (auto i = 0; model && i < model->numBones; i++)
                    found = found || std::string(strings.Value(model->boneNames[i])) == "tag_" + option;
                if (!found)
                {
                    con::error("Weapon \"{}\": the view model of the base weapon has no \"tag_{}\". Use a campaign weapon as base "
                               "(its view model is named *_sp_iw5)",
                               name,
                               option);
                    return false;
                }
            }

            std::vector<std::string> hidden;
            for (auto i = 0; src.hideTags && i < 32; i++)
            {
                const std::string tag = strings.Value(src.hideTags[i]);
                const auto isAttachment = tag.starts_with("tag_") && std::ranges::find(ATTACHMENTS, tag.substr(4)) != std::end(ATTACHMENTS);
                if (!tag.empty() && !isAttachment)
                    hidden.emplace_back(tag);
            }
            for (const auto* attachment : ATTACHMENTS)
            {
                if (!wanted.contains(attachment))
                    hidden.emplace_back(std::string("tag_") + attachment);
            }

            w.hideTags = m_memory.Alloc<uint16_t>(32);
            for (size_t i = 0; i < 32; i++)
                w.hideTags[i] = h.Intern(i < hidden.size() ? hidden[i] : std::string());
            return true;
        }

        struct Wanted
        {
            const IW5::WeaponAttachment* att;
            IW5::WeaponAttachmentCombination slot; // how the donor weapon refers to it in its override lists
        };

        // The gameplay data of each attachment comes from the MW3 weapon that has them: the multiplayer / survival
        // version of the same gun (iw5_<gun>_mp), found in the zones given with -l.
        void ApplyEffects(const std::string& name, const std::string& baseName, const std::string& options, IW4::WeaponCompleteDef& w,
                          HelperToIw4& h)
        {
            static constexpr std::pair<const char*, const char*> NAMES[]{{"acog_2", "acog"},
                                                                         {"eotech", "eotech"},
                                                                         {"red_dot", "reflex"},
                                                                         {"hamr_hybrid", "hamrhybrid"},
                                                                         {"magnifier", "hybrid"},
                                                                         {"thermal_scope", "thermal"},
                                                                         {"silencer", "silencer"},
                                                                         {"heartbeat", "heartbeat"}};
            auto gun = baseName.starts_with("iw5_") ? baseName.substr(4) : baseName;
            gun = gun.substr(0, gun.find('_'));
            const auto donorName = "iw5_" + gun + "_mp";
            const auto* info = IW5::mw2::GetGlobalAsset<IW5::WeaponCompleteDef>(donorName);
            if (!info || info->IsReference())
            {
                con::warn("Weapon \"{}\": \"{}\" not loaded (add -l common_survival.ff), the attachments only change the looks", name, donorName);
                return;
            }
            const auto& donor = *info->Asset();

            std::vector<Wanted> wanted;
            for (const auto& [option, key] : NAMES)
            {
                if (options.find("__" + std::string(option) + "__") == std::string::npos)
                    continue;
                const std::string k = key;
                const auto before = wanted.size();
                const auto search = [&](IW5::WeaponAttachment* const* list, const int count, const int type)
                {
                    for (auto i = 0; list && i < count && wanted.size() == before; i++)
                    {
                        if (!list[i] || !list[i]->szInternalName)
                            continue;
                        const std::string n = list[i]->szInternalName;
                        if (n != k && n != k + "smg" && n != k + "lmg" && n != k + "02" && n != k + "03")
                            continue;
                        IW5::WeaponAttachmentCombination slot{};
                        if (type == 0)
                            slot.scope = static_cast<unsigned short>(i + 1);
                        else if (type == 1)
                            slot.underBarrel = static_cast<unsigned short>(i + 1);
                        else
                            slot.other = static_cast<unsigned short>(1 << i);
                        wanted.push_back({list[i], slot});
                    }
                };
                search(donor.scopes, 6, 0);
                search(donor.underBarrels, 3, 1);
                search(donor.others, 4, 2);
                if (wanted.size() == before)
                    con::warn("Weapon \"{}\": \"{}\" has no \"{}\", it only changes the looks", name, donorName, option);
            }
            for (const auto* option : {"gp25", "m320", "shotgun"})
                if (options.find("__" + std::string(option) + "__") != std::string::npos)
                    con::warn("Weapon \"{}\": \"{}\" only changes the looks (its alternate fire is not converted)", name, option);

            auto& d = *w.weapDef;
            for (const auto& [att, slot] : wanted)
            {
                if (const auto* ads = att->adsSettings)
                {
                    if (ads->adsZoomFov > 0)
                        w.fAdsZoomFov = ads->adsZoomFov;
                    // times are seconds in the attachment, milliseconds in the weapon
                    const int in = static_cast<int>(ads->adsTransInTime * 1000.0f + 0.5f);
                    const int out = static_cast<int>(ads->adsTransOutTime * 1000.0f + 0.5f);
                    if (in > 0 && w.iAdsTransInTime > 0)
                    {
                        d.fOOPosAnimLength[0] *= static_cast<float>(w.iAdsTransInTime) / static_cast<float>(in);
                        w.iAdsTransInTime = in;
                    }
                    if (out > 0 && w.iAdsTransOutTime > 0)
                    {
                        d.fOOPosAnimLength[1] *= static_cast<float>(w.iAdsTransOutTime) / static_cast<float>(out);
                        w.iAdsTransOutTime = out;
                    }
                    d.fAdsZoomInFrac = ads->adsZoomInFrac;
                    d.fAdsZoomOutFrac = ads->adsZoomOutFrac;
                    d.fAdsBobFactor = ads->adsBobFactor;
                    d.fAdsViewBobMult = ads->adsViewBobMult;
                }
                const auto scale = [](int& value, const float factor)
                {
                    if (factor > 0.0f && factor != 1.0f)
                        value = static_cast<int>(static_cast<float>(value) * factor + 0.5f);
                };
                scale(d.damage, att->damageScale);
                scale(d.playerDamage, att->damageScale);
                scale(d.minDamage, att->damageScaleMin);
                scale(d.minPlayerDamage, att->damageScaleMin);
                if (att->addOns && att->addOns->silenced)
                    d.silenced = true;
                con::info("Weapon \"{}\": gameplay of attachment \"{}\" applied", name, att->szInternalName);
            }

            const auto has = [&wanted](const IW5::WeaponAttachmentCombination c)
            {
                return std::ranges::any_of(wanted,
                                           [c](const Wanted& x)
                                           {
                                               return x.slot.fields == c.fields;
                                           });
            };
            // entries for one attachment first, then the ones for a pair (they win)
            for (const auto pair : {false, true})
            {
                const auto matches = [&](const auto& e)
                {
                    return (e.attachment2.fields != 0) == pair && has(e.attachment1) && (!pair || has(e.attachment2));
                };
                for (auto i = 0u; i < donor.numSoundOverrides; i++)
                {
                    const auto& e = donor.soundOverrides[i];
                    if (!matches(e) || !e.overrideSound.sound)
                        continue;
                    if (e.soundType == IW5::SNDTYPE_FIRE)
                        d.fireSound = h.Sound(e.overrideSound);
                    else if (e.soundType == IW5::SNDTYPE_PLAYER_FIRE)
                        d.fireSoundPlayer = h.Sound(e.overrideSound);
                }
                for (auto i = 0u; i < donor.numFxOverrides; i++)
                {
                    const auto& e = donor.fxOverrides[i];
                    if (!matches(e) || !e.overrideFx)
                        continue;
                    if (e.fxType == IW5::FXTYPE_VIEW_FLASH)
                        d.viewFlashEffect = h.Fx(e.overrideFx);
                    else if (e.fxType == IW5::FXTYPE_WORLD_FLASH)
                        d.worldFlashEffect = h.Fx(e.overrideFx);
                }
            }
        }

        // 0..34 equal, MW3 35..38 are the blast anims, ADS_UP 39 -> 35, ADS_DOWN 40 -> 36
        template<typename T> const char** ConvertAnims(const T src, HelperToIw4& h)
        {
            if (!src)
                return nullptr;
            auto* out = m_memory.Alloc<const char*>(IW4::NUM_WEAP_ANIMS);
            for (auto i = 0; i < IW4::NUM_WEAP_ANIMS; i++)
                out[i] = h.Anim(src[Iw4ToIw5AnimIndex(i)]);
            return out;
        }

        // MW3 maps have up to 24 sound entries, MW2 16: keep the used pairs together and drop only what does not fit
        void ConvertNoteTracks(const IW5::ScriptString* keys, const IW5::ScriptString* values, const int count, uint16_t*& outKeys,
                               uint16_t*& outValues, const std::string& weapon, HelperToIw4& h, const bool sounds = false)
        {
            if (!keys || !values)
                return;
            outKeys = m_memory.Alloc<uint16_t>(16);
            outValues = m_memory.Alloc<uint16_t>(16);
            auto used = 0;
            auto dropped = 0;
            for (auto i = 0; i < count; i++)
            {
                if (!keys[i])
                    continue;
                if (used >= 16)
                {
                    dropped++;
                    continue;
                }
                outKeys[used] = h.Remap(keys[i]);
                outValues[used] = sounds ? h.NoteSound(values[i]) : h.Remap(values[i]);
                used++;
            }
            for (; used < 16; used++)
                outKeys[used] = outValues[used] = h.Remap(0);
            if (dropped)
                con::warn("Weapon \"{}\": {} notetrack entries do not fit in MW2 and are dropped", weapon, dropped);
        }

        template<typename From, typename To> To** ConvertModels(From* const* src, HelperToIw4& h)
        {
            if (!src)
                return nullptr;
            auto* out = m_memory.Alloc<To*>(16);
            for (auto i = 0; i < 16; i++)
                out[i] = h.Model(src[i]);
            return out;
        }

        IW4::WeaponDef* ConvertDef(const std::string& weapon, const IW5::WeaponDef& s, HelperToIw4& h)
        {
            auto* d = m_memory.Alloc<IW4::WeaponDef>();
            ConvertWeaponDefCommonFieldsToIW4(s, *d, h);

            // weapType: MW3 has WEAPTYPE_NONE = 0 before the MW2 values
            const auto type = static_cast<int>(s.weapType);
            d->weapType = static_cast<IW4::weapType_t>(type > 0 ? type - 1 : 0);

            d->szXAnimsRightHanded = ConvertAnims(s.szXAnimsRightHanded, h);
            d->szXAnimsLeftHanded = ConvertAnims(s.szXAnimsLeftHanded, h);
            ConvertNoteTracks(s.notetrackSoundMapKeys, s.notetrackSoundMapValues, 24, d->notetrackSoundMapKeys, d->notetrackSoundMapValues, weapon, h, true);
            ConvertNoteTracks(s.notetrackRumbleMapKeys, s.notetrackRumbleMapValues, 16, d->notetrackRumbleMapKeys, d->notetrackRumbleMapValues, weapon, h);
            d->gunXModel = ConvertModels<IW5::XModel, IW4::XModel>(s.gunXModel, h);
            d->worldModel = ConvertModels<IW5::XModel, IW4::XModel>(s.worldModel, h);
            if (s.bounceSound)
            {
                d->bounceSound = m_memory.Alloc<IW4::SndAliasCustom>(IW4::SURF_TYPE_NUM);
                for (auto i = 0; i < IW4::SURF_TYPE_NUM && i < IW5::SURF_TYPE_COUNT; i++)
                    d->bounceSound[i] = h.Sound(s.bounceSound[i]);
            }
            d->originalAiVsAiAccuracyGraphKnotCount = s.originalAiVsAiAccuracyGraphKnotCount;
            d->originalAiVsPlayerAccuracyGraphKnotCount = s.originalAiVsPlayerAccuracyGraphKnotCount;

            // MW2 weapons name their ammo and clip (shared by variants); an empty MW3 name would be shared by all
            if (!d->szAmmoName || !d->szAmmoName[0])
                d->szAmmoName = m_memory.Dup(weapon.c_str());
            if (!d->szClipName || !d->szClipName[0])
                d->szClipName = m_memory.Dup(weapon.c_str());

            const auto& t = s.stateTimers;
            d->iFireDelay = t.iFireDelay;
            d->iMeleeDelay = t.iMeleeDelay;
            d->meleeChargeDelay = t.meleeChargeDelay;
            d->iDetonateDelay = t.iDetonateDelay;
            d->iRechamberTime = t.iRechamberTime;
            d->rechamberTimeOneHanded = t.rechamberTimeOneHanded;
            d->iRechamberBoltTime = t.iRechamberBoltTime;
            d->iHoldFireTime = t.iHoldFireTime;
            d->iDetonateTime = t.iDetonateTime;
            d->iMeleeTime = t.iMeleeTime;
            d->meleeChargeTime = t.meleeChargeTime;
            d->iReloadTime = t.iReloadTime;
            d->reloadShowRocketTime = t.reloadShowRocketTime;
            d->iReloadEmptyTime = t.iReloadEmptyTime;
            d->iReloadAddTime = t.iReloadAddTime;
            d->iReloadStartTime = t.iReloadStartTime;
            d->iReloadStartAddTime = t.iReloadStartAddTime;
            d->iReloadEndTime = t.iReloadEndTime;
            d->iDropTime = t.iDropTime;
            d->iRaiseTime = t.iRaiseTime;
            d->iAltDropTime = t.iAltDropTime;
            d->quickDropTime = t.quickDropTime;
            d->quickRaiseTime = t.quickRaiseTime;
            d->iBreachRaiseTime = t.iBreachRaiseTime;
            d->iEmptyRaiseTime = t.iEmptyRaiseTime;
            d->iEmptyDropTime = t.iEmptyDropTime;
            d->sprintInTime = t.sprintInTime;
            d->sprintLoopTime = t.sprintLoopTime;
            d->sprintOutTime = t.sprintOutTime;
            d->stunnedTimeBegin = t.stunnedTimeBegin;
            d->stunnedTimeLoop = t.stunnedTimeLoop;
            d->stunnedTimeEnd = t.stunnedTimeEnd;
            d->nightVisionWearTime = t.nightVisionWearTime;
            d->nightVisionWearTimeFadeOutEnd = t.nightVisionWearTimeFadeOutEnd;
            d->nightVisionWearTimePowerUp = t.nightVisionWearTimePowerUp;
            d->nightVisionRemoveTime = t.nightVisionRemoveTime;
            d->nightVisionRemoveTimePowerDown = t.nightVisionRemoveTimePowerDown;
            d->nightVisionRemoveTimeFadeInStart = t.nightVisionRemoveTimeFadeInStart;
            d->fuseTime = t.fuseTime;
            d->aiFuseTime = t.aiFuseTime;
            d->overlayMaterial = h.Material(s.overlay.shader);
            d->overlayMaterialLowRes = h.Material(s.overlay.shaderLowRes);
            d->overlayMaterialEMP = h.Material(s.overlay.shaderEMP);
            d->overlayMaterialEMPLowRes = h.Material(s.overlay.shaderEMPLowRes);
            d->overlayReticle = static_cast<decltype(d->overlayReticle)>(s.overlay.reticle);
            d->overlayWidth = s.overlay.width;
            d->overlayHeight = s.overlay.height;
            d->overlayWidthSplitscreen = s.overlay.widthSplitscreen;
            d->overlayHeightSplitscreen = s.overlay.heightSplitscreen;
            return d;
        }

        MemoryManager& m_memory;
        Zone& m_zone;
    };
} // namespace

namespace IW5::mw2
{
    void ConfigureMw2WeaponConverters(AssetCreatorCollection& collection, Zone& zone, MemoryManager& memory)
    {
        collection.AddAssetCreator(std::make_unique<WeaponConverter>(memory, zone));
    }

    void ConfigureMw3ToMw2WeaponConverters(AssetCreatorCollection& collection, Zone& zone, MemoryManager& memory)
    {
        collection.AddAssetCreator(std::make_unique<Mw3WeaponConverter>(memory, zone));
    }
} // namespace IW5::mw2
