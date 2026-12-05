#include "LoaderMw2ModelsIW5.h"

#include "Asset/AssetRegistration.h"
#include "Game/IW4/IW4.h"
#include "Game/IW5/IW5.h"
#include "Mw2GlobalPoolsIW5.h"
#include "Utils/Logging/Log.h"

#include <cstring>
#include <string>

// MW3 x64 fork: MW2 -> MW3 conversion of models, model surfaces, animations and physics.
// Values that do not exist in MW2 were measured on MW3 x64 zones (common, common_survival, paris_a):
//   XSurface.quantizeScale is 1.0 in all 15134 surfaces; MW2 deformed=1 -> MW3 flags 64 (14/14), 0 -> 0 (843/843);
//   XModel.invHighMipRadius is null in all 2483 models; XModel.flags are equal in 279 models present in both games;
//   XModel.quantization is 0 for most viewmodel_* (438/537) and weapon_* (428/567) models, 1 for the others;
//   PhysPreset: 57 of 64 MW3 presets use momentum 250/250, pitch 1/1, volume/pitch type 0.

namespace
{
    std::string CleanName(const char* name)
    {
        std::string n(name ? name : "");
        if (!n.empty() && n[0] == ',')
            n.erase(0, 1);
        return n;
    }

    template<typename T> XAssetInfo<T>* FindMw2(const std::string& name)
    {
        auto* info = IW5::mw2::GetGlobalAsset<T>(name);
        if (!info || info->IsReference())
            return nullptr;
        return info;
    }

    // Types with identical layout in both games: data is shared with the loaded MW2 zone
    static_assert(sizeof(IW4::XModelQuat) == sizeof(IW5::XModelQuat));
    static_assert(sizeof(IW4::DObjAnimMat) == sizeof(IW5::DObjAnimMat));
    static_assert(sizeof(IW4::XModelCollSurf_s) == sizeof(IW5::XModelCollSurf_s));
    static_assert(sizeof(IW4::XBoneInfo) == sizeof(IW5::XBoneInfo));
    static_assert(sizeof(IW4::GfxPackedVertex) == sizeof(IW5::GfxPackedVertex));
    static_assert(sizeof(IW4::XRigidVertList) == sizeof(IW5::XRigidVertList));
    static_assert(sizeof(IW4::XSurfaceVertexInfo) == sizeof(IW5::XSurfaceVertexInfo));
    static_assert(sizeof(IW4::XAnimParts) == sizeof(IW5::XAnimParts));
    static_assert(sizeof(IW4::XAnimNotifyInfo) == sizeof(IW5::XAnimNotifyInfo));
    static_assert(sizeof(IW4::PhysCollmap) == sizeof(IW5::PhysCollmap));

    IW5::XModelSurfs* ConvertSurfs(const IW4::XModelSurfs& srcRef, const std::string& assetName, MemoryManager& m_memory)
    {
        const auto* src = &srcRef;
            auto* dst = m_memory.Alloc<IW5::XModelSurfs>();
            dst->name = m_memory.Dup(assetName.c_str());
            dst->numsurfs = src->numsurfs;
            std::memcpy(dst->partBits, src->partBits, sizeof(dst->partBits));
            if (src->surfs && src->numsurfs)
            {
                dst->surfs = m_memory.Alloc<IW5::XSurface>(src->numsurfs);
                for (auto i = 0u; i < src->numsurfs; i++)
                {
                    const auto& s = src->surfs[i];
                    auto& d = dst->surfs[i];
                    d.tileMode = static_cast<unsigned char>(s.tileMode);
                    d.flags = s.deformed ? 64u : 0u;
                    d.vertCount = s.vertCount;
                    d.triCount = s.triCount;
                    d.zoneHandle = s.zoneHandle;
                    d.baseTriIndex = s.baseTriIndex;
                    d.baseVertIndex = s.baseVertIndex;
                    d.quantizeScale = 1.0f;
                    d.triIndices = reinterpret_cast<decltype(d.triIndices)>(s.triIndices);
                    std::memcpy(&d.vertInfo, &s.vertInfo, sizeof(d.vertInfo));
                    d.verts0 = reinterpret_cast<IW5::GfxPackedVertex*>(s.verts0);
                    d.vertListCount = s.vertListCount;
                    d.vertList = reinterpret_cast<IW5::XRigidVertList*>(s.vertList);
                    std::memcpy(d.partBits, s.partBits, sizeof(d.partBits));
                }
            }
        return dst;
    }

