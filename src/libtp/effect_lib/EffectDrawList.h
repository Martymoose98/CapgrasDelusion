#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <vector>

#include "libtp/effect_lib/EffectHarmonics.h"
#include "libtp/effect_lib/EffectMath.h"
#include "libtp/eft/EfdRecords.h"

namespace tp::eft
{
class ResEfd;
}

namespace tp::effect_lib
{

/** @brief A corner as the effects' own shaders take it. Written in 0x1407FEE80 and its neighbours, described in 0x14081D480 (read). */
struct EffectVertex
{
    Vector4 m_Position; // in the world
    Vector4 m_Color;
    float m_Texture[2];
    float m_Detail[3];  // where the next picture of the texture is, and how much of it is seen; of a lit sprite its normal; of one
                        // whose texture flows the phase and the strength
    float m_Tangent[3]; // for the shaders with a normal map; for BlendedLit where the next picture is
    Vector4 m_Middle;   // of the four; w says where the sun's shadow comes from: 1 from its maps, -1 from the shadow volume. For
                        // PassEffectGBuffer x is the kind of the surface instead, as the G-buffer counts them
};

static_assert(offsetof(EffectVertex, m_Detail) == 40);
static_assert(offsetof(EffectVertex, m_Tangent) == 52);
static_assert(sizeof(EffectVertex) == 80);

/** @brief The shaders by ParticleRecord::m_Shader: all but 5, which no file uses. The names are ours. */
enum class EffectShader : uint32_t
{
    Plain = 0,
    MappedLit = 1, // like 4, with a texture of normals
    Distortion = 2,
    HardLit = 3, // like 4, but not soft
    Lit = 4,     // and soft
    Soft = 6,    // less near a surface behind it
    BandLit = 7, // like 4, and nothing far from the surface, either
    Band = 8,    // like 6, and nothing far from the surface, either
    SoftFlow = 9,
    SoftBlended = 10, // goes over from one picture of the texture into the next
    BlendedLit = 11,  // the same, lit
    Flow = 12,        // the texture flows as a second one says
    Blended = 13,     // like 10, but not soft

    // Surfaces for the G-buffer, with colour, material, normals and light of their own. They differ in what cuts holes into them.
    SolidDithered = 14,     // the opacity, by a pattern
    Solid = 15,             // the opacity, at one threshold
    SolidSoftDithered = 16, // the same as 14, and near a surface behind it
    SolidSoft = 17,         // the same as 15, and by a pattern near a surface behind it
    SolidBandDithered = 18, // the same as 16, and far from it
    SolidBand = 19,         // the same as 17, and far from it
};

constexpr bool IsAnyOf(uint32_t Shader, std::initializer_list<EffectShader> Wanted) noexcept
{
    return std::ranges::any_of(Wanted, [Shader](EffectShader Next) { return static_cast<uint32_t>(Next) == Shader; });
}

/** @brief Whether PassEffectParticle has to light it. */
constexpr bool IsLitShader(uint32_t Shader) noexcept
{
    return IsAnyOf(Shader, { EffectShader::MappedLit, EffectShader::HardLit, EffectShader::Lit, EffectShader::BandLit,
                             EffectShader::BlendedLit });
}

/** @brief Whether it goes over from one picture of its texture into the next. */
constexpr bool BlendsPictures(uint32_t Shader) noexcept
{
    return IsAnyOf(Shader, { EffectShader::SoftBlended, EffectShader::BlendedLit, EffectShader::Blended });
}

/** @brief Whether PassEffectGBuffer draws it. */
constexpr bool IsSolidShader(uint32_t Shader) noexcept
{
    return Shader >= static_cast<uint32_t>(EffectShader::SolidDithered) && Shader <= static_cast<uint32_t>(EffectShader::SolidBand);
}

/** @brief How many textures belong together. The same three groups as in 0x1408D27D0 (read). */
constexpr uint32_t GetTexturesPerSet(uint32_t Shader) noexcept
{
    if (IsSolidShader(Shader))
    {
        return 4; // colour, material, normals, light of its own
    }

    return IsAnyOf(Shader, { EffectShader::MappedLit, EffectShader::SoftFlow, EffectShader::Flow }) ? 2 : 1;
}

/** @brief What sprites have to share to be drawn at one go. Retail packs it into a key of 64 bits and three bytes. */
struct EffectRunKind
{
    static constexpr size_t kMaxTextures = 4;

