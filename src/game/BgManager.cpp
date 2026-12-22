#include "game/BgManager.h"

#include <algorithm>
#include <cctype>
#include <cstring>

#include "capgras/Log.h"
#include "game/LightManager.h"
#include "libtp/fnd/Text.h"
#include "libtp/fwk/ResourceManager.h"

using tp::fnd::TextFormat;
using tp::fwk::ResourceManager;
using tp::K_MATH::CVector;
using tp::res::ResourcePack;

static constexpr CVector kSpotLightForward = { 0.0f, -1.0f, 0.0f }; // 0x140663290
static constexpr int32_t kPartGroupLength = 32;                     // the size of the three texts in 0x1406DC950

void ApplyPartGroup(const char* PartName, uint32_t Group, bool Shows, PartVisibility& Part)
{
    if (strstr(PartName, TextFormat<kPartGroupLength>("pg%03d_shadow", Group).Get()) != nullptr)
    {
        Part = { false, Shows };
    }
    else if (strstr(PartName, TextFormat<kPartGroupLength>("pg%03ds", Group).Get()) != nullptr)
    {
        Part = { Shows, true };
    }
    else if (strstr(PartName, TextFormat<kPartGroupLength>("pg%03d", Group).Get()) != nullptr)
    {
        Part = { Shows, Shows };
    }
}

PartVisibility BgManager::StaticMesh::GetPart(const char* PartName) const
{
    PartVisibility Part;

    for (const GroupSwitch& Switch : m_Switches)
    {
        ApplyPartGroup(PartName, Switch.m_Group, Switch.m_bShows, Part);
    }

    return Part;
}

BgManager& BgManager::GetInstance(void)
{
    static BgManager s_Instance;

    return s_Instance;
}

void BgManager::Load(const char* Level)
{
    std::string Name = TextFormat<64>("snow/bg/%s", Level).Get();
    std::transform(Name.begin(), Name.end(), Name.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    m_Level = ResourceManager::GetInstance().Load(Name.c_str());
}

static bool HasPackFailed(const tp::fnd::SharedHandle<ResourcePack>& Pack) noexcept
{
    return Pack && !Pack->IsLoading() && !Pack->IsReady();
}

bool BgManager::HasFailed(void) const noexcept
{
    const auto HasMeshFailed = [](const std::unique_ptr<StaticMesh>& Mesh) { return HasPackFailed(Mesh->m_Pack); };

    return HasPackFailed(m_Level) || std::any_of(m_StaticMeshes.begin(), m_StaticMeshes.end(), HasMeshFailed);
}

/** @brief The first level of a pack or of the packs it imports. Retail asks for it by its class (0x1407B40B0, read). */
static const ResLevel* FindLevel(const ResourcePack& Pack)
{
    for (const std::unique_ptr<tp::res::Resource>& Resource : Pack.GetResources())
    {
        if (const auto* Level = dynamic_cast<const ResLevel*>(Resource.get()))
        {
            return Level;
        }
    }

    for (const ResourcePack::Depend& Depend : Pack.GetDepends())
    {
        const ResLevel* Level = Depend.m_Pack ? FindLevel(*Depend.m_Pack) : nullptr;

        if (Level != nullptr)
        {
            return Level;
        }
    }

    return nullptr;
}

void BgManager::CreateFromLevel(void)
{
    const ResLevel* Resource = m_Level ? FindLevel(*m_Level) : nullptr;
    const LevelData* Level = Resource != nullptr ? Resource->GetLevel() : nullptr;

    if (Level == nullptr)
    {
        return;
    }

    capgras::NotBuilt(0x1400F2810, "the layers of a level that BgManager refuses");

    for (const LevelData::Layer& Layer : std::span(Level->m_Layers.Get(), Level->m_LayerCount))
    {
        for (const LevelData::Group& Group : std::span(Layer.m_Groups.Get(), Layer.m_GroupCount))
        {
            for (const auto& Record : std::span(Group.m_Records.Get(), Group.m_RecordCount))
            {
                AddRecord(Group.m_Id, *Record.Get());
            }
        }
    }
}

void BgManager::AddRecord(uint8_t Group, const LevelRecord& Record)
{
    switch (Record.m_Type)
    {
    case LevelRecordType::StaticMesh:
        AddStaticMesh(static_cast<const LevelStaticMesh&>(Record));
        break;

    case LevelRecordType::PointLight:
    {
        const auto& Source = static_cast<const LevelPointLight&>(Record);
        PointLight Light;
        Light.m_Position = Source.m_Position;
        std::copy(std::begin(Source.m_Color), std::end(Source.m_Color), Light.m_Color);
        Light.m_Range = Source.m_Range;
        Light.m_Intensity = Source.m_Intensity;
        Light.m_Group = Group;
        LightManager::GetInstance().Add(Light);

        break;
    }

    case LevelRecordType::SpotLight:
    {
        const auto& Source = static_cast<const LevelSpotLight&>(Record);
        SpotLight Light;
        Light.m_Position = Source.m_Position;
        Light.m_Direction = Rotate(Source.m_Rotation, kSpotLightForward);
        std::copy(std::begin(Source.m_Color), std::end(Source.m_Color), Light.m_Color);
        Light.m_Range = Source.m_Range;
        Light.m_Intensity = Source.m_Intensity;
        Light.m_InnerAngle = Source.m_InnerAngle;
        Light.m_OuterAngle = Source.m_OuterAngle;
        Light.m_Group = Group;
        LightManager::GetInstance().Add(Light);

        break;
    }

    default:
        capgras::NotBuilt(0x140661580, "a record of a level that is neither a mesh nor a point or spot light");
        break;
    }
}

void BgManager::AddStaticMesh(const LevelStaticMesh& Record)
{
    auto Mesh = std::make_unique<StaticMesh>();
    Mesh->m_Pack = ResourceManager::GetInstance().Load(Record.m_PackName.Get());
    Mesh->m_Id = Record.m_Id;
    Mesh->m_Position = Record.m_Position;
    Mesh->m_Rotation = Record.m_Rotation;
    Mesh->m_Scale = Record.m_Scale;
    Mesh->m_World = MakeTransform(Record.m_Position, Record.m_Rotation, Record.m_Scale);

    m_StaticMeshes.push_back(std::move(Mesh));
}

bool BgManager::AreMeshesReady(void) const noexcept
{
    const auto IsReady = [](const std::unique_ptr<StaticMesh>& Mesh) { return Mesh->m_Pack->IsReady(); };

    return std::all_of(m_StaticMeshes.begin(), m_StaticMeshes.end(), IsReady);
}

void BgManager::SetPartGroupShown(uint32_t Group, bool Shows)
{
    for (const std::unique_ptr<StaticMesh>& Mesh : m_StaticMeshes)
    {
        Mesh->m_Switches.push_back({ Group, Shows });
    }
}

void BgManager::Unload(void) noexcept
{
    m_StaticMeshes.clear();
    m_Level.Reset();
}