    class Base
    {
    public:
        Base(MemoryManager& memory, Zone& zone)
            : m_memory(memory),
              m_zone(zone)
        {
        }

    protected:
        IW5::ScriptString RemapString(const Zone& from, const IW4::ScriptString value, GenericAssetRegistration& registration) const
        {
            const auto result = m_zone.m_script_strings.AddOrGetScriptString(from.m_script_strings.Value(value));
            registration.AddScriptString(result);
            return static_cast<IW5::ScriptString>(result);
        }

        template<typename Asset> typename Asset::Type* Dep(const char* name, AssetCreationContext& context, GenericAssetRegistration& registration) const
        {
            if (!name)
                return nullptr;
            auto* info = context.LoadDependency<Asset>(CleanName(name));
            if (!info)
                return nullptr;
            registration.AddDependency(info);
            return info->Asset();
        }

        MemoryManager& m_memory;
        Zone& m_zone;
    };

    class XModelSurfsConverter final : public AssetCreator<IW5::AssetXModelSurfs>, Base
    {
    public:
        using Base::Base;

        AssetCreationResult CreateAsset(const std::string& assetName, AssetCreationContext& context) override
        {
            const auto* info = FindMw2<IW4::XModelSurfs>(assetName);
            if (!info)
                return AssetCreationResult::NoAction();
            const auto* src = info->Asset();

            auto* dst = ConvertSurfs(*src, assetName, m_memory);
            return AssetCreationResult::Success(context.AddAsset<IW5::AssetXModelSurfs>(assetName, dst));
        }
    };

    class XModelConverter final : public AssetCreator<IW5::AssetXModel>, Base
    {
    public:
        using Base::Base;

