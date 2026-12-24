#include "game/BgManager.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iterator>
#include <numbers>
#include <string_view>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "game/CAudioMan.h"
#include "game/CLightMan.h"
#include "game/EnvironmentAreas.h"
#include "game/ModelParts.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptScenes.h"
#include "game/SnowEffectMan.h"
#include "libtp/fnd/Text.h"
#include "libtp/gx/Skylight.h"
#include "libtp/xon/ResXon.h"

using tp::fnd::TextFormat;
using tp::K_MATH::CVector;
using tp::res::ResourcePack;

static constexpr float kDegreeToRadian = std::numbers::pi_v<float> / 180.0f;
static constexpr int32_t kNoScene = -1; // of who stands in a level by itself
static constexpr const char* kMeshParamPack = "param/common/mesh_asset_param";
static constexpr const char* kMeshParamFile = "msh_asset_param.bxon";

/**
 * @brief The meshes of the levels that are drawn as one of many, sorted by hash. The type name and id are the file's. 0x14061B870 (read)
 * looks a mesh up in a table of this shape; that it is this file is inferred.
 */
struct AppMeshAssetParamData
{
    static constexpr uint32_t kTypeId = 0xC37BE7AE;

    struct Entry
    {
        tp::xon::hash_utf8_ptr m_PackName;
        uint8_t m_Unknown08;
        uint8_t m_Filler[3];
        uint32_t m_Unknown0C[2];
    };

    uint32_t m_Count;
    tp::fnd::RelPtr<Entry> m_Entries;
};

static_assert(sizeof(AppMeshAssetParamData::Entry) == 20);

static constexpr CVector kSpotLightForward = { 0.0f, -1.0f, 0.0f }; // 0x140663290
static constexpr int32_t kPartGroupLength = 32;                     // the size of the three texts in 0x1406DC950

void ApplyPartGroup(const char* PartName, uint32_t Group, bool Shows, PartVisibility& Part)
{
    if (strstr(PartName, TextFormat<kPartGroupLength>("pg%03d_shadow", Group).Get()) != nullptr)
    {
        Part = { false, Shows, false };
    }
    else if (strstr(PartName, TextFormat<kPartGroupLength>("pg%03ds", Group).Get()) != nullptr)
    {
        Part = { Shows, true, false };
    }
    else if (strstr(PartName, TextFormat<kPartGroupLength>("pg%03d", Group).Get()) != nullptr)
    {
        Part = { Shows, Shows, false };
    }
}

/** @brief A part whose name has Mark in it stands in for others in the shadow maps, and the camera does not see it. */
static PartVisibility GetPartByName(const char* PartName, const char* Mark)
{
    const bool IsStandIn = strstr(PartName, Mark) != nullptr;

    return { !IsStandIn, true, !IsStandIn };
}

PartVisibility BgManager::StaticMesh::GetPart(const char* PartName) const
{
    PartVisibility Part = GetPartByName(PartName, "shadow");

    bool IsShown = true;

    for (const GroupSwitch& Switch : m_Switches)
    {
        if (Switch.m_Group == kWhole)
        {
            IsShown = Switch.m_bShows;
        }
        else
        {
            ApplyPartGroup(PartName, Switch.m_Group, Switch.m_bShows, Part);
        }
    }

    if (!IsShown)
    {
        return { false, false, false };
    }

    Part.m_bCastsShadow = Part.m_bCastsShadow && m_bCastsShadow;
    Part.m_bCastsLampShadow = Part.m_bCastsLampShadow && m_bCastsShadow;

    return Part;
}

PartVisibility BgManager::InstancedMesh::GetPart(const char* PartName)
{
    return GetPartByName(PartName, "_shadow");
}

