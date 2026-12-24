#include "game/FlagPoints.h"

#include <algorithm>
#include <cstring>
#include <numbers>

#include "capgras/Log.h"
#include "game/ActionTargets.h"
#include "game/AssetManager.h"
#include "game/SnowEffectMan.h"
#include "libtp/res/CtfTable.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr const char* kPackName = "snow/struct2bin/point_table";
static constexpr const char* kFileName = "point_table.ctf";
static constexpr char kTableKind = 'g';
static constexpr uint32_t kTableVersion = 102;
static constexpr size_t kMostPoints = 255;

static constexpr int32_t kFirstTargetId = 29999; // 0x1403B8640: and the number of the point
static constexpr uint32_t kGlowEffect = 504;
static constexpr int kForwardColumn = 2;
static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr float kHalfCircleDegrees = 180.0f;

FlagPoints& FlagPoints::GetInstance(void)
{
    static FlagPoints s_Instance;

    return s_Instance;
}

void FlagPoints::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kPackName);
    }
}

void FlagPoints::SetPoints(std::span<const FlagPoint> Points)
{
    m_Places.clear();

    for (const FlagPoint& Point : Points.first(std::min(Points.size(), kMostPoints)))
    {
        m_Places.push_back({ Point });
    }
}

void FlagPoints::TakeFiles(void)
{
    if (!m_Places.empty() || !m_Files || !m_Files->IsReady())
    {
        return;
    }

    if (const tp::res::Resource* const pFile = m_Files->Find(tp::fnd::HashTextPtr(kFileName)))
    {
        SetPoints(tp::res::GetCtfRecords<FlagPoint>(pFile->GetHeader(), kTableKind, kTableVersion));
    }

    if (m_Places.empty())
    {
        capgras::Log("the table of the mail boxes cannot be used");
    }
}

/** @brief a_center_village_01, b_center_village_01 and a_center_village_21 are one place: only the first letter and the tens differ. */
static bool IsSamePlace(std::string Map, std::string Other)
{
    static constexpr size_t kShortest = 3;

    if (Map.size() != Other.size() || Map.size() < kShortest)
    {
        return false;
    }

    Map[0] = Other[0];
    Map[Map.size() - 2] = Other[Other.size() - 2];

    return _stricmp(Map.c_str(), Other.c_str()) == 0;
}

void FlagPoints::BeginMap(const std::string& MapName)
{
    TakeFiles();
    EndMap();

    for (Place& Candidate : m_Places)
    {
        const std::string Map(Candidate.m_Point.m_Map, strnlen(Candidate.m_Point.m_Map, sizeof(Candidate.m_Point.m_Map)));
        Candidate.m_bIsHere = _stricmp(Map.c_str(), MapName.c_str()) == 0;
        Candidate.m_bIsNear = IsSamePlace(Map, MapName);
    }
}

void FlagPoints::EndMap(void) noexcept
{
    for (Place& Old : m_Places)
    {
        Hide(Old);
        Old.m_bIsActive = false;
        Old.m_bIsHere = false;
        Old.m_bIsNear = false;
    }

    m_RestSeconds = 0.0f;
}

void FlagPoints::SetActive(int32_t Number, bool IsActive)
{
    for (Place& Changed : m_Places)
    {
        if (Changed.m_Point.m_Number != Number)
        {
            continue;
        }

        Changed.m_bIsActive = IsActive;

        if (Changed.m_bIsActive && Changed.m_bIsHere)
        {
            Show(Changed);
        }
        else
        {
            Hide(Changed);
        }
    }
}

std::vector<const FlagPoint*> FlagPoints::FindOthers(int32_t Number) const
{
    const FlagPoint* const pHere = Find(Number);
    std::vector<const FlagPoint*> Others;

    for (const Place& Other : m_Places)
    {
        if (pHere != nullptr && Other.m_bIsActive && Other.m_Point.m_Kind == pHere->m_Kind && Other.m_Point.m_Number != Number)
        {
            Others.push_back(&Other.m_Point);
        }
    }

    return Others;
}

static CVector GetVector(const float (&Place)[4]) noexcept
{
    return { Place[0], Place[1], Place[2] };
}

