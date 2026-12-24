#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "libtp/fnd/RelPtr.h"
#include "libtp/math/KeyCurve.h"
#include "libtp/res/ResourcePack.h"

/** @brief Some curves that belong together, by a name. They go by the frames of a cut. */
template <size_t Count>
struct EventCurveSet
{
    uint32_t m_Hash;
    tp::fnd::RelPtr<char> m_Name;
    float m_FirstFrame;
    float m_LastFrame;
    std::array<tp::K_MATH::KeyCurve, Count> m_Curves;
};

/** @brief How bright a light is. */
using EventLightCurve = EventCurveSet<1>;

/** @brief The four numbers of a constant of a material. */
using EventMaterialCurves = EventCurveSet<4>;

/** @brief Where a light is, and three angles in degrees. */
using EventPlaceCurves = EventCurveSet<6>;

/** @brief The five numbers of a blur that runs away from somewhere. */
struct EventBlurCurves : EventCurveSet<5>
{
    enum Number : size_t
    {
        Number_X,
        Number_Y,
        Number_DistancePower,
        Number_Strength,
        Number_Length,
    };
};

static_assert(sizeof(EventLightCurve) == 28 && sizeof(EventMaterialCurves) == 64);
static_assert(sizeof(EventPlaceCurves) == 88 && sizeof(EventBlurCurves) == 76);

/** @brief event_curve.bxon, by its names and sizes (measured, all 39). */
struct EventCurveParamPackage
{
    static constexpr uint32_t kTypeId = 0x5C92DC95;

    template <typename Set>
    struct List
    {
        int32_t m_Count;
        tp::fnd::RelPtr<Set> m_Sets;
    };

    List<EventLightCurve> m_Lights;
    uint32_t m_Unknown08[2]; // a list that is empty in all files
    List<EventBlurCurves> m_Blurs;         // +0x10
    List<EventMaterialCurves> m_Materials; // +0x18
    List<EventPlaceCurves> m_Places;       // +0x20
};

static_assert(sizeof(EventCurveParamPackage) == 40);

/**
 * @brief A file with one curve, a PACK for each: `CURV`. Its layout is measured in four of the 19; that the points are joined by straight
 * lines is inferred, for they have no slopes: 0x1403925E0 (read) only finds the two between which it is.
 */
struct EventCurveFile
{
    static constexpr uint32_t kMagic = 0x56525543;

    struct Point
    {
        float m_Frame;
        float m_Value;
    };

    uint32_t m_Magic;
    uint32_t m_Version; // 0x1000
    uint32_t m_Unknown08;
    float m_FirstFrame; // of the scene, not of the cut, in most
    float m_LastFrame;
    float m_Most;
    float m_Least;
    uint32_t m_PointCount; // that many follow

    /** @brief At so many frames after its first one; nothing for a file that is not whole. */
    static std::optional<float> GetValue(std::span<const uint8_t> File, float Frames) noexcept;
};

static_assert(sizeof(EventCurveFile) == 32);

/** @brief The curves of a scene. Ours; retail looks for each as it reads the lists (0x140378370). */
class EventCurves
{
public:
    /** @brief The PACK of the scene's text has them; null for none. It has to stay. */
    void Set(const tp::res::ResourcePack* pFiles) noexcept;

    // Null for a name that there is not, or when the file is not whole.
    const EventLightCurve* FindLight(const char* Name) const noexcept;
    const EventBlurCurves* FindBlur(const char* Name) const noexcept;
    const EventMaterialCurves* FindMaterial(const char* Name) const noexcept;
    const EventPlaceCurves* FindPlace(const char* Name) const noexcept;

private:
    const EventCurveParamPackage* m_pPackage = nullptr;
    std::span<const uint8_t> m_File;
};
