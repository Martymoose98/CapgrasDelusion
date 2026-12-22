#pragma once

#include <array>
#include <cstdint>

#include "libtp/effect_lib/EffectCurve.h"
#include "libtp/effect_lib/EffectMath.h"
#include "libtp/eft/EfdRecords.h"

namespace tp::effect_lib
{

/** @brief Names an effect of the manager, and nothing once that one is gone. Retail's has a base class and a virtual function (RTTI). */
struct CEffectHandle
{
    uint32_t m_Index = 0;
    uint32_t m_Generation = 0; // 0 names nothing
};

/** @brief One particle. Class name from RTTI; retail's is 400 bytes, a mesh's (CModelParticle) 432. The offsets are retail's. */
struct CParticleStatus
{
    static constexpr uint32_t kAngleCount = 4;
    static constexpr uint32_t kViewCount = 4;

    enum Flag : uint8_t
    {
        Flag_KeepsSpeed = 0x01,   // the speed is summed up, without curves; who sets it was not found
        Flag_FlippedU = 0x02,
        Flag_FlippedV = 0x04,
        Flag_KeptAtBirth = 0xE6,  // what 0x1408D27D0 leaves of an older particle
    };

    CMatrix m_Transform;          // +0x00, in the emitter's space or in the world
    CMatrix m_BirthTransform;     // +0x40
    Vector4 m_Speed;              // +0x80, that of its birth; the present one is worked out every frame
    Vector4 m_Angles;             // +0x90
    Vector4 m_Turning;            // +0xA0, in a 60th of a second
    Vector4 m_Push;               // +0xB0, by wind and turbulence
    float m_Age = 0.0f;           // +0xC0
    float m_Life = 0.0f;          // +0xC4
    float m_SamplesPerSecond = 0.0f; // +0xC8, how fast it goes through its curves
    float m_Size[3] = {};         // +0xCC, +0xD0 half width and height; a mesh has all three
    int32_t m_FirstTexture = -1;  // the place in EmitterRecord::m_Textures. Retail packs the numbers into a key for sorting, at +0xD8
    float m_ChildTimers[eft::ParticleRecord::kChildCount] = {}; // +0xE0
    float m_Distances[kViewCount] = {}; // +0xF0, squared, below 0 to sort the other way round
    std::array<uint8_t, kViewCount> m_Opacities = {}; // +0x100, by the distance
    float m_ScreenAngles[kAngleCount] = {}; // +0x104, one for each view
    std::array<CEffectHandle, eft::ParticleRecord::kChildCount> m_Children; // +0x118
    uint16_t m_Random = 0;        // +0x160
    uint8_t m_Flags = 0;          // +0x162
    float m_MovedTime = 0.0f;     // since it was born, whatever its age; ours, for the motions of meshes
    int32_t m_Next = -1;          // +0x170, places in the list of the emitter
    int32_t m_Previous = -1;      // +0x178

    CurvePlace GetCurvePlace(void) const noexcept;
};

} // namespace tp::effect_lib
