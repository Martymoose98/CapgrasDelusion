#pragma once

#include <array>
#include <memory>

#include "game/PhysicalChainTables.h"
#include "libtp/math/KMath.h"

class CModelMotionManager;

/**
 * @brief A shape that keeps the older engine's swinging chains out. It is made anew from the pose in every step. Class name from RTTI, as
 * are the three below.
 */
class CChainCollisionBase
{
public:
    virtual ~CChainCollisionBase(void) = default;

    /**
     * @brief Whether the link from From to End is in the way, and then moves End out of it so that the link keeps its Length. Normal is the
     * way out of the shape.
     */
    virtual bool Test(const tp::K_MATH::CVector& From, float Length, tp::K_MATH::CVector& End,
                      tp::K_MATH::CVector& Normal) const noexcept = 0;

    /** @brief A shape as the pose has it now, or null if its joint is not there. 0x140404DB0 (read). */
    static std::unique_ptr<CChainCollisionBase> Create(const ChainShapeRecord& Record, const CModelMotionManager& Manager);

    /** @brief The same with the joints' numbers known; without an OtherJoint, kNoBone. 0x140404F20 (read). */
    static std::unique_ptr<CChainCollisionBase> Create(ChainShapeRecord::Kind Kind, int32_t Joint, int32_t OtherJoint,
                                                       const tp::K_MATH::CVector& Offset, const std::array<float, 3>& Size,
                                                       const CModelMotionManager& Manager);
};

/** @brief Vtable 0x140BA3038. */
class CChainCollisionSphere final : public CChainCollisionBase
{
public:
    CChainCollisionSphere(const tp::K_MATH::CVector& Center, float Radius) noexcept : m_Center(Center), m_Radius(Radius) {}

    /** @brief 0x1403FB5F0 (read). */
    bool Test(const tp::K_MATH::CVector& From, float Length, tp::K_MATH::CVector& End, tp::K_MATH::CVector& Normal) const noexcept override;

private:
    tp::K_MATH::CVector m_Center; // +0x10
    float m_Radius;               // +0x20
};

/** @brief Vtable 0x140BA3020. */
class CChainCollisionCapsule final : public CChainCollisionBase
{
public:
    CChainCollisionCapsule(const tp::K_MATH::CVector& Begin, const tp::K_MATH::CVector& End, float Radius) noexcept
        : m_Begin(Begin), m_End(End), m_Radius(Radius)
    {
    }

    /** @brief 0x1403FB330 (read). */
    bool Test(const tp::K_MATH::CVector& From, float Length, tp::K_MATH::CVector& End, tp::K_MATH::CVector& Normal) const noexcept override;

private:
    tp::K_MATH::CVector m_Begin; // +0x10
    tp::K_MATH::CVector m_End;   // +0x20
    float m_Radius;              // +0x30
};

/** @brief A box whose y axis goes from Bottom to Top. Vtable 0x140BA3008. */
class CChainCollisionBox final : public CChainCollisionBase
{
public:
    /** @brief Side: a direction that the x axis is square to. 0x1403FBC10 (read). */
    CChainCollisionBox(const tp::K_MATH::CVector& Side, const tp::K_MATH::CVector& Top, const tp::K_MATH::CVector& Bottom,
                       const tp::K_MATH::CVector& HalfSize) noexcept;

    /** @brief 0x1403FAFF0 (read). */
    bool Test(const tp::K_MATH::CVector& From, float Length, tp::K_MATH::CVector& End, tp::K_MATH::CVector& Normal) const noexcept override;

private:
    tp::K_MATH::CMatrix m_Matrix;   // +0x10
    tp::K_MATH::CVector m_HalfSize; // +0x50
};
