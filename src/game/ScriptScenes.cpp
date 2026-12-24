#include "game/ScriptScenes.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/ActorKinds.h"
#include "game/ActorMan.h"
#include "game/AssetManager.h"
#include "game/CActorBox.h"
#include "game/CActorDoor.h"
#include "game/CGameTask.h"
#include "game/ResKpk.h"
#include "game/ScriptActors.h"
#include "game/ScriptEffects.h"
#include "game/SnowEffectMan.h"
#include "libtp/effect_lib/EmtPlayer.h"
#include "libtp/res/ResFile.h"

using tp::effect_lib::CEmtPlayer;
using tp::effect_lib::EmtHeader;

static constexpr const char* kFile = "snow/scene/emt_all"; // 0x140BA62A8
static constexpr const char* kSharedCameras = "old_resource/camera/camera_pakl"; // 0x140B7E1C8
static constexpr char kSeparator = '_';

ScriptScenes& ScriptScenes::GetInstance(void)
{
    static ScriptScenes s_Instance;

    return s_Instance;
}

ScriptScenes::NodeName ScriptScenes::ReadName(const char* pName)
{
    static constexpr struct
    {
        const char* m_pBeginning;
        Kind m_What;
    } kKinds[] = { { "actor_", Kind::Actor }, { "effect_", Kind::Effect }, { "sound_", Kind::Sound }, { "light_", Kind::Light } };

    for (const auto& Known : kKinds)
    {
        const size_t Length = strlen(Known.m_pBeginning);

        if (_strnicmp(pName, Known.m_pBeginning, Length) != 0)
        {
            continue;
        }

        const char* const pText = pName + Length;
        const char* const pEnd = strchr(pText, kSeparator);
        const char* const pNumber = strrchr(pName, kSeparator) + 1; // there is one: the beginning ends with it

        return { Known.m_What, pEnd != nullptr ? std::string(pText, pEnd) : std::string(pText), atoi(pNumber) };
    }

    return {};
}

void ScriptScenes::LoadFiles(void)
{
    if (!m_File)
    {
        m_File = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kFile);
        m_SharedCameras = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kSharedCameras);
    }
}

/** @brief The file in a PACK that has only one. */
static std::span<const uint8_t> GetFirstFile(const tp::fnd::SharedHandle<tp::res::ResourcePack>& Pack)
{
    if (!Pack || !Pack->IsReady())
    {
        return {};
    }

    for (const std::unique_ptr<tp::res::Resource>& Part : Pack->GetResources())
    {
        if (const auto* const pFile = dynamic_cast<const tp::res::ResFile*>(Part.get()))
        {
            return pFile->GetHeader();
        }
    }

    return {};
}

