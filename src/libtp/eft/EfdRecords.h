#pragma once

#include <cstddef>
#include <cstdint>

namespace tp::eft
{

/**
 * @brief The records of an .efd (docs/formats/effects.md). Offsets, widths and what each field does are read in 0x1407F9A30, 0x1408D1FC0,
 * 0x1408193A0, 0x1408D0B50, 0x1408D27D0, 0x1408D48E0 and 0x1408040E0; the names are ours. A field called m_Unknown is one whose reader was
 * not found. Numbers of other records are -1 for none.
 */
struct Float3
{
    float m_X;
    float m_Y;
    float m_Z;
};

struct Float4
{
    float m_X;
    float m_Y;
    float m_Z;
    float m_W;
};

/** @brief The start of a table in the file, which is a KPK: "CTFd", then the records. */
struct EffectTableHeader
{
    char m_Magic[4];
    uint32_t m_Unknown0;
    uint32_t m_Count;
    uint32_t m_Unknown1;
};

static_assert(sizeof(EffectTableHeader) == 16);

/** @brief One value over a life. Evaluate is in effect_lib/EffectCurve.h. */
struct CurveRecord
{
    static constexpr uint32_t kSampleCount = 32;

    int32_t m_KeyCount; // 0 or less: the values are samples; else pairs of time and value
    float m_Values[kSampleCount];
};

static_assert(sizeof(CurveRecord) == 132);

/** @brief One colour over a life. */
struct ColorRecord
{
    static constexpr uint32_t kSampleCount = 32;

    Float3 m_Colors[kSampleCount];
};

static_assert(sizeof(ColorRecord) == 384);

/** @brief An effect: up to 16 emitters. */
struct EffectRecord
{
    static constexpr uint32_t kEmitterCount = 16;
    static constexpr uint32_t kSeedCount = 4;

    /** @brief Retail can also end (2) or halt (3) an effect that is not seen, but nothing was found that turns that on. */
    enum Unseen : int32_t
    {
        Unseen_Drawn = 0,
        Unseen_NotDrawn = 1,
        Unseen_Ends = 2,
        Unseen_Halts = 3,
    };

    int32_t m_Index;
    int32_t m_Emitters[kEmitterCount];
    float m_Length;            // +0x44, in seconds
    float m_FadeOutTime;       // +0x48, once it is stopped
    int32_t m_bLoops;          // +0x4C
    float m_SortOffset;        // +0x50, on the depth by which the effects are drawn one after the other
    int32_t m_bPlaceOnly;      // +0x54, does not take the rotation of what starts it
    uint8_t m_Unknown58[8];
    Float4 m_Blast;            // +0x60, radius and strength of a push away from it when it starts, and with a third number no push
    int32_t m_OutOfView;       // +0x70, what happens while the sphere is not in the picture
    float m_Radius;            // +0x74, of the sphere
    uint8_t m_Unknown78[8];
    Float4 m_Middle;           // +0x80, of the sphere
    int32_t m_FarAway;         // +0x90, what happens beyond the distance
    float m_SquaredDistance;   // +0x94
    float m_NearFadeFrom;      // +0x98, from the camera
    float m_NearFadeTo;        // +0x9C
    float m_FarFadeFrom;       // +0xA0
    float m_FarFadeTo;         // +0xA4
    int32_t m_Layer;           // +0xA8, which of the manager's lists
    uint32_t m_UnknownAC;
    int32_t m_Seeds[kSeedCount]; // +0xB0, 0 for none
    int32_t m_bAmbientOwn;     // +0xC0
    int32_t m_bAmbient;        // +0xC4
    int32_t m_bLights;         // +0xC8
    int32_t m_AmbientColors;   // +0xCC
    Float4 m_AmbientDirection; // +0xD0
    float m_AmbientSpread;     // +0xE0
    int32_t m_AmbientCurve;    // +0xE4
    float m_SpeedSpread;       // +0xE8
    int32_t m_bIsRoot;         // +0xEC, treated like one that the game itself starts, though a particle did
};

static_assert(offsetof(EffectRecord, m_Length) == 0x44);
static_assert(offsetof(EffectRecord, m_Blast) == 0x60);
static_assert(offsetof(EffectRecord, m_Middle) == 0x80);
static_assert(offsetof(EffectRecord, m_Layer) == 0xA8);
static_assert(offsetof(EffectRecord, m_Seeds) == 0xB0);
static_assert(offsetof(EffectRecord, m_SpeedSpread) == 0xE8);
static_assert(sizeof(EffectRecord) == 240);

/** @brief An emitter: when, where and how many particles come, and what acts on them. */
struct EmitterRecord
{
    static constexpr uint32_t kTextureCount = 8;

