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

    bool operator==(const CVector&) const noexcept = default;
};

/** @brief A rotation, in the order in which files store it. The name is ours. */
struct CQuaternion
{
    float m_X = 0.0f;
    float m_Y = 0.0f;
    float m_Z = 0.0f;
    float m_W = 1.0f;

    bool operator==(const CQuaternion&) const noexcept = default;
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

/** @brief Actors and cameras have their left in the first column and look along the third. */
/** @brief What the engine takes for 0 when it divides or compares, 0x140D4F018. The float type's own epsilon is a little more. */
inline constexpr float kEpsilon = 1e-7f;

static constexpr int kLeftColumn = 0;
static constexpr int kUpColumn = 1;
static constexpr int kForwardColumn = 2;
static constexpr int kTranslationColumn = 3;

CVector operator+(const CVector& Left, const CVector& Right) noexcept;
CVector operator-(const CVector& Left, const CVector& Right) noexcept;
CVector operator*(const CVector& Left, float Factor) noexcept;

float DotProduct(const CVector& Left, const CVector& Right) noexcept;
float GetLength(const CVector& Vector) noexcept;

/** @brief The vector with length 1; one without a length stays as it is. */
CVector GetDirection(const CVector& Vector) noexcept;

/** @brief 0x1400E5B70 and, for the older engine, 0x140054730 (read). */
CMatrix operator*(const CMatrix& Left, const CMatrix& Right) noexcept;

/** @brief The turn of Right, then that of Left. Inlined in 0x140844AD0 (read). */
CQuaternion operator*(const CQuaternion& Left, const CQuaternion& Right) noexcept;

/** @brief The way from one point to another, Passed from 0 to 1. */
CVector Lerp(const CVector& From, const CVector& To, float Passed) noexcept;

/** @brief The cosine of half the angle between two rotations; below 0 the other sign of one of them is the shorter way. */
float Dot(const CQuaternion& Left, const CQuaternion& Right) noexcept;

/** @brief Vector turned by Rotation. 0x14003FDF0 (read). */
CVector Rotate(const CQuaternion& Rotation, const CVector& Vector) noexcept;

/** @brief A point moved by a matrix whose fourth row is 0 0 0 1. */
CVector Transform(const CMatrix& Matrix, const CVector& Point) noexcept;

/** @brief Position * Rotation * Scale. Inlined in 0x1400F19B0 (read). */
CMatrix MakeTransform(const CVector& Position, const CQuaternion& Rotation, float Scale) noexcept;

/** @brief The same with a size for each of the three axes. Inlined in 0x140845360 (read). */
CMatrix MakeTransform(const CVector& Position, const CQuaternion& Rotation, const CVector& Scale) noexcept;

/** @brief Matrix * a scaling: the three axes become longer, the translation stays. */
CMatrix ScaleAxes(const CMatrix& Matrix, const CVector& Scale) noexcept;

/** @brief The lengths of the three axes. */
CVector GetScale(const CMatrix& Matrix) noexcept;

/**
 * @brief The matrix without its scaling: z keeps its direction, x becomes y cross z, and y follows from the two. 0x1400E6CF0 and
 * 0x1400E59B0 (read): with an axis of no length only the translation is left. Axes that are only nearly nothing give no number, in retail
 * too: what hangs from a bone shrunk like that is not drawn.
 */
CMatrix RemoveScale(const CMatrix& Matrix) noexcept;

/** @brief The rotation of a matrix without scaling. 0x14010A9D0 (read). */
CQuaternion GetRotation(const CMatrix& Matrix) noexcept;

/** @brief Turns by the three angles of Euler, in radians: about x first, then y, then z. 0x1408CBC00 (read). */
CQuaternion MakeRotation(const CVector& Angles) noexcept;

/** @brief The same in another order: about y first, then x, then z. 0x140072280 (read). */
CQuaternion MakeRotationYxz(const CVector& Angles) noexcept;

/** @brief From one rotation to another on the shorter way, Passed from 0 to 1. 0x14010ABD0 (read). */
CQuaternion Slerp(const CQuaternion& From, const CQuaternion& To, float Passed) noexcept;

/** @brief The same on a straight line, brought back to length 1: quicker, and not at an even speed. 0x140401E10 (read). */
CQuaternion Nlerp(const CQuaternion& From, const CQuaternion& To, float Passed) noexcept;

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
