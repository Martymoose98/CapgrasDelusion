#include "game/SnowEffectMan.h"

#include <algorithm>
#include <cctype>
#include <string>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/FootStepPrinter.h"
#include "game/StageEnvironmentManager.h"
#include "game/StageWind.h"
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
    m_LevelName = Level;
    std::ranges::transform(m_LevelName, m_LevelName.begin(), [](unsigned char Letter) { return static_cast<char>(std::toupper(Letter)); });

    LoadPack(m_LevelName.c_str());
}

void SnowEffectMan::LoadPack(const char* Name)
{
    if (FindPack(Name) == nullptr)
    {
        m_Packs.push_back({ Name, tp::fwk::ResourceManager::GetInstance().Load((std::string("effect/") + Name).c_str()) });
    }
}

void SnowEffectMan::LoadCommon(void)
{
    static constexpr const char* kCommonName = "effect_com";

    m_Tables.Load();
    m_OtherNames.Load();
    LoadPack(kCommonName);
    std::ranges::find(m_Packs, kCommonName, &EffectPack::m_Name)->m_bIsCommon = true;
}

bool SnowEffectMan::IsLoading(void) const noexcept
{
    return m_Tables.IsLoading() || m_OtherNames.IsLoading() ||
           std::ranges::any_of(m_Packs, [](const EffectPack& Pack) { return Pack.m_Pack && Pack.m_Pack->IsLoading(); });
}

