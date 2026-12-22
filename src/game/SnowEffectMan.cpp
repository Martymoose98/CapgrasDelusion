#include "game/SnowEffectMan.h"

#include <algorithm>
#include <cctype>
#include <string>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/StageEnvironmentManager.h"
#include "libtp/xon/ResXon.h"

/** @brief The payload of efd_info.bxon: a name for each row, or none. The type name and id are the file's. */
struct tpEffectResourceInfo
{
    static constexpr uint32_t kTypeId = 0x780DDB39;

    uint32_t m_Count;
    tp::fnd::RelPtr<tp::fnd::RelPtr<char>> m_Names;
};

static_assert(sizeof(tpEffectResourceInfo) == 8);

static constexpr const char* kInfoName = "efd_info.bxon";

SnowEffectMan& SnowEffectMan::GetInstance(void)
{
    static SnowEffectMan s_Instance;

    return s_Instance;
}

void SnowEffectMan::Load(const char* Level)
{
    std::string Name = Level;
    std::ranges::transform(Name, Name.begin(), [](unsigned char Letter) { return static_cast<char>(std::toupper(Letter)); });

    m_pFile = nullptr;
    m_FileName = Name + ".efd";
    m_Pack = tp::fwk::ResourceManager::GetInstance().Load(("effect/" + Name).c_str());
}

void SnowEffectMan::AddLevelEffect(const LevelEffect& Record)
{
    const bool bInGroup = Record.m_Group >= 0 && static_cast<uint32_t>(Record.m_Group) < kGroupCount;
    std::vector<Item>& Items = m_Items[bInGroup ? static_cast<uint32_t>(Record.m_Group) : kUngrouped];

    if (Items.size() < kMaxItems)
    {
        Items.push_back({ &Record });
    }
}

bool SnowEffectMan::OpenFile(void)
{
    if (m_pFile != nullptr || !m_Pack || !m_Pack->IsReady())
    {
        return m_pFile != nullptr;
    }

    m_pFile = dynamic_cast<const tp::eft::ResEfd*>(m_Pack->Find(tp::fnd::HashTextPtr(m_FileName.c_str())));

    if (m_pFile != nullptr)
    {
        m_Textures.Add(*m_pFile, *m_Pack);
    }

    return m_pFile != nullptr;
}

int32_t SnowEffectMan::FindEffect(uint32_t Row) const
{
    const auto* const File = dynamic_cast<const tp::xon::ResXon*>(m_Pack->Find(tp::fnd::HashTextPtr(kInfoName)));
    const tpEffectResourceInfo* const Info = File != nullptr ? File->GetPayload<tpEffectResourceInfo>() : nullptr;

    if (Info == nullptr || Row >= Info->m_Count)
    {
        return -1;
    }

    const capgras::ByteRange Bytes(File->GetHeader().data(), File->GetHeader().size());

    if (!Bytes.ContainsArray(Info->m_Names.Get(), Info->m_Count))
    {
        return -1;
    }

    const char* const Name = Info->m_Names.Get()[Row].Get();

    return Name != nullptr && Bytes.ContainsText(Name) ? m_pFile->FindEffectIndex(Name) : -1;
}

void SnowEffectMan::Start(std::vector<Item>& Items)
{
    if (!OpenFile())
    {
        return;
    }

    for (Item& Current : Items)
    {
        if (Current.m_bIsStarted)
        {
            continue;
        }

        // Retail says nothing about those that the PACK does not have, which are 901 in all levels.
        const LevelEffect& Record = *Current.m_pRecord;
        const tp::K_MATH::CMatrix Place = tp::K_MATH::MakeTransform(Record.m_Position, Record.m_Rotation, 1.0f);
        const tp::effect_lib::CEffectHandle Handle = m_Effects.Create(*m_pFile, FindEffect(Record.m_Number), Place);

        if (tp::effect_lib::CEffect* const Effect = m_Effects.Find(Handle))
        {
            Effect->SetScale({ Record.m_Scale, Record.m_Scale, Record.m_Scale, Record.m_Scale });
        }

        Current.m_Effect = Handle;
        Current.m_bIsStarted = true;
    }

    capgras::Log("the level: %zu effects are at work, after %zu more were to start", m_Effects.GetCount(), Items.size());
}

