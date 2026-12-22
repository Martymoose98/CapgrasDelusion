#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "game/CLightMan.h"
#include "game/EventCurves.h"
#include "game/EventPaths.h"
#include "libtp/fnd/RelPtr.h"

/**
 * @brief A light in the lists of a scene: EventCutLight. Its places in the file are from 4,681 of them, compared with the XML that lies
 * beside each list and names every field (measured); where nothing is said here, nothing was found there.
 */
struct EventCutLight
{
    static constexpr uint32_t kType = 227;

    enum class Kind : uint8_t
    {
        PointFixed = 1, // POINT_LIGHT_FIXED_POINT
        SpotPath = 3,   // SPOT_LIGHT_PATH_MOVE: an EVMT moves it
        SpotFixed = 4,  // SPOT_LIGHT_FIXED_POINT
    };

    uint32_t m_Type;
    float m_Color[4];
    int32_t m_StartFrame;
    int32_t m_EndFrame;
    int32_t m_PathFramesAhead; // pass_frame_
    tp::fnd::RelPtr<char> m_PathFile; // for SpotPath
    int32_t m_FadeStart; // vanish_start_sec_, but frames; -1 for none
    int32_t m_FadeEnd;
    tp::fnd::RelPtr<char> m_IntensityCurve; // their names
    tp::fnd::RelPtr<char> m_PlaceCurve;
    uint8_t m_bCastsShadow;
    uint8_t m_bLightsSurfaces;  // is_lighting_gi_
    Kind m_Kind;
    uint8_t m_bHasIntensityCurve; // intensity_override_flag_
    uint8_t m_bHasPlaceCurve;     // posture_animation_flag_
    uint8_t m_Padding39[3];
    float m_Position[3];
    float m_Range;
    float m_Intensity;
    uint8_t m_bIsSpecular;
    uint8_t m_Padding51[3];
    tp::fnd::RelPtr<char> m_Model; // whose bone it hangs on, for the kinds that do
    int32_t m_ModelNumber;
    int32_t m_ControlPoint;
    int32_t m_Unread60[3];
    float m_InnerAngle; // degrees, across the cone
    float m_OuterAngle;
    float m_Scale[3];
    float m_Offset[3];
    float m_Rotation[3]; // degrees
    float m_ConstantBias;
    float m_SlopeScaleBias;
    float m_NormalOffset;
    float m_CameraBias;
    uint8_t m_Resolution; // of the shadow: 0 high, 1 medium, 2 low
    uint8_t m_PaddingA9[3];
};

static_assert(offsetof(EventCutLight, m_PathFile) == 32 && offsetof(EventCutLight, m_IntensityCurve) == 44);
static_assert(offsetof(EventCutLight, m_bCastsShadow) == 52);
static_assert(offsetof(EventCutLight, m_Position) == 60);
static_assert(offsetof(EventCutLight, m_InnerAngle) == 108);
static_assert(offsetof(EventCutLight, m_Rotation) == 140);
static_assert(sizeof(EventCutLight) == 172);

/**
 * @brief The lights of a scene, cut by cut: they shine on whoever acts, and are gone with their cut. The end of retail's 0x140397930 (read)
 * with the cases 26 to 28 of 0x140378370; the name is ours.
 */
class EventLights
{
public:
    /** @brief One of a list, which has to stay, as the curves do. The cuts are numbered from 1 on; 0 is for the whole scene. */
    void Add(const EventCutLight& Light, int32_t Cut, const EventCurves& Curves);

    /** @brief Asks for the animations that move some of them. Folder is the scene's own, with a / at its end. */
    void Load(const std::string& Folder);

    /** @brief Once the files are there. */
    void Open(void) { m_Paths.Open(); }

    /** @brief Puts those that shine at this moment into CLightMan, in place of those of the frame before. */
    void Shine(int32_t Cut, float SceneSeconds, float CutSeconds) const;

    void Clear(void);

private:
    struct Entry
    {
        const EventCutLight* m_pLight = nullptr;
        const EventLightCurve* m_pIntensity = nullptr; // +0x148, null without
        const EventPlaceCurves* m_pPlace = nullptr;    // +0x138, likewise
        int32_t m_Cut = 0;                             // 0 for the whole scene
    };

    /** @brief As it is now: what a command says, an animation or a curve. */
    std::optional<SpotLight> Describe(const Entry& Listed, float Now) const;

    std::vector<Entry> m_Lights;
    EventPaths m_Paths;
};

/** @brief How bright a light is that comes or goes: up to its end when that lies before its start. In 0x140397930 (read). */
float GetEventLightFade(float Seconds, float FadeStart, float FadeEnd) noexcept;
