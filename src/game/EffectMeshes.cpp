#include "game/EffectMeshes.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <utility>

#include "capgras/Log.h"
#include "game/SnowEffectMan.h"
#include "libtp/eft/EfdRecords.h"
#include "libtp/gx/GxRenderSystem.h"
#include "libtp/gx/ResMesh.h"

using tp::gx::SceneMesh;

EffectMeshes::Entry& EffectMeshes::FindEntry(const SnowEffectMan& Effects, const tp::effect_lib::EffectModel& Model)
{
    const std::string Name(Model.m_MeshName, strnlen(Model.m_MeshName, tp::eft::ParticleRecord::kNameSize));
    std::vector<Entry>& Entries = m_Meshes[Name];

    const auto Own = std::ranges::find(Entries, Model.m_pOwner, &Entry::m_pOwner);

    if (Own != Entries.end())
    {
        return *Own;
    }

    const auto Free = std::ranges::find(Entries, nullptr, &Entry::m_pOwner);

    if (Free != Entries.end())
    {
        Free->m_pOwner = Model.m_pOwner;
        Free->m_MotionTime = std::numeric_limits<float>::max(); // another particle's: the motion begins anew
        return *Free;
    }

    return Entries.emplace_back(MakeEntry(Effects, Model, Name));
}

EffectMeshes::Entry EffectMeshes::MakeEntry(const SnowEffectMan& Effects, const tp::effect_lib::EffectModel& Model, const std::string& Name)
{
    static constexpr int32_t kChannels = 1;
    static constexpr int32_t kPlayers = 1;

    Entry Result;
    Result.m_pOwner = Model.m_pOwner;

    const tp::res::ResourcePack* const Pack = Effects.FindMeshPack(Model.m_pFile, Name);
    const tp::res::ResourcePack* const MeshPack = Pack != nullptr ? tp::gx::FindMeshPack(*Pack) : nullptr;

    if (MeshPack == nullptr)
    {
        capgras::Log("an effect's mesh %s: %s", Name.c_str(), Pack == nullptr ? "no PACK of that name" : "its PACK has no mesh");
        return Result;
    }

    Result.m_Mesh = std::make_unique<SceneMesh>();

    if (!Result.m_Mesh->Initialize(tp::gx::GxRenderSystem::GetInstance().GetDevice(), *MeshPack, { &Model.m_World, 1 },
                                   SceneMesh::Kind::Placed))
    {
        capgras::Log("an effect's mesh %s cannot be drawn", Name.c_str());
        Result.m_Mesh.reset();
        return Result;
    }

    auto Motion = std::make_unique<ActorMotion>();

    if (!Result.m_Mesh->GetHead().GetSkinBones().empty() && Motion->Create(*Pack, kChannels, kPlayers))
    {
        if (!Motion->GetBinder()->Bind(Result.m_Mesh->GetHead()))
        {
            capgras::Log("an effect's mesh %s: some of its bones are not in the skeleton", Name.c_str());
        }

        Result.m_Motion = std::move(Motion);
        Result.m_Motion->Play(0, { .m_Motion = Model.m_Motion, .m_bLoops = true });
    }

    return Result;
}

void EffectMeshes::Move(Entry& Target, const tp::effect_lib::EffectModel& Model)
{
    if (Target.m_Motion == nullptr)
    {
        return;
    }

    if (Model.m_MotionTime < Target.m_MotionTime)
    {
        Target.m_Motion->Play(0, { .m_Motion = Model.m_Motion, .m_bLoops = true });
        Target.m_MotionTime = 0.0f;
    }

    // The bones stay in the space of the mesh, which has the particle's place itself.
    Target.m_Motion->Update(Model.m_MotionTime - Target.m_MotionTime, tp::K_MATH::CMatrix());
    Target.m_MotionTime = Model.m_MotionTime;
    Target.m_Mesh->UpdateBones(*Target.m_Motion->GetBinder());
}

/** @brief What the materials take from the particle. 0x1408DDCE0 (read), by the names in it. */
static void SetColor(SceneMesh& Mesh, const tp::effect_lib::EffectModel& Model, float Seconds) noexcept
{
    const float Color[] = { Model.m_Color.m_X, Model.m_Color.m_Y, Model.m_Color.m_Z, Model.m_Color.m_W };
    const float Threshold = std::max(0.0f, 1.0f - Model.m_Color.m_W);
    const float Birth = Seconds - Model.m_Age;

    Mesh.SetMaterialValue("gColorScale", Color);
    Mesh.SetMaterialValue("gAlphaThreshold", { &Threshold, 1 });
    Mesh.SetMaterialValue("gOffsetTime", { &Birth, 1 });
}

void EffectMeshes::Update(const SnowEffectMan& Effects, float Seconds, std::vector<SceneMesh*>& Seen)
{
    for (const tp::effect_lib::EffectModel& Model : Effects.GetDrawLists().m_Models)
    {
        Entry& Current = FindEntry(Effects, Model);
        Current.m_bIsUsed = true;

        if (Current.m_Mesh != nullptr)
        {
            SetColor(*Current.m_Mesh, Model, Seconds);
            Current.m_Mesh->SetWorld(Model.m_World);
            Move(Current, Model);
            Seen.push_back(Current.m_Mesh.get());
        }
    }

    for (auto& [Name, Entries] : m_Meshes)
    {
        for (Entry& Current : Entries)
        {
            Current.m_pOwner = Current.m_bIsUsed ? Current.m_pOwner : nullptr;
            Current.m_bIsUsed = false;
        }
    }
}