    enum Shape : int32_t
    {
        Shape_Volume = 0, // anything else is a row
    };

    enum Aim : int32_t
    {
        Aim_None = 0,
        Aim_Middle = 1,
        Aim_Away = 2,
        Aim_MiddleLevel = 3,
        Aim_AwayLevel = 4,
    };

    enum Path : int32_t
    {
        Path_None = 0,
        Path_Rigid = 1, // the particles stay where they were born, seen from the emitter
        Path_Moves = 2,
        Path_MovesBirth = 3, // the way counts for place and speed at birth too
    };

    enum SceneBrightness : int32_t
    {
        SceneBrightness_Unlit = 0, // unless the shader lights the particle
        SceneBrightness_Always = 1,
        SceneBrightness_Never = 2,
    };

    uint32_t m_Unknown00;
    int32_t m_bOnce;             // +0x04
    int32_t m_Particle;          // +0x08
    float m_Length;              // +0x0C, 0 or less: that of the effect
    float m_Unknown10;
    float m_Life;                // +0x14
    float m_LifeSpread;          // +0x18
    float m_Delay;               // +0x1C
    int32_t m_Count;             // +0x20
    int32_t m_CountSpread;       // +0x24
    int32_t m_MaxCount;          // +0x28
    float m_Interval;            // +0x2C
    float m_IntervalSpread;      // +0x30
    int32_t m_bSpreadBirths;     // +0x34
    float m_ReduceNear;          // +0x38
    float m_ReduceFar;           // +0x3C
    float m_Reduction;           // +0x40
    int32_t m_Shape;             // +0x44
    uint8_t m_Unknown48[8];
    Float4 m_Middle;             // +0x50
    float m_InnerRadius;         // +0x60
    float m_OuterRadius;         // +0x64
    uint8_t m_Unknown68[8];
    Float4 m_Extent;             // +0x70, of the volume; the step of a row
    Float4 m_VolumeAngles;       // +0x80, from and to about x, from and to about y
    Float4 m_RowAngles;          // +0x90
    Float4 m_RowRotation;        // +0xA0
    int32_t m_bBirthFrame;       // +0xB0
    uint8_t m_UnknownB4[12];
    Float4 m_FrameRotation;      // +0xC0
    Float4 m_FrameRotationSpread; // +0xD0
    Float4 m_FrameRotationStep;  // +0xE0
    Float4 m_FramePlace;         // +0xF0
    Float4 m_FramePlaceSpread;   // +0x100
    Float4 m_FramePlaceStep;     // +0x110
    int32_t m_bFrameTurnsBoth;   // +0x120
    uint8_t m_Unknown124[12];
    Float4 m_PlaceRotation;      // +0x130
    Float4 m_PlaceRotationSpread; // +0x140
    Float4 m_PlaceRotationStep;  // +0x150
    float m_Width;               // +0x160, half
    float m_Height;              // +0x164, half
    float m_SizeSpread;          // +0x168, percent
    float m_WidthSpread;         // +0x16C, percent
    float m_HeightSpread;        // +0x170, percent
    float m_Speed;               // +0x174
    float m_SpeedSpread;         // +0x178
    float m_DirectionX;          // +0x17C
    float m_DirectionY;          // +0x180
    float m_DirectionXSpread;    // +0x184
    float m_DirectionYSpread;    // +0x188
    uint32_t m_Unknown18C;
    Float4 m_CurvedSpeed;        // +0x190
    Float4 m_Acceleration;       // +0x1A0
    uint8_t m_Unknown1B0[0x20];
    Float4 m_Rotation;           // +0x1D0; w, whole: 1 or 2 quarter turns more
    Float4 m_RotationSpread;     // +0x1E0
    Float4 m_Turning;            // +0x1F0, in a 60th of a second
    Float4 m_TurningSpread;      // +0x200
    int32_t m_Aim;               // +0x210
    uint8_t m_Unknown214[12];
    Float4 m_AimOffset;          // +0x220
    int32_t m_bLooksAlongSpeed;  // +0x230
    int32_t m_SortCount;         // +0x234
    float m_NearFadeFrom;        // +0x238
    float m_NearFadeTo;          // +0x23C
    float m_FarFadeFrom;         // +0x240
    float m_FarFadeTo;           // +0x244
    int32_t m_Path;              // +0x248
    uint32_t m_Unknown24C;
    Float4 m_AddedSpeed;         // +0x250
    Float4 m_PathRotation;       // +0x260
    Float4 m_PathTurning;        // +0x270, in a 60th of a second
    float m_Wind;                // +0x280
    uint32_t m_Unknown284;
    float m_Unknown288;
    uint8_t m_Unknown28C[16];
    float m_LightLength;         // +0x29C
    float m_LightRange;          // +0x2A0
    float m_LightIntensity;      // +0x2A4
    float m_LightFadeIn;         // +0x2A8
    float m_LightFadeOut;        // +0x2AC
    float m_LightNearFadeFrom;   // +0x2B0
    float m_LightNearFadeTo;     // +0x2B4
    float m_LightFarFadeFrom;    // +0x2B8
    float m_LightFarFadeTo;      // +0x2BC
    int16_t m_bLightRandomStart; // +0x2C0
    int16_t m_LightQuality;      // +0x2C2, there only if the setting is above it; 0 in all files (measured)
    int16_t m_bLightIsPhysical;  // +0x2C4
    int16_t m_bLightsSurfaces;   // +0x2C6, for the light between surfaces; 0 in all files (measured)
    int32_t m_bCommonSeed;       // +0x2C8
    int32_t m_bScalesPlaces;     // +0x2CC
    Float4 m_AnimationScale;     // +0x2D0
    Float4 m_SelfTurning;        // +0x2E0, in a 60th of a second
    Float4 m_SelfTurningSpread;  // +0x2F0
    Float4 m_SelfSpeed;          // +0x300
    Float4 m_SelfSpeedSpread;    // +0x310
    float m_DirectionXTurning;   // +0x320
    float m_DirectionYTurning;   // +0x324
    float m_DirectionXTurningSpread; // +0x328
    float m_DirectionYTurningSpread; // +0x32C
    int32_t m_bNewestFirst;      // +0x330
    int32_t m_SceneBrightness;   // +0x334
    uint8_t m_bTurbulence;       // +0x338
    uint8_t m_Unknown339[3];
    float m_TurbulenceSpeed;     // +0x33C
    float m_TurbulenceScale;     // +0x340
    float m_TurbulenceStrength;  // +0x344
    float m_TurbulenceKept;      // +0x348
    uint32_t m_Unknown34C;
    Float4 m_PullPlace;          // +0x350, from the place of the emitter, along the axes of the world
    float m_PullInnerRadius;     // +0x360, within it nothing pulls
    float m_PullOuterRadius;     // +0x364, from there on it does not get stronger; 0: there is no pull
    float m_PullStrength;        // +0x368, below 0 it pushes, and only within the outer radius
    int32_t m_EmitterFacing;     // +0x36C, while it is drawn the emitter turns to the camera: 0 altogether, 1 upright, -1 not
    int32_t m_Surface;           // +0x370, for the solid shaders: 0 or 1
    int32_t m_Unknown374;
    int32_t m_bFadesByDistance;  // +0x378
    int32_t m_bTurns;            // +0x37C
    int32_t m_bRowTurns;         // +0x380
    int32_t m_bLightFades;       // +0x384
    int32_t m_CountCurve;        // +0x388
    int32_t m_OpacityCurve;      // +0x38C
    int32_t m_PlaceCurves[3];    // +0x390
    int32_t m_PathTurningCurve;  // +0x39C
    int32_t m_PathSizeCurves[3]; // +0x3A0
    int32_t m_WindCurve;         // +0x3AC
    int32_t m_CurvedSpeedCurve;  // +0x3B0
    int32_t m_TimeCurve;         // +0x3B4
    int32_t m_Textures[kTextureCount]; // +0x3B8
    int32_t m_Animation;         // +0x3D8, moves the emitter
    int32_t m_BirthAnimation;    // +0x3DC, places the particles
    int32_t m_LightKind;         // +0x3E0
    int32_t m_LightColors;       // +0x3E4
    int32_t m_LightIntensityCurve; // +0x3E8
    int32_t m_LightRangeCurve;   // +0x3EC
    int32_t m_FacingCurve;       // +0x3F0
    int32_t m_TakenOpacityCurve; // +0x3F4
    uint8_t m_Unknown3F8[8];
};

static_assert(offsetof(EmitterRecord, m_Shape) == 0x44);
static_assert(offsetof(EmitterRecord, m_Middle) == 0x50);
static_assert(offsetof(EmitterRecord, m_FrameRotation) == 0xC0);
static_assert(offsetof(EmitterRecord, m_PlaceRotation) == 0x130);
static_assert(offsetof(EmitterRecord, m_Width) == 0x160);
static_assert(offsetof(EmitterRecord, m_CurvedSpeed) == 0x190);
static_assert(offsetof(EmitterRecord, m_Rotation) == 0x1D0);
static_assert(offsetof(EmitterRecord, m_AimOffset) == 0x220);
static_assert(offsetof(EmitterRecord, m_AddedSpeed) == 0x250);
static_assert(offsetof(EmitterRecord, m_LightLength) == 0x29C);
static_assert(offsetof(EmitterRecord, m_bCommonSeed) == 0x2C8);
static_assert(offsetof(EmitterRecord, m_AnimationScale) == 0x2D0);
static_assert(offsetof(EmitterRecord, m_DirectionXTurning) == 0x320);
static_assert(offsetof(EmitterRecord, m_PullPlace) == 0x350);
static_assert(offsetof(EmitterRecord, m_bTurns) == 0x37C);
static_assert(offsetof(EmitterRecord, m_Textures) == 0x3B8);
static_assert(offsetof(EmitterRecord, m_Animation) == 0x3D8);
static_assert(offsetof(EmitterRecord, m_TakenOpacityCurve) == 0x3F4);
static_assert(sizeof(EmitterRecord) == 1024);

/** @brief What a particle looks like, and what changes over its life. */
struct ParticleRecord
{
    static constexpr uint32_t kNameSize = 32;
    static constexpr uint32_t kChildCount = 4;
    static constexpr int32_t kNoSpeedCurves = -99; // m_SpeedCurves[0]: none of the three counts