/** @brief The mail boxes' part of 0x1403B8640 (read). */
void FlagPoints::Show(Place& Shown)
{
    static constexpr int32_t kSaveSymbol = 12;
    static constexpr float kShowDistance = 10.0f;
    static constexpr float kReach = 1.2f;
    static constexpr float kReachUp = 3.0f;
    static constexpr float kLeastPlayerFacing = 0.4f;
    static constexpr float kMarkerHeight = 0.3f;
    static constexpr float kBeforeBox = 0.3f;

    const FlagPoint& Point = Shown.m_Point;

    if (Point.m_Kind != FlagPoint::kSavePoint)
    {
        capgras::NotBuilt(0x1403B8640, "the places from which the player travels");
        return;
    }

    Hide(Shown);
    const float Angle = Point.m_AngleDegrees * kPi / kHalfCircleDegrees;

    CMatrix Glow = tp::K_MATH::MakeRotationY(Angle);
    Glow.SetColumn(tp::K_MATH::kTranslationColumn, GetVector(Point.m_Place));
    Shown.m_Glow = SnowEffectMan::GetInstance().CreateByNumber(kGlowEffect, Glow);

    ActionTarget Target;
    Target.m_Id = kFirstTargetId + Point.m_Number;
    Target.m_Place = tp::K_MATH::MakeRotationY(Angle + kPi);
    Target.m_Place.SetColumn(tp::K_MATH::kTranslationColumn,
                             GetVector(Point.m_Place) + Target.m_Place.GetColumn(kForwardColumn) * kBeforeBox);
    Target.m_ShowDistance = kShowDistance;
    Target.m_Reach = kReach;
    Target.m_ReachUp = kReachUp;
    Target.m_LeastPlayerFacing = kLeastPlayerFacing;
    Target.m_MarkerHeight = kMarkerHeight;
    Target.m_Symbol = kSaveSymbol;
    Target.m_bStaysAfterUse = true;
    ActionTargets::GetInstance().Add(Target);
}

void FlagPoints::Hide(Place& Hidden)
{
    SnowEffectMan::GetInstance().Stop(Hidden.m_Glow, false);
    Hidden.m_Glow = {};
    ActionTargets::GetInstance().Remove(kFirstTargetId + Hidden.m_Point.m_Number);
}

const FlagPoint* FlagPoints::Find(int32_t Number) const noexcept
{
    const auto Found =
        std::find_if(m_Places.begin(), m_Places.end(), [Number](const Place& Candidate) { return Candidate.m_Point.m_Number == Number; });

    return Found != m_Places.end() ? &Found->m_Point : nullptr;
}

std::optional<CMatrix> FlagPoints::FindPlayerPlace(int32_t Number) const noexcept
{
    static constexpr int32_t kThousand = 1000;
    const FlagPoint* const pPoint = Number / kThousand == kSavePointThousand ? Find(Number) : nullptr;

    if (pPoint == nullptr)
    {
        return std::nullopt;
    }

    CMatrix Found = tp::K_MATH::MakeRotationY(pPoint->m_AngleDegrees * kPi / kHalfCircleDegrees);
    Found.SetColumn(tp::K_MATH::kTranslationColumn, GetVector(pPoint->m_PlayerPlace));

    return Found;
}

std::string FlagPoints::GetName(int32_t Number, const CTextDataMan& Texts, const std::string& PlayerName) const
{
    static constexpr std::string_view kNameTag = "<NAME>";

    const FlagPoint* const pPoint = Find(Number);
    std::string Name = pPoint != nullptr ? Texts.Get(pPoint->m_NameText) : std::string();
    const size_t Tag = Name.find(kNameTag);

    if (Tag != std::string::npos)
    {
        Name.replace(Tag, kNameTag.size(), PlayerName);
    }

    return Name;
}

bool FlagPoints::HasPlaceHere(uint32_t Kind) const noexcept
{
    return std::ranges::any_of(m_Places, [Kind](const Place& One) { return One.m_bIsNear && One.m_Point.m_Kind == Kind; });
}

std::optional<int32_t> FlagPoints::FindUsable(void) const noexcept
{
    const ActionTarget* const pTarget = m_RestSeconds <= 0.0f ? ActionTargets::GetInstance().GetCurrent() : nullptr;
    const FlagPoint* const pPoint = pTarget != nullptr ? Find(pTarget->m_Id - kFirstTargetId) : nullptr;

    return pPoint != nullptr && pPoint->m_Kind == FlagPoint::kSavePoint ? std::optional(pPoint->m_Number) : std::nullopt;
}

void FlagPoints::Rest(void) noexcept
{
    static constexpr float kSeconds = 1.2f;

    m_RestSeconds = kSeconds;
}

void FlagPoints::Update(float DeltaSeconds) noexcept
{
    m_RestSeconds = std::max(m_RestSeconds - DeltaSeconds, 0.0f);
}

void FlagPoints::Finalize(void) noexcept
{
    EndMap();
    m_Places.clear();
    m_Files.Reset();
}
