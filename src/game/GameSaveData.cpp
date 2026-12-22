#include "game/GameSaveData.h"

#include <algorithm>
#include <cstring>
#include <iterator>

#include <Windows.h>

GameSaveDate GameSaveDate::GetNow(void) noexcept
{
    SYSTEMTIME Now = {};
    GetLocalTime(&Now);

    return { static_cast<int16_t>(Now.wYear), static_cast<int8_t>(Now.wMonth),  static_cast<int8_t>(Now.wDay),
             static_cast<int8_t>(Now.wHour),  static_cast<int8_t>(Now.wMinute), static_cast<int8_t>(Now.wSecond),
             static_cast<int8_t>(Now.wDayOfWeek) };
}

void GameSaveData::Reset(void) noexcept
{
    static constexpr int32_t kDaySeconds = 24 * 60 * 60;
    static constexpr int32_t kHundred = 100; // of what was not read
    static constexpr int32_t kFirstMagicSlots[kMagicSlotCount] = { 0, 3, 1, 2 };
    static constexpr int32_t kKaineMagicSlots[kMagicSlotCount] = { 11, 12, 1, 2 };
    static constexpr size_t kGivenWeapons[] = { 0, 13 };
    static constexpr uint8_t kNoByte = 0xFF;

    memset(this, 0, sizeof(*this));

    m_Version = kVersion;
    m_Entrance = 1;
    strcpy_s(m_PlayerName, "NIER");
    std::fill(std::begin(m_Life), std::end(m_Life), kHundred);
    std::fill(std::begin(m_WeaponsOfKinds), std::end(m_WeaponsOfKinds), kNone);
    m_Unread9C = kNone;
    std::copy(std::begin(kFirstMagicSlots), std::end(kFirstMagicSlots), m_MagicSlots);

    std::fill(std::begin(m_Unread420), std::end(m_Unread420), kNone);
    std::fill(std::begin(m_WeaponLevels), std::end(m_WeaponLevels), static_cast<int8_t>(kNone));

    for (const size_t Weapon : kGivenWeapons)
    {
        m_WeaponLevels[Weapon] = 0;
    }

    std::fill(std::begin(m_Unread4F0), std::end(m_Unread4F0), kNone);
    m_NextStepItem = kNone;
    m_MediatedQuest = kNone;
    std::fill(std::begin(m_Unread718), std::end(m_Unread718), kNone);
    std::fill(std::begin(m_Unread748), std::end(m_Unread748), kNone);
    std::fill(std::begin(m_Unread800), std::end(m_Unread800), kNone);
    m_LoadingMessages = 1;
    m_FishingLevel = 1;
    std::fill(std::begin(m_Unread818), std::end(m_Unread818), static_cast<double>(kNone));

    for (Unread998& Entry : m_Unread998)
    {
        Entry.m_Kind = kNoByte;
    }

    m_UnreadBA8 = kNone;
    m_UnreadBAC[0] = 0xFF;
    m_UnreadBAC[1] = 0x1F;

    m_KaineLife = kHundred;
    m_KaineMagicPower = 50.0f;
    std::copy(std::begin(kKaineMagicSlots), std::end(kKaineMagicSlots), m_KaineMagicSlots);
    std::copy(std::begin(kKaineMagicSlots), std::end(kKaineMagicSlots), m_KaineMagicSlots2_maybe);

    for (const int32_t Magic : kKaineMagicSlots)
    {
        m_KaineMagic[Magic] = 1;
    }

    memset(&m_Date, kNoByte, offsetof(GameSaveDate, m_DayOfWeek));

    for (Unread1198& Entry : m_Unread1198)
    {
        Entry = { kDaySeconds, 0, kNone };
    }

    std::fill(std::begin(m_Unread1228), std::end(m_Unread1228), kNone);
}