    enum Kind : int32_t
    {
        Kind_Sprite = 0,
        Kind_Cross = 1,
        Kind_Trace = 2,
        Kind_Model = 3,
        Kind_TwoPointTrace = 4,
        Kind_Trace5 = 5, // made like Kind_Trace
        Kind_Cloth = 6,
    };

    enum Blend : int32_t
    {
        Blend_None = 0,
        Blend_Alpha = 1,
        Blend_Add = 2,
        Blend_Subtract = 3,
        Blend_DepthOnly = 4,
        Blend_Unknown5 = 5,
        Blend_Add6 = 6,
    };

    enum DepthTest : int32_t
    {
        DepthTest_Always = 0,
        DepthTest_InFront = 1, // drawn where nothing is nearer
        DepthTest_Behind = 2,
    };

    /** @brief How it stands. What is below 0 is like Facing_Space. */
    enum Facing : int32_t
    {
        Facing_Space = -1,       // turned in space
        Facing_Camera = 0,
        Facing_CameraUpright = 1,
        Facing_CameraSpeed = 2,  // its up is the direction it flies in
        Facing_CameraLit = 3,
        Facing_SpaceAxis = 4,    // turned in space, then towards the camera about one axis
        Facing_SpaceCamera = 5,  // turned in space, as seen from the camera
        Facing_AlongSpeed = 6,
        Facing_AlongSpeedUp = 7,
        Facing_Count = 8,
    };

