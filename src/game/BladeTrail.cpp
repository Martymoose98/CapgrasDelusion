#include "game/BladeTrail.h"

#include <algorithm>
#include <cmath>

#include "game/SnowEffectMan.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CVector;

static constexpr float kFrameSeconds = 1.0f / 60.0f;

static CVector Mix(const CVector& From, const CVector& To, float Share) noexcept { return From + (To - From) * Share; }

CVector BladeTrail::GetOnCurve(const std::array<CVector, 4>& Points, float Share) noexcept
{
    static constexpr float kTension = 1.5f; // 1 would be the curve of Catmull and Rom
    static constexpr float kHalf = 0.5f;

    const CVector Begin = (Points[2] - Points[0]) * (kHalf * kTension);
    const CVector End = (Points[3] - Points[1]) * (kHalf * kTension);
    const float Square = Share * Share;
    const float Cube = Square * Share;

    // Hermite's four.
    return Points[1] * (2.0f * Cube - 3.0f * Square + 1.0f) + Points[2] * (3.0f * Square - 2.0f * Cube) +
           Begin * (Cube - 2.0f * Square + Share) + End * (Cube - Square);
}

CVector BladeTrail::GuessNext(const CVector& First, const CVector& Second, const CVector& Third) noexcept
{
    static constexpr float kHalf = 0.5f;
    static constexpr float kPart = 1.0f / 1.5f;

    const float LengthBefore = tp::K_MATH::GetLength(Second - First);
    const float Length = tp::K_MATH::GetLength(Third - Second);
    const CVector Before = tp::K_MATH::Normalize(Second - First);
    const CVector Way = tp::K_MATH::Normalize(Third - Second);
    const CVector Axis = tp::K_MATH::Normalize(tp::K_MATH::Cross(Before, Way));
    const float Cosine = std::clamp(tp::K_MATH::DotProduct(Before, Way), -1.0f, 1.0f);
    const float Sine = std::sqrt(1.0f - Cosine * Cosine);

    // The same turn once more; the axis stands upright on the way.
    const CVector Next = Way * Cosine + tp::K_MATH::Cross(Axis, Way) * Sine;

    return Third + Next * ((LengthBefore * kHalf + Length) * kPart);
}

void BladeTrail::Begin(tp::effect_lib::CEffectHandle Effect) noexcept
{
    m_Effect = Effect;
    m_Count = 0;
    m_SecondsSince = 0.0f;
}

void BladeTrail::Add(const Cut& New, float Seconds)
{
    static constexpr float kAlmost = 0.001f; // of a frame

    if (m_Count == 0)
    {
        AddFrame(New);
        m_Last = New;

        return;
    }

    const float Before = m_SecondsSince;
    m_SecondsSince += Seconds;

    for (float At = kFrameSeconds - Before; m_SecondsSince >= kFrameSeconds * (1.0f - kAlmost); At += kFrameSeconds)
    {
        const float Share = Seconds > 0.0f ? std::clamp(At / Seconds, 0.0f, 1.0f) : 1.0f;
        AddFrame({ Mix(m_Last.m_First, New.m_First, Share), Mix(m_Last.m_Second, New.m_Second, Share) });
        m_SecondsSince = std::max(m_SecondsSince - kFrameSeconds, 0.0f);
    }

    m_Last = New;
}

void BladeTrail::AddFrame(const Cut& New)
{
    using tp::effect_lib::TracePoints;

    tp::effect_lib::CEffect* const pEffect = SnowEffectMan::GetInstance().Find(m_Effect);

    if (pEffect == nullptr)
    {
        return;
    }

    static constexpr auto kCuts = static_cast<int32_t>(std::tuple_size_v<decltype(m_Cuts)>);
    static constexpr auto ToPoint = [](const CVector& Point) { return tp::effect_lib::Vector4{ Point.m_X, Point.m_Y, Point.m_Z, 1.0f }; };

    const Cut Dropped = m_Count > 0 ? m_Cuts[0] : New;

    if (m_Count < kCuts)
    {
        m_Cuts[static_cast<size_t>(m_Count++)] = New;
    }
    else
    {
        std::rotate(m_Cuts.begin(), m_Cuts.begin() + 1, m_Cuts.end());
        m_Cuts.back() = New;
    }

    if (m_Count < kCuts)
    {
        pEffect->SetTracePoints({ ToPoint(New.m_First), ToPoint(New.m_Second) });

        return;
    }

    // Now that the next cut is known the last piece of the curve is drawn anew, and then one more with a guess.
    const auto& [First, Second, Third] = m_Cuts;
    const Cut Guess = { GuessNext(First.m_First, Second.m_First, Third.m_First), GuessNext(First.m_Second, Second.m_Second, Third.m_Second) };
    const auto Draw = [&](const std::array<const Cut*, 4>& Cuts, bool IsAnew)
    {
        for (int32_t Step = 1; Step < kStepsBetween; ++Step)
        {
            const float Share = static_cast<float>(Step) / static_cast<float>(kStepsBetween - 1);
            const CVector Edge = GetOnCurve({ Cuts[0]->m_First, Cuts[1]->m_First, Cuts[2]->m_First, Cuts[3]->m_First }, Share);
            const CVector Other = GetOnCurve({ Cuts[0]->m_Second, Cuts[1]->m_Second, Cuts[2]->m_Second, Cuts[3]->m_Second }, Share);
            pEffect->SetTracePoints({ ToPoint(Edge), ToPoint(Other), IsAnew ? kStepsBetween - 1 - Step : -1 });
        }
    };

    Draw({ &Dropped, &First, &Second, &Third }, true);
    Draw({ &First, &Second, &Third, &Guess }, false);
}
