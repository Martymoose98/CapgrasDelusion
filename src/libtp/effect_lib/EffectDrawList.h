#pragma once

#include <cstdint>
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
    float m_Detail[3];  // where the next picture of the texture is, and how much of it is seen; of a lit sprite its normal
    float m_Tangent[3]; // only for the shaders with a normal map, which are not built
    Vector4 m_Middle;   // of the four; w says where the sun's shadow comes from: 1 from its maps, -1 from the shadow volume
};

static_assert(offsetof(EffectVertex, m_Detail) == 40);
static_assert(offsetof(EffectVertex, m_Tangent) == 52);
static_assert(sizeof(EffectVertex) == 80);

/** @brief The shaders by ParticleRecord::m_Shader: those that are built. The names are ours. */
enum class EffectShader : uint32_t
{
    Plain = 0,
    Distortion = 2,
    Lit = 4, // and soft
    Soft = 6,
    SoftBlended = 10, // goes over from one picture of the texture into the next
};

/** @brief What sprites have to share to be drawn at one go. Retail packs it into a key of 64 bits and three bytes. */
struct EffectRunKind
{
    const eft::ResEfd* m_pFile = nullptr;
    int32_t m_Texture = -1; // in the file
    uint32_t m_Shader = 0;
    int32_t m_Blend = 0;
    int32_t m_DepthTest = 0;
    bool m_bClampsTexture = false;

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
    EffectDrawList m_Blended;    // PassEffectParticle
    EffectDrawList m_Distortion; // PassEffectDistortion

    void Clear(void) noexcept;
};

} // namespace tp::effect_lib