    int32_t m_Kind;
    int32_t m_Blend;             // +0x04
    int32_t m_DepthTest;         // +0x08
    int32_t m_Facing;            // +0x0C
    int32_t m_bWorld;            // +0x10, stays where it is when the emitter moves
    char m_MeshName[kNameSize];  // +0x14, of a PACK that the effect's PACK needs (0x1407FCB0A, read)
    int32_t m_bIgnoresEffectColor; // +0x34, but not its opacity
    float m_TextureU;            // +0x38
    float m_TextureV;            // +0x3C
    float m_TextureWidth;        // +0x40
    float m_TextureHeight;       // +0x44
    float m_StepU;               // +0x48
    float m_StepV;               // +0x4C
    float m_StepTime;            // +0x50
    float m_StepDelay;           // +0x54
    int32_t m_RandomSteps;       // +0x58
    float m_CycleLength;         // +0x5C
    int32_t m_CycleSpread;       // +0x60, in frames
    float m_CycleStrength;       // +0x64
    int32_t m_FlipU;             // +0x68: 0 never, 1 at random, else always
    int32_t m_FlipV;             // +0x6C
    int32_t m_bNoSteps;          // +0x70
    int32_t m_bMirrorsTexture;   // +0x74, at its edges: two samplers, 0x14081EAC1 (read)
    int32_t m_StepRounds;        // +0x78
    int32_t m_bAlongWay;         // +0x7C
    int32_t m_AlongWayCount;     // +0x80
    float m_AlongWayLength;      // +0x84
    uint32_t m_Shader;           // +0x88
    int32_t m_bMiddleNegative;   // +0x8C
    float m_NormalX;             // +0x90, radians: how far the corners of a lit sprite look up and down,
    float m_NormalY;             // +0x94, and to the sides
    float m_FadeIn;              // +0x98
    float m_FadeOut;             // +0x9C
    Float4 m_Color;              // +0xA0
    int32_t m_bRandomColor;      // +0xB0
    float m_StripeTextureRate;   // +0xB4, less 1: how often the texture goes along the stripe
    int32_t m_StripeInterval;    // +0xB8, frames between two points, less 1
    float m_WobbleSpeed;         // +0xBC
    float m_WobbleWaves;         // +0xC0
    float m_WobbleWidth;         // +0xC4, 0 for none
    float m_WobbleTurn;          // +0xC8
    int32_t m_bStripeFollows;    // +0xCC, all of it moves with the effect
    int32_t m_StripeSmoothing;   // +0xD0, points between two on a curve
    int32_t m_bStripeStays;      // +0xD4, as it is when the effect begins to end
    int32_t m_ChildEffects[kChildCount]; // +0xD8
    float m_ChildDelays[kChildCount];    // +0xE8
    float m_ChildIntervals[kChildCount]; // +0xF8
    float m_ChildIntervalSpreads[kChildCount]; // +0x108
    int32_t m_bChildFollows[kChildCount]; // +0x118
    uint8_t m_Unknown128[8];
    Float4 m_Pivot;              // +0x130
    int32_t m_bOneSizeCurve;     // +0x140
    int32_t m_bLoopsFromStart;   // +0x144
    float m_Size[3];             // +0x148; that it scales the mesh was checked against the level's flower (measured)
    float m_SizeSpread;          // +0x154
    float m_SizeSpreads[3];      // +0x158
    int32_t m_ModelMotion;       // +0x164, of a mesh with a skeleton: the number of the motion that it plays, over and over
    uint8_t m_Unknown168[0xC];
    float m_LeastOpacity;        // +0x174, of a mesh: below it nothing is seen
    float m_StripePoints;        // +0x178
    float m_StripeTwist;         // +0x17C
    int32_t m_Colors;            // +0x180
    int32_t m_OpacityCurve;      // +0x184
    int32_t m_StripeColors;      // +0x188, along a stripe, from its end to the particle
    int32_t m_BrightnessCurve;   // +0x18C
    int32_t m_StripeOpacityCurve; // +0x190, likewise
    int32_t m_StripeWidthCurve;  // +0x194
    int32_t m_SizeCurves[3];     // +0x198
    int32_t m_SpeedCurves[3];    // +0x1A4
    int32_t m_TurningCurve;      // +0x1B0
    int32_t m_TurbulenceCurve;   // +0x1B4
    int32_t m_bSizeCurves;       // +0x1B8
    int32_t m_bOneSpeedCurve;    // +0x1BC
};

static_assert(offsetof(ParticleRecord, m_TextureU) == 0x38);
static_assert(offsetof(ParticleRecord, m_StepRounds) == 0x78);
static_assert(offsetof(ParticleRecord, m_Color) == 0xA0);
static_assert(offsetof(ParticleRecord, m_ChildEffects) == 0xD8);
static_assert(offsetof(ParticleRecord, m_Pivot) == 0x130);
static_assert(offsetof(ParticleRecord, m_Size) == 0x148);
static_assert(offsetof(ParticleRecord, m_StripePoints) == 0x178);
static_assert(offsetof(ParticleRecord, m_SpeedCurves) == 0x1A4);
static_assert(sizeof(ParticleRecord) == 448);

} // namespace tp::eft
