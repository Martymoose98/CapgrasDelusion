#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "libtp/res/Kpk.h"

/** @brief The size of every name in the tables of an .mdvl. */
static constexpr size_t kChainNameSize = 32;

/** @brief How many shapes a chain names, and how many of a model's shapes can be named. 0x140153A50 (read). */
static constexpr int32_t kShapesPerChain = 4;
static constexpr int32_t kMaxChainShapes = 16;

/**
 * @brief A chain of joints that swings, in the second table of an .mdvl (docs/formats/swinging_bones.md). A CTF of version 102, as the two
 * others here. The names of the fields are ours. Read in 0x140404A70.
 */
struct ChainRecord
{
    char m_FirstJoint[kChainNameSize];
    int32_t m_JointCount;              // the joints after the first are each time the first child of the one before
    int32_t m_bRestsInPose;            // at rest it is where the motion has it; if 0, it hangs straight down
    float m_Pull;                      // the share of the way to its rest that a joint goes at once in every step
    float m_Spring;                    // how strongly it is pulled there besides, with the square of the way
    float m_Damping;                   // how much of its speed it loses in 1/60 s, in hundredths
    float m_Stretch_maybe;             // how much longer or shorter a link may be drawn, if m_Lag is above 0
    float m_Lag;                       // how far what is seen stays behind what was worked out: 0 for not at all
    float m_WindResponse;              //
    int32_t m_Shapes[kShapesPerChain]; // what keeps it out: numbers in the table of shapes, or none
    float m_Limits[3][2];              // the least and the largest share of a link along each axis of the joint before it, -1 and 1 for any
};

static_assert(offsetof(ChainRecord, m_Shapes) == 0x40);
static_assert(sizeof(ChainRecord) == 104);

/** @brief A shape that keeps chains out, in the third table. Read in 0x140404DB0, 0x1404052C0, 0x140405540 and 0x140405750. */
struct ChainShapeRecord
{
    enum Kind : int32_t
    {
        Kind_Sphere = 0,
        Kind_Capsule = 1,
        Kind_Box = 2,
    };

    char m_Joint[kChainNameSize];
    char m_OtherJoint[kChainNameSize]; // the shape is half way between the two, a box points from one to the other
    float m_Offset[3];                 // along the axes of the first joint
    float m_Unknown4C;                 // 0 in all files
    Kind m_Kind;
    std::array<float, 3> m_Size; // the radius of a sphere; radius and length of a capsule; half the sides of a box
};

static_assert(offsetof(ChainShapeRecord, m_Kind) == 0x50);
static_assert(sizeof(ChainShapeRecord) == 96);

/**
 * @brief The first table: while a motion is between two frames, one of the model's feet stays where it is and the model moves over it.
 * Read in 0x140405250.
 */
struct GroundFootRecord
{
    char m_Motion[kChainNameSize];
    float m_FirstFrame;
    float m_LastFrame;
    int32_t m_Foot; // 0 or 1
};

static_assert(sizeof(GroundFootRecord) == 44);

/** @brief The three tables of an .mdvl; an empty one for one that is not there. Ours: retail looks each of them up where it needs it. */
struct PhysicalChainTables
{
    std::span<const GroundFootRecord> m_GroundFeet;
    std::span<const ChainRecord> m_Chains;
    std::span<const ChainShapeRecord> m_Shapes;

    /** @brief Out of the whole .mdvl. 0x140403CD0 (read) finds the chains, 0x140155BE0 the others. */
    static PhysicalChainTables Read(const tp::res::Kpk& Model) noexcept;

    /** @brief How many of the three tables are in the file but cannot be read. For checking. */
    static int32_t CountDamaged(const tp::res::Kpk& Model) noexcept;
};
