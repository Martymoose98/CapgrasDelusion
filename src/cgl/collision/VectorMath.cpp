#include "cgl/collision/VectorMath.h"

namespace cgl::collision
{

static constexpr float kSmallestRotation = 0.0000001f; // 0x140D4F018

CQuaternion Invert(const CQuaternion& Rotation) noexcept
{
    const float Squared =
        Rotation.m_X * Rotation.m_X + Rotation.m_Y * Rotation.m_Y + Rotation.m_Z * Rotation.m_Z + Rotation.m_W * Rotation.m_W;

    if (kSmallestRotation >= Squared)
    {
        return {};
    }

    const float Factor = 1.0f / Squared;

    return { -(Rotation.m_X * Factor), -(Rotation.m_Y * Factor), -(Rotation.m_Z * Factor), Rotation.m_W * Factor };
}

CQuaternion Multiply(const CQuaternion& Left, const CQuaternion& Right) noexcept
{
    return { Right.m_X * Left.m_W - Right.m_Y * Left.m_Z + Right.m_Z * Left.m_Y + Right.m_W * Left.m_X,
             Right.m_Y * Left.m_W + Right.m_X * Left.m_Z - Right.m_Z * Left.m_X + Right.m_W * Left.m_Y,
             Right.m_Y * Left.m_X - Right.m_X * Left.m_Y + Right.m_Z * Left.m_W + Right.m_W * Left.m_Z,
             Right.m_W * Left.m_W - (Right.m_X * Left.m_X + Right.m_Y * Left.m_Y + Right.m_Z * Left.m_Z) };
}

CQuaternion MakeQuaternion(const Matrix3& Matrix) noexcept
{
    const auto& M = Matrix.m_Rows;
    float Xx = M[0][0];
    float Yy = M[1][1];
    float Zz = M[2][2];
    float Xy = M[0][1];
    float Yz = M[1][2];
    float Zx = M[2][0];
    bool TurnedX = false;
    bool TurnedY = false;

    // With a trace below 0 two of the axes are turned round first, so that the largest part of the result is never divided by.
    if (Yy + Xx + Zz < 0.0f)
    {
        const bool ZOverX = Zz > Xx;
        const bool ZOverY = Zz > Yy;
        const bool YOverX = Yy > Xx;

        if (!ZOverX || !ZOverY)
        {
            TurnedY = true;
            Zz = -Zz;
            Xy = -Xy;
        }

        if (YOverX || ZOverX)
        {
            TurnedX = true;
            Xx = -Xx;
            Yz = -Yz;
        }

        if (ZOverY || !YOverX)
        {
            Yy = -Yy;
            Zx = -Zx;
        }
    }

    const float Trace = Yy + Xx + Zz + 1.0f;
    const float Factor = 1.0f / sqrtf(Trace) * 0.5f;
    float X = (M[2][1] - Yz) * Factor;
    float Y = (M[0][2] - Zx) * Factor;
    float Z = (M[1][0] - Xy) * Factor;
    float W = Factor * Trace;

    if (TurnedY)
    {
        const float OldW = W;
        const float OldZ = Z;

        W = X;
        Z = Y;
        X = OldW;
        Y = OldZ;
    }

    if (TurnedX)
    {
        const float OldY = Y;
        const float OldW = W;

        Y = X;
        W = Z;
        X = OldY;
        Z = OldW;
    }

    return { X, Y, Z, W };
}

Matrix3 MakeMatrix(const CQuaternion& Rotation) noexcept
{
    const float TwiceX = Rotation.m_X + Rotation.m_X;
    const float TwiceY = Rotation.m_Y + Rotation.m_Y;
    const float TwiceZ = Rotation.m_Z + Rotation.m_Z;
    const float Zw = TwiceZ * Rotation.m_W;
    const float Zz = TwiceZ * Rotation.m_Z;
    const float Yw = TwiceY * Rotation.m_W;
    const float Xy = TwiceX * Rotation.m_Y;
    const float Xw = TwiceX * Rotation.m_W;
    const float Yy = TwiceY * Rotation.m_Y;
    const float Xx = TwiceX * Rotation.m_X;
    const float Xz = TwiceX * Rotation.m_Z;
    const float Yz = TwiceY * Rotation.m_Z;

    return { { { 1.0f - Yy - Zz, Xy - Zw, Yw + Xz }, { Zw + Xy, 1.0f - Zz - Xx, Yz - Xw }, { Xz - Yw, Yz + Xw, 1.0f - Xx - Yy } } };
}

CMatrix Invert(const CMatrix& Matrix) noexcept
{
    const auto& M = Matrix.m_Rows;

    // The minors of two rows each, named by the rows and columns they come from.
    const float Rows23Zx = M[2][2] * M[3][0] - M[2][0] * M[3][2];
    const float Rows23Wy = M[2][3] * M[3][1] - M[2][1] * M[3][3];
    const float Rows12Xz = M[1][0] * M[2][2] - M[1][2] * M[2][0];
    const float Rows12Yw = M[1][1] * M[2][3] - M[1][3] * M[2][1];
    const float Rows13Zx = M[1][2] * M[3][0] - M[1][0] * M[3][2];
    const float Rows13Wy = M[1][3] * M[3][1] - M[1][1] * M[3][3];
    const float Rows01Zx = M[0][2] * M[1][0] - M[0][0] * M[1][2];
    const float Rows01Wy = M[0][3] * M[1][1] - M[0][1] * M[1][3];
    const float Rows03Zx = M[0][2] * M[3][0] - M[0][0] * M[3][2];
    const float Rows03Wy = M[0][3] * M[3][1] - M[0][1] * M[3][3];
    const float Rows02Zx = M[0][2] * M[2][0] - M[0][0] * M[2][2];
    const float Rows02Wy = M[0][3] * M[2][1] - M[0][1] * M[2][3];

    const float First[4] = { M[1][2] * Rows23Wy - M[3][2] * Rows12Yw - M[2][2] * Rows13Wy,
                             M[1][3] * Rows23Zx - M[3][3] * Rows12Xz - M[2][3] * Rows13Zx,
                             M[2][0] * Rows13Wy + M[3][0] * Rows12Yw - M[1][0] * Rows23Wy,
                             M[2][1] * Rows13Zx + M[3][1] * Rows12Xz - M[1][1] * Rows23Zx };
    const float Second[4] = { -(M[0][2] * Rows23Wy) + (M[2][2] * Rows03Wy - M[3][2] * Rows02Wy),
                              -(M[0][3] * Rows23Zx) + (M[2][3] * Rows03Zx - M[3][3] * Rows02Zx),
                              M[0][0] * Rows23Wy + (M[3][0] * Rows02Wy - M[2][0] * Rows03Wy),
                              M[0][1] * Rows23Zx + (M[3][1] * Rows02Zx - M[2][1] * Rows03Zx) };
    const float Third[4] = { M[0][2] * Rows13Wy + (M[3][2] * Rows01Wy - M[1][2] * Rows03Wy),
                             M[0][3] * Rows13Zx + (M[3][3] * Rows01Zx - M[1][3] * Rows03Zx),
                             -(M[0][0] * Rows13Wy) + (M[1][0] * Rows03Wy - M[3][0] * Rows01Wy),
                             -(M[0][1] * Rows13Zx) + (M[1][1] * Rows03Zx - M[3][1] * Rows01Zx) };
    const float Fourth[4] = { M[0][2] * Rows12Yw + (M[1][2] * Rows02Wy - M[2][2] * Rows01Wy),
                              M[0][3] * Rows12Xz + (M[1][3] * Rows02Zx - M[2][3] * Rows01Zx),
                              M[2][0] * Rows01Wy - M[1][0] * Rows02Wy - M[0][0] * Rows12Yw,
                              -(M[0][1] * Rows12Xz) + (M[2][1] * Rows01Zx - M[1][1] * Rows02Zx) };

    const float Factor = 1.0f / (First[1] * M[0][1] + First[0] * M[0][0] + First[2] * M[0][2] + First[3] * M[0][3]);
    CMatrix Result;

    for (int Row = 0; Row < 4; ++Row)
    {
        Result.m_Rows[Row][0] = First[Row] * Factor;
        Result.m_Rows[Row][1] = Second[Row] * Factor;
        Result.m_Rows[Row][2] = Third[Row] * Factor;
        Result.m_Rows[Row][3] = Fourth[Row] * Factor;
    }

    return Result;
}

} // namespace cgl::collision
