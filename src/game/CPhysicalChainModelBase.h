#pragma once

#include <array>
#include <memory>
#include <span>
#include <vector>

#include "game/CChainCollision.h"
#include "game/PhysicalChainTables.h"
#include "libtp/math/KMath.h"
#include "libtp/mot/Damping.h"

class CModelMotionManager;

/**
 * @brief A row of points on strings that swings: the older engine's hair, cloth and tails (docs/formats/swinging_bones.md). Class name from
 * RTTI (vtable 0x140B2EBE8 with its two functions for what it hangs on).
 */
class CPhysicalChainBase
{
public:
    explicit CPhysicalChainBase(const ChainRecord& Record);
    virtual ~CPhysicalChainBase(void) = default;

    /** @brief Wind at the start and at the end, blowing a little unevenly. 0x1403FD4E0 (read). */
    void AddWind(const tp::K_MATH::CVector& AtStart, const tp::K_MATH::CVector& AtEnd, float Unevenness) noexcept;

    /** @brief The whole row goes to another place as it is, and stands still. 0x1403FD710 (read). */
    void MoveTo(const tp::K_MATH::CVector& Root) noexcept;

    /** @brief The shapes of the next step. 0x1403FAE00 (read), which takes eight. */
    void SetCollisions(std::span<const CChainCollisionBase* const> Shapes) { m_Collisions.assign(Shapes.begin(), Shapes.end()); }

    // What the table of the models that differ sets, 0x140158A10 (read). Retail keeps the file's own values beside these.
    void SetPull(float Value) noexcept { m_Pull = Value; }
    void SetSpring(float Value) noexcept { m_Spring = Value; }
    void SetBounce(float Value) noexcept { m_Bounce = Value; }
    void SetWindResponse(float Value) noexcept { m_WindResponse = Value; }

    int32_t GetLinkCount(void) const noexcept { return static_cast<int32_t>(m_Links.size()); }

    /** @brief Where a point is, 0 to GetLinkCount(). */
    const tp::K_MATH::CVector& GetPoint(int32_t Index) const noexcept { return m_Points[static_cast<size_t>(Index)].m_Value; }
    const tp::K_MATH::CVector& GetVelocity(int32_t Link) const noexcept { return m_Links[static_cast<size_t>(Link)].m_Velocity.m_Value; }

protected:
    /** @brief One step from point to point. 0x1403FBFB0 (read). */
    void Integrate(float Seconds, const tp::K_MATH::CVector& Root) noexcept;

    /** @brief Slot 1: where a point is at rest, 0 to GetLinkCount(). */
    virtual tp::K_MATH::CVector GetRestPosition(int32_t Index) const noexcept = 0;

    /** @brief Slot 2: the turn of the joint at a point, for the limits. */
    virtual tp::K_MATH::CMatrix GetRestMatrix(int32_t Index) const noexcept = 0;

    /** @brief 0x1403FCAB0 (read): the points straight below each other. */
    void SetLengths(std::span<const float> Lengths, const tp::K_MATH::CVector& Root);
    void PlaceAtRest(const tp::K_MATH::CVector& Root) noexcept;

    float GetLength(int32_t Link) const noexcept { return m_Links[static_cast<size_t>(Link)].m_Length; }

    /** @brief Where the step has put a point; GetPoint is what is shown of it. */
    const tp::K_MATH::CVector& GetGoal(int32_t Index) const noexcept { return m_Points[static_cast<size_t>(Index)].m_Goal; }

private:
    /** @brief The link in front of a point. */
    struct Link
    {
        float m_Length;                                   // +0x10
        tp::mot::CDampNo<tp::K_MATH::CVector> m_Velocity; // +0x20, metres in 1/60 s; the goal is 0
    };

    bool HasLimits(void) const noexcept;
    bool ApplyLimits(int32_t Index, tp::K_MATH::CVector& Direction) const noexcept;
    void Collide(int32_t Index, tp::K_MATH::CVector& Place) noexcept;
    void Rebound(tp::K_MATH::CVector& Velocity, const tp::K_MATH::CVector& Normal) const noexcept;
    void KeepLengths(void) noexcept;

    std::vector<Link> m_Links;
    std::vector<tp::mot::CDampNo<tp::K_MATH::CVector>> m_Points; // +0x18: one more than links
    std::vector<const CChainCollisionBase*> m_Collisions;        // +0x90
    float m_Spring;                                              // +0x48, or +0x44
    float m_Bounce = 1.0f;                                       // +0x4C
    float m_Stretch;                                             // +0x50
    float m_PointRate;                                           // +0x54
    float m_WindResponse;                                        // +0x58
    float m_Pull;                                                // +0x64, or +0x60
    std::array<std::array<float, 2>, 3> m_Limits;                // +0x68
    float m_VelocityRate;
};

/**
 * @brief Such a chain on joints of a model. Class name from RTTI; retail makes objects of CPhysicalChainModelWithNew (vtable 0x140BA3050),
 * which only brings the memory.
 */
class CPhysicalChainModelBase final : public CPhysicalChainBase
{
public:
    /** @brief A chain of a model's table, or null if the skeleton does not have all its joints. 0x140404A70 with 0x1403FCC40 (read). */
    static std::unique_ptr<CPhysicalChainModelBase> Create(const ChainRecord& Record, CModelMotionManager& Manager);

    /** @brief One step, and the joints in the manager's pose are turned to the points. 0x1403FCFE0 (read). */
    void Update(float Seconds);

    /** @brief The points go to where they rest, and stand still. 0x1403FD390 (read). */
    void Reset(void) noexcept;

    /** @brief Held still: the row stays as it is and only goes along with the model. 0x1403FD810 (read). */
    void FollowModel(void) noexcept;

    /** @brief The joint that the chain begins with. */
    int32_t GetFirstJoint(void) const noexcept { return m_Joints.front(); }
    const ChainRecord& GetRecord(void) const noexcept { return m_Record; }

protected:
    tp::K_MATH::CVector GetRestPosition(int32_t Index) const noexcept override; // 0x1403FC8A0 (read)
    tp::K_MATH::CMatrix GetRestMatrix(int32_t Index) const noexcept override;   // 0x1403FCA00 (read)

private:
    CPhysicalChainModelBase(const ChainRecord& Record, CModelMotionManager& Manager, std::vector<int32_t> Joints);

    tp::K_MATH::CVector GetRoot(void) const noexcept;

    const ChainRecord& m_Record;                   // +0x220, in the model's file
    std::vector<int32_t> m_Joints;                 // +0x1B8
    CModelMotionManager& m_Manager;                // +0x1C0
    tp::mot::CDampNo<float> m_MotionShare{ 0.1f }; // +0x1D0: how much of the motion shows; nothing in the game raises it
};
