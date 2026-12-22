#pragma once

#include <array>
#include <memory>
#include <vector>

#include "libtp/effect_lib/CEffectPartsBase.h"
#include "libtp/effect_lib/CRingBuff.h"
#include "libtp/effect_lib/EffectDrawList.h"

namespace tp::effect_lib
{

/**
 * @brief An effect at work: up to 16 emitters, one clock, two seeds. Retail's has no type information of its own (the handles name a
 * CEffectHandleBase); the name CEffect is inferred from its neighbours. The offsets are retail's.
 */
class CEffect
{
public:
    /**
     * @brief Makes the emitters and draws their first numbers. 0x1407F9A30 (read).
     * @param Seed the manager's. Retail keeps one for the whole program and moves it on here once or twice.
     */
    CEffect(CEffectMan& Manager, const eft::ResEfd& File, const eft::EffectRecord& Record, const CMatrix& Transform, CEffectHandle Handle,
            CEffectHandle Parent, EffectRandom& Seed);

    CEffect(const CEffect&) = delete;
    CEffect& operator=(const CEffect&) = delete;

    /** @brief A frame. 0x1408CDFA0 (read). */
    void Update(float Seconds);

    /** @brief Starts the effects that particles bear. 0x1408CD940 (read). */
    void StartChildren(void);

    /** @brief Nothing more is born and the effect fades; with bNow it is gone. 0x1408CF610 (read). */
    void Stop(bool bNow);

    /** @brief 0x1408CF830 (read): some effects take the place only. */
    void SetTransform(const CMatrix& Transform);

    /** @brief The size of the whole. 0x1408CFA20 (read). */
    void SetScale(const Vector4& Scale) noexcept { m_Scale = Scale; }

    /** @brief The next cut of its stripes between two points, once a frame. 0x1408CFB20 (read). */
    void SetTracePoints(const TracePoints& Points);

    /** @brief What the colours at the two edges of those stripes are multiplied by. 0x1408CFBC0 (read). */
    void SetTraceColors(const Vector4& First, const Vector4& Second);

    float GetSpeed(void) const noexcept { return m_Speed; }
    void SetSpeed(float Speed) noexcept { m_Speed = Speed < 0.0f ? 0.0f : Speed; }
    void SetColor(const Vector4& Color) noexcept { m_Color = Color; }

    /** @brief Takes size, colour and speed of what started it. 0x1408CD980 (read), but for the light, which is not built. */
    void Inherit(const CEffect& Parent) noexcept;

    /** @brief 0x1408CF4B0 (read). */
    bool IsLooping(void) const noexcept;

    /** @brief Whether it only fades. */
    bool IsStopped(void) const noexcept { return m_FadeTime >= 0.0f; }

    bool IsFinished(void) const noexcept { return m_FramesLeft >= 0; }

    /** @brief Counts the frames after the end. 0x1408CD910 (read). @return whether it can go. */
    bool CountDown(void) noexcept;

    /** @brief A scene can hide one that goes on. +0x9E, and +0x210 says that somebody has set it (both read in 0x140397930). */
    void SetShown(bool Value) noexcept { m_bIsShown = Value; }
    bool IsShown(void) const noexcept { return m_bIsShown; }

    /** @brief Whether the camera can see it: not too far away, and its sphere in the picture. In 0x1407FE7D0 (read). */
    bool IsSeen(void) const noexcept;

    /** @brief The depth by which the effects are put in order, below 0 in front of the camera. 0x1408CFC50 (read). */
    float GetSortDepth(void) const noexcept;

    /**
     * @brief Sorts the particles and gives them to the lists of the frame. 0x1408CDA90 (read).
     * @param bHidden the camera cannot see it. Then, as when it has faded away, only its meshes go on, for which the scene decides.
     */
    void Draw(EffectDrawLists& Lists, bool bHidden);

    /** @brief The lamps of its emitters, as they shine now. 0x1408CEA70 (read). */
    void AddLights(std::vector<EffectLight>& Lights) const;