        AssetCreationResult CreateAsset(const std::string& assetName, AssetCreationContext& context) override
        {
            const auto* info = FindMw2<IW4::XModel>(assetName);
            if (!info)
                return AssetCreationResult::NoAction();
            const auto* src = info->Asset();

            auto* m = m_memory.Alloc<IW5::XModel>();
            AssetRegistration<IW5::AssetXModel> registration(assetName, m);

            m->name = m_memory.Dup(assetName.c_str());
            m->numBones = src->numBones;
            m->numRootBones = src->numRootBones;
            m->numsurfs = src->numsurfs;
            m->scale = src->scale;
            std::memcpy(m->noScalePartBits, src->noScalePartBits, sizeof(m->noScalePartBits));

            if (src->boneNames && src->numBones)
            {
                m->boneNames = m_memory.Alloc<IW5::ScriptString>(src->numBones);
                for (auto i = 0u; i < src->numBones; i++)
                    m->boneNames[i] = RemapString(*info->m_zone, src->boneNames[i], registration);
            }
            m->parentList = src->parentList;
            m->quats = reinterpret_cast<IW5::XModelQuat*>(src->quats);
            m->trans = src->trans;
            m->partClassification = src->partClassification;
            m->baseMat = reinterpret_cast<IW5::DObjAnimMat*>(src->baseMat);

            if (src->materialHandles && src->numsurfs)
            {
                m->materialHandles = m_memory.Alloc<IW5::Material*>(src->numsurfs);
                for (auto i = 0u; i < src->numsurfs; i++)
                {
                    const auto* mat = src->materialHandles[i];
                    if (!mat)
                        continue;
                    m->materialHandles[i] = Dep<IW5::AssetMaterial>(mat->info.name, context, registration);
                    if (!m->materialHandles[i])
                    {
                        con::error("Model \"{}\": material \"{}\" not found", assetName, mat->info.name);
                        return AssetCreationResult::Failure();
                    }
                }
            }

            for (auto l = 0; l < 4; l++)
            {
                const auto& s = src->lodInfo[l];
                auto& d = m->lodInfo[l];
                d.dist = s.dist;
                d.numsurfs = s.numsurfs;
                d.surfIndex = s.surfIndex;
                std::memcpy(d.partBits, s.partBits, sizeof(d.partBits));
                d.lod = static_cast<unsigned char>(s.lod);
                d.smcBaseIndexPlusOne = s.smcBaseIndexPlusOne;
                d.smcSubIndexMask = s.smcSubIndexMask;
                d.smcBucket = s.smcBucket;
                d.surfs = nullptr; // filled by the game
                if (s.modelSurfs && s.modelSurfs->name)
                {
                    // MW2 zones keep model surfaces inside the model (no xmodelsurfs asset), convert them from the pointer
                    const auto surfsName = CleanName(s.modelSurfs->name);
                    const auto* existing = IW5::mw2::GetGlobalAsset<IW5::XModelSurfs>(surfsName);
                    if ((!existing || existing->IsReference()) && !FindMw2<IW4::XModelSurfs>(surfsName) && s.modelSurfs->surfs)
                    {
                        auto* added = context.AddAsset<IW5::AssetXModelSurfs>(surfsName, ConvertSurfs(*s.modelSurfs, surfsName, m_memory));
                        registration.AddDependency(added);
                        d.modelSurfs = added->Asset();
                    }
                    else
                        d.modelSurfs = Dep<IW5::AssetXModelSurfs>(s.modelSurfs->name, context, registration);
                    if (!d.modelSurfs)
                    {
                        con::error("Model \"{}\": surfaces \"{}\" not found", assetName, s.modelSurfs->name);
                        return AssetCreationResult::Failure();
                    }
                }
            }

            m->maxLoadedLod = src->maxLoadedLod;
            m->numLods = src->numLods;
            m->collLod = src->collLod;
            m->flags = static_cast<unsigned char>(src->flags);
            m->collSurfs = reinterpret_cast<IW5::XModelCollSurf_s*>(src->collSurfs);
            m->numCollSurfs = src->numCollSurfs;
            m->contents = src->contents;
            m->boneInfo = reinterpret_cast<IW5::XBoneInfo*>(src->boneInfo);
            m->radius = src->radius;
            std::memcpy(&m->bounds, &src->bounds, sizeof(m->bounds));
            m->memUsage = src->memUsage;
            m->invHighMipRadius = nullptr;
            m->quantization = (assetName.rfind("viewmodel_", 0) == 0 || assetName.rfind("weapon_", 0) == 0) ? 0.0f : 1.0f;

            if (src->physPreset && src->physPreset->name)
                m->physPreset = Dep<IW5::AssetPhysPreset>(src->physPreset->name, context, registration);
            if (src->physCollmap && src->physCollmap->name)
                m->physCollmap = Dep<IW5::AssetPhysCollMap>(src->physCollmap->name, context, registration);

            return AssetCreationResult::Success(context.AddAsset(std::move(registration)));
        }
    };

    class XAnimConverter final : public AssetCreator<IW5::AssetXAnim>, Base
    {
    public:
        using Base::Base;

        AssetCreationResult CreateAsset(const std::string& assetName, AssetCreationContext& context) override
        {
            const auto* info = FindMw2<IW4::XAnimParts>(assetName);
            if (!info)
                return AssetCreationResult::NoAction();
            const auto* src = info->Asset();

            auto* a = m_memory.Alloc<IW5::XAnimParts>();
            std::memcpy(a, src, sizeof(*a));
            a->name = m_memory.Dup(assetName.c_str());
            AssetRegistration<IW5::AssetXAnim> registration(assetName, a);

            const auto nameCount = static_cast<unsigned>(src->boneCount[9] /* same index as ZoneCode/Game/IW4/XAssets/XAnimParts.txt: set count names boneCount[9] */);
            if (src->names && nameCount)
            {
                a->names = m_memory.Alloc<IW5::ScriptString>(nameCount);
                for (auto i = 0u; i < nameCount; i++)
                    a->names[i] = RemapString(*info->m_zone, src->names[i], registration);
            }
            if (src->notify && src->notifyCount)
            {
                a->notify = m_memory.Alloc<IW5::XAnimNotifyInfo>(static_cast<unsigned char>(src->notifyCount));
                for (auto i = 0u; i < static_cast<unsigned char>(src->notifyCount); i++)
                {
                    a->notify[i].name = RemapString(*info->m_zone, src->notify[i].name, registration);
                    a->notify[i].time = src->notify[i].time;
                }
            }
            return AssetCreationResult::Success(context.AddAsset(std::move(registration)));
        }
    };

