#include "libtp/hid/Pad.h"

#include <algorithm>
#include <cstdlib>
#include <limits>

#include <Windows.h>
#include <Xinput.h>

#include "capgras/Log.h"

namespace tp::hid
{

// The constructor's values, 0x1407C13D0.
static constexpr int32_t kStickDeadZone = 7849;
static constexpr int32_t kTriggerThreshold = 30;

static constexpr int32_t kStickMaximum = std::numeric_limits<int16_t>::max();
static constexpr int32_t kStickMinimum = std::numeric_limits<int16_t>::min();

// Ours: asking XInput for a pad that is not there takes long, so it is not done in every frame. Retail waits for a device to arrive.
static constexpr float kSecondsBetweenSearches = 2.0f;

/** @brief A button of XInput and what it is for the engine. 0x1407C0E80 (read). */
struct ButtonPair
{
    uint32_t m_XInput;
    uint32_t m_Buttons;
};

static constexpr ButtonPair kButtonPairs[] = {
    { XINPUT_GAMEPAD_DPAD_UP, PAD_UP },
    { XINPUT_GAMEPAD_DPAD_DOWN, PAD_DOWN },
    { XINPUT_GAMEPAD_DPAD_LEFT, PAD_LEFT },
    { XINPUT_GAMEPAD_DPAD_RIGHT, PAD_RIGHT },
    { XINPUT_GAMEPAD_START, PAD_START },
    { XINPUT_GAMEPAD_BACK, PAD_BACK },
    { XINPUT_GAMEPAD_LEFT_THUMB, PAD_LEFT_THUMB },
    { XINPUT_GAMEPAD_RIGHT_THUMB, PAD_RIGHT_THUMB },
    { XINPUT_GAMEPAD_LEFT_SHOULDER, PAD_LEFT_SHOULDER },
    { XINPUT_GAMEPAD_RIGHT_SHOULDER, PAD_RIGHT_SHOULDER },
    { XINPUT_GAMEPAD_A, PAD_A | PAD_A_SECOND },
    { XINPUT_GAMEPAD_B, PAD_B | PAD_B_SECOND },
    { XINPUT_GAMEPAD_X, PAD_X | PAD_X_SECOND },
    { XINPUT_GAMEPAD_Y, PAD_Y | PAD_Y_SECOND },
};

static bool IsBeyond(int32_t Value, int32_t Threshold) noexcept
{
    return Value != 0 && std::abs(Value) >= Threshold;
}

void Pad::Update(const PadRawState& State)
{
    m_State = State.m_bIsConnected ? State : PadRawState();

    uint32_t Held = m_State.m_Buttons;
    Held |= IsBeyond(m_State.m_LeftTrigger, kTriggerThreshold) ? PAD_LEFT_TRIGGER : 0;
    Held |= IsBeyond(m_State.m_RightTrigger, kTriggerThreshold) ? PAD_RIGHT_TRIGGER : 0;
    Held |= IsBeyond(m_State.m_LeftStickX, kStickDeadZone) ? PAD_LEFT_STICK_X : 0;
    Held |= IsBeyond(m_State.m_LeftStickY, kStickDeadZone) ? PAD_LEFT_STICK_Y : 0;
    Held |= IsBeyond(m_State.m_RightStickX, kStickDeadZone) ? PAD_RIGHT_STICK_X : 0;
    Held |= IsBeyond(m_State.m_RightStickY, kStickDeadZone) ? PAD_RIGHT_STICK_Y : 0;

    m_Pressed = Held & ~m_Held;
    m_Released = m_Held & ~Held;
    m_Held = Held;
}

/** @brief An axis from -1 to 1. Its dead zone only counts while the other axis is inside its own. */
static float GetStickValue(int32_t Value, int32_t Other) noexcept
{
    const int32_t DeadZone = IsBeyond(Other, kStickDeadZone) ? 0 : kStickDeadZone;

    if (Value > DeadZone)
    {
        return std::min(static_cast<float>(Value - DeadZone) / static_cast<float>(kStickMaximum - DeadZone), 1.0f);
    }

    if (Value < -DeadZone)
    {
        return std::max(static_cast<float>(Value + DeadZone) / static_cast<float>(-kStickMinimum - DeadZone), -1.0f);
    }

    return 0.0f;
}

float Pad::GetLeftStickX(void) const noexcept
{
    return GetStickValue(m_State.m_LeftStickX, m_State.m_LeftStickY);
}

float Pad::GetLeftStickY(void) const noexcept
{
    return GetStickValue(m_State.m_LeftStickY, m_State.m_LeftStickX);
}

float Pad::GetRightStickX(void) const noexcept
{
    return GetStickValue(m_State.m_RightStickX, m_State.m_RightStickY);
}

float Pad::GetRightStickY(void) const noexcept
{
    return GetStickValue(m_State.m_RightStickY, m_State.m_RightStickX);
}

/** @brief Class name from RTTI (vtable 0x140CDFF20, in an unnamed namespace there). */
class PadRawDeviceWin32 final : public Pad::RawDevice
{
public:
    void Update(float DeltaSeconds) override
    {
        capgras::NotBuilt(0x1407C0C80, "pads that XInput does not know");

        m_SearchTime -= DeltaSeconds;
        const bool IsSearching = m_SearchTime <= 0.0f;

        if (IsSearching)
        {
            m_SearchTime = kSecondsBetweenSearches;
        }

        for (uint32_t Index = 0; Index < kPadCount; ++Index)
        {
            if (m_States[Index].m_bIsConnected || IsSearching)
            {
                m_States[Index] = Read(Index);
            }
        }
    }

