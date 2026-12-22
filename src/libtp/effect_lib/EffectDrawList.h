#pragma once

#include <cstdint>
#include <span>
#include <vector>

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
    float m_NextTexture[2]; // the picture after this one,
    float m_NextShare;      // and how much of it is seen
    float m_Normal[3];
    Vector4 m_Middle; // of the four; w, 1 or -1, turns the light round
};

static_assert(offsetof(EffectVertex, m_NextTexture) == 40);
static_assert(offsetof(EffectVertex, m_Normal) == 52);
static_assert(sizeof(EffectVertex) == 80);

/** @brief The shaders by ParticleRecord::m_Shader: those that a level uses. The names are ours. */
enum class EffectShader : uint32_t
{
    Plain = 0,
    Distortion = 2,
    Lit = 4,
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
};

/** @brief A lamp of an effect: a flame's light. It shines like the lamps of the level (0x140837D39, read). */
struct EffectLight
{
    Vector4 m_Position;
    Vector4 m_Color;
    float m_Intensity = 0.0f;
    float m_Range = 0.0f;
};

/** @brief All that the effects give to a frame. */
struct EffectDrawLists
{
    static constexpr size_t kMaxLights = 624; // in 0x140827C90

    float m_FadeStart = 10000.0f; // metres from the camera: from here on every sprite is seen less and less
    float m_FadeEnd = 50000.0f;
    std::vector<EffectLight> m_Lights;
    std::vector<EffectModel> m_Models; // with the scene's meshes
    EffectDrawList m_Blended;    // PassEffectParticle
    EffectDrawList m_Distortion; // PassEffectDistortion

    void Clear(void) noexcept;
};

} // namespace tp::effect_lib
