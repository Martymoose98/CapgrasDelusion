#include "game/AppDecalManager.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "game/FootStepPrinter.h"
#include "game/GameRandom.h"
#include "libtp/fnd/Hash.h"
#include "libtp/gx/ResTexture.h"
#include "libtp/xon/ResXon.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kFramesPerSecond = 60.0f;

AppDecalManager& AppDecalManager::GetInstance(void)
{
    static AppDecalManager s_Instance;

    return s_Instance;
}

void AppDecalManager::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, "effect/decal/dcl_all");
    }
}

template <typename T>
const T* AppDecalManager::GetTable(const char* FileName) const
{
    const auto* const pFile =
        m_Files && m_Files->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(FileName))) : nullptr;

    return pFile != nullptr ? pFile->GetPayload<T>() : nullptr;
}

/** @brief The PACKs with the pictures, as soon as the table that names them is there. */
void AppDecalManager::LoadPictures(void)
{
    const auto* const pSystem = m_bHasPictures ? nullptr : GetTable<DecalSystemParam>("decal_system_param.bxon");

    if (pSystem == nullptr)
    {
        return;
    }

    for (size_t Index = 0; Index < m_Pictures.size(); ++Index)
    {
        const DecalSystemParam::Material& Material = pSystem->m_Materials[Index];
        const char* const pPack = Material.m_Pack.Get();

        if (pPack != nullptr && *pPack != '\0')
        {
            m_Pictures[Index] = { AssetManager::GetInstance().Load(AssetManager::Owner::Always, pPack), &Material };
        }
    }

    m_bHasPictures = true;
}

bool AppDecalManager::SetPictures(tp::gx::SceneDecal& Node, uint16_t Material) const
{
    if (Material >= m_Pictures.size() || !m_Pictures[Material].m_Pack || !m_Pictures[Material].m_Pack->IsReady())
    {
        return false;
    }

    const Pictures& From = m_Pictures[Material];
    const char* const pName = From.m_pMaterial->m_Name.Get();

    const auto Find = [&From, pName](const char* Ending)
    {
        const std::string Name = std::string(pName != nullptr ? pName : "") + Ending;
        const auto* const pFile = dynamic_cast<const tp::gx::ResTexture*>(From.m_Pack->Find(tp::fnd::HashTextPtr(Name.c_str())));

        return pFile != nullptr ? pFile->GetTextureView() : tp::rhi::RefPtr<tp::rhi::TextureView>();
    };

    Node.m_BaseColor = Find(".bc.rtex");
    Node.m_Normal = Find(".n.rtex");
    Node.m_Orm = Find(".orm.rtex");
    Node.m_Emissive = Find(".e.rtex");

    return Node.m_BaseColor && Node.m_Normal && Node.m_Orm;
}

const AppDecalManager::Decal* AppDecalManager::Find(Id Decal) const noexcept
{
    const auto Found = std::ranges::find(m_Decals, Decal, &Decal::m_Id);

    return Decal != 0 && Found != m_Decals.end() ? &*Found : nullptr;
}