const SnowEffectMan::EffectPack* SnowEffectMan::FindPack(const std::string& Name) const noexcept
{
    const auto Found = std::ranges::find(m_Packs, Name, &EffectPack::m_Name);

    return Found != m_Packs.end() ? &*Found : nullptr;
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

void SnowEffectMan::ReadNames(EffectPack& Pack)
{
    const auto* const File = dynamic_cast<const tp::xon::ResXon*>(Pack.m_Pack->Find(tp::fnd::HashTextPtr(kInfoName)));
    const tpEffectResourceInfo* const Info = File != nullptr ? File->GetPayload<tpEffectResourceInfo>() : nullptr;

    if (Info == nullptr)
    {
        return;
    }

    const capgras::ByteRange Bytes(File->GetHeader().data(), File->GetHeader().size());

    if (!Bytes.ContainsArray(Info->m_Names.Get(), Info->m_Count))
    {
        return;
    }

    for (uint32_t Row = 0; Row < Info->m_Count; ++Row)
    {
        const char* const Name = Info->m_Names.Get()[Row].Get();
        Pack.m_Names.push_back(Name != nullptr && Bytes.ContainsText(Name) ? Name : nullptr);
    }
}

void SnowEffectMan::OpenPacks(void)
{
    for (EffectPack& Pack : m_Packs)
    {
        if (Pack.m_pFile == nullptr && Pack.m_Pack && Pack.m_Pack->IsReady())
        {
            Pack.m_pFile = dynamic_cast<const tp::eft::ResEfd*>(Pack.m_Pack->Find(tp::fnd::HashTextPtr((Pack.m_Name + ".efd").c_str())));

            if (Pack.m_pFile != nullptr)
            {
                m_Textures.Add(*Pack.m_pFile, *Pack.m_Pack);
                ReadNames(Pack);
            }
        }

        if (Pack.m_pFile == nullptr || Pack.m_bIsNumbered || !m_Tables.IsReady())
        {
            continue;
        }

        for (uint32_t Row = 0; Row < Pack.m_Names.size(); ++Row)
        {
            const int32_t Effect = FindEffect(Pack, Row);

            for (const uint32_t Number : Effect >= 0 ? m_Tables.Find(Pack.m_Names[Row]) : std::vector<uint32_t>())
            {
                m_Numbers[Number] = { Pack.m_pFile, Effect };
            }
        }

        Pack.m_bIsNumbered = true;
    }
}

int32_t SnowEffectMan::FindEffect(const EffectPack& Pack, uint32_t Row)
{
    const char* const Name = Row < Pack.m_Names.size() ? Pack.m_Names[Row] : nullptr;

    return Name != nullptr ? Pack.m_pFile->FindEffectIndex(Name) : -1;
}

void SnowEffectMan::Start(std::vector<Item>& Items)
{
    OpenPacks();
    const EffectPack* const Pack = FindPack(m_LevelName);

    if (Pack == nullptr || Pack->m_pFile == nullptr)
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
        const tp::effect_lib::CEffectHandle Handle = m_Effects.Create(*Pack->m_pFile, FindEffect(*Pack, Record.m_Number), Place);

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
    OpenPacks();
    const char* const pName = m_OtherNames.Find(EffectName);

    for (auto Pack = m_Packs.rbegin(); Pack != m_Packs.rend(); ++Pack)
    {
        const int32_t Effect = Pack->m_pFile != nullptr ? Pack->m_pFile->FindEffectIndex(pName) : -1;

        if (Effect >= 0)
        {
            return m_Effects.Create(*Pack->m_pFile, Effect, Place);
        }
    }

    return {};
}

tp::effect_lib::CEffectHandle SnowEffectMan::CreateByNumber(uint32_t Number, const tp::K_MATH::CMatrix& Place)
{
    OpenPacks();
    const auto Found = m_Numbers.find(Number);

    if (Found == m_Numbers.end())
    {
        return {};
    }

    snow::FootStepPrinter::GetInstance().OnEffect(Number, Place);

    const NumberedEffect& Effect = Found->second;
    const char* const pName = Effect.m_pFile->GetEffectName(Effect.m_Effect);

    return pName != nullptr && m_OtherNames.Find(pName) != pName ? Create(pName, Place)
                                                                 : m_Effects.Create(*Effect.m_pFile, Effect.m_Effect, Place);
}

void SnowEffectMan::Stop(tp::effect_lib::CEffectHandle Effect, bool bNow) noexcept
{
    if (tp::effect_lib::CEffect* const Found = m_Effects.Find(Effect))
    {
        Found->Stop(bNow);
    }
}

void SnowEffectMan::Update(float DeltaSeconds)
{
    OpenPacks();

    const tp::K_MATH::CVector& Wind = StageWind::GetInstance().GetWind();
    m_Effects.SetWind({ Wind.m_X, Wind.m_Y, Wind.m_Z, 0.0f });
    m_Effects.Update(DeltaSeconds);
}

/** @brief "effect/model/efg/efg_flower010/msh_efg_flower010" for its end. */
const tp::res::ResourcePack* SnowEffectMan::FindMeshPack(const tp::eft::ResEfd* pFile, const std::string& MeshName) const
{
    const auto Owner = std::ranges::find(m_Packs, pFile, &EffectPack::m_pFile);

    if (pFile == nullptr || Owner == m_Packs.end())
    {
        return nullptr;
    }

    for (const tp::res::ResourcePack::Depend& Needed : Owner->m_Pack->GetDepends())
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
    m_DrawLists.m_Lighting = MakeParticleLighting(Stage);
    m_Effects.SetCamera(Camera.m_View, Projection, Camera.m_Near);
    m_Effects.SetSceneColor({ Color[0], Color[1], Color[2], Color[3] });
    m_Effects.Draw(m_DrawLists);
}

void SnowEffectMan::AddLamps(tp::rs::SceneLights& Lights)
{
    static constexpr float kFalloff = 4.0f; // in 0x140837D56 (read)

    m_Lamps.assign(Lights.m_Lamps.begin(), Lights.m_Lamps.end());

    for (const tp::effect_lib::EffectLight& Source : m_DrawLists.m_Lights)
    {
        tp::rs::GroupLight& Lamp = m_Lamps.emplace_back();
        Lamp.m_Position = { Source.m_Position.m_X, Source.m_Position.m_Y, Source.m_Position.m_Z };
        Lamp.m_Color[0] = std::clamp(Source.m_Color.m_X, 0.0f, 1.0f);
        Lamp.m_Color[1] = std::clamp(Source.m_Color.m_Y, 0.0f, 1.0f);
        Lamp.m_Color[2] = std::clamp(Source.m_Color.m_Z, 0.0f, 1.0f);
        Lamp.m_Range = Source.m_Range;
        Lamp.m_Intensity = Source.m_Intensity;
        Lamp.m_Falloff = kFalloff;
        Lamp.m_bIsPhysical = Source.m_bIsPhysical;
        Lamp.m_bIgnoresExposure = !Source.m_bIsPhysical;
    }

    Lights.m_Lamps = m_Lamps;
}

void SnowEffectMan::Clear(void)
{
    m_DrawLists.Clear();
    m_Effects.Clear();

    for (std::vector<Item>& Items : m_Items)
    {
        Items.clear();
    }

    for (EffectPack& Pack : m_Packs)
    {
        if (!Pack.m_bIsCommon && Pack.m_pFile != nullptr)
        {
            m_Textures.Remove(*Pack.m_pFile);
        }

        Pack.m_bIsNumbered = false;
    }

    std::erase_if(m_Packs, [](const EffectPack& Pack) { return !Pack.m_bIsCommon; });
    m_LevelName.clear();
    m_Numbers.clear();
    m_OtherNames.SetInUse(false);
}

void SnowEffectMan::Finalize(void)
{
    Clear();

    for (const EffectPack& Pack : m_Packs)
    {
        if (Pack.m_pFile != nullptr)
        {
            m_Textures.Remove(*Pack.m_pFile);
        }
    }

    m_Packs.clear();
    m_Tables = {};
    m_OtherNames = {};
}
