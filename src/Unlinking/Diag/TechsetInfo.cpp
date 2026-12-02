#include "TechsetInfo.h"

#include "Game/IW4/IW4.h"
#include "Game/IW5/IW5.h"

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <iterator>

namespace
{
    template<typename TechniqueSet> void PrintTechniqueSet(const TechniqueSet& set)
    {
        std::cout << "TS " << (set.name ? set.name : "?");
        for (auto i = 0u; i < std::extent_v<decltype(set.techniques)>; i++)
        {
            const auto* technique = set.techniques[i];
            if (technique && technique->name)
                std::cout << ' ' << i << '=' << technique->name;
        }
        std::cout << '\n';
    }
} // namespace

namespace
{
    template<typename Image> void PrintImage(const Image& img, const int flagsOrSrgb, const int levelOrDelay)
    {
        const auto* ld = img.texture.loadDef;
        std::cout << "IMG " << (img.name ? img.name : "?") << " map=" << int(img.mapType) << " sem=" << int(img.semantic) << " cat=" << int(img.category)
                  << " f=" << flagsOrSrgb << " nopicmip=" << int(img.noPicmip) << " track=" << int(img.track) << " lvl=" << levelOrDelay
                  << " w=" << img.width << " h=" << img.height << " d=" << img.depth;
        if (ld)
            std::cout << " ldlevels=" << int(ld->levelCount) << " ldflags=" << ld->flags << " fmt=" << ld->format << " size=" << ld->resourceSize;
        std::cout << '\n';
    }
} // namespace

namespace
{
    void PrintModelIW4(const IW4::XModel& m)
    {
        std::cout << "MDL " << (m.name ? m.name : "?") << " lodRamp=" << int(m.lodRampType) << " flags=" << int(m.flags) << " bad=" << int(m.bad)
                  << " numLods=" << int(m.numLods) << " collLod=" << int(m.collLod) << " maxLoadedLod=" << int(m.maxLoadedLod);
        for (auto l = 0; l < m.numLods && l < 4; l++)
        {
            const auto* surfs = m.lodInfo[l].modelSurfs;
            if (!surfs || !surfs->surfs)
                continue;
            for (auto s = 0; s < surfs->numsurfs; s++)
                std::cout << " s" << l << "." << s << "=" << int(surfs->surfs[s].tileMode) << "/" << int(surfs->surfs[s].deformed);
        }
        std::cout << '\n';
    }

    void PrintModelIW5(const IW5::XModel& m)
    {
        std::cout << "MDL " << (m.name ? m.name : "?") << " quant=" << m.quantization << " flags=" << int(m.flags) << " numLods=" << int(m.numLods)
                  << " collLod=" << int(m.collLod) << " maxLoadedLod=" << int(m.maxLoadedLod) << " invHigh=" << (m.invHighMipRadius ? 1 : 0);
        for (auto l = 0; l < m.numLods && l < 4; l++)
        {
            const auto* surfs = m.lodInfo[l].modelSurfs;
            if (!surfs || !surfs->surfs)
                continue;
            for (auto s = 0; s < surfs->numsurfs; s++)
                std::cout << " s" << l << "." << s << "=" << int(surfs->surfs[s].tileMode) << "/" << int(surfs->surfs[s].flags) << "/q"
                          << surfs->surfs[s].quantizeScale;
        }
        std::cout << '\n';
    }
} // namespace