    class PhysCollmapConverter final : public AssetCreator<IW5::AssetPhysCollMap>, Base
    {
    public:
        using Base::Base;

        AssetCreationResult CreateAsset(const std::string& assetName, AssetCreationContext& context) override
        {
            const auto* info = FindMw2<IW4::PhysCollmap>(assetName);
            if (!info)
                return AssetCreationResult::NoAction();
            auto* c = m_memory.Alloc<IW5::PhysCollmap>();
            std::memcpy(c, info->Asset(), sizeof(*c));
            c->name = m_memory.Dup(assetName.c_str());
            return AssetCreationResult::Success(context.AddAsset<IW5::AssetPhysCollMap>(assetName, c));
        }
    };

    class PhysPresetConverter final : public AssetCreator<IW5::AssetPhysPreset>, Base
    {
    public:
        using Base::Base;

        AssetCreationResult CreateAsset(const std::string& assetName, AssetCreationContext& context) override
        {
            const auto* info = FindMw2<IW4::PhysPreset>(assetName);
            if (!info)
                return AssetCreationResult::NoAction();
            const auto* s = info->Asset();
            auto* p = m_memory.Alloc<IW5::PhysPreset>();
            p->name = m_memory.Dup(assetName.c_str());
            p->type = s->type;
            p->mass = s->mass;
            p->bounce = s->bounce;
            p->friction = s->friction;
            p->bulletForceScale = s->bulletForceScale;
            p->explosiveForceScale = s->explosiveForceScale;
            p->sndAliasPrefix = s->sndAliasPrefix ? m_memory.Dup(s->sndAliasPrefix) : nullptr;
            p->piecesSpreadFraction = s->piecesSpreadFraction;
            p->piecesUpwardVelocity = s->piecesUpwardVelocity;
            p->minMomentum = 250.0f;
            p->maxMomentum = 250.0f;
            p->minPitch = 1.0f;
            p->maxPitch = 1.0f;
            p->volumeType = static_cast<decltype(p->volumeType)>(0);
            p->pitchType = static_cast<decltype(p->pitchType)>(0);
            p->tempDefaultToCylinder = s->tempDefaultToCylinder;
            p->perSurfaceSndAlias = s->perSurfaceSndAlias;
            return AssetCreationResult::Success(context.AddAsset<IW5::AssetPhysPreset>(assetName, p));
        }
    };
} // namespace

namespace IW5::mw2
{
    void ConfigureMw2ModelConverters(AssetCreatorCollection& collection, Zone& zone, MemoryManager& memory)
    {
        collection.AddAssetCreator(std::make_unique<XModelConverter>(memory, zone));
        collection.AddAssetCreator(std::make_unique<XModelSurfsConverter>(memory, zone));
        collection.AddAssetCreator(std::make_unique<XAnimConverter>(memory, zone));
        collection.AddAssetCreator(std::make_unique<PhysCollmapConverter>(memory, zone));
        collection.AddAssetCreator(std::make_unique<PhysPresetConverter>(memory, zone));
    }
} // namespace IW5::mw2

// ---------------------------------------------------------------------------------------------- MW3 -> MW2
// XAnimParts has the same layout in both games; only the script strings (bone and notetrack names) are per zone.
namespace
{
    class XAnimToMw2 final : public AssetCreator<IW4::AssetXAnim>
    {
    public:
        XAnimToMw2(MemoryManager& memory, Zone& zone)
            : m_memory(memory),
              m_zone(zone)
        {
        }

