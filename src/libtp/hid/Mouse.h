#pragma once

#include <cstdint>

#include <Windows.h>

namespace tp::hid
{

/** @brief The mouse's buttons, in DirectInput's order (0x1407C4280, read). */
enum MouseButtons : uint8_t
{
    MOUSE_LEFT = 1 << 0,
    MOUSE_RIGHT = 1 << 1,
    MOUSE_MIDDLE = 1 << 2,
    MOUSE_BUTTON_4 = 1 << 3,
    MOUSE_BUTTON_5 = 1 << 4,
};

/** @brief What the mouse reports. The fields are those of retail's 24 bytes, the names ours. */
struct MouseRawState
{
    int32_t m_X = 0; // in the window's client area, in pixels
    int32_t m_Y = 0;
    int32_t m_MovedX = 0;
    int32_t m_MovedY = 0;
    int32_t m_Wheel = 0; // the sum of all turns
    uint8_t m_Held = 0;
    bool m_bIsValid = false;
};

/** @brief The mouse as one frame sees it. Class name from RTTI (its nested RawDevice). */
class Mouse
{
public:
    /** @brief The system's mouse. Class name from RTTI (vtable 0x140CE05D8). */
    class RawDevice
    {
    public:
        virtual ~RawDevice(void) = default;

        /** @brief Reads it; once a frame. */
        virtual void Update(void) = 0;
        virtual const MouseRawState& GetState(void) const = 0;
    };

    /** @brief 0x1407C39A0 (read). */
    void Update(const MouseRawState& State);

    const MouseRawState& GetState(void) const noexcept { return m_State; }
    int32_t GetWheelTurn(void) const noexcept { return m_WheelTurn; }
    uint8_t GetPressed(void) const noexcept { return m_Pressed; }
    uint8_t GetHeld(void) const noexcept { return m_State.m_Held; }
    uint8_t GetReleased(void) const noexcept { return m_Released; }

private:
    MouseRawState m_State;
    int32_t m_WheelTurn = 0;
    uint8_t m_Pressed = 0;
    uint8_t m_Released = 0;
};

/** @brief The Windows mouse, read through DirectInput like retail's. 0x1407C43C0 (read). Null when DirectInput has none. */
Mouse::RawDevice* InitializeMouse(HWND hWindow);

} // namespace tp::hid
