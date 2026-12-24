#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

#include "game/CameraLever.h"
#include "game/CameraShakes.h"
#include "game/LerpParameter.h"
#include "libtp/math/KMath.h"

/** @brief What a camera of the Cavia side ends up with, for the renderer. */
struct CameraState
{
    tp::K_MATH::CVector m_Eye;
    tp::K_MATH::CVector m_Forward = { 0.0f, 0.0f, 1.0f };
    tp::K_MATH::CVector m_Up = { 0.0f, 1.0f, 0.0f };
    tp::K_MATH::CMatrix m_View;
    float m_VerticalFieldOfView = 0.0f; // radians
    float m_Near = 0.0f;
    float m_Far = 0.0f;

    tp::K_MATH::CMatrix GetProjection(float Aspect) const noexcept
    {
        return tp::K_MATH::MakeProjection(m_VerticalFieldOfView, Aspect, m_Near, m_Far);
    }
};

/**
 * @brief A camera. Class name from RTTI; retail's has 54 virtual functions, of which the title needs one. Its matrix looks along its
 * third column and has its left in the first.
 */
class CCamera
{
public:
    CCamera(void) = default;
    virtual ~CCamera(void) = default;

    CCamera(const CCamera&) = delete;
    CCamera& operator=(const CCamera&) = delete;

    /**
     * @brief Slot 7, every frame: works out the matrix and the field of view. Read at its caller, 0x1403459A0, which goes on with slots 8 to
     * 11; here each camera does all that in this one.
     */
    virtual void Calculate(bool IsActive, float Seconds) = 0;

    /** @brief Slots 13 and 14, when the manager changes to this camera and away from it. Read at their caller, 0x140343330. */
    virtual void OnActivate(void) {}
    virtual void OnDeactivate(void) {}

    const tp::K_MATH::CMatrix& GetMatrix(void) const noexcept { return m_Matrix; }
    float GetFieldOfView(void) const noexcept { return m_FieldOfView; }

    // 15 to 18: what the way from one camera to the next goes by. Without a target of its own it is what lies a metre ahead.
    virtual tp::K_MATH::CVector GetTarget(void) const noexcept;
    virtual float GetYaw(void) const noexcept { return GetYawOf(m_Matrix.GetColumn(tp::K_MATH::kForwardColumn)); }
    virtual float GetPitch(void) const noexcept { return GetPitchOf(m_Matrix.GetColumn(tp::K_MATH::kForwardColumn)); }
    virtual float GetDistance(void) const noexcept;

    /** @brief How the player's hands turn it, if a script lets them. */
    CameraLever& GetLever(void) noexcept { return m_Lever; }

    /** @brief The part of 0x140339830 (read) that every camera has after its own work. */
    void TurnByHand(const StickInput& Hands, const CameraLever::Range& Most, float Seconds) noexcept;

    /** @brief Whether a shake is worth it: not when what it looks at is further away. In 0x140640720 (read). */
    virtual bool IsNearEnoughToShake(float Farthest) const noexcept { return GetDistance() <= Farthest; }

    /** @brief The angles of a direction: 0x1406DBD30 and 0x1406DB8C0 (read at their callers); looking down is positive. */
    static float GetYawOf(const tp::K_MATH::CVector& Direction) noexcept;
    static float GetPitchOf(const tp::K_MATH::CVector& Direction) noexcept;

    /**
     * @brief Looks at a point from a distance. 0x1403405F0 (read): turned by the yaw about y, then by the pitch about its own x, then by
     * the roll about its own z, and moved back from the point along its third column.
     */
    static tp::K_MATH::CMatrix MakeOrbit(const tp::K_MATH::CVector& Point, float Yaw, float Pitch, float Roll, float Distance) noexcept;

protected:
    tp::K_MATH::CMatrix m_Matrix; // +0x10
    float m_FieldOfView = 0.0f;   // +0xA0, vertical, in radians

private:
    CameraLever m_Lever; // +0x120
};

/** @brief How the picture goes from one camera to the next. +0x120 of the manager. */
enum class CameraBlend : int32_t
{
    ByTarget = 0,    // what they look at, their angles and distances, while both move
    FromPicture = 2, // from where the picture was, which stays there; for the same camera, too
};

/**
 * @brief The cameras and which of them is shown. The object is at 0x1432E7A00 and has no type information, so the name is ours. Retail
 * can also split the picture; that is not built.
 */
class CameraManager
{
public:
    static CameraManager& GetInstance(void);

    /** @brief 0x140343230 (read at its callers). */
    void Add(CCamera& Camera);
    void Remove(CCamera& Camera) noexcept;

