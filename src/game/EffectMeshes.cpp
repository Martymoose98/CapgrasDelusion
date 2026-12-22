#include "game/EffectMeshes.h"

#include <algorithm>
#include <cstring>
#include <utility>

#include "capgras/Log.h"
#include "game/SnowEffectMan.h"
#include "libtp/eft/EfdRecords.h"
#include "libtp/gx/GxRenderSystem.h"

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
        return *Free;
    }

    const tp::res::ResourcePack* const Pack = Effects.FindMeshPack(Model.m_pFile, Name);
    tp::rhi::Device& Device = tp::gx::GxRenderSystem::GetInstance().GetDevice();
    auto Mesh = std::make_unique<SceneMesh>();

    if (Pack == nullptr || !Mesh->Initialize(Device, *Pack, { &Model.m_World, 1 }, SceneMesh::Kind::Placed))
    {
        capgras::Log("an effect's mesh %s is not there or cannot be drawn", Name.c_str());
        Mesh.reset();
    }

    return Entries.emplace_back(std::move(Mesh), Model.m_pOwner);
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