        AssetCreationResult CreateAsset(const std::string& assetName, AssetCreationContext& context) override
        {
            const auto* info = IW5::mw2::GetGlobalAsset<IW5::XAnimParts>(assetName);
            if (!info || info->IsReference())
                return AssetCreationResult::NoAction();
            const auto* src = info->Asset();

            auto* a = m_memory.Alloc<IW4::XAnimParts>();
            std::memcpy(a, src, sizeof(*a));
            a->name = m_memory.Dup(assetName.c_str());
            AssetRegistration<IW4::AssetXAnim> registration(assetName, a);

            const auto remap = [this, &info, &registration](const IW5::ScriptString value)
            {
                const auto result = m_zone.m_script_strings.AddOrGetScriptString(info->m_zone->m_script_strings.Value(value));
                registration.AddScriptString(result);
                return static_cast<IW4::ScriptString>(result);
            };

            const auto nameCount = static_cast<unsigned>(src->boneCount[9]);
            if (src->names && nameCount)
            {
                a->names = m_memory.Alloc<IW4::ScriptString>(nameCount);
                for (auto i = 0u; i < nameCount; i++)
                    a->names[i] = remap(src->names[i]);
            }
            const auto notifyCount = static_cast<unsigned char>(src->notifyCount);
            if (src->notify && notifyCount)
            {
                a->notify = m_memory.Alloc<IW4::XAnimNotifyInfo>(notifyCount);
                for (auto i = 0u; i < notifyCount; i++)
                {
                    a->notify[i].name = remap(src->notify[i].name);
                    a->notify[i].time = src->notify[i].time;
                }
            }
            return AssetCreationResult::Success(context.AddAsset(std::move(registration)));
        }

    private:
        MemoryManager& m_memory;
        Zone& m_zone;
    };
} // namespace

namespace IW5::mw2
{
    void ConfigureMw3ToMw2AnimConverter(AssetCreatorCollection& collection, Zone& zone, MemoryManager& memory)
    {
        collection.AddAssetCreator(std::make_unique<XAnimToMw2>(memory, zone));
    }
} // namespace IW5::mw2

// MW3 -> MW2 models. The inverse of the converters above; the MW3 only fields are dropped.
namespace
{
    class ToMw2Base
    {
    public:
        ToMw2Base(MemoryManager& memory, Zone& zone)
            : m_memory(memory),
              m_zone(zone)
        {
        }

    protected:
        template<typename Asset> typename Asset::Type* Dep(const char* name, AssetCreationContext& context, GenericAssetRegistration& registration) const
        {
            if (!name)
                return nullptr;
            auto* info = context.LoadDependency<Asset>(CleanName(name));
            if (!info)
                return nullptr;
            registration.AddDependency(info);
            return info->Asset();
        }

        template<typename T> static XAssetInfo<T>* FindMw3(const std::string& name)
        {
            auto* info = IW5::mw2::GetGlobalAsset<T>(name);
            if (!info || info->IsReference())
                return nullptr;
            return info;
        }

        MemoryManager& m_memory;
        Zone& m_zone;
    };

    // MW2 zones keep the surfaces inside the model: there is no xmodelsurfs asset to write
    IW4::XModelSurfs* SurfsToMw2(const IW5::XModelSurfs* src, const std::string& assetName, MemoryManager& m_memory)
    {
            auto* dst = m_memory.Alloc<IW4::XModelSurfs>();
            dst->name = m_memory.Dup(assetName.c_str());
            dst->numsurfs = src->numsurfs;
            std::memcpy(dst->partBits, src->partBits, sizeof(dst->partBits));
            if (src->surfs && src->numsurfs)
            {
                dst->surfs = m_memory.Alloc<IW4::XSurface>(src->numsurfs);
                for (auto i = 0u; i < src->numsurfs; i++)
                {
                    const auto& s = src->surfs[i];
                    auto& d = dst->surfs[i];
                    if (s.quantizeScale != 1.0f)
                        con::warn("Surfaces \"{}\": quantizeScale {} does not exist in MW2, the size may be wrong", assetName, s.quantizeScale);
                    d.tileMode = static_cast<char>(s.tileMode);
                    d.deformed = (s.flags & 64) != 0;
                    d.vertCount = s.vertCount;
                    d.triCount = s.triCount;
                    d.zoneHandle = s.zoneHandle;
                    d.baseTriIndex = s.baseTriIndex;
                    d.baseVertIndex = s.baseVertIndex;
                    d.triIndices = reinterpret_cast<decltype(d.triIndices)>(s.triIndices);
                    std::memcpy(&d.vertInfo, &s.vertInfo, sizeof(d.vertInfo));
                    d.verts0 = reinterpret_cast<IW4::GfxPackedVertex*>(s.verts0);
                    d.vertListCount = s.vertListCount;
                    d.vertList = reinterpret_cast<IW4::XRigidVertList*>(s.vertList);
                    std::memcpy(d.partBits, s.partBits, sizeof(d.partBits));
                }
            }
            return dst;
    }

