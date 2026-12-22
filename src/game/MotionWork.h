#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

#include "game/ActorMotion.h"

namespace snow
{

/**
 * @brief The motions of a character that acts, by name, with times in frames of a sixtieth of a second. Class name from RTTI (vtable
 * 0x140C8A190, 40 functions); it is at +0x163C0 of the actor. Retail has three channels: the whole body, a second motion for all of it,
 * and the upper body, for whoever strikes while running. The last one is not built.
 */
class MotionWork
{
public:
    /** @brief The part of the body: retail's numbers. */
    enum Layer : int32_t
    {
        Layer_WholeBody = 0,
        Layer_SecondTrack = 1, // for ways between two motions: GuardWalk
        Layer_UpperBody = 2,
    };

    static constexpr int32_t kTracks = 2; // that are built

    explicit MotionWork(ActorMotion& Motion) noexcept : m_Motion(Motion) {}

    MotionWork(const MotionWork&) = delete;
    MotionWork& operator=(const MotionWork&) = delete;

    /**
     * @brief Takes down the names of the model's motions without what stands before the first "_", so that the actions of one character
     * fit all of them: "NIER020_run_lp" is found as "NIER013_run_lp". 0x140676030 (read). What lies on the second track takes the place
     * of what is below, as far as it counts, and is no difference: 0x1406750D0 (read).
     */
    void CollectNames(void);

    /** @brief A motion's number for the name in an action, or MotionPackages::kNoMotion. 34: 0x140674ED0 (read). */
    int32_t Find(const char* Name) const;

    /**
     * @brief 5: 0x140675880 and 0x140675500 (read), for the whole body.
     * @param BlendFrames until the motion before is gone.
     * @param Curve how that goes: 1 evenly, less at first quickly. 19: 0x140675C60 (read), which 0x140677870 calls before and after.
     * A second motion fades out.
     */
    bool Play(const char* Name, float BlendFrames, float Curve, float StartFrame);

    /** @brief The second track counts, too, until somebody plays a motion for the whole body. */
    void BeginSecondTrack(void) noexcept { m_bHasSecondTrack = true; }
    void EndSecondTrack(void) noexcept;
    bool HasSecondTrack(void) const noexcept { return m_bHasSecondTrack; }

    /** @brief One of the two tracks on its own: a motion by its number, how much it counts, and what it plays. */
    void PlayOn(int32_t Track, int32_t Motion, float BlendFrames);
    void SetShareOf(int32_t Track, float Share, float Seconds) noexcept;
    float GetShareOf(int32_t Track) const noexcept;
    int32_t GetMotionOf(int32_t Track) const noexcept;
    float GetFrameOf(int32_t Track) const noexcept;
    void SetFrameOf(int32_t Track, float Frame) noexcept;

    /** @brief 9: 0x140674D80 (read). 0 without a motion. */
    float GetFrame(void) const noexcept { return GetFrameOf(Layer_WholeBody); }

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
    bool m_bHasSecondTrack = false;
};

} // namespace snow