namespace
{
    void PrintSoundsIW4(const Zone& zone)
    {
        for (const auto* info : zone.m_pools.PoolAssets<IW4::AssetSound>())
            {
                const auto* list = info->Asset();
                for (auto i = 0; list->head && i < list->count; i++)
                {
                    const auto& a = list->head[i];
                    const auto* sf = a.soundFile;
                    std::cout << "SND " << (list->aliasName ? list->aliasName : "?") << " i=" << i << " flags=" << a.flags << " seq=" << a.sequence
                              << " mix=" << (a.mixerGroup ? a.mixerGroup : "-") << " slaveMaster=" << a.slavePercentage << " prob=" << a.probability
                              << " type=" << (sf ? int(sf->type) : -1);
                    if (sf && sf->type == IW4::SAT_LOADED && sf->u.loadSnd)
                        std::cout << " fmt=" << sf->u.loadSnd->sound.info.format << " ch=" << sf->u.loadSnd->sound.info.channels
                                  << " rate=" << sf->u.loadSnd->sound.info.rate << " bits=" << sf->u.loadSnd->sound.info.bits
                                  << " blk=" << sf->u.loadSnd->sound.info.block_size << " len=" << sf->u.loadSnd->sound.info.data_len;
                    else if (sf && sf->type == IW4::SAT_STREAMED)
                        std::cout << " stream=" << (sf->u.streamSnd.dir ? sf->u.streamSnd.dir : "") << "|"
                                  << (sf->u.streamSnd.name ? sf->u.streamSnd.name : "");
                    std::cout << '\n';
                }
            }
        for (const auto* info : zone.m_pools.PoolAssets<IW4::AssetPhysPreset>())
            std::cout << "PHY " << info->m_name << '\n';
    }

    void PrintSoundsIW5(const Zone& zone)
    {
        for (const auto* info : zone.m_pools.PoolAssets<IW5::AssetSound>())
            {
                const auto* list = info->Asset();
                for (auto i = 0; list->head && i < list->count; i++)
                {
                    const auto& a = list->head[i];
                    const auto* sf = a.soundFile;
                    std::cout << "SND " << (list->aliasName ? list->aliasName : "?") << " i=" << i << " flags=" << a.flags << " seq=" << a.sequence
                              << " mix=" << (a.mixerGroup ? a.mixerGroup : "-") << " volMod=" << a.volModIndex << " masterPrio=" << int(a.masterPriority)
                              << " master=" << a.masterPercentage << " slave=" << a.slavePercentage << " prob=" << a.probability
                              << " type=" << (sf ? int(sf->type) : -1);
#ifdef ARCH_x64
                    if (sf && sf->type == IW5::SAT_LOADED && sf->u.loadSnd)
                    {
                        const auto& in = sf->u.loadSnd->sound.info;
                        std::cout << " fmt=" << in.format << " ch=" << in.channels << " rate=" << in.rate << " bits=" << in.bits << " blk=" << in.block_size
                                  << " len=" << in.data_len << " off=" << in.dataOffset << " u0=" << in.unknown0 << " u1=" << in.unknown1 << " cb=" << in.cbSize;
                    }
#endif
                    std::cout << '\n';
                }
            }
        for (const auto* info : zone.m_pools.PoolAssets<IW5::AssetPhysPreset>())
            {
                const auto* p = info->Asset();
                std::cout << "PHY " << info->m_name << " minMom=" << p->minMomentum << " maxMom=" << p->maxMomentum << " minPitch=" << p->minPitch
                          << " maxPitch=" << p->maxPitch << " vol=" << int(p->volumeType) << " pitch=" << int(p->pitchType) << '\n';
            }
    }
} // namespace

namespace diag
{
    bool IsTechsetInfoRequested()
    {
        return std::getenv("OAT_TECHSET_INFO") != nullptr;
    }