    const PadRawState& GetState(uint32_t Index) const override { return m_States.at(Index); }

    void SetMotors(uint32_t Index, float Low, float High) override
    {
        static constexpr float kFull = 65535.0f;

        XINPUT_VIBRATION Wanted;
        Wanted.wLeftMotorSpeed = static_cast<WORD>(std::clamp(Low, 0.0f, 1.0f) * kFull);
        Wanted.wRightMotorSpeed = static_cast<WORD>(std::clamp(High, 0.0f, 1.0f) * kFull);
        XINPUT_VIBRATION& Now = m_Motors.at(Index);

        // Only when it changes, for each time it goes over the cable.
        if (m_States[Index].m_bIsConnected &&
            (Wanted.wLeftMotorSpeed != Now.wLeftMotorSpeed || Wanted.wRightMotorSpeed != Now.wRightMotorSpeed))
        {
            Now = Wanted;
            XInputSetState(Index, &Wanted);
        }
    }

private:
    /** @brief 0x1407C0E80 (read). */
    static PadRawState Read(uint32_t Index)
    {
        PadRawState State;
        XINPUT_STATE Report = {};

        if (XInputGetState(Index, &Report) != ERROR_SUCCESS)
        {
            return State;
        }

        State.m_bIsConnected = true;

        for (const ButtonPair& Pair : kButtonPairs)
        {
            State.m_Buttons |= (Report.Gamepad.wButtons & Pair.m_XInput) != 0 ? Pair.m_Buttons : 0;
        }

        State.m_LeftStickX = Report.Gamepad.sThumbLX;
        State.m_LeftStickY = Report.Gamepad.sThumbLY;
        State.m_RightStickX = Report.Gamepad.sThumbRX;
        State.m_RightStickY = Report.Gamepad.sThumbRY;
        State.m_LeftTrigger = Report.Gamepad.bLeftTrigger;
        State.m_RightTrigger = Report.Gamepad.bRightTrigger;

        return State;
    }

    std::array<PadRawState, kPadCount> m_States;
    std::array<XINPUT_VIBRATION, kPadCount> m_Motors = {};
    float m_SearchTime = 0.0f;
};

Pad::RawDevice& GetPadDevice(void)
{
    static PadRawDeviceWin32 s_Device;

    return s_Device;
}

} // namespace tp::hid
