#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "libtp/effect_lib/CParticleStatus.h"
#include "libtp/effect_lib/EffectCurve.h"
#include "libtp/effect_lib/EffectDrawList.h"
#include "libtp/effect_lib/EffectRandom.h"
#include "libtp/effect_lib/EmtPlayer.h"

namespace tp::eft
{
class ResEfd;
}

namespace tp::effect_lib
{

class CEffect;
class CEffectMan;

/** @brief A cut through a stripe of the kind 4, from one edge to the other. */
struct TracePoints
{
    Vector4 m_First;
    Vector4 m_Second;
    int32_t m_Back = -1;    // below 0: one more at the stripe's head. 0 and more: in the place of the one so many before the newest
    int32_t m_Particle = 0; // by its number in the emitter
};

/**
 * @brief One emitter at work: its clock, its place, its particles. Class name from RTTI. Retail has a class for each kind and number of
 * particles (CEffectParts<CParticleStatus, 32> and so on), whose bodies are the same code over and over; ours takes the number at run time.
 */
class CEffectPartsBase
{
public:
    CEffectPartsBase(CEffect& Effect, CEffectMan& Manager, const eft::ResEfd& File, const eft::EmitterRecord& Emitter,
                     const eft::ParticleRecord& Particle, uint32_t Capacity);
    virtual ~CEffectPartsBase(void) = default;

    CEffectPartsBase(const CEffectPartsBase&) = delete;
    CEffectPartsBase& operator=(const CEffectPartsBase&) = delete;

    /** @brief Draws the random numbers of the emitter itself and sets its clock. 0x1408D1FC0 (read). */
    void Initialize(const CMatrix& Base);

    /**
     * @brief A frame. 0x1408193A0 (read).
     * @param bOnlyPlace moves the emitter and leaves the particles alone.
     * @return whether the emitter still lives; nobody asks.
     */
    bool Update(float Seconds, const CMatrix& Base, bool bOnlyPlace);

    /** @brief The effect begins again. 0x1408D5710 (read). */
    void Restart(const CMatrix& Base);

    /** @brief Bears no more. 0x140832740 (read). @param bNow what the particles started ends at once too. */
    void StopBirths(bool bNow);

    /** @brief Slot 15 and 16, for stripes between two points only. */
    virtual void SetTracePoints(const TracePoints&) {}
    virtual void SetTraceColors(const Vector4&, const Vector4&) {}

    /** @brief Starts the effects whose time has come. 0x1408D0380 for every particle (read). */
    void StartChildren(void);

    bool HasChildren(void) const noexcept;

    /** @brief Slot 20: meshes are drawn even if the effect is hidden. 0x14081B7C0 (read), which counts them; 0 for all others. */
    bool IsDrawnHidden(void) const noexcept { return m_Particle.m_Kind == eft::ParticleRecord::Kind_Model && m_Count > 0; }

    /** @brief Before Draw: the order of the particles, and how they fade near and far. 0x14082EB60 (read). */
    void SortByDistance(void);

    /** @brief Gives the particles to the lists of the frame. Slot 13 of the classes, with what 0x1408CDA90 does round it (read). */
    void Draw(const Vector4& EffectColor, EffectDrawLists& Lists);

    const eft::EmitterRecord& GetEmitter(void) const noexcept { return m_Emitter; }
    const eft::ParticleRecord& GetParticle(void) const noexcept { return m_Particle; }
    const eft::ResEfd& GetFile(void) const noexcept { return m_File; }
    const CEffect& GetEffect(void) const noexcept { return m_Effect; }
    const CMatrix& GetWorld(void) const noexcept { return m_World; }
    float GetTime(void) const noexcept { return m_Time; }
    uint32_t GetCount(void) const noexcept { return m_Count; }

    /** @brief How often the effect began again. */
    int32_t GetRestartCount(void) const noexcept { return m_RestartCount; }

    /** @brief How bright its lamp is at its distance from the camera, 0 to 1. Inlined in 0x1408CEA70 (read). */
    float GetLightShareAt(const Vector4& Place) const noexcept;