float BgManager::StaticMesh::GetCameraFade(const CVector& Camera) const noexcept
{
    const CVector Offset = m_Position + CVector{ 0.0f, m_CameraFade.m_OffsetY, 0.0f } - Camera;

    if (!m_bCameraFade || fabsf(Offset.m_Y) > m_CameraFade.m_HalfHeight)
    {
        return 1.0f;
    }

    const float Distance = sqrtf(Offset.m_X * Offset.m_X + Offset.m_Y * Offset.m_Y + Offset.m_Z * Offset.m_Z);

    if (Distance > m_CameraFade.m_Far)
    {
        return 1.0f;
    }

    const float Range = m_CameraFade.m_Far - m_CameraFade.m_Near;

    return Distance < m_CameraFade.m_Near || Range == 0.0f ? 0.0f : (Distance - m_CameraFade.m_Near) / Range;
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

    AssetManager& Assets = AssetManager::GetInstance();
    m_MeshParam = Assets.Load(AssetManager::Owner::Always, kMeshParamPack);
    m_Level = Assets.Load(AssetManager::Owner::Level, Name.c_str());
}

bool BgManager::AddProhibitedLayer(xp::LevelWorkID Layer)
{
    if (IsProhibitedLayer(Layer))
    {
        return false;
    }

    m_ProhibitedLayers.push_back(Layer);

    return true;
}

bool BgManager::IsProhibitedLayer(xp::LevelWorkID Layer) const noexcept
{
    return std::find(m_ProhibitedLayers.begin(), m_ProhibitedLayers.end(), Layer) != m_ProhibitedLayers.end();
}

static bool HasPackFailed(const tp::fnd::SharedHandle<ResourcePack>& Pack) noexcept
{
    return Pack && !Pack->IsLoading() && !Pack->IsReady();
}

