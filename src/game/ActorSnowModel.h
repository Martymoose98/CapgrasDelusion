#pragma once

#include <optional>
#include <string>

#include "game/CActorModelBase.h"

namespace snow
{

/**
 * @brief A model that somebody else leads, and that plays its motions by their names: the book and what comes out of it. Class name from
 * RTTI (vtable 0x140B09EC0, 303 functions).
 */
class ActorSnowModel : public CActorModelBase
{
public:
    using CActorModelBase::CActorModelBase;

    /** @brief A motion of its own, by the end of its name. False if it has none. 0x14062F380 and 0x14062E670 (read). */
    bool PlayMotion(const char* Name, bool Loops, bool OnlyIfOther, float BlendFrames, float StartFrame);

    /** @brief And one for after its end. 0x14062F470 (read). */
    void QueueMotion(const char* Name, float BlendFrames, float BlendCurve);

    /** @brief How fast the motion goes. 0x14062F550 (read). */
    void SetMotionSpeed(float Speed) noexcept;

    /** @brief 0x14062EC30 and 0x14062EC90 (read). */
    bool HasMotionEnded(void) const noexcept;
    bool IsMotionAt(float Frame) const noexcept; // 0x14062EBA0, its end counts, too
    bool IsMotionLooping(void) const noexcept;

    /** @brief 0x14062EB40 (read). */
    float GetMotionFrame(void) const noexcept;

protected:
    static constexpr float kFramesPerSecond = 60.0f;

    void PlayQueuedMotion(void); // 0x14062F070 (read)

private:
    /** @brief +0x14FE8 to +0x15038. */
    struct QueuedMotion
    {
        std::string m_Name;
        float m_BlendFrames;
        float m_BlendCurve;
    };

    std::optional<QueuedMotion> m_NextMotion;
};

} // namespace snow
