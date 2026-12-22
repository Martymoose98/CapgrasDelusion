#pragma once

#include "libtp/math/KMath.h"
#include "libtp/rhi/Resources.h"

namespace tp::gx
{

/**
 * @brief A picture that is painted on whatever lies in a box, along the box's y axis. In retail a node of the scene of 416 bytes
 * (0x1407DA950), whose name is in a text of the executable; the numbers behind the fields are its places there.
 */
struct SceneDecal
{
    K_MATH::CMatrix m_Place;                      // +0xB0
    K_MATH::CVector m_Size = { 1.0f, 1.0f, 1.0f }; // +0xE0, half of the box's edges
    float m_Color[3] = { 1.0f, 1.0f, 1.0f };      // +0xEC, as the eye sees it
    float m_Light[3] = { 1.0f, 1.0f, 1.0f };      // +0xFC, the colour of the light of its own
    float m_LightFactor = 1.0f;                   // +0x10C
    float m_Opacity = 1.0f;                       // +0x110

    // What looks away from the box's axis is painted less: from this part of a quarter turn on, and not at all from there on.
    bool m_bFadesByAngle = false; // +0x124
    float m_AngleStart = 0.0f;    // +0x128
    float m_AngleEnd = 0.0f;      // +0x12C, how much of the rest

    // The same for what is far from the middle of the box, up or down.
    bool m_bFadesByHeight = false; // +0x125
    float m_HeightStart = 0.0f;    // +0x130
    float m_HeightEnd = 0.0f;      // +0x134

    // It dissolves along the values of its opacity.
    bool m_bDissolves = false; // +0x126
    float m_Dissolved = 0.0f;  // +0x138, 1: nothing is left

    float m_Thickness = 0.8f;     // +0x158, how rough it covers what is below
    float m_CylinderRate = -1.0f; // +0x15C, above 0 it is wound round the axis

    rhi::RefPtr<rhi::TextureView> m_BaseColor; // +0x98
    rhi::RefPtr<rhi::TextureView> m_Normal;    // +0xA0
    rhi::RefPtr<rhi::TextureView> m_Orm;       // +0xA8
    rhi::RefPtr<rhi::TextureView> m_Emissive;  // +0x90, null for one without a light of its own
};

} // namespace tp::gx
