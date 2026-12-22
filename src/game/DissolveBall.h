#pragma once

/**
 * @brief How the edge looks along which a model dissolves. A number below 0, or a black colour, leaves what its materials say. Read in
 * 0x140049760; the names of the constants are in it.
 */
struct DissolveLook
{
    float m_Thresholds[2] = { -1.0f, -1.0f };           // gDissolveAlphaThreshold0 and 1
    float m_TransitionRate = -1.0f;                     // gDissolveTransitionAlphaRate
    float m_FirstColor[4] = {};                         // gDissolveTransitionEmissive0, each 0 to 1
    float m_FirstIntensity = -1.0f;
    float m_SecondColor[4] = {};
    float m_SecondIntensity = -1.0f;
    float m_FadeDistance = -1.0f; // gDissolveSphereFadeOffsetDistance: how far outside the ball it goes on
};

static_assert(sizeof(DissolveLook) == 56);

/** @brief A ball in the world; what of a model lies in it is gone. +0x8E60 of an actor, 0x14039BFA0 (read). */
struct DissolveBall
{
    float m_Center[3] = {};
    float m_Radius = 0.0f; // 0 for none
    DissolveLook m_Look;
};

static_assert(sizeof(DissolveBall) == 72);
