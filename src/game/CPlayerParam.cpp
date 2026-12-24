#include "game/CPlayerParam.h"

#include <algorithm>

#include "game/GameDifficult.h"
#include "game/GameProgress.h"

CPlayerParam::CPlayerParam(int32_t Who, GameSaveData& Save) noexcept : m_Who(Who), m_Save(Save)
{
    SetLevel(GetLevel(), false, false);
}

CPlayerParam& CPlayerParam::Get(int32_t Who) noexcept
{
    static CPlayerParam s_All[] = { { 0, GameProgress::GetInstance().GetData() },
                                    { 1, GameProgress::GetInstance().GetData() },
                                    { 2, GameProgress::GetInstance().GetData() } };

    return s_All[Who];
}

CPlayerParam::Record CPlayerParam::GetRecord(void) const noexcept
{
    if (m_Who == 0 && m_Save.m_bIsKaineStory == 1)
    {
        return { m_Save.m_KaineLife, m_Save.m_KaineMagicPower, m_Save.m_KaineLevel, m_Save.m_KaineExperience };
    }

    return { m_Save.m_Life[m_Who], m_Save.m_MagicPower[m_Who], m_Save.m_Level[m_Who], m_Save.m_Experience[m_Who] };
}

void CPlayerParam::SetLevelCap(int32_t Level) noexcept { s_LevelCap = std::min(Level, kLastLevel); }

int32_t CPlayerParam::GetAttackOfLevel(void) const noexcept
{
    const bool IsCapped = s_LevelCap >= 0 && s_LevelCap < GetLevel();
    const snow::StatusSpecLevel* const pLevel = IsCapped ? FindLevel(s_LevelCap) : nullptr;

    return pLevel != nullptr ? pLevel->m_Attack : m_Attack;
}

int32_t CPlayerParam::TakePart(int32_t Value, int32_t snow::WeaponStrength::*Percentage, bool IsCapped) const noexcept
{
    static constexpr float kPerCent = 0.0099999998f;     // 0x140D4F030
    static constexpr float kRoundUp = 0.00000011920929f; // 0x140AC7310, so that 100 percent of a whole number are not one less

    if (m_pWeapon == nullptr || m_pWeapon->m_Number < 0 || static_cast<size_t>(m_pWeapon->m_Number) >= GameSaveData::kWeaponCount)
    {
        return Value;
    }

    const snow::WeaponStrength* const pStrength = m_pWeapon->GetStrength(IsCapped ? 0 : m_Save.m_WeaponLevels[m_pWeapon->m_Number]);

    if (pStrength == nullptr)
    {
        return Value;
    }

    return static_cast<int32_t>((static_cast<float>(pStrength->*Percentage) * kPerCent + kRoundUp) * static_cast<float>(Value));
}

float CPlayerParam::GetMagic(void) const noexcept
{
    return GetRecord().m_Magic;
}

int32_t CPlayerParam::GetLevel(void) const
{
    return GetRecord().m_Level;
}

int32_t CPlayerParam::GetLife(void) const
{
    return GetRecord().m_Life;
}

int32_t CPlayerParam::GetPower(void) const noexcept
{
    const snow::StatusSpecLevel* const pLevel = FindLevel(GetLevel());

    return pLevel != nullptr ? pLevel->m_Power : 0;
}

const snow::StatusSpecLevel* CPlayerParam::FindLevel(int32_t Level) const noexcept
{
    const snow::StatusSpecLevel* const pLevels = m_pSpec != nullptr ? m_pSpec->m_Levels.Get() : nullptr;

    // Retail does not look at the count.
    return pLevels != nullptr && Level >= 0 && static_cast<uint32_t>(Level) < m_pSpec->m_Count ? &pLevels[Level] : nullptr;
}

void CPlayerParam::SetSpec(const snow::StatusSpec* pSpec) noexcept
{
    m_pSpec = pSpec;
    SetGuardSteps(0.0f, 0.0f);
    SetLevel(GetLevel(), false, true);
}