bool BgManager::HasFailed(void) const noexcept
{
    const auto HasMeshFailed = [](const std::unique_ptr<StaticMesh>& Mesh) { return HasPackFailed(Mesh->m_Pack); };

    const auto HasInstancedFailed = [](const auto& Entry) { return HasPackFailed(Entry.second.m_Pack); };

    return HasPackFailed(m_Level) || std::any_of(m_StaticMeshes.begin(), m_StaticMeshes.end(), HasMeshFailed) ||
           std::any_of(m_InstancedMeshes.begin(), m_InstancedMeshes.end(), HasInstancedFailed);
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

const LevelData* BgManager::GetLevel(void) const noexcept
{
    const ResLevel* Resource = m_Level ? FindLevel(*m_Level) : nullptr;

    return Resource != nullptr ? Resource->GetLevel() : nullptr;
}

/** @brief snow/bg/<level> needs level/<part>/<level>, and that the one with the light. */
static const ResourcePack* FindLighting(const ResourcePack& Pack)
{
    static constexpr std::string_view kEnding = "_gi";

    for (const ResourcePack::Depend& Needed : Pack.GetDepends())
    {
        const ResourcePack* Found = nullptr;

        if (Needed.m_Pack)
        {
            const bool IsIt = std::string_view(Needed.m_Name.GetText()).ends_with(kEnding);
            Found = IsIt ? Needed.m_Pack.Get() : FindLighting(*Needed.m_Pack);
        }

        if (Found != nullptr)
        {
            return Found;
        }
    }

    return nullptr;
}

const ResourcePack* BgManager::GetLighting(void) const noexcept
{
    return m_Level && m_Level->IsReady() ? FindLighting(*m_Level) : nullptr;
}

void BgManager::CreateFromLevel(void)
{
    const LevelData* Level = GetLevel();

    if (Level == nullptr)
    {
        return;
    }

    Level->ForEachRecord(
        [this](const LevelData::Layer& Layer, const LevelData::Group& Group, const LevelRecord& Record)
        {
            if (!IsProhibitedLayer(Layer.m_Id))
            {
                AddRecord(Group.m_Id, Record);
            }
        });

    // In 0x14070F310, when the level comes into the scene.
    Ladders::GetInstance().Set(MakeLadders());

    for (const Ladder& Each : Ladders::GetInstance().GetAll())
    {
        capgras::Log("ladder %d: from (%.2f %.2f %.2f), %.2f m high, climbed from the side of (%.2f %.2f)", Each.m_Number, Each.m_Lower.m_X,
                     Each.m_Lower.m_Y, Each.m_Lower.m_Z, Each.m_Upper.m_Y - Each.m_Lower.m_Y, Each.m_Normal.m_X, Each.m_Normal.m_Z);
    }
}

void BgManager::AddRecord(uint8_t Group, const LevelRecord& Record)
{
    switch (Record.m_Type)
    {
    case LevelRecordType::StaticMesh:
    {
        const auto& Source = static_cast<const LevelStaticMesh&>(Record);

        if (CanBeInstanced(Source))
        {
            AddInstance(Source);
        }
        else
        {
            AddStaticMesh(Source);
        }

        break;
    }

    case LevelRecordType::RectangleLight:
    case LevelRecordType::PointLight:
    case LevelRecordType::SpotLight:
        AddLight(Group, Record);
        break;

    case LevelRecordType::ClipBoxes:
        m_ClipBoxes.push_back(&static_cast<const LevelClipBoxes&>(Record));
        break;

    case LevelRecordType::LocalSkyLight:
    {
        // 0x1400EF050 (read)
        const auto& Source = static_cast<const LevelLocalSkyLight&>(Record);
        m_LocalSkyLights.push_back({ AssetManager::GetInstance().Load(AssetManager::Owner::Level, GetRecordName(Record)), &Source });

        break;
    }

    case LevelRecordType::Gimmick:
    {
        // 0x1400F2F00 (read)
        const auto& Source = static_cast<const LevelGimmick&>(Record);
        const char* Name = GetRecordName(Record);
        m_Gimmicks.push_back({ Name != nullptr ? Name : "", Source.m_Position, Source.m_Angles, Source.m_Scale });

        break;
    }

    case LevelRecordType::EmtGimmick:
    {
        // 0x1400F33D0 (read)
        const auto& Source = static_cast<const LevelEmtGimmick&>(Record);
        const char* Name = GetRecordName(Record);
        const char* Slash = Name != nullptr ? strrchr(Name, '/') : nullptr;

        if (Source.m_Number >= 0 && Source.m_Kind == LevelEmtGimmick::kPlayed)
        {
            m_EmtGimmicks.push_back({ Slash != nullptr ? Slash + 1 : Name, Source.m_Number, Source.m_Id });
        }

        break;
    }

    case LevelRecordType::LadderEnd:
    {
        // 0x1400EEFD0 (read)
        const auto& Source = static_cast<const LevelLadderEnd&>(Record);
        m_LadderEnds.push_back({ Source.m_Ladder, Source.m_Position, Source.m_Angles });

        break;
    }

    case LevelRecordType::EnvironmentArea:
    {
        // 0x1406627F0 (read)
        const auto& Source = static_cast<const LevelEnvironmentArea&>(Record);
        EnvironmentAreas::GetInstance().Add(
            { Source.m_Position, Source.m_Angles * kDegreeToRadian, Source.m_HalfSize, Source.m_Pattern, Source.m_BlendSeconds_maybe });

        break;
    }

    case LevelRecordType::Effect:
        SnowEffectMan::GetInstance().AddLevelEffect(static_cast<const LevelEffect&>(Record));
        break;

    case LevelRecordType::Sound:
    {
        const auto& Source = static_cast<const LevelSound&>(Record);

        if (!CAudioMan::GetInstance().AddEnvironmentSound(Source.m_Number, Source.m_Position, Source.m_Volume))
        {
            capgras::Log("a level has more than %zu sounds in places", CAudioMan::kMaxEnvironmentSounds);
        }

        break;
    }

    case LevelRecordType::EventBox:
    {
        // 0x140662F10 (read)
        const auto& Source = static_cast<const LevelEventBox&>(Record);
        ScriptCallbacks::GetInstance().AddLevelArea({ static_cast<int32_t>(Source.m_Number), false, Source.m_bHeightCounts != 0,
                                                      Source.m_Position, Source.m_Angles * kDegreeToRadian, Source.m_HalfSize });

        break;
    }

    case LevelRecordType::EventCylinder:
    {
        // 0x1406630E0 (read)
        const auto& Source = static_cast<const LevelEventCylinder&>(Record);
        ScriptCallbacks::GetInstance().AddLevelArea({ static_cast<int32_t>(Source.m_Number), true, Source.m_bHeightCounts != 0,
                                                      Source.m_Position, Source.m_Angles * kDegreeToRadian,
                                                      { Source.m_Radius, Source.m_HalfHeight, 0.0f } });

        break;
    }

    case LevelRecordType::Character:
    {
        // 0x140662C90 (read)
        const auto& Source = static_cast<const LevelCharacter&>(Record);
        ScriptScenes::GetInstance().AddLevelPlace(Source.m_bNoGroup != 0 ? kNoScene : Source.m_Group, false, Source.m_Name.m_Text.Get(),
                                                  Source.m_Number, tp::K_MATH::MakeTransform(Source.m_Position, Source.m_Rotation, 1.0f));

        break;
    }

    case LevelRecordType::Object:
    {
        // 0x140662A10 (read)
        const auto& Source = static_cast<const LevelObject&>(Record);
        ScriptScenes::GetInstance().AddLevelPlace(Source.m_Group, true, Source.m_Name.m_Text.Get(), Source.m_Number,
                                                  tp::K_MATH::MakeTransform(Source.m_Position, Source.m_Rotation, 1.0f));

        break;
    }

    case LevelRecordType::ActorPointLight:
    case LevelRecordType::ActorSpotLight:
        capgras::NotBuilt(0x1401495E0, "ActorMan::Create for a level's lights that are actors");
        break;

    default:
        break; // retail has a function that does nothing for every other number, the gray boxes' among them
    }
}

void BgManager::AddLight(uint8_t Group, const LevelRecord& Record)
{
    CLightMan& Lights = CLightMan::GetInstance();

    if (Record.m_Type == LevelRecordType::RectangleLight)
    {
        const auto& Source = static_cast<const LevelRectangleLight&>(Record);
        RectangleLight Light;
        Light.m_Position = Source.m_Position;
        Light.m_Rotation = Source.m_Rotation;
        std::copy(std::begin(Source.m_Color), std::end(Source.m_Color), Light.m_Color);
        Light.m_Intensity = Source.m_Intensity;
        Light.m_Width = Source.m_Width;
        Light.m_Height = Source.m_Height;
        Light.m_Group = Group;
        Lights.Add(Light);
    }
    else if (Record.m_Type == LevelRecordType::PointLight)
    {
        const auto& Source = static_cast<const LevelPointLight&>(Record);
        PointLight Light;
        Light.m_Position = Source.m_Position;
        std::copy(std::begin(Source.m_Color), std::end(Source.m_Color), Light.m_Color);
        Light.m_Range = Source.m_Range;
        Light.m_Intensity = Source.m_Intensity;
        Light.m_Group = Group;

        if (Source.m_bOnlyBounced != 0)
        {
            Lights.AddBounced(Light);
        }
        else
        {
            Lights.Add(Light);
        }
    }
    else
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
        Light.m_bCastsShadow = Source.m_bCastsShadow != 0;
        Light.m_ShadowMapSize = Source.GetShadowMapSize();
        Light.m_ConstantBias = Source.m_ConstantBias;
        Light.m_SlopeScaleBias = Source.m_SlopeScaleBias;
        Light.m_NormalOffsetScale = Source.m_NormalOffsetScale;
        Light.m_CameraBias = Source.m_CameraBias;
        Lights.Add(Light);
    }
}