    /**
     * @brief Changes to a camera, at once or within some seconds. 0x140343330 (read), but for the moments in which the pause forbids it. A
     * scene that runs keeps its camera until that is at its end.
     */
    void SetActive(CCamera& Camera, float Seconds = 0.0f, CameraBlend Blend = CameraBlend::ByTarget);
    void SetActive(CCamera& Camera, const LerpOption& Option, CameraBlend Blend);
    bool IsActive(const CCamera& Camera) const noexcept { return m_pActive == &Camera; }

    /** @brief Whether it is still one of them; also for a camera that may be gone. */
    bool Has(const CCamera* pCamera) const noexcept { return std::find(m_Cameras.begin(), m_Cameras.end(), pCamera) != m_Cameras.end(); }

    const CCamera* GetActive(void) const noexcept { return m_pActive; }
    CCamera* GetActive(void) noexcept { return m_pActive; }

    bool IsChanging(void) const noexcept { return m_Weight.IsGoing(); }

    /** @brief The way from the camera before is at its end. In 0x1406E9840 (read). */
    void FinishChange(void) noexcept { m_Weight.Set(m_Weight.GetTarget()); }

    /** @brief What shakes the picture. Every camera of the game lets itself be shaken (+0x385). */
    CameraShakes& GetShakes(void) noexcept { return m_Shakes; }

    /** @brief The camera that was shown before, or null. */
    const CCamera* GetBefore(void) const noexcept { return m_pBefore; }

    /** @brief How such a way goes: slowly at both ends. In 0x140343330 and 0x140343650 (read). */
    static LerpOption MakeOption(float Seconds) noexcept;

    /** @brief A scene has its own near plane, cut by cut (+0x2C8 and +0x2CC, 0x14039C2E0, read). */
    void SetClipPlanes(float Near, float Far) noexcept { m_ClipPlanes = { Near, Far }; }

    /** @brief From now on those of the surroundings again. */
    void ResetClipPlanes(void) noexcept { m_ClipPlanes.reset(); }

    /** @brief Near and far, or nothing as long as those of the surroundings are right. */
    const std::optional<std::pair<float, float>>& GetClipPlanes(void) const noexcept { return m_ClipPlanes; }

    /**
     * @brief Whether the camera stays in front of walls: as a script says, and not for so many seconds. 0x14435AFC1 and 0x1432E7E24,
     * written in 0x1406F7440 and 0x1406F7470 (read); that they are asked together is inferred.
     */
    void SetCollides(bool Value) noexcept { m_bCollides = Value; }
    void SetSecondsWithoutWalls(float Value) noexcept { m_SecondsWithoutWalls = Value; }
    bool Collides(void) const noexcept { return m_bCollides && m_SecondsWithoutWalls <= 0.0f; }

    /** @brief What the player's hands ask of a camera with a lever (none: it stays straight), and how far that goes. Until the next one. */
    void SetHands(const std::optional<StickInput>& Hands, const CameraLever::Range& Most) noexcept
    {
        m_Hands = Hands;
        m_LeverRange = Most;
    }

    /** @brief Lets every camera work itself out and takes over the active one. 0x1403459A0 with 0x1403F1150 (read). */
    void Update(float Seconds);

    const CameraState& GetState(void) const noexcept { return m_State; }

    /** @brief The matrix of the picture, also between two cameras. 0x140345D10 (read). */
    const tp::K_MATH::CMatrix& GetMatrix(void) const noexcept { return m_Matrix; }

private:
    /** @brief The matrix and the view between two cameras. 0x140343D80 (measured in retail's code for both kinds). */
    void Blend(float Seconds) noexcept;

    static constexpr float kNear = 0.05f; // 0x140345EE0; the record "TITLE" of the environment has the same two
    static constexpr float kFar = 2500.0f;

    std::vector<CCamera*> m_Cameras; // +0x130
    CCamera* m_pActive = nullptr;    // +0x00, an index there
    CCamera* m_pBefore = nullptr;    // +0x04

    CameraBlend m_Blend = CameraBlend::ByTarget;                   // +0x120
    lerp_parameter<float> m_Weight = { 1.0f, 0.1f, 1e-3f, 1e-3f }; // +0x80, 1 when the active camera is all there is
    tp::K_MATH::CMatrix m_From;                                    // +0x10, the picture when the change began
    float m_ViewFrom = 0.0f;                                       // +0x50
    tp::K_MATH::CMatrix m_Matrix;                                  // +0x240
    float m_View = 0.0f;                                           // +0x2C0
    CameraShakes m_Shakes;                                         // +0x4D8
    std::optional<std::pair<float, float>> m_ClipPlanes;
    std::optional<StickInput> m_Hands;
    CameraLever::Range m_LeverRange;
    bool m_bCollides = true;
    float m_SecondsWithoutWalls = 0.0f;
    CameraState m_State;
};
