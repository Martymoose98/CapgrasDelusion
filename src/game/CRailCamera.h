#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "game/CCamera.h"
#include "game/LerpParameter.h"
#include "game/PathFile.h"

/** @brief A row of <map>_rail.ctfl: a way of the map on which a camera goes along with the player. 0x1403410B0 (read), the names are ours. */
struct RailParam
{
    static constexpr uint32_t kVersion = 102; // as the rows of the cameras have: 0x140340120 does not look

    /** @brief A way of one of the map's files with ways. */
    struct WayNumber
    {
        int32_t m_File; // below 0: none
        int32_t m_Way;
    };

    WayNumber m_Rail;     // of it the camera takes the first and the last key; the others say how far along the player is
    float m_HalfWidth;    // +0x08, of the band about the rail in which that counts
    WayNumber m_Eye;      // +0x0C, instead of the rail: where it is, how it is turned and how much it sees
    int32_t m_LooksAhead; // +0x14, with m_Eye: as the way is turned, also if there is m_Target
    float m_Height;       // +0x18, metres over the player's middle, or the target, that it looks at
    WayNumber m_Target;   // +0x1C, what it looks at instead of the player
    float m_More[2];      // +0x24, metres farther along the rail, at its beginning and at its end
    float m_Yaw;          // +0x2C, degrees; from -360 on it keeps them, whoever it looks at
    float m_Pitch;        // +0x30
    float m_MostBeside;   // +0x34, so far beside the rail it goes with the player
    float m_Beside;       // +0x38, and so far they may be off before it does
};

static_assert(sizeof(RailParam) == 60);
static_assert(offsetof(RailParam, m_Target) == 0x1C && offsetof(RailParam, m_Beside) == 0x38);

/**
 * @brief A camera that goes on a rail beside the player. Class name from RTTI (vtable 0x140B7D180). There are two of them (0x1432E6210 and
 * 0x1432E68A0), so that the picture can go from one rail to the next.
 */
class CRailCamera final : public CCamera
{
public:
    static constexpr size_t kCount = 2;

    static CRailCamera& Get(size_t Index);

    /** @brief The rail that it is on, and its row. False without one. 0x1403410B0 (read). */
    bool SetRail(int32_t Number, const RailParam& Param);
    int32_t GetRail(void) const noexcept { return m_Number; }

    /** @brief The way of a camera out of the level's third file instead, by how far along the player is. 0x140341CD0 (read). */
    void SetCameraWay(std::optional<uint32_t> Camera) noexcept { m_CameraWay = Camera; }

    /** @brief So long it follows only little by little. _SetRailCameraTargetLockSec, 0x140700FD0 (read). */
    void SetSlowSeconds(float Seconds) noexcept { m_SlowSeconds = Seconds; }

    /** @brief At the end of a map: the ways do not outlive it. */
    void Clear(void) noexcept;

    /** @brief 13 and 14: 0x14033B360 and 0x14033B3F0 (read). */
    void OnActivate(void) override;
    void OnDeactivate(void) override;

    /** @brief 0x14033B410 (read). */
    void Calculate(bool IsActive, float Seconds) override;

    tp::K_MATH::CVector GetTarget(void) const noexcept override { return m_Target; }
    float GetDistance(void) const noexcept override { return m_Distance; }

private:
    using Vector = tp::K_MATH::CVector;

    static constexpr int32_t kNoRail = -1;
    static constexpr float kUsualView = 0.87266463f; // radians, 50 degrees
    static constexpr float kUsualDistance = 10.0f;   // to what it looks at, if that is nothing

    /** @brief How far along it is, from 0 to 1. */
    struct Along
    {
        float m_Share = 0.0f;
        Vector m_Eye;    // on the straight line from the first key to the last
        Vector m_Beside; // how far the player is beside the rail, for the two that go with them
    };

    /** @brief The player's middle, little by little. The first half of 0x14033B410 (read). */
    void Follow(const Vector& Player, float Seconds) noexcept;
    Along FindAlong(void) const;
    bool LookAsCameraWay(const Along& Now);
    void LookAsWay(const Along& Now, Vector Target);
    void LookFromRail(const Along& Now, Vector Target) noexcept;
    void SetView(const tp::K_MATH::CMatrix& Matrix, float Distance) noexcept;

    int32_t m_Number = kNoRail;            // +0x4E0
    RailParam m_Param = {};
    Vector m_Begin;                        // +0x4F0
    Vector m_End;                          // +0x500
    float m_Views[2] = { kUsualView, kUsualView }; // +0x51C
    const PathFile::Way* m_pRail = nullptr;   // +0x530, only with three keys or more
    const PathFile::Way* m_pEye = nullptr;    // +0x540
    const PathFile::Way* m_pTarget = nullptr; // +0x548
    std::optional<uint32_t> m_CameraWay;      // +0x558 and +0x55C

    bool m_bIsNew = true;                                                  // +0x560
    lerp_parameter<Vector> m_Player = { Vector{}, 0.1f, 0.0f, 1e-4f };     // +0x570
    float m_SlowSeconds = -1.0f;                                           // +0x680
    float m_SlowTime = 0.0f;                                               // +0x684
    Vector m_Target;                                                       // +0x3A0
    float m_Distance = kUsualDistance;                                     // +0x3E0
};