/** @brief The first test of 0x1400F30D0, with 0x14061B870 (read). */
bool BgManager::CanBeInstanced(const LevelStaticMesh& Record) const noexcept
{
    const bool IsAlone = Record.m_Kind_maybe == LevelStaticMesh::kNeverInstanced || Record.m_bFades_maybe != 0 || Record.m_bCameraFade != 0;

    if (IsAlone || !m_MeshParam || !m_MeshParam->IsReady())
    {
        return false;
    }

    const auto* File = dynamic_cast<const tp::xon::ResXon*>(m_MeshParam->Find(tp::fnd::HashTextPtr(kMeshParamFile)));
    const auto* Table = File != nullptr ? File->GetPayload<AppMeshAssetParamData>() : nullptr;

    if (Table == nullptr ||
        !capgras::ByteRange(File->GetHeader().data(), File->GetHeader().size()).ContainsArray(Table->m_Entries.Get(), Table->m_Count))
    {
        return false;
    }

    const std::span<const AppMeshAssetParamData::Entry> Entries(Table->m_Entries.Get(), Table->m_Count);
    const auto IsMesh = [&Record](const auto& Entry) { return Entry.m_PackName.m_Hash == Record.m_PackName.m_Hash; };

    return std::any_of(Entries.begin(), Entries.end(), IsMesh);
}