    const eft::ResEfd* m_pFile = nullptr;
    std::array<int32_t, kMaxTextures> m_Textures = { -1, -1, -1, -1 }; // in the file; most shaders have one
    uint32_t m_Shader = 0;
    int32_t m_Blend = 0;
    int32_t m_DepthTest = 0;
    bool m_bMirrorsTexture = false; // at its edges; else it is repeated

    bool operator==(const EffectRunKind&) const noexcept = default;
};

/** @brief Sprites that follow one another and share all that. */
struct EffectRun
{
    EffectRunKind m_Kind;
    uint32_t m_FirstQuad = 0;
    uint32_t m_QuadCount = 0;
};

/** @brief The sprites of one pass, in the order in which they are drawn. Retail has five of these for each view (0x14081B560, read). */
class EffectDrawList
{
public:
    static constexpr uint32_t kCornerCount = 4;

    void Clear(void) noexcept;

    /** @brief @param Corners in the order of a strip: left below, left above, right below, right above. */
    void Add(const EffectRunKind& Kind, const EffectVertex (&Corners)[kCornerCount]);

    std::span<const EffectVertex> GetVertices(void) const noexcept { return m_Vertices; }
    std::span<const EffectRun> GetRuns(void) const noexcept { return m_Runs; }

private:
    std::vector<EffectVertex> m_Vertices;
    std::vector<EffectRun> m_Runs;
};

/** @brief A particle that is a mesh. */
struct EffectModel
{
    const eft::ResEfd* m_pFile = nullptr;
    const char* m_MeshName = "";    // of a PACK that the file's PACK needs; the text is the file's and may fill all of its place
    const void* m_pOwner = nullptr; // the particle: the same as long as it lives
    CMatrix m_World;
    Vector4 m_Color;
    float m_Age = 0.0f;
    int32_t m_Motion = 0;     // the number of the motion, for a mesh with a skeleton
    float m_MotionTime = 0.0f; // how long it has played
};

/** @brief A lamp of an effect: a flame's light. It goes among the lamps of the level (0x140837D39, read). */
struct EffectLight
{
    Vector4 m_Position;
    Vector4 m_Color;
    float m_Intensity = 0.0f;
    float m_Range = 0.0f;
    bool m_bIsPhysical = false; // like a lamp of the level; four in all files are
};

/** @brief All that the effects give to a frame. */
struct EffectDrawLists
{
    static constexpr size_t kMaxLights = 624; // in 0x140827C90

    float m_FadeStart = 10000.0f; // metres from the camera: from here on every sprite is seen less and less
    float m_FadeEnd = 50000.0f;
    EffectLighting m_Lighting;
    std::vector<EffectLight> m_Lights;
    std::vector<EffectModel> m_Models; // with the scene's meshes

    // Three of PassEffectParticle, in this order. The first two write the depth, so what is behind them is hidden from the third.
    EffectDrawList m_DepthOnly;
    EffectDrawList m_Solid;
    EffectDrawList m_Blended;

    EffectDrawList m_Distortion; // PassEffectDistortion
    EffectDrawList m_GBuffer;    // PassEffectGBuffer

    void Clear(void) noexcept;

    /** @brief Where a sprite goes. 0x14081B560 (read). */
    EffectDrawList& Choose(const EffectRunKind& Kind) noexcept;
};

} // namespace tp::effect_lib