AppDecalManager::Id AppDecalManager::Create(int32_t Kind, const CMatrix& Place, float Delay, uint32_t Options, float Size)
{
    static constexpr float kPerCent = 0.01f;

    LoadPictures();

    const auto* const pTable = GetTable<DecalGenerateParamTable>("decal_generate_param.bxon");
    const auto* const pSystem = GetTable<DecalSystemParam>("decal_system_param.bxon");

    if (pTable == nullptr || pSystem == nullptr || Kind < 0 || static_cast<uint32_t>(Kind) >= pTable->m_Count)
    {
        return 0;
    }

    const DecalGenerateParam& Param = pTable->m_Params.Get()[Kind];
    Decal New;

    if (Param.m_List >= DecalSystemParam::kLists || !SetPictures(New.m_Node, Param.m_Material))
    {
        return 0;
    }

    // One chance for the size, and one for each angle, in this order. Part of 0x14006CDB0.
    const float Spread = GameRandom::GetFloat(-Param.m_SizeSpread, Param.m_SizeSpread) * kPerCent + 1.0f;
    CVector Angles;
    Angles.m_X = Param.m_Angles[0] + GameRandom::GetFloat(-Param.m_AngleSpread[0], Param.m_AngleSpread[0]);
    Angles.m_Y = Param.m_Angles[1] + GameRandom::GetFloat(-Param.m_AngleSpread[1], Param.m_AngleSpread[1]);
    Angles.m_Z = Param.m_Angles[2] + GameRandom::GetFloat(-Param.m_AngleSpread[2], Param.m_AngleSpread[2]);

    const CMatrix Turn = tp::K_MATH::MakeTransform({}, tp::K_MATH::MakeRotation(Angles), 1.0f);

    New.m_Id = ++m_LastId;
    New.m_List = Param.m_List;
    New.m_pParam = &Param;
    New.m_Size = CVector{ Param.m_Width * Spread, Param.m_Height, Param.m_Length * Spread } * Size;
    New.m_Delay = Delay;
    New.m_SecondsLeft = static_cast<float>(Param.m_LifeFrames) / kFramesPerSecond;

    tp::gx::SceneDecal& Node = New.m_Node;
    Node.m_Place = tp::K_MATH::RemoveScale(Place) * Turn;
    Node.m_Size = New.m_Size;

    for (size_t Channel = 0; Channel < std::size(Node.m_Color); ++Channel)
    {
        Node.m_Color[Channel] = std::clamp(Param.m_Color[Channel], 0.0f, 1.0f);
        Node.m_Light[Channel] = std::clamp(Param.m_Light[Channel], 0.0f, 1.0f);
    }

    Node.m_LightFactor = Param.m_LightFactor;
    Node.m_Opacity = Param.m_Opacity;
    Node.m_bFadesByAngle = true;
    Node.m_AngleStart = Param.m_AngleStart;
    Node.m_AngleEnd = Param.m_AngleEnd;
    Node.m_bFadesByHeight = true;
    Node.m_HeightStart = Param.m_HeightStart;
    Node.m_HeightEnd = Param.m_HeightEnd;
    Node.m_bDissolves = Param.m_AppearDissolve > 0.0f || Param.m_VanishDissolve > 0.0f;
    Node.m_Thickness = Param.m_Thickness;
    Node.m_CylinderRate = Param.m_CylinderRate;

    // The oldest of a list that is full gives way. In 0x14006C6A0.
    const int32_t Limit = pSystem->m_Lists[Param.m_List].m_Limit;
    const auto IsInList = [&Param](const Decal& Next) { return !Next.m_bVanishes && Next.m_List == Param.m_List; };

    if (Limit > 0 && std::ranges::count_if(m_Decals, IsInList) + 1 > Limit)
    {
        Vanish(*std::ranges::find_if(m_Decals, IsInList));
    }

    UpdateLiving(New, 0.0f);
    m_Decals.push_back(New);

    if ((Options & Option_LeavesFeet) == 0)
    {
        snow::FootStepPrinter::GetInstance().OnDecal(New.m_Id, Kind, Node.m_Place.GetColumn(tp::K_MATH::kTranslationColumn),
                                                     New.m_SecondsLeft, Delay, (Options & Option_Small) != 0);
    }

    return New.m_Id;
}

void AppDecalManager::Vanish(Decal& Which) noexcept
{
    Which.m_bVanishes = true;
    Which.m_FadeLeft = static_cast<float>(Which.m_pParam->m_FadeFrames) / kFramesPerSecond;
    Which.m_Time = 0.0f;
}

/** @brief The part of a time that has passed, bent by a power; without one all of it. */
static float Bend(float Passed, float Power) noexcept { return Power > 0.0f ? std::pow(Passed, Power) : 1.0f; }

