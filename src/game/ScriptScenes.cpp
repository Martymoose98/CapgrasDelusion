#include "game/ScriptScenes.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/ActorMan.h"
#include "game/AssetManager.h"
#include "game/CActorDoor.h"
#include "game/CGameTask.h"
#include "game/ScriptActors.h"
#include "game/ScriptEffects.h"
#include "game/SnowEffectMan.h"
#include "libtp/effect_lib/EmtPlayer.h"
#include "libtp/res/ResFile.h"

using tp::effect_lib::CEmtPlayer;
using tp::effect_lib::EmtHeader;

static constexpr const char* kFile = "snow/scene/emt_all"; // 0x140BA62A8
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
    }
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

void ScriptScenes::PutActor(const NodeName& Name, int32_t Group, const tp::K_MATH::CMatrix& Place)
{
    std::string Model = Name.m_Text;
    std::transform(Model.begin(), Model.end(), Model.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    // 0x140147910 (read): a list in the program knows the class of every model, and every door by this word.
    const bool IsDoor = Model.find("door") != std::string::npos;
    CActorModelBase* const pActor =
        ScriptActors::GetInstance().Make(Name.m_Text, IsDoor ? ActorMan::ClassNumber::Door : ActorMan::ClassNumber::Event, Place);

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

void ScriptScenes::Clear(void) noexcept
{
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
}
