#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

#include "game/ActorMotion.h"

namespace snow
{

/**
 * @brief The motions of a character that acts, by name, with times in frames of a sixtieth of a second. Class name from RTTI (vtable
 * 0x140C8A190, 40 functions); it is at +0x163C0 of the actor. Retail has three channels: the whole body, one that is not used here, and the
 * upper body, for whoever strikes while running. Built so far: the first.
 */
class MotionWork
{
public:
    /** @brief The part of the body: retail's numbers. */
    enum Layer : int32_t
    {
        Layer_WholeBody = 0,
        Layer_UpperBody = 2,
    };

    explicit MotionWork(ActorMotion& Motion) noexcept : m_Motion(Motion) {}

    MotionWork(const MotionWork&) = delete;
    MotionWork& operator=(const MotionWork&) = delete;

    /**
     * @brief Takes down the names of the model's motions without what stands before the first "_", so that the actions of one character
     * fit all of them: "NIER020_run_lp" is found as "NIER013_run_lp". 0x140676030 (read).
     */
    void CollectNames(void);

    /** @brief A motion's number for the name in an action, or MotionPackages::kNoMotion. 34: 0x140674ED0 (read). */
    int32_t Find(const char* Name) const;

    /**
     * @brief 5: 0x140675880 and 0x140675500 (read), for the whole body.
     * @param BlendFrames until the motion before is gone.
     * @param Curve how that goes: 1 evenly, less at first quickly. 19: 0x140675C60 (read), which 0x140677870 calls before and after.
     */
    bool Play(const char* Name, float BlendFrames, float Curve, float StartFrame);

    /** @brief 9: 0x140674D80 (read). 0 without a motion. */
    float GetFrame(void) const noexcept;

    /** @brief 11: 0x140674DF0 (read). */
    int32_t GetFrameCount(void) const noexcept;

    /** @brief 20: 0x140675220 (read). A character without a motion is at the end of it, too. */
    bool HasEnded(void) const noexcept;

    /** @brief 22: 0x140675280 (read). Whether the motion still fades in. */
    bool IsBlending(void) const noexcept;

    /** @brief How fast the motion goes that plays, and the next ones. Part of slot 334 of the actor, 0x14066DAE0 (read). */
    void SetSpeed(float Speed) noexcept;

    /** @brief A second factor of the same, which no action changes: for scripts. */
    void SetLastingSpeed(float Speed) noexcept;

    /** @brief 337 of the actor: 0x140667C80. Whether the motion that plays begins again at its end, whatever its file says. */
    void SetLoop(bool Loops) noexcept;

private:
    ActorMotion& m_Motion;                         // +0x10
    std::unordered_map<uint32_t, int32_t> m_Names; // +0xB8, by the hash of the name's end in small letters
    float m_Speed = 1.0f;                          // +0x18
    float m_LastingSpeed = 1.0f;
};

} // namespace snow
