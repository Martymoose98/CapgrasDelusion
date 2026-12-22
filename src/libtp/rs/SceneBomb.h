#pragma once

#include "libtp/math/KMath.h"

namespace tp::rs
{

/** @brief The colours in a ball or a cylinder where it cuts the scene. Those of SceneBombSphere's constructor, 0x14086EB40 (read). */
struct BombMaterial
{
    float m_LineColor[4] = { 0.9f, 0.0f, 0.0f, 1.0f }; // all three as a picture stores them; the last is how much they cover
    float m_InnerColor[4] = { 0.8f, 0.5f, 0.0f, 1.0f };
    float m_GradientColor[4] = { 0.6f, 0.15f, 0.0f, 0.6f };
    float m_LineWidth = 10.0f;   // metres, at the edge
    float m_InnerCenter = 0.8f;  // of the ring inside, for a radius of 1
    float m_InnerWidth = 0.4f;   // the same
    float m_InnerFalloff = 8.0f; // exponents
    float m_GradientFalloff = 2.0f;
};

/**
 * @brief What shows where a bomb will reach: the ground and the walls are painted wherever they lie in it. A node of the scene in retail:
 * tp::rs::SceneBombSphere (RTTI), and one for the cylinder, whose name RTTI does not have.
 */
struct SceneBomb
{
    K_MATH::CVector m_Center;
    float m_Radius = 0.0f;
    float m_Height = 0.0f; // from the middle up and down; not for a ball
    BombMaterial m_Material;
};

} // namespace tp::rs
