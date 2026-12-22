#pragma once

#include <array>
#include <cstdint>
#include <functional>

#include "libtp/math/KMath.h"

/** @brief The last places of something, the oldest first. Class name from RTTI (vtables 0x140AE7D80 for 64 and 0x140AE87C8 for 45). */
template <typename T, int32_t Capacity>
class CRingBuff
{
public:
    static constexpr int32_t kCapacity = Capacity;

    void Add(const T& Value) noexcept
    {
        m_Values[static_cast<size_t>(m_Next)] = Value;
        m_Next = (m_Next + 1) % Capacity;
        m_Count = m_Count < Capacity ? m_Count + 1 : Capacity;
    }

    void Clear(void) noexcept { m_Next = m_Count = 0; }
    bool IsFull(void) const noexcept { return m_Count == Capacity; }
    int32_t GetCount(void) const noexcept { return m_Count; }
    const T& Get(int32_t Index) const noexcept { return m_Values[static_cast<size_t>((Index + Capacity + m_Next - m_Count) % Capacity)]; }

private:
    std::array<T, Capacity> m_Values = {}; // +0x08
    int32_t m_Next = 0;                    // +0x18
    int32_t m_Count = 0;                   // +0x20
};

/**
 * @brief The way that somebody has gone, for one who goes after them: +0x153B0 of CActorPartner, with functions from 0x140183690 to
 * 0x140183E3F. The type information only names the ring in it; the other names are ours.
 */
class WayTrail
{
public:
    static constexpr int32_t kPlaces = 64;

    enum class Mode : int32_t
    {
        ToTarget = 0, // straight there, or to the last place of the trail that can be seen
        Along = 1,    // from place to place
    };

    enum class Way : int32_t
    {
        None = -1,
        Straight = 0,
        ByPlace = 1,
    };

    /** @brief Whether something is between two places. */
    using IsBlocked = std::function<bool(const tp::K_MATH::CVector& From, const tp::K_MATH::CVector& To)>;

    /** @brief The other one has stood here for ever. 0x140183DE0 (read). */
    void Begin(const tp::K_MATH::CVector& Place) noexcept;

    /** @brief Remembers a place if it is far enough from the last one. 0x140183690 (read). */
    bool Add(const tp::K_MATH::CVector& Place, float Least) noexcept;

    /** @brief 0x1401839C0 and 0x1401839F0 (read). */
    void SetMode(Mode New) noexcept;
    void AddTime(float Seconds) noexcept { m_ModeTime += Seconds; }
    Mode GetMode(void) const noexcept { return m_Mode; }
    float GetModeTime(void) const noexcept { return m_ModeTime; }

    /**
     * @brief Where to go next. 0x140183B40 (read).
     * @param Target in: whom it is about; out: where to go
     * @param Above from how far over From it is asked what can be seen
     */
    Way Find(const tp::K_MATH::CVector& From, float Above, tp::K_MATH::CVector& Target, const IsBlocked& IsBetween) noexcept;

    /** @brief The number of the nearest place; heights count more or less than ways on the ground. 0x140183A10 (read). */
    int32_t FindNearest(const tp::K_MATH::CVector& Place, float HeightWeight) const noexcept;

    /** @brief One of the places; the last one for a number that is too large. 0x140183AF0 (read). */
    tp::K_MATH::CVector Get(int32_t Index) const noexcept;

private:
    static constexpr int32_t kNoPlace = -1;
    static constexpr float kThere = 1.7f; // metres

    int32_t FindOnwards(const tp::K_MATH::CVector& From, int32_t First, tp::K_MATH::CVector& Target) const noexcept;

    CRingBuff<tp::K_MATH::CVector, kPlaces> m_Places; // +0x000
    tp::K_MATH::CVector m_Last;                       // +0x430
    Mode m_Mode = Mode::ToTarget;                     // +0x440
    float m_ModeTime = 0.0f;                          // +0x444
    int32_t m_Place = kNoPlace;                       // +0x448
};
