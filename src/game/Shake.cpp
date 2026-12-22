#include "game/Shake.h"
#include "game/GameRandom.h"

#include <algorithm>
#include <cmath>
#include <numbers>


using tp::K_MATH::CVector;

static constexpr float kTurn = 2.0f * std::numbers::pi_v<float>;

void Shake::Start(const ShakeParam& Param, float Strength) noexcept
{
    const bool WentOn = IsActive();

    m_Amplitude = CVector{ Param.m_Amplitude[0], Param.m_Amplitude[1], Param.m_Amplitude[2] } * Strength;
    m_bIsEndless = Param.m_Seconds <= 0.0f;
    m_Seconds = m_bIsEndless ? 1.0f : Param.m_Seconds;
    m_SecondsLeft = m_Seconds;
    m_Speed = Param.m_Speed;
    m_Bend = Param.m_Bend;

    if (!WentOn)
    {
        m_Sign = (GameRandom::Get() & 1) != 0 ? -1.0f : 1.0f;
        m_Phases = {};
    }
}

void Shake::Stop(float Seconds) noexcept
{
    if (!IsActive())
    {
        return;
    }

    if (Seconds <= 0.0f)
    {
        Reset();

        return;
    }

    m_FadeSeconds = Seconds;
    m_FadeLeft = Seconds;
}

float Shake::GetFade(float Seconds) noexcept
{
    if (m_FadeLeft <= 0.0f)
    {
        return 1.0f;
    }

    m_FadeLeft = std::max(m_FadeLeft - Seconds, 0.0f);

    if (m_FadeLeft <= 0.0f)
    {
        Reset();

        return 0.0f;
    }

    return m_FadeLeft / m_FadeSeconds;
}

/** @brief So far on, the amplitude is there by this part. */
static float BendPart(float Part, float Bend) noexcept
{
    if (Part <= 0.0f || Part >= 1.0f || Bend == 1.0f)
    {
        return Part;
    }

    const float Over = Bend - 1.0f;
    const float Below = (1.0f - Part) * Over + 1.0f;

    // Ours: with a bend of 0 and next to nothing left retail divides 0 by 0 here, and for a frame the camera's matrix is no number.
    return Below > 0.0f ? (Bend / Below - 1.0f) / Over : 1.0f;
}

std::optional<Shake::Step> Shake::Update(float Seconds) noexcept
{
    static constexpr float kSlowest = 0.5f;
    static constexpr float kFastest = 2.0f;
    static constexpr float kPartOfEndless = 0.99f;

    // As in retail, one that is over keeps a fading that had begun, and the next fades with it.
    if (!IsActive())
    {
        return std::nullopt;
    }

    const float Fade = GetFade(Seconds);

    if (!IsActive())
    {
        return std::nullopt;
    }

    const auto Advance = [&](float Phase)
    {
        const float Chance = static_cast<float>(GameRandom::Get()) / static_cast<float>(GameRandom::kGreatest);
        const float Next = Phase + (kFastest - kSlowest) * m_Speed * Chance * Seconds * m_Sign + kSlowest * m_Speed * Seconds * m_Sign;

        // Those that go backwards are left to grow, as in retail.
        return Next >= kTurn ? Next - std::floor(Next / kTurn + 0.5f) * kTurn : Next;
    };

    // One after the other: each takes its own number.
    const float X = Advance(m_Phases.m_X);
    const float Y = Advance(m_Phases.m_Y);
    m_Phases = { X, Y, Advance(m_Phases.m_Z) };

    const float Part = BendPart(m_bIsEndless ? kPartOfEndless : m_SecondsLeft / m_Seconds, m_Bend);
    m_SecondsLeft = m_bIsEndless ? m_SecondsLeft : std::max(m_SecondsLeft - Seconds, 0.0f);

    return Step{ { std::sin(m_Phases.m_X), std::sin(m_Phases.m_Y), std::sin(m_Phases.m_Z) }, Part * Fade };
}