    /** @brief Calls Visit with every particle, in the order in which they are drawn. */
    template <typename Visitor>
    void ForEach(Visitor&& Visit) const
    {
        for (int32_t Index = m_Head; Index >= 0; Index = m_Storage[static_cast<size_t>(Index)].m_Next)
        {
            Visit(m_Storage[static_cast<size_t>(Index)]);
        }
    }

    /** @brief A curve of the file by its number, 1 for none. */
    float EvaluateOrOne(int32_t Curve, const CurvePlace& Place) const noexcept;

    /** @brief The matrix of a particle in the world. */
    CMatrix GetParticleWorld(const CParticleStatus& Particle) const noexcept;

protected:
    /** @brief A part of a texture; left and right are exchanged when it is mirrored. */
    struct TextureArea
    {
        float m_Left;
        float m_Top;
        float m_Right;
        float m_Bottom;
    };

    /** @brief The picture a particle shows, the one that follows, and how much of that is seen already. */
    struct TexturePlace
    {
        TextureArea m_Now;
        TextureArea m_Next;
        float m_NextShare;
    };

    /** @brief 0x1408D12A0 (read). */
    Vector4 GetParticleColor(const CParticleStatus& Particle, const CurvePlace& Place) const noexcept;

    /** @brief 0x1408D1870 and 0x1408D1C40 (read). */
    TexturePlace GetTexturePlace(const CParticleStatus& Particle) const noexcept;

    /** @brief What a kind of particles has on top of the others. Slot 11 of the classes, behind the birth. */
    virtual void OnBorn(CParticleStatus&) {}

    /** @brief Slot 3: after a particle has moved. */
    virtual void OnMoved(CParticleStatus&, float) {}

    /** @brief Slot 13: the particles as sprites, 0x1408040E0 (read), in its parts. @param EffectColor with the emitter's own opacity. */
    virtual void DrawParticles(const Vector4& EffectColor, const EffectRunKind& Kind, EffectDrawList& List);

    /** @brief Sprites and crosses are born by one function (0x1407FD9F0, read), the others by one of their own. */
    bool IsMadeOfSprites(void) const noexcept
    {
        return m_Particle.m_Kind == eft::ParticleRecord::Kind_Sprite || m_Particle.m_Kind == eft::ParticleRecord::Kind_Cross;
    }

    /** @brief The number of a particle's place in the storage. */
    size_t GetIndex(const CParticleStatus& Particle) const noexcept { return static_cast<size_t>(&Particle - m_Storage.data()); }

    /** @brief How much of a sprite in space is seen by the angle at which the camera sees it. */
    float GetFacingOpacity(const CMatrix& Transform) const noexcept;

    /** @brief The size of the effect, times the curves for width and height if they count: x and y. */
    Vector4 GetSpriteScale(const CurvePlace& Place) const noexcept;

    /** @brief A quad without a second picture or normals. */
    struct Quad
    {
        Vector4 m_Places[4]; // left below, left above, right below, right above
        Vector4 m_Colors[4]; // of the same corners
        TextureArea m_Area;
    };

    /** @brief 0x1407FEE80, 0x140800BA0 and 0x140800950 (read). */
    void AddQuad(const Quad& Source, const EffectRunKind& Kind, EffectDrawList& List) const;

    /** @brief The textures of a particle, for its run: one, two or four, by the shader. */
    std::array<int32_t, EffectRunKind::kMaxTextures> GetTextures(const CParticleStatus& Particle) const noexcept;

    /** @brief Gives a quad the emitter's kind of surface, as the G-buffer counts them. 0x140834AB0 (read): 0 is 1, 1 is 11, others 0. */
    void SetSurface(EffectVertex (&Corners)[EffectDrawList::kCornerCount]) const noexcept;

private:
    /** @brief Where an effect starts that a particle bears: as the sprite stands on the screen. 0x1408CFEA0 (read). */
    CMatrix GetChildTransform(const CParticleStatus& Particle) const;

    /** @brief A particle of the free list, at the end of the list or its start. 0x1407FC470, 0x1407FC640 (read). Null if all are out. */
    CParticleStatus* Take(void);

    /** @brief Back to the end of the free list. 0x14082A310 (read). */
    void GiveBack(CParticleStatus& Particle);

