#pragma once

#include <cstddef>
#include <cstdint>

#include "libtp/math/KMath.h"

namespace tp::gx
{

/** @brief Which curve pfx_displaymap_p applies. The numbers are read in 0x140900090, the names from the shaders' code. */
enum class DisplayMapKind : uint8_t
{
    None = 0, // what is brighter than the screen is cut off
    GranTurismo = 1,
    Inui = 2,
    FourPoint = 3, // through four points: a toe, a straight line, a shoulder and a second line
};

/** @brief Which of two passes does a step that both have shaders for. 0x140900090 looks for 1, 0x1408B2F50 for 2 (read). */
enum class DisplayStep : uint8_t
{
    Nowhere_maybe = 0,
    InDisplayMap = 1,
    InOetfPass = 2,
};

/** @brief What kind of screen the picture is for: the number after which both passes choose their shaders. */
enum class DisplayOutput : uint8_t
{
    Srgb = 0,
    Pq = 1, // HDR10
    Hlg = 2,
};

/**
 * @brief A record of display_map_setting.bxon. The renderer's settings hold it in the same layout, tp::fwk::GraphicsSettings from +24 on
 * and tp::gx::PfxSystem's from +12 (read in 0x140362D60, 0x14035A120 and 0x1407EDD40). The initial values are those of 0x140896760 (read);
 * the fields have the names of the shader's constants that they end up in.
 */
struct DisplayMapSetting
{
    static constexpr uint32_t kPointCount = 4;

    float m_Exposure = 1.0f; // goes into the constants, but no shader reads it there
    float m_Unknown4 = 100.0f;
    DisplayMapKind m_Kind = DisplayMapKind::FourPoint;
    DisplayStep m_EncodeStep = DisplayStep::InOetfPass; // the transfer function of the screen
    DisplayStep m_GamutStep = DisplayStep::InOetfPass;  // from the colours of sRGB to those of Rec. 2020
    uint8_t m_PaddingB = 0;

    float m_Contrast = 1.0f; // these five: GranTurismo
    float m_MidStart = 0.22f;
    float m_MidLength = 0.4f;
    float m_Toe = 1.33f;
    float m_ToeOffset = 0.0f;

    float m_InuiS = 0.98f; // these three: Inui
    float m_InuiM = 2.0f;
    float m_InuiA = 1.35f;