void CPlayerParam::SetLevel(int32_t Level, bool TakesItsExperience, bool FillUp) noexcept
{
    GetRecord().m_Level = std::clamp(Level, 0, kLastLevel);

    if (TakesItsExperience)
    {
        const snow::StatusSpecLevel* const pBefore = FindLevel(Level - 1);
        GetRecord().m_Experience = pBefore != nullptr ? pBefore->m_NextLevel : 0;
    }

    if (const snow::StatusSpecLevel* const pLevel = FindLevel(Level); pLevel != nullptr)
    {
        SetMaxLife(pLevel->m_Life);
        m_MaxMagic = pLevel->m_Magic;
        m_MaxGuard = pLevel->m_Guard;
        m_Guard = static_cast<float>(GetMaxGuard());
        m_Attack = pLevel->m_Attack;
        m_MagicAttack = pLevel->m_MagicAttack;
        m_GuardAttack = pLevel->m_GuardAttack;
        m_EnduranceAttack = pLevel->m_EnduranceAttack;
        m_Defence = pLevel->m_Defence;
        m_MagicDefence = pLevel->m_MagicDefence_maybe;
    }
    else
    {
        // Retail first asks an older table (0x1447C2638), which is empty before the script of 2010 fills it, and then takes these.
        static constexpr int32_t kLife = 200;
        static constexpr float kMagic = 1000.0f;
        static constexpr int32_t kGuard = 200;
        static constexpr int32_t kStrength = 10;

        SetMaxLife(kLife);
        m_MaxMagic = kMagic;
        m_Guard = static_cast<float>(kGuard);
        m_MaxGuard = kGuard;
        m_Attack = m_MagicAttack = m_GuardAttack = m_EnduranceAttack = kStrength;
        m_Defence = m_MagicDefence = kStrength;
    }

    if (FillUp)
    {
        SetLife(GetMaxLife());
        SetMagic(GetMaxMagic());
    }

    SetGuard(GetGuard());
}

int32_t CPlayerParam::GetMissingExperience(void) const noexcept
{
    const snow::StatusSpecLevel* const pLevel = GetLevel() < kLastLevel ? FindLevel(GetLevel()) : nullptr;

    return pLevel != nullptr ? std::max(pLevel->m_NextLevel - GetRecord().m_Experience, 0) : 0;
}

bool CPlayerParam::AddExperience(int32_t Amount, bool LevelsUp) noexcept
{
    if (GetLevel() >= kLastLevel)
    {
        return false;
    }

    GetRecord().m_Experience += Amount;

    return LevelsUp && LevelUp();
}

bool CPlayerParam::LevelUp(void) noexcept
{
    static constexpr int32_t kNever = 9999999;
    bool HasReachedOne = false;

    while (GetLevel() < kLastLevel)
    {
        const snow::StatusSpecLevel* const pLevel = FindLevel(GetLevel());

        if ((pLevel != nullptr ? pLevel->m_NextLevel : kNever) > GetRecord().m_Experience)
        {
            break;
        }

        SetLevel(GetLevel() + 1, false, true);
        HasReachedOne = true;
    }

    return HasReachedOne;
}

void CPlayerParam::SetGuardSteps(float From, float To) noexcept
{
    m_GuardStepFrom = From;
    m_GuardStepTo = To;
}

void CPlayerParam::SetMagic(float Value) noexcept
{
    GetRecord().m_Magic = std::min(std::max(Value, 0.0f), m_MaxMagic);
}

int32_t CPlayerParam::GetMagicAttack_maybe(void) const
{
    return m_Who == 0 ? TakePart(GetAttackOfLevel(), &snow::WeaponStrength::m_Magic, s_LevelCap >= 0) : GetAttackOfLevel();
}

int32_t CPlayerParam::GetAttack(void) const
{
    return m_Who == 0 ? TakePart(GetAttackOfLevel(), &snow::WeaponStrength::m_Attack, s_LevelCap >= 0) : GetAttackOfLevel();
}

int32_t CPlayerParam::GetGuardAttack(void) const
{
    return TakePart(m_GuardAttack, &snow::WeaponStrength::m_Guard);
}

int32_t CPlayerParam::GetEnduranceAttack(void) const
{
    return TakePart(m_EnduranceAttack, &snow::WeaponStrength::m_Endurance);
}

int32_t CPlayerParam::GetDefence(void) const
{
    return m_Defence;
}

int32_t CPlayerParam::GetMagicDefence_maybe(void) const
{
    return m_MagicDefence;
}

int32_t CPlayerParam::GetMaxGuard(void) const
{
    return m_MaxGuard;
}

void CPlayerParam::SetLife(int32_t Value)
{
    const int32_t Life = std::min(std::max(Value, 0), GetMaxLife());

    GetRecord().m_Life = Life;
    SetFlag(Flag_Alive, Life > 0);
}

void CPlayerParam::SetGuard(int32_t Value)
{
    m_Guard = static_cast<float>(std::min(std::max(Value, 0), GetMaxGuard()));
}

void CPlayerParam::SetMaxLife(int32_t Value)
{
    const float Rate = snow::GameDifficult::GetInstance().Get().m_PlayerLife;

    m_MaxLife = std::max(static_cast<int32_t>(Rate * static_cast<float>(Value)), 1);
    SetLife(GetLife());
}

float CPlayerParam::GetGuardStepFrom(void) const
{
    return static_cast<float>(GetMaxGuard()) * m_GuardStepFrom;
}

float CPlayerParam::GetGuardStepTo(void) const
{
    return static_cast<float>(GetMaxGuard()) * m_GuardStepTo;
}