void AppDecalManager::UpdateLiving(Decal& Which, float Seconds)
{
    const DecalGenerateParam& Param = *Which.m_pParam;

    if (Which.m_Delay > 0.0f)
    {
        Which.m_Delay -= Seconds;

        if (Which.m_Delay > 0.0f)
        {
            return;
        }
    }

    float Whole = 1.0f;
    float Grown = 1.0f;

    if (Param.m_AppearSeconds > 0.0f)
    {
        Which.m_Time += Seconds;

        if (Which.m_Time < Param.m_AppearSeconds)
        {
            const float Passed = std::clamp(Which.m_Time / Param.m_AppearSeconds, 0.0f, 1.0f);
            Whole = Bend(Passed, Param.m_AppearDissolve);
            Grown = Bend(Passed, Param.m_AppearGrow);
        }

        Which.m_Node.m_Dissolved = Param.m_AppearDissolve > 0.0f ? 1.0f - Whole : Which.m_Node.m_Dissolved;

        if (Param.m_AppearGrow > 0.0f)
        {
            Which.m_Node.m_Size = { Which.m_Size.m_X * Grown, Which.m_Size.m_Y, Which.m_Size.m_Z * Grown };
        }
    }

    if (Which.m_SecondsLeft > 0.0f)
    {
        Which.m_SecondsLeft -= Seconds;

        if (Which.m_SecondsLeft <= 0.0f)
        {
            Vanish(Which);
        }
    }
}

void AppDecalManager::UpdateVanishing(Decal& Which, float Seconds)
{
    const DecalGenerateParam& Param = *Which.m_pParam;

    if (Param.m_VanishSeconds <= 0.0f)
    {
        const float FadeSeconds = static_cast<float>(Param.m_FadeFrames) / kFramesPerSecond;
        Which.m_FadeLeft -= Seconds;
        Which.m_bIsOver = Which.m_FadeLeft < 0.0f;
        Which.m_Node.m_Opacity = Which.m_bIsOver ? 0.0f : Param.m_Opacity * Which.m_FadeLeft / FadeSeconds;

        return;
    }

    float Dissolved = 1.0f;
    float Shrunk = 1.0f;
    Which.m_Time += Seconds;

    if (Which.m_Time < Param.m_VanishSeconds)
    {
        const float Passed = std::clamp(Which.m_Time / Param.m_VanishSeconds, 0.0f, 1.0f);
        Dissolved = Bend(Passed, Param.m_VanishDissolve);
        Shrunk = Bend(Passed, Param.m_VanishShrink);
    }
    else
    {
        Which.m_bIsOver = true;
    }

    Which.m_Node.m_Dissolved = Param.m_VanishDissolve > 0.0f ? Dissolved : Which.m_Node.m_Dissolved;

    if (Param.m_VanishShrink > 0.0f)
    {
        Which.m_Node.m_Size = { Which.m_Size.m_X * (1.0f - Shrunk), Which.m_Size.m_Y, Which.m_Size.m_Z * (1.0f - Shrunk) };
    }
}

void AppDecalManager::Update(float Seconds)
{
    LoadPictures();

    for (Decal& Next : m_Decals)
    {
        if (Next.m_bVanishes)
        {
            UpdateVanishing(Next, Seconds);
        }
        else
        {
            UpdateLiving(Next, Seconds);
        }
    }

    std::erase_if(m_Decals, [](const Decal& Next) { return Next.m_bIsOver; });
}

void AppDecalManager::Clear(void) noexcept
{
    m_Decals.clear();
    m_Shown.clear();
}

std::span<const tp::gx::SceneDecal> AppDecalManager::GetDecals(void)
{
    m_Shown.clear();

    for (const Decal& Next : m_Decals)
    {
        if (Next.m_Delay <= 0.0f)
        {
            m_Shown.push_back(Next.m_Node);
        }
    }

    return m_Shown;
}

void AppDecalManager::Finalize(void) noexcept
{
    Clear();
    m_Pictures = {};
    m_Files.Reset();
    m_bHasPictures = false;
}