    class XModelToMw2 final : public AssetCreator<IW4::AssetXModel>, ToMw2Base
    {
    public:
        using ToMw2Base::ToMw2Base;

        AssetCreationResult CreateAsset(const std::string& assetName, AssetCreationContext& context) override
        {
            const auto* info = FindMw3<IW5::XModel>(assetName);
            if (!info)
                return AssetCreationResult::NoAction();
            const auto* src = info->Asset();

            auto* m = m_memory.Alloc<IW4::XModel>();
            AssetRegistration<IW4::AssetXModel> registration(assetName, m);
            m->name = m_memory.Dup(assetName.c_str());
            m->numBones = src->numBones;
            m->numRootBones = src->numRootBones;
            m->numsurfs = src->numsurfs;
            m->scale = src->scale;
            std::memcpy(m->noScalePartBits, src->noScalePartBits, sizeof(m->noScalePartBits));

            if (src->boneNames && src->numBones)
            {
                m->boneNames = m_memory.Alloc<IW4::ScriptString>(src->numBones);
                for (auto i = 0u; i < src->numBones; i++)
                {
                    const auto id = m_zone.m_script_strings.AddOrGetScriptString(info->m_zone->m_script_strings.Value(src->boneNames[i]));
                    registration.AddScriptString(id);
                    m->boneNames[i] = static_cast<IW4::ScriptString>(id);
                }
            }
            m->parentList = src->parentList;
            m->quats = reinterpret_cast<IW4::XModelQuat*>(src->quats);
            m->trans = src->trans;
            m->partClassification = src->partClassification;
            m->baseMat = reinterpret_cast<IW4::DObjAnimMat*>(src->baseMat);

            if (src->materialHandles && src->numsurfs)
            {
                m->materialHandles = m_memory.Alloc<IW4::Material*>(src->numsurfs);
                for (auto i = 0u; i < src->numsurfs; i++)
                {
                    const auto* mat = src->materialHandles[i];
                    if (!mat)
                        continue;
                    m->materialHandles[i] = Dep<IW4::AssetMaterial>(mat->info.name, context, registration);
                    if (!m->materialHandles[i])
                    {
                        con::error("Model \"{}\": material \"{}\" could not be converted", assetName, mat->info.name);
                        return AssetCreationResult::Failure();
                    }
                }
            }

            for (auto l = 0; l < 4; l++)
            {
                const auto& s = src->lodInfo[l];
                auto& d = m->lodInfo[l];
                d.dist = s.dist;
                d.numsurfs = s.numsurfs;
                d.surfIndex = s.surfIndex;
                std::memcpy(d.partBits, s.partBits, sizeof(d.partBits));
                d.lod = static_cast<char>(s.lod);
                d.smcBaseIndexPlusOne = s.smcBaseIndexPlusOne;
                d.smcSubIndexMask = s.smcSubIndexMask;
                d.smcBucket = s.smcBucket;
                d.surfs = nullptr; // filled by the game
                if (s.modelSurfs && s.modelSurfs->name)
                {
                    const auto surfsName = CleanName(s.modelSurfs->name);
                    const auto* surfs = FindMw3<IW5::XModelSurfs>(surfsName);
                    if (surfs)
                        d.modelSurfs = SurfsToMw2(surfs->Asset(), surfsName, m_memory);
                    if (!d.modelSurfs)
                    {
                        con::error("Model \"{}\": surfaces \"{}\" not found", assetName, s.modelSurfs->name);
                        return AssetCreationResult::Failure();
                    }
                }
            }

            m->maxLoadedLod = src->maxLoadedLod;
            m->numLods = src->numLods;
            m->collLod = src->collLod;
            m->flags = static_cast<unsigned char>(src->flags);
            m->collSurfs = reinterpret_cast<IW4::XModelCollSurf_s*>(src->collSurfs);
            m->numCollSurfs = src->numCollSurfs;
            m->contents = src->contents;
            m->boneInfo = reinterpret_cast<IW4::XBoneInfo*>(src->boneInfo);
            m->radius = src->radius;
            std::memcpy(&m->bounds, &src->bounds, sizeof(m->bounds));
            m->memUsage = src->memUsage;

            if (src->physPreset && src->physPreset->name)
                m->physPreset = Dep<IW4::AssetPhysPreset>(src->physPreset->name, context, registration);
            if (src->physCollmap && src->physCollmap->name)
                m->physCollmap = Dep<IW4::AssetPhysCollMap>(src->physCollmap->name, context, registration);

            return AssetCreationResult::Success(context.AddAsset(std::move(registration)));
        }
    };