    /** @brief Those that are born at once. 0x1408D0B50 (read). @param Age how long ago that was. */
    void Bear(const CMatrix& World, float Age);

    /** @brief One of them, or null if there are too many. 0x1407FD9F0 (read). */
    CParticleStatus* Create(const CMatrix& World, int32_t Number, float Age);

    /** @brief 0x1408D27D0 (read), in its parts. */
    void InitializeParticle(CParticleStatus& Particle, const CMatrix& World, int32_t Number, float Age);
    Vector4 InitializeSpeedAndRotation(CParticleStatus& Particle, CMatrix& Direction, float Number);
    void InitializePlace(CParticleStatus& Particle, const CMatrix& Direction, float Number);
    void ApplyBirthFrame(CParticleStatus& Particle);
    void InitializeTurning(CParticleStatus& Particle);
    void InitializeLife(CParticleStatus& Particle, float Age);
    void InitializeLook(CParticleStatus& Particle);
    void TurnByAge(CParticleStatus& Particle, float Age);

    /** @brief A place in the volume of births. 0x1408D1D70 (read). */
    Vector4 DrawPlace(void);

    /** @brief Base with a random part for each of x, y and z whose limit is above 0. Inlined in 0x1408D27D0 (read). */
    Vector4 DrawAround(const Vector4& Base, const Vector4& Limit);

    /** @brief The three numbers are drawn whatever the limits are, z first. Inlined in 0x1408D27D0 (read). */
    Vector4 DrawSpread(const Vector4& Limit);

    /** @brief 0x1408D48E0 (read), in its parts. */
    void UpdateParticle(CParticleStatus& Particle, float Seconds);
    Vector4 GetSpeed(CParticleStatus& Particle, const CurvePlace& Place, float Seconds);
    void TurnParticle(CParticleStatus& Particle, const CurvePlace& Place, const Vector4& Speed, float Seconds);
    void PushParticle(CParticleStatus& Particle, const CurvePlace& Place, const Vector4& Position, Vector4& Speed, float Seconds);

    /**
     * @brief How strongly the emitter's point pulls at this place, or pushes away from it. 0x1408CD5E0 with the numbers that
     *        0x1408CF7E0 sets (both read). Retail can turn the pull about the upright as well; an emitter never asks for that.
     */
    Vector4 GetPull(const Vector4& Position) const noexcept;

    /** @brief The wind of the scene. In 0x1408D48E0 (read). */
    void BlowParticle(CParticleStatus& Particle, const CurvePlace& Place, Vector4& Speed, float Seconds) const;

    /** @brief The speed after its curves. Inlined in 0x1408D48E0 and 0x1408D1110 (read). */
    Vector4 ApplySpeedCurves(Vector4 Speed, const CurvePlace& Place) const noexcept;

    /** @brief @return whether the particle's time is over. */
    bool AgeParticle(CParticleStatus& Particle);
    void UpdatePlace(float Seconds, const CMatrix& Base);
    void UpdatePath(float Seconds);
    void UpdateBirths(const CMatrix& Base);

    /**
     * @brief New particles for the next picture alone, on a smooth curve through the last places of the effect: the older the place, the
     * older the particle. They go on after the emitter was stopped, in retail too. In 0x1408193A0 (read).
     */
    void BearAlongWay(void);

    /** @brief All births that were due since the last one, along the way that the emitter went in this frame. In 0x1408193A0 (read). */
    void BearOnTheWay(float Distance);

    /** @brief A particle for every node of an animation, where the node is in the first frame. In 0x1408D0B50 (read). */
    void BearAtNodes(const CMatrix& World, float Age);

    /** @brief Puts the list in the order of the distances. 0x140831B00 and 0x140828520 (read). */
    void Sort(void);

    /** @brief 0 to 1: grows between the first two distances and goes down between the others; what is not above 0 does not count. */
    static float FadeByDistance(float SquaredDistance, float NearFrom, float NearTo, float FarFrom, float FarTo) noexcept;

