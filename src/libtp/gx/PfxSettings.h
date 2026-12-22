#pragma once

#include <cstddef>
#include <cstdint>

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

/**
 * @brief What the post effects are set to: the part of retail's 1,472 bytes that is built. 0x1407EDD40 fills them from
 * tp::fwk::GraphicsSettings once a frame (read); the initial values are those of 0x140896760 (read).
 */
struct PfxSettings
{
    bool m_bEnabled = true;                       // +0: without it the picture is only copied
    DisplayOutput m_Output = DisplayOutput::Srgb; // +1
    float m_UserGamma = 1.0f;                     // +8; who writes it is not read
    DisplayMapSetting m_DisplayMap;               // +12
    ScreenGradientSetting m_Gradient;             // +1052
    bool m_bCalibrates = false; // +1432: the screens on which the player sets up the display; the last pass leaves them as they are
};

} // namespace tp::gx