tp::effect_lib::CEffectHandle SnowEffectMan::Create(const char* EffectName, const tp::K_MATH::CMatrix& Place)
{
    return OpenFile() ? m_Effects.Create(*m_pFile, m_pFile->FindEffectIndex(EffectName), Place) : tp::effect_lib::CEffectHandle();
}

/** @brief "effect/model/efg/efg_flower010/msh_efg_flower010" for its end. */
const tp::res::ResourcePack* SnowEffectMan::FindMeshPack(const std::string& MeshName) const
{
    if (!m_Pack)
    {
        return nullptr;
    }

    for (const tp::res::ResourcePack::Depend& Needed : m_Pack->GetDepends())
    {
        const std::string Name = Needed.m_Name.GetText();

        if (Needed.m_Pack && Name.substr(Name.rfind('/') + 1) == MeshName)
        {
            return Needed.m_Pack.Get();
        }
    }

    return nullptr;
}

void SnowEffectMan::StartGroup(uint32_t Group)
{
    if (Group < kGroupCount)
    {
        Start(m_Items[Group]);
    }
}

void SnowEffectMan::StopGroup(uint32_t Group)
{
    if (Group >= kGroupCount)
    {
        return;
    }

    for (Item& Current : m_Items[Group])
    {
        if (tp::effect_lib::CEffect* const Effect = m_Effects.Find(Current.m_Effect))
        {
            Effect->Stop(false);
        }

        Current.m_bIsStarted = false;
    }
}

void SnowEffectMan::Draw(const tp::rs::SceneCamera& Camera, float Aspect)
{
    const StageSettings& Stage = StageEnvironmentManager::GetInstance().GetSettings();
    const float(&Color)[4] = Stage.m_ParticleColor;
    const tp::K_MATH::CMatrix Projection =
        tp::K_MATH::MakeProjection(Camera.m_VerticalFieldOfView, Aspect, Camera.m_Near, Camera.m_Far);

    m_DrawLists.Clear();
    m_DrawLists.m_FadeStart = Stage.m_ParticleFadeStart;
    m_DrawLists.m_FadeEnd = Stage.m_ParticleFadeEnd;
    m_Effects.SetCamera(Camera.m_View, Projection, Camera.m_Near);
    m_Effects.SetSceneColor({ Color[0], Color[1], Color[2], Color[3] });
    m_Effects.Draw(m_DrawLists);
}

void SnowEffectMan::AddLamps(tp::rs::SceneLights& Lights)
{
    m_Lamps.assign(Lights.m_Lamps.begin(), Lights.m_Lamps.end());

    for (const tp::effect_lib::EffectLight& Source : m_DrawLists.m_Lights)
    {
        tp::rs::GroupLight& Lamp = m_Lamps.emplace_back();
        Lamp.m_Position = { Source.m_Position.m_X, Source.m_Position.m_Y, Source.m_Position.m_Z };
        Lamp.m_Color[0] = Source.m_Color.m_X;
        Lamp.m_Color[1] = Source.m_Color.m_Y;
        Lamp.m_Color[2] = Source.m_Color.m_Z;
        Lamp.m_Range = Source.m_Range;
        Lamp.m_Intensity = Source.m_Intensity;
    }

    Lights.m_Lamps = m_Lamps;
}

void SnowEffectMan::Clear(void)
{
    m_DrawLists.Clear();
    m_Effects.Clear();

    if (m_pFile != nullptr)
    {
        m_Textures.Remove(*m_pFile);
    }

    for (std::vector<Item>& Items : m_Items)
    {
        Items.clear();
    }

    m_pFile = nullptr;
    m_Pack = {};
}