    class PhysCollmapToMw2 final : public AssetCreator<IW4::AssetPhysCollMap>, ToMw2Base
    {
    public:
        using ToMw2Base::ToMw2Base;

        AssetCreationResult CreateAsset(const std::string& assetName, AssetCreationContext& context) override
        {
            const auto* info = FindMw3<IW5::PhysCollmap>(assetName);
            if (!info)
                return AssetCreationResult::NoAction();
            auto* c = m_memory.Alloc<IW4::PhysCollmap>();
            std::memcpy(c, info->Asset(), sizeof(*c));
            c->name = m_memory.Dup(assetName.c_str());
            return AssetCreationResult::Success(context.AddAsset<IW4::AssetPhysCollMap>(assetName, c));
        }
    };

    class PhysPresetToMw2 final : public AssetCreator<IW4::AssetPhysPreset>, ToMw2Base
    {
    public:
        using ToMw2Base::ToMw2Base;

        AssetCreationResult CreateAsset(const std::string& assetName, AssetCreationContext& context) override
        {
            const auto* info = FindMw3<IW5::PhysPreset>(assetName);
            if (!info)
                return AssetCreationResult::NoAction();
            const auto* s = info->Asset();
            auto* p = m_memory.Alloc<IW4::PhysPreset>();
            p->name = m_memory.Dup(assetName.c_str());
            p->type = s->type;
            p->mass = s->mass;
            p->bounce = s->bounce;
            p->friction = s->friction;
            p->bulletForceScale = s->bulletForceScale;
            p->explosiveForceScale = s->explosiveForceScale;
            p->sndAliasPrefix = s->sndAliasPrefix ? m_memory.Dup(s->sndAliasPrefix) : nullptr;
            p->piecesSpreadFraction = s->piecesSpreadFraction;
            p->piecesUpwardVelocity = s->piecesUpwardVelocity;
            p->tempDefaultToCylinder = s->tempDefaultToCylinder;
            p->perSurfaceSndAlias = s->perSurfaceSndAlias;
            return AssetCreationResult::Success(context.AddAsset<IW4::AssetPhysPreset>(assetName, p));
        }
    };
} // namespace

namespace IW5::mw2
{
    void ConfigureMw3ToMw2ModelConverters(AssetCreatorCollection& collection, Zone& zone, MemoryManager& memory)
    {
        collection.AddAssetCreator(std::make_unique<XModelToMw2>(memory, zone));
        collection.AddAssetCreator(std::make_unique<PhysCollmapToMw2>(memory, zone));
        collection.AddAssetCreator(std::make_unique<PhysPresetToMw2>(memory, zone));
    }
} // namespace IW5::mw2
