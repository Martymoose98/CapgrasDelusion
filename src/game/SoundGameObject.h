#pragma once

#include <cstdint>

#include "libtp/math/KMath.h"
#include "wwise/AkTypes.h"

namespace tp::sound
{

/**
 * @brief Something in the world that sounds come from: known to the engine from its making to its end. Class name from RTTI (vtable
 * 0x140B90F60: 0x1407CA3A0, 0x1407CB020 and 0x1407CA070). Without sound it does nothing.
 */
class GameObject
{
public:
    explicit GameObject(const char* Name);
    ~GameObject(void);

    GameObject(const GameObject&) = delete;
    GameObject& operator=(const GameObject&) = delete;

    /** @brief 0x1407CB020 (read). */
    void SetPosition(const K_MATH::CVector& Position, const K_MATH::CVector& Front = { 0.0f, 0.0f, 1.0f },
                     const K_MATH::CVector& Up = { 0.0f, 1.0f, 0.0f });

    /** @brief How loud all of its sounds are, 0 to 1: the engine's value "Volume". 0x1407CB2B0 (read). */
    void SetVolume(float Volume, float Seconds);

    /** @brief A value that only its sounds follow, "yoroi" for example: what somebody wears. 0x1407CB0F0 (read). */
    void SetValue(const char* Name, float Value, float Seconds);

    /**
     * @brief The number of what has begun; 0 for nothing. 0x1407CA070 (read).
     * @param KeepsPosition whether TaskSound::GetSourcePosition shall know it
     */
    AkPlayingId PostEvent(uint32_t EventId, bool KeepsPosition = false);

    AkGameObjectId GetId(void) const noexcept { return m_Id; }

private:
    AkGameObjectId m_Id; // +0x08; kAkInvalidGameObject without sound
};

} // namespace tp::sound
