#pragma once

#include <array>
#include <cstdint>
#include <map>

#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

/** @brief How the pad shakes under a name. The names of the numbers are ours, by 0x140078390 and 0x140078720 (read). */
struct PadShakeParam
{
    uint32_t m_Hash;
    tp::fnd::RelPtr<char> m_Name;
    float m_LowStrength;  // of the heavy motor, 0 to 1,
    float m_HighStrength; // and of the light one
    float m_LowRise;      // seconds until it is there
    float m_LowFall;
    float m_HighRise;
    float m_HighFall;
    float m_Unread20[8];
    float m_Seconds; // as long as it stays
    float m_Spread;  // by chance so much more or less strength
    uint8_t m_bGoesOn;
    uint8_t m_Filler49[3];
    uint32_t m_Unread4C[2];
};

static_assert(sizeof(PadShakeParam) == 84 && offsetof(PadShakeParam, m_Seconds) == 0x40);

/** @brief pad_shake_param.bxon. Type name from the file. */
struct PadShakeParamPackage
{
    static constexpr uint32_t kTypeId = 0x9CF346B9;

    uint32_t m_Count;
    tp::fnd::RelPtr<PadShakeParam> m_Rows;
};

namespace snow
{

/**
 * @brief Lets the pad shake, by the name of a row: scripts, scenes, blows and actions ask for it. In retail in the InputManager (0x1400760B0,
 * at +0x1770) with PadShakeDataBase for the table (class name from RTTI).
 */
class PadShakes
{
public:
    static PadShakes& GetInstance(void);

    void LoadFiles(void);
    void Finalize(void) noexcept;

    /** @brief 0x1400760B0 with 0x140078390 (read). An empty name asks for nothing. */
    void Play(const char* pName);
    void Play(const PadShakeParam& What);

    /** @brief 0x1400761D0 (read). */
    void StopAll(void) noexcept;

    /** @brief The player's setting. 0x1411FE004 (read). */
    void SetEnabled(bool Value) noexcept { m_bIsEnabled = Value; }

    /** @brief One frame. @param IsAllowed a pad in the hand and no pause; without it the motors rest */
    void Update(float Seconds, bool IsAllowed);

    enum Motor : uint8_t
    {
        Motor_Low,
        Motor_High,
        Motor_Count,
    };

    /** @brief The strongest of all that go on. 0x140078720 (read). */
    float GetStrength(Motor Which) const noexcept;

private:
    static constexpr size_t kMostAtOnce = 4; // for each motor; another one takes the place of the one that has the least left

    struct Shake
    {
        float m_Strength = 0.0f;
        float m_Time = 0.0f;
        float m_RiseEnd = 0.0f;
        float m_FallBegin = 0.0f;
        float m_End = 0.0f;
        bool m_bGoesOn = false;
        bool m_bIsActive = false;

        float GetStrength(void) const noexcept;
    };

    void Add(Motor Which, float Strength, float Rise, float Seconds, float Fall, bool GoesOn) noexcept;
    void ReadTable(void);

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
    std::map<uint32_t, const PadShakeParam*> m_Rows; // of the file, which stays
    bool m_bIsEnabled = true;
    std::array<std::array<Shake, kMostAtOnce>, Motor_Count> m_Shakes;
};

} // namespace snow
