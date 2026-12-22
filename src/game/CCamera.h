#pragma once

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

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

protected:
    /**
     * @brief Looks at a point from a distance. 0x1403405F0 (read): turned by the yaw about y, then by the pitch about its own x, then by
     * the roll about its own z, and moved back from the point along its third column.
     */
    static tp::K_MATH::CMatrix MakeOrbit(const tp::K_MATH::CVector& Point, float Yaw, float Pitch, float Roll, float Distance) noexcept;

    tp::K_MATH::CMatrix m_Matrix; // +0x10
    float m_FieldOfView = 0.0f;   // +0xA0, vertical, in radians
};

/**
 * @brief The cameras and which of them is shown. The object is at 0x1432E7A00 and has no type information, so the name is ours. Retail
 * can also blend from one camera to the next, shake, and split the picture; that is not built.
 */
class CameraManager
{
public:
    static CameraManager& GetInstance(void);

    /** @brief 0x140343230 (read at its callers). */
    void Add(CCamera& Camera);
    void Remove(CCamera& Camera) noexcept;

    /** @brief Changes to a camera at once. 0x140343330 without its blend (read). */
    void SetActive(CCamera& Camera);
    bool IsActive(const CCamera& Camera) const noexcept { return m_pActive == &Camera; }

    /** @brief A scene has its own near plane, cut by cut (+0x2C8 and +0x2CC, 0x14039C2E0, read). */
    void SetClipPlanes(float Near, float Far) noexcept { m_ClipPlanes = { Near, Far }; }

    /** @brief From now on those of the surroundings again. */
    void ResetClipPlanes(void) noexcept { m_ClipPlanes.reset(); }

    /** @brief Near and far, or nothing as long as those of the surroundings are right. */
    const std::optional<std::pair<float, float>>& GetClipPlanes(void) const noexcept { return m_ClipPlanes; }

    /** @brief Lets every camera work itself out and takes over the active one. 0x1403459A0 with 0x1403F1150 (read). */
    void Update(float Seconds);

    const CameraState& GetState(void) const noexcept { return m_State; }

    /** @brief The matrix of the active camera as it was last worked out. 0x140345D10 (read), but for its blend. */
    tp::K_MATH::CMatrix GetMatrix(void) const noexcept { return m_pActive != nullptr ? m_pActive->GetMatrix() : tp::K_MATH::CMatrix(); }

private:
    static constexpr float kNear = 0.05f; // 0x140345EE0; the record "TITLE" of the environment has the same two
    static constexpr float kFar = 2500.0f;

    std::vector<CCamera*> m_Cameras; // +0x130
    CCamera* m_pActive = nullptr;    // +0x00, an index there
    std::optional<std::pair<float, float>> m_ClipPlanes;
    CameraState m_State;
};