std::span<const uint8_t> ScriptScenes::FindFile(const char* pKind, int32_t Number) const
{
    static constexpr size_t kLongestName = 256;

    char Name[kLongestName];
    snprintf(Name, sizeof(Name), "%s_%s%03d.emtl", CGameTask::GetInstance().GetNamedMap(), pKind, Number);
    std::transform(std::begin(Name), std::end(Name), Name, [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    const auto* const pFile =
        m_File && m_File->IsReady() ? dynamic_cast<const tp::res::ResFile*>(m_File->Find(tp::fnd::HashTextPtr(Name))) : nullptr;

    if (pFile == nullptr)
    {
        capgras::Log("there is no %s", Name);
    }

    return pFile != nullptr ? pFile->GetHeader() : std::span<const uint8_t>();
}

tp::effect_lib::CEmtCameraPlayer ScriptScenes::FindCamera(int32_t File, uint32_t Camera) const
{
    const std::span<const uint8_t> Found = FindFile("ai", File);
    const capgras::ByteRange Bytes(Found.data(), Found.size());
    const auto* const pHeader = reinterpret_cast<const EmtHeader*>(Found.data());

    return Camera < tp::effect_lib::CEmtCameraPlayer::GetCameraCount(Bytes, pHeader)
               ? tp::effect_lib::CEmtCameraPlayer(Bytes, pHeader, Camera)
               : tp::effect_lib::CEmtCameraPlayer();
}

tp::effect_lib::CEmtCameraPlayer ScriptScenes::FindSharedCamera(int32_t Number) const
{
    std::span<const uint8_t> Found;

    if (m_SharedCameras && m_SharedCameras->IsReady())
    {
        for (const std::unique_ptr<tp::res::Resource>& Part : m_SharedCameras->GetResources())
        {
            if (const auto* const pFile = dynamic_cast<const ResPAKL*>(Part.get()))
            {
                Found = pFile->GetFile().GetBytes(Number);
            }
        }
    }

    const capgras::ByteRange Bytes(Found.data(), Found.size());
    const auto* const pHeader = reinterpret_cast<const EmtHeader*>(Found.data());

    return tp::effect_lib::CEmtCameraPlayer::GetCameraCount(Bytes, pHeader) > 0
               ? tp::effect_lib::CEmtCameraPlayer(Bytes, pHeader, 0)
               : tp::effect_lib::CEmtCameraPlayer();
}

void ScriptScenes::Load(int32_t Scene)
{
    const std::span<const uint8_t> File = FindScene(Scene);
    const capgras::ByteRange Bytes(File.data(), File.size());
    const auto* const pHeader = reinterpret_cast<const EmtHeader*>(File.data());

    for (uint32_t Node = 0; Node < CEmtPlayer::GetNodeCount(Bytes, pHeader); ++Node)
    {
        if (const NodeName Name = ReadName(CEmtPlayer::GetNodeName(Bytes, pHeader, Node)); Name.m_What == Kind::Actor)
        {
            ScriptActors::GetInstance().LoadModel(Name.m_Text);
        }
    }
}

std::optional<tp::K_MATH::CMatrix> ScriptScenes::FindPoint(int32_t Number) const
{
    const std::span<const uint8_t> File = FindFile("point", 0);
    const capgras::ByteRange Bytes(File.data(), File.size());
    const auto* const pHeader = reinterpret_cast<const EmtHeader*>(File.data());

    for (uint32_t Node = 0; Node < CEmtPlayer::GetNodeCount(Bytes, pHeader); ++Node)
    {
        const std::string_view Name = CEmtPlayer::GetNodeName(Bytes, pHeader, Node);
        const size_t Mark = Name.find('_');
        const std::string Digits(Mark != std::string_view::npos ? Name.substr(Mark + 1) : Name);
        tp::K_MATH::CMatrix Place;

        if (atoi(Digits.c_str()) == Number && CEmtPlayer(Bytes, pHeader, Node).GetMatrix(0.0f, Place))
        {
            return Place;
        }
    }

    return std::nullopt;
}

const tp::effect_lib::CEffect* ScriptScenes::FindEffect(int32_t Group, size_t Index) const noexcept
{
    if (Group < 0 || Group >= kGroupCount || Index >= m_Effects[static_cast<size_t>(Group)].size())
    {
        return nullptr;
    }

    return SnowEffectMan::GetInstance().Find(m_Effects[static_cast<size_t>(Group)][Index]);
}

void ScriptScenes::Set(int32_t Scene, int32_t Group, Kind Only)
{
    const std::span<const uint8_t> File = FindScene(Scene);
    const capgras::ByteRange Bytes(File.data(), File.size());
    const auto* const pHeader = reinterpret_cast<const EmtHeader*>(File.data());

    int32_t EffectCount = 0;
    int32_t StartedCount = 0;

    if (Group < 0 || Group >= kGroupCount)
    {
        return;
    }

    for (uint32_t Node = 0; Node < CEmtPlayer::GetNodeCount(Bytes, pHeader); ++Node)
    {
        const NodeName Name = ReadName(CEmtPlayer::GetNodeName(Bytes, pHeader, Node));

        if (Name.m_What == Kind::None || (Only != Kind::None && Name.m_What != Only))
        {
            continue;
        }

        tp::K_MATH::CMatrix Place;
        CEmtPlayer(Bytes, pHeader, Node).GetMatrix(0.0f, Place);

        switch (Name.m_What)
        {
        case Kind::Actor:
            PutActor(Name, Group, Place);
            break;

        case Kind::Effect:
            if (const int32_t Number = atoi(Name.m_Text.c_str()); Number > 0)
            {
                m_Effects[static_cast<size_t>(Group)].push_back(ScriptEffects::Make(Number, Place));
                StartedCount += SnowEffectMan::GetInstance().Find(m_Effects[static_cast<size_t>(Group)].back()) != nullptr ? 1 : 0;
                ++EffectCount;
            }

            break;

        case Kind::Sound:
            capgras::NotBuilt(0x140428A10, "the sounds in the scenes of a map");
            break;

        default:
            capgras::NotBuilt(0x14041F6E0, "the lamps in the scenes of a map");
            break;
        }
    }

    if (EffectCount != 0)
    {
        capgras::Log("scene %d: %d of its %d effects have started", Scene, StartedCount, EffectCount);
    }
}

/** @brief The head of a file of places, and what is in it. 0x14040F0C0, 0x14040F010 and 0x14040EF70 (read). */
struct PlacesHeader
{
    static constexpr uint32_t kMagic = 0x01465043; // "CPF" and a 1

    uint32_t m_Magic;
    uint32_t m_ActorCount;
    uint32_t m_EffectCount;
    uint32_t m_ActorsOffset;
    uint32_t m_EffectsOffset;
};

struct ActorPlace
{
    char m_Name[32];
    float m_Matrix[4][4]; // left, up, ahead, and where
    int32_t m_Number;
};

struct EffectPlace
{
    uint32_t m_Number;
    float m_Matrix[4][4];
    int32_t m_Unknown44;
};

static_assert(sizeof(PlacesHeader) == 20 && sizeof(ActorPlace) == 100 && sizeof(EffectPlace) == 72);

static tp::K_MATH::CMatrix ToMatrix(const float (&Source)[4][4]) noexcept
{
    tp::K_MATH::CMatrix Result;

    for (int32_t Column = 0; Column < static_cast<int32_t>(std::size(Source)); ++Column)
    {
        Result.SetColumn(Column, { Source[Column][0], Source[Column][1], Source[Column][2] });
    }

    return Result;
}

/** @brief The records of one kind, or none if the file is shorter than it says. */
template <typename Record>
static std::span<const Record> GetRecords(std::span<const uint8_t> File, uint32_t PlacesHeader::*pCount, uint32_t PlacesHeader::*pOffset)
{
    if (File.size() < sizeof(PlacesHeader))
    {
        return {};
    }

    const auto& Header = *reinterpret_cast<const PlacesHeader*>(File.data());
    const uint64_t End = Header.*pOffset + static_cast<uint64_t>(Header.*pCount) * sizeof(Record);

    if (Header.m_Magic != PlacesHeader::kMagic || End > File.size())
    {
        return {};
    }

    return { reinterpret_cast<const Record*>(File.data() + Header.*pOffset), Header.*pCount };
}

static std::span<const ActorPlace> GetActors(std::span<const uint8_t> File)
{
    return GetRecords<ActorPlace>(File, &PlacesHeader::m_ActorCount, &PlacesHeader::m_ActorsOffset);
}

static std::string GetName(const ActorPlace& Source) { return { Source.m_Name, strnlen(Source.m_Name, sizeof(Source.m_Name)) }; }

std::span<const uint8_t> ScriptScenes::GetPlaces(const PlacesFile& File)
{
    return GetFirstFile(File.m_Pack);
}

void ScriptScenes::LoadPlaces(int32_t File)
{
    static constexpr size_t kLongestName = 256;

    if (std::any_of(m_Places.begin(), m_Places.end(), [File](const PlacesFile& Asked) { return Asked.m_Number == File; }))
    {
        return;
    }

    // Retail has them all in memory; here only those that are asked for.
    char Name[kLongestName];
    snprintf(Name, sizeof(Name), "old_resource/pos/%s_pos%03d_scrl", CGameTask::GetInstance().GetNamedMap(), File);
    std::transform(std::begin(Name), std::end(Name), Name, [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });
    m_Places.push_back({ File, AssetManager::GetInstance().Load(AssetManager::Owner::Script, Name) });
}

bool ScriptScenes::IsLoading(void)
{
    ScriptActors& Actors = ScriptActors::GetInstance();
    bool IsWaiting = (m_File && m_File->IsLoading()) || (m_SharedCameras && m_SharedCameras->IsLoading());

    for (PlacesFile& File : m_Places)
    {
        if (File.m_Pack && File.m_Pack->IsLoading())
        {
            IsWaiting = true;
        }
        else if (!File.m_bIsRead)
        {
            File.m_bIsRead = true;

            for (const ActorPlace& Next : GetActors(GetPlaces(File)))
            {
                Actors.LoadModel(GetName(Next));
            }
        }
    }

    for (; m_AskedLevelPlaces < m_LevelPlaces.size(); ++m_AskedLevelPlaces)
    {
        Actors.LoadModel(m_LevelPlaces[m_AskedLevelPlaces].m_Name);
    }

    return IsWaiting;
}

void ScriptScenes::PutByName(std::string_view Name, int32_t Number, int32_t Group, const tp::K_MATH::CMatrix& Place)
{
    static constexpr int32_t kNumberOfPlaces = 1001; // by which scripts know all of them together: 0x1404259C0 (read)

    if (FindActorKind(Name) == nullptr)
    {
        PutActor({ Kind::Actor, std::string(Name), 0 }, Group, Place);
        return;
    }

    const CActor* const pActor = ScriptActors::GetInstance().Put(ScriptActors::Kind::Enemy, Number, kNumberOfPlaces, Place);

    if (pActor != nullptr)
    {
        m_Groups[static_cast<size_t>(Group)].push_back({ 0, pActor->GetHandle() });
    }
}

void ScriptScenes::SetPlaces(int32_t File, int32_t Group, Kind Only)
{
    const auto Found =
        std::find_if(m_Places.begin(), m_Places.end(), [File](const PlacesFile& Asked) { return Asked.m_Number == File; });

    if (Found == m_Places.end() || Group < 0 || Group >= kGroupCount)
    {
        return;
    }

    const std::span<const uint8_t> Bytes = GetPlaces(*Found);
    const std::span<const ActorPlace> Actors = GetActors(Bytes);
    const std::span<const EffectPlace> Effects =
        GetRecords<EffectPlace>(Bytes, &PlacesHeader::m_EffectCount, &PlacesHeader::m_EffectsOffset);

    if (Only == Kind::None || Only == Kind::Actor)
    {
        for (const ActorPlace& Next : Actors)
        {
            PutByName(GetName(Next), Next.m_Number, Group, ToMatrix(Next.m_Matrix));
        }
    }

    if (Only == Kind::None || Only == Kind::Effect)
    {
        for (const EffectPlace& Next : Effects)
        {
            m_Effects[static_cast<size_t>(Group)].push_back(
                SnowEffectMan::GetInstance().CreateByNumber(Next.m_Number, ToMatrix(Next.m_Matrix)));
        }
    }

    capgras::Log("places %d: %zu things and %zu effects", File, Actors.size(), Effects.size());
}

void ScriptScenes::AddLevelPlace(int32_t Scene, bool IsThing, const char* pName, int32_t Number, const tp::K_MATH::CMatrix& Place)
{
    if (Scene < 0)
    {
        capgras::NotBuilt(0x14041C7C0, "what stands in a level by itself, without a script that puts it up");
        return;
    }

    m_LevelPlaces.push_back({ Scene, IsThing, pName, Number, Place });
}

void ScriptScenes::SetLevelPlaces(int32_t Scene)
{
    if (Scene < 0 || Scene >= kGroupCount)
    {
        return;
    }

    for (const LevelPlace& Next : m_LevelPlaces)
    {
        if (Next.m_Scene != Scene)
        {
            continue;
        }

        if (Next.m_bIsThing)
        {
            PutActor({ Kind::Actor, Next.m_Name, Next.m_Number }, Scene, Next.m_Place);
        }
        else
        {
            PutByName(Next.m_Name, Next.m_Number, Scene, Next.m_Place);
        }
    }
}

/** @brief All models of the list in the program that have the classes 171 and 172 (measured): what can be pushed. */
static bool IsPushedBox(std::string_view Model) noexcept
{
    static constexpr std::string_view kModels[] = {
        "box001_mermaid",    "box002_mermaid",     "box010",          "box010-seasidetown", "box011-seasidetown", "box020",
        "box020-deserttemple", "box020-mountrobot", "box020-stonetemple", "box020_bookshelf", "box020_mermaid",   "box020-desertfield",
    };

    return std::find(std::begin(kModels), std::end(kModels), Model) != std::end(kModels);
}

void ScriptScenes::PutActor(const NodeName& Name, int32_t Group, const tp::K_MATH::CMatrix& Place)
{
    std::string Model = Name.m_Text;
    std::transform(Model.begin(), Model.end(), Model.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    // 0x140147910 (read): a list in the program knows the class of every model, and every door by this word.
    const bool IsDoor = Model.find("door") != std::string::npos;
    const bool IsBox = IsPushedBox(Model);
    const ActorMan::ClassNumber Class = IsDoor  ? ActorMan::ClassNumber::Door
                                        : IsBox ? ActorMan::ClassNumber::Box
                                                : ActorMan::ClassNumber::Event;
    CActorModelBase* const pActor = ScriptActors::GetInstance().Make(Name.m_Text, Class, Place);

    if (pActor == nullptr)
    {
        return;
    }

    if (IsDoor)
    {
        auto& Door = static_cast<CActorDoor&>(*pActor);
        Door.SetNumber(Name.m_Number);
        Door.Prepare(Model);
    }
    else if (IsBox)
    {
        static_cast<CActorBox&>(*pActor).Prepare(Model);
    }

    m_Groups[static_cast<size_t>(Group)].push_back({ Name.m_Number, pActor->GetHandle() });
}

void ScriptScenes::RemoveGroup(int32_t Group, Kind Only)
{
    if (Group < 0 || Group >= kGroupCount)
    {
        return;
    }

    std::vector<Item>& Actors = m_Groups[static_cast<size_t>(Group)];
    std::vector<tp::effect_lib::CEffectHandle>& Effects = m_Effects[static_cast<size_t>(Group)];

    if (Only == Kind::None || Only == Kind::Actor)
    {
        for (const Item& Old : Actors)
        {
            if (CActor* const pActor = CActor::Find(Old.m_Actor))
            {
                ActorMan::GetInstance().Remove(*pActor);
            }
        }

        Actors.clear();
    }

    if (Only == Kind::None || Only == Kind::Effect)
    {
        for (const tp::effect_lib::CEffectHandle Effect : Effects)
        {
            SnowEffectMan::GetInstance().Stop(Effect, false);
        }

        Effects.clear();
    }

    if (Only != Kind::Actor && Only != Kind::Effect)
    {
        capgras::NotBuilt(0x14041C4F0, "taking away the sounds and lamps of a scene");
    }
}

void ScriptScenes::SetId(int32_t Group, int32_t Id) const
{
    if (Group < 0 || Group >= kGroupCount)
    {
        return;
    }

    for (const Item& Next : m_Groups[static_cast<size_t>(Group)])
    {
        if (const CActor* const pActor = CActor::Find(Next.m_Actor))
        {
            ScriptActors::GetInstance().SetId(*pActor, Id);
        }
    }
}

CActor* ScriptScenes::Find(int32_t Number) const noexcept
{
    for (const std::vector<Item>& Group : m_Groups)
    {
        const auto Found = std::find_if(Group.begin(), Group.end(), [Number](const Item& Some) { return Some.m_Number == Number; });

        if (Found != Group.end())
        {
            return CActor::Find(Found->m_Actor);
        }
    }

    return nullptr;
}

int32_t ScriptScenes::FindNumber(const CActor& Whom) const noexcept
{
    for (const std::vector<Item>& Group : m_Groups)
    {
        const auto Found = std::find_if(Group.begin(), Group.end(), [&Whom](const Item& Some) { return Some.m_Actor == Whom.GetHandle(); });

        if (Found != Group.end())
        {
            return Found->m_Number;
        }
    }

    return 0;
}

void ScriptScenes::Clear(void) noexcept
{
    m_Places.clear();
    m_LevelPlaces.clear();
    m_AskedLevelPlaces = 0;

    for (std::vector<Item>& Group : m_Groups)
    {
        Group.clear();
    }

    for (std::vector<tp::effect_lib::CEffectHandle>& Group : m_Effects)
    {
        Group.clear();
    }
}

void ScriptScenes::Finalize(void) noexcept
{
    Clear();
    m_File.Reset();
    m_SharedCameras.Reset();
}