void BgManager::AddInstance(const LevelStaticMesh& Record)
{
    InstancedMesh& Mesh = m_InstancedMeshes[Record.m_PackName.m_Hash];

    if (!Mesh.m_Pack)
    {
        Mesh.m_Pack = AssetManager::GetInstance().Load(AssetManager::Owner::InstancedMesh, GetRecordName(Record));
    }

    if (Mesh.m_Instances.size() < InstancedMesh::kMaxInstances)
    {
        Mesh.m_Instances.push_back({ MakeTransform(Record.m_Position, Record.m_Rotation, Record.m_Scale), Record.m_bCastsShadow != 0 });
    }
}

void BgManager::AddStaticMesh(const LevelStaticMesh& Record)
{
    auto Mesh = std::make_unique<StaticMesh>();
    Mesh->m_Pack = AssetManager::GetInstance().Load(AssetManager::Owner::Level, GetRecordName(Record));
    Mesh->m_Id = Record.m_Id;
    Mesh->m_Position = Record.m_Position;
    Mesh->m_Rotation = Record.m_Rotation;
    Mesh->m_Scale = Record.m_Scale;
    Mesh->m_World = MakeTransform(Record.m_Position, Record.m_Rotation, Record.m_Scale);
    Mesh->m_bCastsShadow = Record.m_bCastsShadow != 0;
    Mesh->m_bFades_maybe = Record.m_bFades_maybe != 0;
    Mesh->m_bCameraFade = Record.m_bCameraFade != 0;
    Mesh->m_CameraFade = Record.m_CameraFade;

    m_StaticMeshes.push_back(std::move(Mesh));
}

std::vector<tp::K_MATH::OrientedBox> BgManager::FindHiddenBoxes(const CVector& Camera) const
{
    static constexpr float kCameraRadius = 0.25f; // slot 27 of CCamera, 0x14033A1F0 (read); CSnowCamera has a table for it

    std::vector<tp::K_MATH::OrientedBox> Boxes;

    for (const LevelClipBoxes* Source : m_ClipBoxes)
    {
        const tp::K_MATH::OrientedBox Room = { Source->m_Rotation, Source->m_Center, Source->m_HalfSize };

        if (Room.GetDistance(Camera) > kCameraRadius)
        {
            continue;
        }

        const std::span<const LevelBox> Hidden(Source->m_Boxes.Get(), Source->m_BoxCount);
        std::transform(Hidden.begin(), Hidden.end(), std::back_inserter(Boxes),
                       [](const LevelBox& Box) { return tp::K_MATH::OrientedBox{ Box.m_Rotation, Box.m_Center, Box.m_HalfSize }; });
    }

    return Boxes;
}

bool BgManager::AreMeshesReady(void) const noexcept
{
    const auto IsReady = [](const std::unique_ptr<StaticMesh>& Mesh) { return Mesh->m_Pack->IsReady(); };

    return std::all_of(m_StaticMeshes.begin(), m_StaticMeshes.end(), IsReady) && !IsLoading();
}

