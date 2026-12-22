#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace tp::mot
{

/**
 * @brief One swinging bone of a .pbs, a CTF of kind 'i' (docs/formats/swinging_bones.md). The names are ours: the format has no type
 * information. Read in 0x140843B10.
 */
struct PbsBone
{
    static constexpr size_t kNameSize = 32;

    /** @brief How the thickness of a bone that is longer or shorter than at rest follows. +0x1E8 of retail's bone. */
    enum StretchMode : int32_t
    {
        StretchMode_MovesChild = 0, // the bone keeps its size, its first child goes to its end
        StretchMode_Thins = 1,      // the two other axes with a power of the length
        StretchMode_Thickens = 2,   // the same, turned round: 2 minus that
    };

    char m_Joint[kNameSize];
    int32_t m_Axis;            // the joint's axis that points along the bone: 1 to 3, or -1 to -3 for the other way; 1 in all files
    float m_Unknown24;         // 1 in all files, not read
    int32_t m_bHangsAlongAxis; // at rest it points along its axis; if 0, straight down
    float m_AnimationWeight;   // how much of the motion stays, from 0 to 1
    float m_Stiffness;         // how strongly it is pulled to where it hangs, 1 for three times the gravity of the earth
    float m_Damping;           // what is left of its speed after 1/60 s
    float m_LimitMin2;         // how far it may lean along the next axis, as sines
    float m_LimitMax2;         //
    float m_LimitMin3;         // along the one after that
    float m_LimitMax3;         //
    int32_t m_bHalfSphere;     // it may not turn back beyond its axis
    float m_Bounce;            // how much of its speed a limit gives back
    float m_StretchRatio;      // how much longer or shorter it may become; up to 0.09 not at all: 0 in all files
    float m_StretchSpring;     //
    float m_StretchDamping;    //
    StretchMode m_StretchMode; //
    float m_StretchPower;      //
    float m_Length;            // 0 for that in the skeleton: 0 in all files
    float m_MaxFollow;         // how far the origin may move in 1/60 s before the bone is taken along; 0 for any way: 0 in all files
};

static_assert(offsetof(PbsBone, m_Stiffness) == 0x30);
static_assert(offsetof(PbsBone, m_StretchRatio) == 0x50);
static_assert(sizeof(PbsBone) == 108);

/** @brief The bones of a .pbs, or none if it is none. 0x140843AC0 (read), which takes any version; all files have 0. */
std::span<const PbsBone> ReadPbs(std::span<const uint8_t> File) noexcept;

} // namespace tp::mot
