#include "MapLoadTask.h"

#include <algorithm>
#include <array>
#include <set>
#include <utility>

#include "capgras/Log.h"
#include "game/BgManager.h"
#include "game/CGameTask.h"
#include "game/CLightMan.h"
#include "game/CollisionWorld.h"
#include "game/EnvironmentAreas.h"
#include "libtp/gx/GxRenderSystem.h"
#include "libtp/gx/Material.h"
#include "libtp/rs/MaterialPassInitializers.h"

MapLoadTask::MapLoadTask(std::vector<std::string> MapNames) : m_MapNames(std::move(MapNames)) {}

void MapLoadTask::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    CGameTask& Game = CGameTask::GetInstance();
    m_Seconds += Frame.m_DeltaSeconds;

    if (Game.HasFailed())
    {
        m_bHasFailed = true;
        m_bIsDone = true;
        return;
    }

    if (Game.IsMapRunning())
    {
        Report();
        ReportCollision();
        ReportMaterials();
        Game.RequestMapEnd();
    }
    else if (Game.GetMapName()[0] == '\0' && Game.GetStep() <= CGameTask::Step::MapNamed)
    {
        if (m_Next == m_MapNames.size())
        {
            m_bIsDone = true;
            return;
        }

        m_Seconds = 0.0f;
        Game.LoadMap(m_MapNames[m_Next++].c_str());
    }

    Game.Update(Frame.m_DeltaSeconds);
}

void MapLoadTask::Report(void) const
{
    const BgManager& Background = BgManager::GetInstance();
    const CLightMan& Lights = CLightMan::GetInstance();
    size_t Instances = 0;

    for (const auto& [Hash, Mesh] : Background.GetInstancedMeshes())
    {
        Instances += Mesh.m_Instances.size();
    }

    const auto IsMissing = [](const auto& Mesh) { return !Mesh->m_Pack->IsReady(); };
    const auto Meshes = Background.GetStaticMeshes();

    capgras::Log("%s, %.1f s: %zu meshes and %zu places of %zu more, %lld missing; "
                 "lights: %zu rectangles, %zu points, %zu spots, %zu bounced; %zu areas, %zu clip boxes, %zu sky lights, %zu ladders",
                 CGameTask::GetInstance().GetMapName(), m_Seconds, Meshes.size(), Instances, Background.GetInstancedMeshes().size(),
                 static_cast<long long>(std::count_if(Meshes.begin(), Meshes.end(), IsMissing)), Lights.GetRectangleLights().size(),
                 Lights.GetPointLights().size(), Lights.GetSpotLights().size(), Lights.GetBouncedPointLights().size(),
                 EnvironmentAreas::GetInstance().GetAreas().size(), Background.GetClipBoxes().size(), Background.GetLocalSkyLights().size(),
                 Ladders::GetInstance().GetAll().size());
}

void MapLoadTask::ReportCollision(void)
{
    static constexpr float kAbove = 1.0f; // a place may be a little under the floor
    static constexpr float kDepth = 3.0f;
    const BgManager& Background = BgManager::GetInstance();
    CollisionWorld& World = CollisionWorld::GetInstance();
    const auto& Meshes = Background.GetCollisionMeshes();
    int32_t Places = 0;
    int32_t WithFloor = 0;

    const auto Look = [&](const tp::K_MATH::CVector& Position)
    {
        ++Places;
        WithFloor += World.CheckFloor(Position, kAbove, kDepth).m_bHit ? 1 : 0;
    };

    if (const LevelData* Level = Background.GetLevel())
    {
        Level->ForEachRecord(
            [&Look](const LevelData::Layer&, const LevelData::Group&, const LevelRecord& Record)
            {
                if (Record.m_Type == LevelRecordType::Character)
                {
                    Look(static_cast<const LevelCharacter&>(Record).m_Position);
                }
                else if (Record.m_Type == LevelRecordType::Object)
                {
                    Look(static_cast<const LevelObject&>(Record).m_Position);
                }
            });
    }

    capgras::Log("collision: %zu floors, %zu walls, %zu for walkers, %zu for all else, %zu triggers, %zu for the computer; "
                 "floor under %d of %d places",
                 Meshes[0].m_Entries.size(), Meshes[1].m_Entries.size(), Meshes[2].m_Entries.size(), Meshes[3].m_Entries.size(),
                 Meshes[4].m_Entries.size(), Meshes[5].m_Entries.size(), WithFloor, Places);
}

void MapLoadTask::ReportMaterials(void)
{
    using tp::rs::MaterialPass;

    static constexpr size_t kPassCount = static_cast<size_t>(MaterialPass::Count);
    static constexpr tp::gx::VariantOverride kInstancing[] = { { "TPSVAR_ENABLE_INSTANCING", 1 } };

    tp::rhi::Device& Device = tp::gx::GxRenderSystem::GetInstance().GetDevice();
    std::set<std::pair<const tp::gx::IAssetMaterialV2*, bool>> Done;
    std::array<size_t, kPassCount> Made = {};
    std::array<size_t, kPassCount> Missing = {};

    const auto AddMesh = [&](const tp::res::ResourcePack& Mesh, bool IsInstanced)
    {
        for (const tp::res::ResourcePack::Depend& Other : Mesh.GetDepends())
        {
            const auto* Material = Other.m_Pack ? Other.m_Pack->GetAsset<tp::gx::AssetMaterialInstanceV2>() : nullptr;

            if (Material == nullptr || !Done.insert({ Material, IsInstanced }).second)
            {
                continue;
            }

            tp::gx::MeshVariation Variation;
            Variation.m_Overrides = IsInstanced ? std::span<const tp::gx::VariantOverride>(kInstancing) : Variation.m_Overrides;

            for (size_t Pass = 0; Pass < kPassCount; ++Pass)
            {
                const auto& Initializer = tp::rs::MaterialPSOInitializer::Get(static_cast<MaterialPass>(Pass));
                const bool IsWanted =
                    Initializer.IsTarget(Material->GetFlags()) && Material->FindPassProgram(Initializer.GetPassName()) != nullptr;
                const bool IsThere = IsWanted && Initializer.Create(Device, *Material, Variation) != nullptr;
                Made[Pass] += IsThere ? 1 : 0;

                if (IsWanted && !IsThere)
                {
                    ++Missing[Pass];
                    capgras::Log("%s: no pipeline for %s", Other.m_Name.GetText(), Initializer.GetPassName());
                }
            }
        }
    };

    for (const auto& Mesh : BgManager::GetInstance().GetStaticMeshes())
    {
        AddMesh(*Mesh->m_Pack, false);
    }

    for (const auto& [Hash, Mesh] : BgManager::GetInstance().GetInstancedMeshes())
    {
        AddMesh(*Mesh.m_Pack, true);
    }

    capgras::Log("%zu materials", Done.size());

    for (size_t Pass = 0; Pass < kPassCount; ++Pass)
    {
        const char* Name = tp::rs::MaterialPSOInitializer::Get(static_cast<MaterialPass>(Pass)).GetPassName();
        capgras::Log("  %-20s %zu pipelines, %zu missing", Name, Made[Pass], Missing[Pass]);
    }
}
