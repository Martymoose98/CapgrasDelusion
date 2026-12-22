#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "libtp/fnd/RelPtr.h"

/** @brief A number that changes along a line through some points, each with a slope on either side. 0x1407CD690 (read). */
struct EventCurve
{
    struct Key
    {
        float m_X;
        float m_Y;
        float m_In[2]; // the way of the line into the point, along x and y
        float m_Out[2];
    };

    uint8_t m_Before; // what is before the first point: 0 the first number again, which is all that is built
    uint8_t m_After;
    uint8_t m_bIsInFile;
    uint8_t m_Filler;
    int32_t m_Count;
    tp::fnd::RelPtr<Key> m_Keys;

    float Get(float X) const noexcept;
};

static_assert(sizeof(EventCurve) == 12 && sizeof(EventCurve::Key) == 24);

/** @brief The five numbers of a blur that runs away from somewhere, by the frame of the cut. */
struct EventBlurCurves
{
    enum Number : size_t
    {
        Number_X,
        Number_Y,
        Number_DistancePower,
        Number_Strength,
        Number_Length,
        Number_Count,
    };

    uint32_t m_Hash;
    tp::fnd::RelPtr<char> m_Name;
    float m_FirstFrame;
    float m_LastFrame;
    std::array<EventCurve, Number_Count> m_Curves;
};

static_assert(sizeof(EventBlurCurves) == 76);

/** @brief event_curve.bxon, by its names and sizes (measured). Those for lights, times and materials are not built. */
struct EventCurveParamPackage
{
    static constexpr uint32_t kTypeId = 0x5C92DC95;

    uint32_t m_Unknown00[4]; // two lists
    int32_t m_BlurCount;
    tp::fnd::RelPtr<EventBlurCurves> m_Blurs;

    /** @brief Null for none by that name, or when the file is not whole. */
    const EventBlurCurves* FindBlur(const char* Name, std::span<const uint8_t> File) const noexcept;
};
