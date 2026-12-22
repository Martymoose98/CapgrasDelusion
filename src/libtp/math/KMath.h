#pragma once

/**
 * @brief The mathematics of the Cavia side. The namespace, CVector and CMatrix are retail's (RTTI); everything in them that is not
 * marked with an address is ours.
 */
namespace tp::K_MATH
{

struct CVector
{
    float m_X = 0.0f;
    float m_Y = 0.0f;
    float m_Z = 0.0f;
};

/** @brief A rotation, in the order in which files store it. The name is ours. */
struct CQuaternion
{
    float m_X = 0.0f;
    float m_Y = 0.0f;
    float m_Z = 0.0f;
    float m_W = 1.0f;
};

/**
 * @brief 4 x 4 floats, row after row, for column vectors: the translation is in the fourth column. The world is right-handed, y up.
 * Read in 0x1403405F0 and 0x1400F19B0.
 */
struct CMatrix
{
    float m_Rows[4][4] = { { 1.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 1.0f } };

    CVector GetColumn(int Column) const noexcept { return { m_Rows[0][Column], m_Rows[1][Column], m_Rows[2][Column] }; }

    void SetColumn(int Column, const CVector& Value) noexcept
    {
        m_Rows[0][Column] = Value.m_X;
        m_Rows[1][Column] = Value.m_Y;
        m_Rows[2][Column] = Value.m_Z;
    }
};

static constexpr int kTranslationColumn = 3;

CVector operator+(const CVector& Left, const CVector& Right) noexcept;
CVector operator-(const CVector& Left, const CVector& Right) noexcept;
CVector operator*(const CVector& Left, float Factor) noexcept;

CMatrix operator*(const CMatrix& Left, const CMatrix& Right) noexcept;

/** @brief Vector turned by Rotation. 0x14003FDF0 (read). */
CVector Rotate(const CQuaternion& Rotation, const CVector& Vector) noexcept;

/** @brief Position * Rotation * Scale. Inlined in 0x1400F19B0 (read). */
CMatrix MakeTransform(const CVector& Position, const CQuaternion& Rotation, float Scale) noexcept;

/** @brief Turns by the three angles of Euler, in radians: about x first, then y, then z. 0x1408CBC00 (read). */
CQuaternion MakeRotation(const CVector& Angles) noexcept;

/** @brief From one rotation to another on the shorter way, Passed from 0 to 1. 0x14010ABD0 (read). */
CQuaternion Slerp(const CQuaternion& From, const CQuaternion& To, float Passed) noexcept;

/** @brief Turns by an angle in radians about one of the three axes. */
CMatrix MakeRotationX(float Angle) noexcept;
CMatrix MakeRotationY(float Angle) noexcept;
CMatrix MakeRotationZ(float Angle) noexcept;

/**
 * @brief The inverse of a matrix whose fourth row is 0 0 0 1. 0x140341E60 (read): one whose determinant is below 1e-7 gives the
 * identity.
 */
CMatrix Inverse(const CMatrix& Matrix) noexcept;

/** @brief Right-handed, depth 0 at Near and 1 at Far, w = -z. 0x1403F15F0 (read), which works out the cotangent itself. */
CMatrix MakeProjection(float VerticalFieldOfView, float Aspect, float Near, float Far) noexcept;

/** @brief The inverse of what MakeProjection makes. Ours; Inverse is for matrices that place something. */
CMatrix InverseProjection(const CMatrix& Projection) noexcept;

} // namespace tp::K_MATH