bool BgManager::IsLoading(void) const noexcept
{
    const auto IsMeshLoading = [](const std::unique_ptr<StaticMesh>& Mesh) { return Mesh->m_Pack->IsLoading(); };
    const auto IsInstancedLoading = [](const auto& Entry) { return Entry.second.m_Pack->IsLoading(); };
    const auto IsSkyLightLoading = [](const LocalSkylightData& SkyLight) { return SkyLight.m_Pack->IsLoading(); };

    return (m_Level && m_Level->IsLoading()) || std::any_of(m_StaticMeshes.begin(), m_StaticMeshes.end(), IsMeshLoading) ||
           std::any_of(m_InstancedMeshes.begin(), m_InstancedMeshes.end(), IsInstancedLoading) ||
           std::any_of(m_LocalSkyLights.begin(), m_LocalSkyLights.end(), IsSkyLightLoading);
}

tp::gx::SceneLocalSkyLight MakeLocalSkyLight(const LevelLocalSkyLight& Record) noexcept
{
    tp::gx::SceneLocalSkyLight Light;
    Light.m_Intensity = Record.m_Intensity;
    Light.m_bCorrectsParallax = Record.m_bCorrectsParallax != 0;

    const tp::K_MATH::CVector FromPlaceToBox = Rotate(Record.m_Rotation, Record.m_Box.m_Center);
    Light.m_BoxPosition = Record.m_Position + FromPlaceToBox;
    Light.m_BoxRotation = Record.m_Rotation * Record.m_Box.m_Rotation;
    Light.m_BoxHalfSize = Record.m_Box.m_HalfSize;
    Light.m_CaptureOffset = Rotate(Record.m_Rotation, Record.m_CaptureOffset) - FromPlaceToBox;

    return Light;
}

void BgManager::CreateLocalSkyLights(void)
{
    m_SceneLocalSkyLights.clear();

    for (const LocalSkylightData& Source : m_LocalSkyLights)
    {
        const auto* Asset = Source.m_Pack->IsReady() ? Source.m_Pack->GetAsset<tp::gx::AssetSkylight>() : nullptr;

        if (Asset != nullptr)
        {
            Asset->SetTo(m_SceneLocalSkyLights.emplace_back(MakeLocalSkyLight(*Source.m_pRecord)));
        }
    }
}

std::vector<Ladder> BgManager::MakeLaddersOfModel(void) const
{
    if (!IsLevelReady())
    {
        return {};
    }

    const ModelParts Parts(FindModelParts(*m_Level));
    std::vector<Ladder> Found;

    for (int32_t Number = ModelParts::Number_FirstLadder; Number < ModelParts::Number_AfterLadders; Number += 2)
    {
        const int32_t First = Parts.Find(Number);
        const int32_t Second = Parts.Find(Number + 1);

        if (First == ModelParts::kNone || Second == ModelParts::kNone)
        {
            continue;
        }

        const tp::K_MATH::CMatrix Place = Parts.GetPlaceAtRest(First);
        const CVector Ends[] = { Place.GetColumn(tp::K_MATH::kTranslationColumn),
                                 Parts.GetPlaceAtRest(Second).GetColumn(tp::K_MATH::kTranslationColumn) };
        const size_t Lower = Ends[0].m_Y > Ends[1].m_Y ? 1 : 0;

        Found.push_back({ Ends[Lower], Ends[1 - Lower], Place.GetColumn(tp::K_MATH::kForwardColumn), Number });
    }

    return Found;
}

std::vector<Ladder> BgManager::MakeLadders(void) const
{
    std::vector<LadderEnd> Ends = m_LadderEnds;
    const auto IsBefore = [](const LadderEnd& Left, const LadderEnd& Right) { return Left.m_Number > Right.m_Number; };
    std::stable_sort(Ends.begin(), Ends.end(), IsBefore);

    std::vector<Ladder> Pairs = MakeLaddersOfModel();

    for (size_t Index = 0; Index + 1 < Ends.size(); Index += 2)
    {
        const LadderEnd& First = Ends[Index];
        const LadderEnd& Second = Ends[Index + 1];
        const bool IsFirstLower = First.m_Position.m_Y <= Second.m_Position.m_Y;
        const float Turn = First.m_Angles.m_Y * kDegreeToRadian;

        Pairs.push_back({ IsFirstLower ? First.m_Position : Second.m_Position, IsFirstLower ? Second.m_Position : First.m_Position,
                            { sinf(Turn), 0.0f, cosf(Turn) }, First.m_Number });
    }

    return Pairs;
}