    float m_Points[kPointCount][2] = {
        { 0.03f, 0.02f }, { 0.5f, 0.52f }, { 1.5f, 1.0f }, { 3.0f, 1.0f }
    };                        // FourPoint: light in, light out
    uint8_t m_bByChannel = 0; // each colour by itself, instead of the brightness of all three
    uint8_t m_Padding4D[3] = {};
};

static_assert(offsetof(DisplayMapSetting, m_Contrast) == 12);
static_assert(offsetof(DisplayMapSetting, m_InuiS) == 32);
static_assert(offsetof(DisplayMapSetting, m_Points) == 44);
static_assert(sizeof(DisplayMapSetting) == 80);

/** @brief A colour that grows across the finished picture ("postgrad" in the shader). PfxSystem's settings from +1052 on (read). */
struct ScreenGradientSetting
{
    float m_Direction[2] = { 0.0f, 1.0f }; // on the screen, down is positive
    float m_Offset = 0.0f;                 // from the middle of the screen
    float m_BandRange = 1.0f;
    float m_Exponent = 1.0f;
    float m_Color[4] = {};
    uint8_t m_bEnabled = 0;
    uint8_t m_bShines = 0; // the colour is laid over the picture as light; else the picture is multiplied by it
    uint8_t m_Padding26[2] = {};
};

static_assert(sizeof(ScreenGradientSetting) == 40);

/** @brief Which pass answers to a BloomSetting. 0x1408F8180 and 0x1408FEB20 (read). */
enum class BloomKind : uint8_t
{
    None = 0,
    Bloom = 1,  // tp::gx::BloomPass, which no record of the game's asks for (measured): not built
    Kawase = 3, // tp::gx::KawaseBloomPass
};

/**
 * @brief A record of bloom_setting.bxon, in the order in which the renderer's settings hold it from +108 on (read). The fields are named
 * after the shaders' constants that they end up in.
 */
struct BloomSetting
{
    float m_Intensity = 1.0f;
    float m_Unknown4 = 0.0f; // the Kawase bloom does not read it
    float m_Threshold = 0.0f;
    float m_UpperLimit = 0.0f;
    float m_Deviation = 1.0f;   // of the Gauss curve, in pixels of the largest step; the smaller ones have twice of it
    float m_BlurRate = 1.0f;    // how much of the blurred picture is added
    float m_BaseRate = 1.0f;    // how much of the picture itself stays
    float m_LevelWeight = 1.0f; // how much more each smaller picture counts than the one before
    BloomKind m_Kind = BloomKind::None;
    uint8_t m_Quality = 1; // 0 to 3: how far the light spreads, and with how many samples
    uint8_t m_Padding22[2] = {};
};

static_assert(sizeof(BloomSetting) == 36);

/**
 * @brief How strongly corners darken: a record of ssao_setting.bxon, which PfxSystem's settings hold in the same layout from +328 on (read).
 * The names are those of the constants that they end in; the initial values are the game's own, 0x140362961 (read).
 */
struct SsaoSetting
{
    float m_Radius = 1.032f; // metres
    float m_Bias = 0.1f;
    float m_Intensity = 2.015f;
    float m_AoScale = 2.161f;
    float m_Sharpness = 1.0f; // of the blur: more stops at smaller jumps of the depth
    uint8_t m_bEnabled = 1;
    uint8_t m_Quality = 1; // only tp::gx::SsaoPass goes by it, which draws for a scene without System
    uint8_t m_Padding16[2] = {};
};

static_assert(sizeof(SsaoSetting) == 24);

/**
 * @brief The reflections that are found in the picture itself: a part of a stage's record, which PfxSystem's settings hold in the same
 * layout from +352 on (read). The names are those of the constants that they end in; the initial values are the game's own, 0x140362A14.
 */
struct SsrSetting
{
    int32_t m_Quality = 0;         // 0 to 3
    int32_t m_RayStridePixel = 16; // from one look at the depth to the next
    float m_Unknown8 = 0.5f;       // neither PassSsrCompute nor PassSsrComposite reads it
    float m_MinThickness = 0.1f;   // metres: how far behind a surface a ray still counts as hitting it
    float m_MaxThickness = 50.0f;
    float m_ThicknessMaxDistance = 100.0f; // where it is the greater one
    float m_TemporalRate = 0.9f;           // the part of the last frame
    float m_Sharpness = 100.0f;            // of the blur
    float m_Intensity = 5.0f;
    uint8_t m_bEnabled = 0;
    uint8_t m_Padding25[3] = {};
};

static_assert(sizeof(SsrSetting) == 40);

/** @brief The smoothing of edges over time: the picture is mixed with the last one, as far as that one still fits. */
struct TaaSetting
{
    bool m_bEnabled = true;    // +100
    uint8_t m_Quality = 0;     // +101: 0 to 3. 0x1407EF169 writes a 0 over what the player's settings say (read)
    float m_Gamma = 0.8f;      // +92: how far, in standard deviations of the pixels round it, a colour of the last picture may be off
    float m_LerpFactor = 0.5f; // +96: the part of the last picture
};

/** @brief The smoothing of edges by the finished picture alone. */
struct FxaaSetting
{
    bool m_bEnabled = true; // +104
    uint8_t m_Quality = 1;  // +105: 0 to 3
};

/**
 * @brief How the brightness of the picture is measured, which an automatic exposure follows. A stage's record has the six numbers; the
 * initial values are those of a scene without a tp::gx::SceneExposure (0x1407E90EA, read).
 */
struct LuminanceMeasure
{
    bool m_bEnabled = false;            // +1448
    float m_Center[2] = { 0.5f, 0.5f }; // +1452: where the samples are closest to each other, in parts of the picture
    float m_Area = 1.0f;                // +1460: how much of the picture they cover
    float m_CenterWeight = 1.0f;        // +1464: above 1 there are more of them near the centre
    float m_PixelLimit = -1.0f;         // no pixel counts for more than this; below 0: without a limit
    float m_SkyEv = -1.0f;              // the exposure value that the sky counts for, whatever it looks like; below 0: as it looks
};

/**
 * @brief The camera of this frame and the last, with the layout of CbVelocity in pfx_velocity_p: the rows of a matrix lie in the registers.
 * Retail has the matrices one by one at +1108 to +1331 and multiplies them in 0x1408F36E0 (read).
 */
struct PfxCamera
{
    K_MATH::CMatrix m_InverseViewProjection;
    K_MATH::CMatrix m_PreviousViewProjection;
    float m_ProjectionOffset[2] = {}; // +1332: a part of a pixel by which the camera is shifted; retail never does it (inferred)
    float m_PreviousProjectionOffset[2] = {};
};

static_assert(sizeof(PfxCamera) == 144);

/** @brief How much the finished picture is disturbed, each from 0 to 1; for GlitchPass. */
struct GlitchSetting
{
    float m_BlockStrength = 0.0f;
    float m_BlockStrengthSub = 0.0f;
    float m_Shake = 0.0f;
    float m_Drift = 0.0f;
    float m_Jitter = 0.0f;
    float m_Jump = 0.0f;
    float m_BlockSize = 16.0f; // pixels
    float m_BlockSizeSub = 16.0f;
    uint8_t m_bEnabled = 0;
    uint8_t m_Filler21[3] = {};
};

static_assert(sizeof(GlitchSetting) == 36);

/**
 * @brief What the post effects are set to: the part of retail's 1,472 bytes that is built. 0x1407EDD40 fills them from
 * tp::fwk::GraphicsSettings once a frame (read); the initial values are those of 0x140896760 (read).
 */
struct PfxSettings
{
    bool m_bEnabled = true;                       // +0: without it the picture is only copied
    DisplayOutput m_Output = DisplayOutput::Srgb; // +1
    float m_UserGamma = 1.0f;                     // +8: the player's brightness, 1.5 to 0.5 in steps of 0.1 (0x1403B3E30, read)
    DisplayMapSetting m_DisplayMap;               // +12
    TaaSetting m_Taa;
    FxaaSetting m_Fxaa;
    BloomSetting m_Bloom;             // +108
    SsaoSetting m_Ssao;               // +328
    SsrSetting m_Ssr;                 // +352
    GlitchSetting m_Glitch;           // +440
    ScreenGradientSetting m_Gradient; // +1052
    PfxCamera m_Camera;
    bool m_bCalibrates = false; // +1432: the screens on which the player sets up the display; the last pass leaves them as they are
    LuminanceMeasure m_Measure;
};

} // namespace tp::gx
