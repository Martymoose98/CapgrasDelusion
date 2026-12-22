#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/math/KMath.h"
#include "libtp/res/ResourcePack.h"

namespace snow
{

/** @brief The wind in one or more areas of a stage. */
struct WindAreaRecord
{
    static constexpr uint32_t kDigitCount = 2;

    uint8_t m_Unknown0[16];
    int32_t m_NumberCount;
    tp::fnd::RelPtr<uint8_t> m_Numbers; // two bytes each: ones, then tens
    float m_AngleY;                     // degrees; the wind blows along z, turned about x first and then about y
    float m_AngleX;                     //
    float m_Strength;                   //
};

static_assert(sizeof(WindAreaRecord) == 36);

/** @brief The payload of <STAGE>_wind.bxon in param/common/wind_param, 161 stages. Name and id are retail's (0x1406DDBD0). */
struct WindEnvironmentSettings
{
    static constexpr uint32_t kTypeId = 0x61D9A959;

    int32_t m_Count;
    tp::fnd::RelPtr<WindAreaRecord> m_Areas;

    /** @brief The records; empty if one of them leaves the file. */
    std::span<const WindAreaRecord> Get(std::span<const uint8_t> File) const noexcept;
};

static_assert(sizeof(WindEnvironmentSettings) == 8);

/**
 * @brief Which wind blows in the area that is set, and the way from that of one area to that of another. Class name and singleton from RTTI
 * (0x140394C50, vtable 0x140B82B70). The areas' numbers are the wind's own: only scripts and films change them, not the player's place.
 */
class WindAreaSettingMan
{
public:
    static constexpr uint32_t kNumberCount = 64;
    static constexpr uint32_t kEventNumberCount = 64; // behind them: those of a scene

    static WindAreaSettingMan& GetInstance(void);

    /** @brief Asks for the files of all stages; they stay for good. */
    void LoadFiles(void);
    bool IsLoading(void) const { return m_Files && m_Files->IsLoading(); }
    void Finalize(void) noexcept;

    /** @brief The winds of a map, and at once that of its first area. 0x140711460 with 0x1406609A0 (read). False without a file. */
    bool SetStageOfMap(const char* MapName);

    /** @brief The winds of a scene, behind those of the map. 0x1406609A0 with its last argument (read). False without a file. */
    bool AddEventStage(const char* EventName);

    /** @brief 0x1406609A0 (read). Areas without a record have no wind. */
    void SetStage(std::span<const WindAreaRecord> Areas) noexcept;

    /** @brief Goes to the wind of an area, at once or within some seconds. 0x1406613D0 (read). False for a number there is not. */
    bool ChangeTo(uint32_t Number, float Seconds) noexcept;
    uint32_t GetNumber(void) const noexcept { return static_cast<uint32_t>(m_Number); }

    /** @brief 0x1406608E0 (read). */
    void Update(float Seconds) noexcept;

    /** @brief Where it blows to. 0x14036A6BD and 0x140361700 (read). */
    tp::K_MATH::CVector GetDirection(void) const noexcept;
    float GetStrength(void) const noexcept { return m_Now.m_Strength; }

private:
    static constexpr int32_t kNoNumber = -1;

    std::span<const WindAreaRecord> FindAreas(const char* StageName) const;
    void SetWinds(uint32_t First, uint32_t Count, std::span<const WindAreaRecord> Areas) noexcept;

    struct Wind
    {
        tp::K_MATH::CVector m_Angles; // radians, for z always 0
        float m_Strength = 0.0f;
    };

    Wind m_Now;                             // +0x10
    Wind m_From;                            // +0x30
    Wind m_To;                              // +0x50
    std::array<Wind, kNumberCount + kEventNumberCount> m_Winds; // +0x70
    uint32_t m_NumberCount = 0;             // how many of them there are
    float m_Seconds = 0.0f;                 // +0x78
    float m_Passed = 0.0f;                  // +0x7C
    int32_t m_Number = kNoNumber;           // +0x80

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
};

} // namespace snow