    /** @brief Colour and opacity of the whole, with the fading at its end. */
    Vector4 GetColor(void) const noexcept;

    const Vector4& GetScale(void) const noexcept { return m_Scale; }
    const CMatrix& GetTransform(void) const noexcept { return m_Transform; }

    /** @brief Where it was. 0x1408CF2A0 (read). @param Number of its frames since then, 0 for the last one; there are 34. */
    const Vector4& GetLastPlace(uint32_t Number) const noexcept;

    const eft::EffectRecord& GetRecord(void) const noexcept { return m_Record; }
    const std::array<std::unique_ptr<CEffectPartsBase>, eft::EffectRecord::kEmitterCount>& GetParts(void) const noexcept { return m_Parts; }
    CEffectHandle GetHandle(void) const noexcept { return m_Handle; }
    CEffectHandle GetParent(void) const noexcept { return m_Parent; }
    EffectRandom& GetRandom(void) noexcept { return m_Random; }
    float GetTime(void) const noexcept { return m_Time; }
    float GetRealTime(void) const noexcept { return m_RealTime; }
    int32_t GetNoisePhase(void) const noexcept { return static_cast<int32_t>(m_NoisePhase); }
    bool HasChildren(void) const noexcept { return m_bHasChildren; }

    /** @brief Until it was drawn once no time passes for it, so that its first picture is that of its start. */
    bool IsNew(void) const noexcept { return m_bIsNew; }
    void SetDrawn(void) noexcept { m_bIsNew = false; }

    /** @brief Started by the game, or by a particle as if it were. */
    bool IsRoot(void) const noexcept { return m_bIsRoot; }
    void SetRoot(void) noexcept { m_bIsRoot = true; }

private:
    /** @brief One of the fixed seeds, or the manager's. Inlined in 0x1407F9A30 (read). */
    void ChooseCommonSeed(const eft::ResEfd& File, EffectRandom& Seed);
    void Kill(void) noexcept;

    void AddLight(const CEffectPartsBase& Parts, std::vector<EffectLight>& Lights) const;

    /** @brief How much of it is seen at its distance from the camera. Inlined in 0x1408CDA90 (read). */
    float GetOpacityByDistance(void) const noexcept;
    bool IsRunning(void) const noexcept { return m_FadeTime < 0.0f; }

    CEffectMan& m_Manager;
    const eft::EffectRecord& m_Record;    // +0x508
    float m_FadeTime = -1.0f;             // +0x4C, seconds since it was stopped
    float m_Time = 0.0f;                  // +0x50
    float m_RealTime = 0.0f;              // +0x54, not touched by its speed
    float m_Speed = 1.0f;                 // +0x60
    float m_OwnSpeed = 1.0f;              // +0x64, drawn at the start
    CMatrix m_Transform;                  // +0x70
    CRingBuff m_LastPlaces;               // +0xB8, one for every frame
    float m_Opacity = 1.0f;               // +0x300
    Vector4 m_Color = { 1.0f, 1.0f, 1.0f, 1.0f }; // +0x310
    Vector4 m_Scale = { 1.0f, 1.0f, 1.0f, 1.0f }; // +0x4E0
    int32_t m_FramesLeft = -1;            // +0x500, 0 or more once it is over
    std::array<std::unique_ptr<CEffectPartsBase>, eft::EffectRecord::kEmitterCount> m_Parts; // +0x590
    bool m_bIsShown = true;               // +0x9E
    bool m_bIsNew = true;                 // +0x611
    bool m_bHasChildren = false;          // +0x619
    bool m_bIsRoot = false;               // +0x61A
    EffectRandom m_Random;                // +0x678, the one in use
    uint32_t m_CommonSeed = 0;            // +0x67C, of the emitters that ask for it
    uint32_t m_OwnSeed = 0;               // +0x680, of the others
    uint32_t m_NoisePhase = 0;            // +0x684
    CEffectHandle m_Handle;               // +0x30
    CEffectHandle m_Parent;               // +0x40
};

} // namespace tp::effect_lib