void BgManager::PlaceCollision(void)
{
    if (!IsLevelReady())
    {
        return;
    }

    CollisionWorld& World = CollisionWorld::GetInstance();
    const tp::res::Kpk Files = FindCollision(*m_Level);

    for (int32_t Place = 0; Place < CollisionWorld::kPlaces; ++Place)
    {
        m_CollisionMeshes[Place] = World.Load(Files.GetBytes(Place));
        World.PlaceFixed(m_CollisionMeshes[Place], static_cast<CollisionGroup>(Place), {}, &m_PlacedCollision[Place]);
    }
}

void BgManager::SetPartGroupShown(uint32_t Group, bool Shows)
{
    for (const PlacedCollision& Placed : m_PlacedCollision)
    {
        CollisionWorld::GetInstance().SetPartGroupEnabled(Placed, Group, Shows);
    }

    for (const std::unique_ptr<StaticMesh>& Mesh : m_StaticMeshes)
    {
        Mesh->m_Switches.push_back({ Group, Shows });
    }
}

void BgManager::SetMeshShown(const char* pName, bool Shows)
{
    int32_t Count = 0;

    for (const std::unique_ptr<StaticMesh>& Mesh : m_StaticMeshes)
    {
        const char* const pText = Mesh->m_Pack ? Mesh->m_Pack->GetName().GetText() : nullptr;
        const std::string_view Path = pText != nullptr ? pText : "";

        if (Path.substr(Path.rfind('/') + 1) == pName)
        {
            Mesh->m_Switches.push_back({ StaticMesh::kWhole, Shows });
            ++Count;
        }
    }

    capgras::Log("%s is %s at %d places", pName, Shows ? "shown" : "hidden", Count);
}

std::optional<bool> BgManager::FindPartGroup(uint32_t Group) const noexcept
{
    if (m_StaticMeshes.empty())
    {
        return {};
    }

    // All of them have the same switches.
    const std::vector<StaticMesh::GroupSwitch>& Switches = m_StaticMeshes.front()->m_Switches;
    const auto Last = std::find_if(Switches.rbegin(), Switches.rend(),
                                   [Group](const StaticMesh::GroupSwitch& Switch) { return Switch.m_Group == Group; });

    return Last != Switches.rend() ? std::optional(Last->m_bShows) : std::nullopt;
}

void BgManager::RestorePartGroup(uint32_t Group, std::optional<bool> Before)
{
    SetPartGroupShown(Group, Before.value_or(true));

    for (const std::unique_ptr<StaticMesh>& Mesh : m_StaticMeshes)
    {
        std::erase_if(Mesh->m_Switches, [Group](const StaticMesh::GroupSwitch& Switch) { return Switch.m_Group == Group; });

        if (Before)
        {
            Mesh->m_Switches.push_back({ Group, *Before });
        }
    }
}

void BgManager::Unload(void) noexcept
{
    for (PlacedCollision& Placed : m_PlacedCollision)
    {
        Placed.m_Entries.clear();
    }

    for (CollisionMeshes& Meshes : m_CollisionMeshes)
    {
        CollisionWorld::GetInstance().Unload(Meshes);
    }

    // These two point into the level.
    m_ClipBoxes.clear();
    m_EmtGimmicks.clear();

    m_StaticMeshes.clear();
    m_InstancedMeshes.clear();
    m_SceneLocalSkyLights.clear();
    m_LocalSkyLights.clear();
    m_Gimmicks.clear();
    m_LadderEnds.clear();
    Ladders::GetInstance().Clear();
    m_Level.Reset();
}

void BgManager::Finalize(void) noexcept
{
    Unload();
    m_MeshParam.Reset();
}