    void PrintTechsetInfo(const Zone& zone)
    {
        if (zone.m_game_id == GameId::IW4)
        {
            {
                for (const auto* info : zone.m_pools.PoolAssets<IW4::AssetTechniqueSet>())
                    PrintTechniqueSet(*info->Asset());
            }
            {
                for (const auto* info : zone.m_pools.PoolAssets<IW4::AssetImage>())
                    PrintImage(*info->Asset(), info->Asset()->useSrgbReads, info->Asset()->delayLoadPixels);
            }
            {
                for (const auto* info : zone.m_pools.PoolAssets<IW4::AssetXModel>())
                    PrintModelIW4(*info->Asset());
            }
            PrintSoundsIW4(zone);
        }
        else if (zone.m_game_id == GameId::IW5)
        {
            {
                for (const auto* info : zone.m_pools.PoolAssets<IW5::AssetTechniqueSet>())
                    PrintTechniqueSet(*info->Asset());
            }
            {
                for (const auto* info : zone.m_pools.PoolAssets<IW5::AssetImage>())
                    PrintImage(*info->Asset(), info->Asset()->flags, info->Asset()->levelCount);
            }
            {
                for (const auto* info : zone.m_pools.PoolAssets<IW5::AssetXModel>())
                    PrintModelIW5(*info->Asset());
            }
            PrintSoundsIW5(zone);
            {
                for (const auto* info : zone.m_pools.PoolAssets<IW5::AssetWeapon>())
                {
                    const auto* w = info->Asset();
                    const auto* d = w->weapDef;
                    if (!d)
                        continue;
                    const auto& t = d->stateTimers;
                    const auto& a = d->akimboStateTimers;
                    std::cout << "WPN " << info->m_name << " type=" << int(d->weapType) << " class=" << int(d->weapClass)
                              << " varZoomSnd=" << (d->changeVariableZoomSound.sound ? 1 : 0) << " rollSnd=" << (d->rollingSound ? 1 : 0)
                              << " adsIdleLerpStart=" << d->adsIdleLerpStartTime << " adsIdleLerp=" << d->adsIdleLerpTime
                              << " rsEnable=" << d->riotShieldEnableDamage << " rsHealth=" << d->riotShieldHealth << " rsMult=" << d->riotShieldDamageMult
                              << " turretADS=" << int(d->turretADSEnabled) << " turretADSTime=" << d->turretADSTime << " turretFov=" << d->turretFov
                              << " turretFovADS=" << d->turretFovADS << " airburst=" << int(d->isAirburstWeapon) << " holdBreath=" << int(d->canHoldBreath)
                              << " varZoom=" << int(d->canVariableZoom) << " stickVeh=" << int(d->stickToVehicles) << " stickTur=" << int(d->stickToTurrets)
                              << " noAttSpread=" << int(d->doNotAllowAttachmentsToOverrideSpread) << " stowTag=" << int(d->stowTag)
                              << " stowModel=" << (d->stowOffsetModel ? 1 : 0) << " blast=" << t.blastFrontTime << "/" << t.blastRightTime << "/"
                              << t.blastBackTime << "/" << t.blastLeftTime << " intr=" << t.raiseInterruptableTime << "/" << t.firstRaiseInterruptableTime
                              << "/" << t.reloadInterruptableTime << "/" << t.reloadEmptyInterruptableTime << "/" << t.fireInterruptableTime
                              << " akimboEq=" << (std::memcmp(&t, &a, sizeof(t)) == 0 ? 1 : 0) << " fireT=" << w->iFireTime << "/" << w->iFireTimeAkimbo
                              << " raise=" << w->iFirstRaiseTime << "/" << w->iFirstRaiseTimeAkimbo << " altRaise=" << w->iAltRaiseTime << "/"
                              << w->iAltRaiseTimeAkimbo << " fireAnim=" << w->fireAnimLength << "/" << w->fireAnimLengthAkimbo
                              << " scopes=" << (w->scopes ? 1 : 0) << " anims=" << w->numAnimOverrides << " snds=" << w->numSoundOverrides
                              << " fxo=" << w->numFxOverrides << " rel=" << w->numReloadStateTimerOverrides << " nt=" << w->numNotetrackOverrides
                              << " altWeapon=" << w->altWeapon << std::endl;
                }
            }
            {
                for (const auto* info : zone.m_pools.PoolAssets<IW5::AssetFx>())
                {
                    const auto* fx = info->Asset();
                    std::cout << "FX " << info->m_name << " occBias=" << fx->occlusionQueryDepthBias << " occIn=" << fx->occlusionQueryFadeIn
                              << " occOut=" << fx->occlusionQueryFadeOut << " occScale=" << fx->occlusionQueryScaleRange.base << "/"
                              << fx->occlusionQueryScaleRange.amplitude;
                    const auto n = fx->elemDefCountLooping + fx->elemDefCountOneShot + fx->elemDefCountEmission;
                    for (auto i = 0; fx->elemDefs && i < n; i++)
                        std::cout << " e" << i << "=" << int(fx->elemDefs[i].elemType) << ":" << fx->elemDefs[i].randomSeed;
                    std::cout << std::endl;
                }
            }
        }
        std::cout.flush();
    }
} // namespace diag
