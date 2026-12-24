#pragma once

#include <array>
#include <cstdint>

namespace tp::hid
{

/**
 * @brief A pad's buttons. The bits are retail's (0x1407C0E80, 0x1407C1D80, read), the names those of an Xbox pad. The four face buttons
 * have a second bit each; what it is for has not been read.
 */
enum PadButtons : uint32_t
{
    PAD_LEFT = 1 << 0,
    PAD_RIGHT = 1 << 1,
    PAD_UP = 1 << 2,
    PAD_DOWN = 1 << 3,
    PAD_LEFT_STICK_X = 1 << 4, // the stick is out of its dead zone on this axis
    PAD_LEFT_STICK_Y = 1 << 5,
    PAD_RIGHT_STICK_X = 1 << 6,
    PAD_RIGHT_STICK_Y = 1 << 7,
    PAD_START = 1 << 8,
    PAD_BACK = 1 << 9,
    PAD_X = 1 << 10,
    PAD_B = 1 << 11,
    PAD_Y = 1 << 12,
    PAD_A = 1 << 13,
    PAD_LEFT_SHOULDER = 1 << 14,
    PAD_RIGHT_SHOULDER = 1 << 15,
    PAD_LEFT_TRIGGER = 1 << 16,
    PAD_RIGHT_TRIGGER = 1 << 17,
    PAD_LEFT_THUMB = 1 << 18,
    PAD_RIGHT_THUMB = 1 << 19,
    PAD_A_SECOND = 1 << 20,
    PAD_B_SECOND = 1 << 21,
    PAD_X_SECOND = 1 << 22,
    PAD_Y_SECOND = 1 << 23,

    /** @brief What counts as "any button" on the title (0x1404EEDE0): everything but the sticks. */
    PAD_ANY = 0xFFF0F,
};

static constexpr uint32_t kPadCount = 4;

/** @brief What a pad reports. Retail's has 56 bytes; the names are ours. */
struct PadRawState
{
    bool m_bIsConnected = false;
    uint32_t m_Buttons = 0;
    int32_t m_LeftStickX = 0; // -32768 to 32767, right is positive
    int32_t m_LeftStickY = 0; // up is positive
    int32_t m_RightStickX = 0;
    int32_t m_RightStickY = 0;
    int32_t m_LeftTrigger = 0; // 0 to 255
    int32_t m_RightTrigger = 0;
};

/** @brief One pad as one frame sees it. Class name from RTTI (its nested RawDevice). */
class Pad
{
public:
    /** @brief The system's pads. Class name from RTTI (vtable 0x140CDFE38). */
    class RawDevice
    {
    public:
        virtual ~RawDevice(void) = default;

        /** @brief Reads all pads; once a frame. */
        virtual void Update(float DeltaSeconds) = 0;
        virtual const PadRawState& GetState(uint32_t Index) const = 0;

        /** @brief How strongly the two motors of a pad run, 0 to 1. In 0x140078720 with 0x1407C3160 (read at its callers). */
        virtual void SetMotors(uint32_t /*Index*/, float /*Low*/, float /*High*/) {}
    };

    /** @brief 0x1407C1B90 with 0x1407C1D80 (read), without the player's own order of the buttons (0x1407C1570). */
    void Update(const PadRawState& State);

    bool IsConnected(void) const noexcept { return m_State.m_bIsConnected; }
    const PadRawState& GetState(void) const noexcept { return m_State; }
    uint32_t GetPressed(void) const noexcept { return m_Pressed; }
    uint32_t GetHeld(void) const noexcept { return m_Held; }
    uint32_t GetReleased(void) const noexcept { return m_Released; }

    /** @brief -1 to 1, right is positive. 0x1407C17E0 (read). */
    float GetLeftStickX(void) const noexcept;

    /** @brief -1 to 1, up is positive. 0x1407C1880 (read). */
    float GetLeftStickY(void) const noexcept;

    /** @brief The same of the right stick. 0x1407C1920 and 0x1407C19C0 (inferred from the left one). */
    float GetRightStickX(void) const noexcept;
    float GetRightStickY(void) const noexcept;

private:
    PadRawState m_State;
    uint32_t m_Pressed = 0;
    uint32_t m_Held = 0;
    uint32_t m_Released = 0;
};

/** @brief The Windows pads. Retail also takes pads that only DirectInput knows (0x1407C0C80); ours only XInput's. */
Pad::RawDevice& GetPadDevice(void);

} // namespace tp::hid
