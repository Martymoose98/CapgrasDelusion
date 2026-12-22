#pragma once

#include <cstdint>
#include <span>

#include "libtp/gx/MeshHead.h"
#include "libtp/math/KMath.h"

namespace tp::gx
{

/** @brief What takes a vertex from the model at rest to its place in the world, as the shaders take it: without the fourth row, 0 0 0 1. */
struct SkinMatrix
{
    float m_Rows[3][4];
};

static_assert(sizeof(SkinMatrix) == 48);

/**
 * @brief Brings the bones of whatever moves a model to the bones that its mesh follows. Class name from RTTI; the names of the functions
 * are ours. Retail's binder also holds the mesh and writes into its buffer; ours writes where it is told to.
 */
class IMotionBinder
{
public:
    virtual ~IMotionBinder(void) = default; // slot 5

    /** @brief Slot 0: finds the mesh's bones. False if one is missing; the mesh is moved without it. */
    virtual bool Bind(const tpGxMeshHead& Mesh) = 0;

    /** @brief Slot 1: a matrix for every skin bone of the mesh, the identity for a missing one. */
    virtual void Update(std::span<SkinMatrix> Bones) = 0;

    /** @brief Slot 2: a bone of the skeleton by its name, or -1. */
    virtual int32_t FindBone(const char* Name) const noexcept = 0;

    /** @brief Slot 3: the matrix of a bone of the skeleton, as the last Update left it. */
    virtual K_MATH::CMatrix GetBoneMatrix(int32_t Bone) const noexcept = 0;

    /** @brief Slot 4. */
    virtual int32_t GetBoneCount(void) const noexcept = 0;
};

} // namespace tp::gx