    /** @brief How much of a particle is seen at a distance from the camera, 0 to 255. Inlined in 0x14082EB60 (read). */
    uint8_t GetOpacityAt(float SquaredDistance) const noexcept;

    /** @brief The place of the emitter while it is drawn, if it turns to the camera. 0x1408CD320 (read). */
    CMatrix GetFacingWorld(void) const;

    void DrawSprites(Vector4 EffectColor, EffectDrawLists& Lists);

    /** @brief Turned about its own z towards the camera, and z made its upright: Facing_SpaceAxis. 0x140801360 (read). */
    CMatrix TurnAboutAxis(const CMatrix& World) const;

    /** @brief The opacity of the emitter by its own time. */
    float GetEmitterOpacity(void) const noexcept;
    /** @brief How much of a cycle has passed for a texture that flows, from 0 to 1. 0x1408D0790 (read). */
    float GetFlowPhase(const CParticleStatus& Particle) const noexcept;
    void DrawSprite(CParticleStatus& Particle, const Vector4& EffectColor, EffectRunKind Kind, EffectDrawList& List);
    CMatrix GetSpriteTransform(const CParticleStatus& Particle, bool bBillboard) const;

    /** @brief Slot 13 of the meshes: 0x140822B50 with 0x140803A40 (read), its place and its colour. */
    void DrawModels(Vector4 EffectColor, EffectDrawLists& Lists);

    /** @brief The angle on the screen at which it flies; with 0x1408D1110 (read). */
    float GetSpeedAngle(const CParticleStatus& Particle, const CurvePlace& Place) const noexcept;

    /** @brief Whether the record names a part of the texture; else a little less than the whole is shown. In 0x1408D1FC0 (read). */
    bool HasTextureArea(void) const noexcept;

    /** @brief The picture number Step. 0x1408D1910 (read). */
    TextureArea GetTextureArea(const CParticleStatus& Particle, int32_t Step) const noexcept;

    /** @brief Seconds until the next birth. 0x1408CFD60 (read). @param Distance of the effect from the camera. */
    float DrawInterval(float Distance);

    /** @brief How much of the births is left at a distance, 1 to 0. 0x1408CFD10 (read). */
    float GetShareLeft(float Distance) const noexcept;
    bool IsReducedByDistance(void) const noexcept;
    float GetCameraDistance(const CMatrix& Matrix) const noexcept;
    float GetScaleOfTime(void) const noexcept;
    EffectRandom& GetRandom(void) const noexcept;

protected:
    const eft::CurveRecord* GetCurve(int32_t Index) const noexcept;

    CEffect& m_Effect;
    CEffectMan& m_Manager;
    const eft::ResEfd& m_File;
    const eft::EmitterRecord& m_Emitter;
    const eft::ParticleRecord& m_Particle;
    CEmtPlayer m_Animation;

    bool m_bFirstBirth = true;     // +0x0C
    bool m_bBears = true;          // +0x0D
    bool m_bIsHidden = false;      // by its animation
    int32_t m_BirthCount = 0;      // +0x10
    int32_t m_RestartCount = 0;    // +0x14
    float m_Time = 0.0f;           // +0x18
    float m_NextBirth = -1.0f;     // +0x1C, below 0: none
    Vector4 m_SelfTurning;         // +0x60, in a second
    Vector4 m_SelfSpeed;           // +0x70
    float m_DirectionXTurning = 0.0f; // +0x80
    float m_DirectionYTurning = 0.0f; // +0x84
    Vector4 m_PathAngles;          // +0xA0
    CMatrix m_PathTransform;       // +0xB0
    CMatrix m_Local;               // +0xF0, m_World without the effect's own place
    CMatrix m_World;               // +0x130
    CMatrix m_ToLocal;             // +0x170, for directions
    CMatrix m_LastWorld;           // +0x1B0

    std::vector<CParticleStatus> m_Storage;
    int32_t m_Head = -1;
    int32_t m_Tail = -1;
    int32_t m_FreeHead = -1;
    int32_t m_FreeTail = -1;
    uint32_t m_Count = 0;
    bool m_bHasMoved = false; // +0x3E0, only for meshes: a particle has been moved since the last one was born or drawn
};

} // namespace tp::effect_lib
