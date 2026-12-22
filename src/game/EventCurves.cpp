#include "game/EventCurves.h"

#include <algorithm>
#include <cfloat>

#include "capgras/ByteRange.h"
#include "libtp/fnd/Hash.h"

/** @brief How steep the line is at a point; 0 for one that says nothing about it. */
static float GetSlope(const float (&Way)[2]) noexcept
{
    static constexpr float kNothing = 1.0e-7f;

    return Way[0] > kNothing || Way[0] < -kNothing ? Way[1] / Way[0] : 0.0f;
}

float EventCurve::Get(float X) const noexcept
{
    const std::span<const Key> Keys(m_Keys.Get(), static_cast<size_t>(std::max(m_Count, 0)));

    if (Keys.empty())
    {
        return 0.0f;
    }

    const auto Next = std::ranges::upper_bound(Keys, X, {}, &Key::m_X);

    if (Next == Keys.begin())
    {
        return Keys.front().m_Y;
    }

    const Key& From = *(Next - 1);

    if (Next == Keys.end() || From.m_X == X)
    {
        return From.m_Y;
    }

    // A point without a way out holds its number until the next one, and one with an endless way jumps there at once.
    if (From.m_Out[0] == 0.0f && From.m_Out[1] == 0.0f)
    {
        return From.m_Y;
    }

    if (From.m_Out[0] == FLT_MAX && From.m_Out[1] == FLT_MAX)
    {
        return Next->m_Y;
    }

    const float Length = Next->m_X - From.m_X;
    const float Share = (X - From.m_X) / Length;
    const float Rise = Next->m_Y - From.m_Y;
    const float Start = GetSlope(From.m_Out) * Length;
    const float End = GetSlope(Next->m_In) * Length;

    return From.m_Y + Share * (Start + Share * (3.0f * Rise - 2.0f * Start - End + Share * (Start + End - 2.0f * Rise)));
}

const EventBlurCurves* EventCurveParamPackage::FindBlur(const char* Name, std::span<const uint8_t> File) const noexcept
{
    const capgras::ByteRange Bytes(File.data(), File.size());

    if (Name == nullptr || *Name == '\0' || m_BlurCount <= 0 || !Bytes.ContainsArray(m_Blurs.Get(), static_cast<uint32_t>(m_BlurCount)))
    {
        return nullptr;
    }

    const uint32_t Hash = tp::fnd::HashText(Name);
    const std::span<const EventBlurCurves> Blurs(m_Blurs.Get(), static_cast<size_t>(m_BlurCount));
    const auto Found = std::ranges::find(Blurs, Hash, &EventBlurCurves::m_Hash);

    if (Found == Blurs.end() ||
        !std::ranges::all_of(Found->m_Curves, [&Bytes](const EventCurve& Curve)
                             { return Curve.m_Count >= 0 && Bytes.ContainsArray(Curve.m_Keys.Get(), static_cast<uint32_t>(Curve.m_Count)); }))
    {
        return nullptr;
    }

    return &*Found;
}
