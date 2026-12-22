#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "enlighten/CpuWorker.h"
#include "enlighten/PppiManager.h"
#include "libtp/gi/AlbedoMap.h"
#include "libtp/math/KMath.h"
#include "libtp/rs/SystemBuffers.h"
#include "libtp/thread/Thread.h"

namespace tp::rs
{

struct GroupLight;
struct SunLight;

} // namespace tp::rs

namespace tp::gi
{

/** @brief What a stage sets for the light that surfaces throw on each other. The numbers are those of 0x140715D00 (read). */
struct GiSettings
{
    float m_Strength = 1.0f; // of all of it, in the picture
    float m_SunScale = 1.0f;
    float m_PointLightScale = 1.0f;
    float m_SpotLightScale = 1.0f;
    float m_RectangleLightScale = 1.0f;
    float m_SkyColor[3] = {}; // the same from all sides
    float m_SkyIntensity = 1.0f;
    bool m_bSky = false;
    float m_ProbeDistance = 10.0f; // metres from the camera to where the probes are most needed, along the z axis of its view
};

/** @brief A shining rectangle. What this class reads from a tp::gx::SceneRectangleLight (RTTI); nothing else in retail reads one. */
struct RectangleLight
{
    K_MATH::CVector m_Position;
    K_MATH::CQuaternion m_Rotation;
    float m_Color[3] = {};
    float m_Intensity = 0.0f; // of the whole of it: a larger one with the same number is not brighter
    float m_Width = 0.0f;     // along its x axis
    float m_Height = 0.0f;    // along its z axis
};

/**
 * @brief Has the solver work on a thread of its own, "EnlUpdateThread", one pass after another. Class name from RTTI. Between two passes,
 * and only then, the scene tells it all of its lights: BeginLights, one call for each, EndLights. While it is still at work, a frame's
 * lights are left out, and the picture keeps the light that it has.
 */
class RuntimeManager
{
public:
    RuntimeManager(void) = default;
    ~RuntimeManager(void) { Finalize(); }

    RuntimeManager(const RuntimeManager&) = delete;
    RuntimeManager& operator=(const RuntimeManager&) = delete;

    /** @brief Starts the thread. Part of 0x140715D00 (read). */
    bool Initialize(void);
    void Finalize(void);

    /** @brief The bytes of a .system_sse; Name is for the log. 0x14071B7F0 (read). Waits for a pass that is under way. */
    bool AddSystem(std::span<const uint8_t> File, const char* Name);

    /** @brief The same for a .ps_sse. 0x14071B5B0 (read). */
    bool AddProbeSet(std::span<const uint8_t> File, const char* Name);

    /** @brief The colours of a system that is there. 0x14071A8A0 (read). */
    bool AddAlbedo(const AlbedoMap& Map);

    /** @brief Waits as well. */
    void RemoveAll(void);

    void SetSettings(const GiSettings& Settings) noexcept { m_Settings = Settings; }

    /** @brief What the light in the textures has to be multiplied by. 0x140712BF0 and 0x140712C70, as in 0x1407EDD40 (read). */
    float GetLightEvaluateScale(void) const noexcept;

    /** @brief False without anything to light, or while the thread is at work. 0x1407176A0 (read). */
    bool BeginLights(void);

    /**
     * @brief In the order that SceneTraverse has them (0x1407E8710, read): the sun, lamps, rectangles, and at the end the lamps that only
     * shine here. A light that is as good as dark is left out, and so are those after the 2,048th. 0x14071D980, 0x14071DE30, 0x14071EAE0,
     * 0x14071E140 and 0x14071E410 (read). Retail also takes a spotlight with four sides, which no level has.
     */
    void AddLight(const rs::SunLight& Sun);
    void AddLight(const rs::GroupLight& Lamp);
    void AddLight(const RectangleLight& Light);

    /** @brief Wakes the thread. View is the camera's: from the world to where it looks. 0x140718A20 (read). */
    void EndLights(const K_MATH::CMatrix& View);

    size_t GetLightmapCount(void) const noexcept { return m_Finished.size(); }

    /** @brief The system, size and version of a lightmap; its pixels are for ReadLightmap. */
    const Geo::GeoGuid& GetLightmapSystem(size_t Index) const noexcept { return m_Finished[Index].m_SystemId; }
    int32_t GetLightmapWidth(size_t Index) const noexcept { return m_Finished[Index].m_Width; }
    int32_t GetLightmapHeight(size_t Index) const noexcept { return m_Finished[Index].m_Height; }

    /**
     * @brief Hands a finished lightmap to Reader, if it is newer than Version. The thread does not touch it meanwhile.
     * @return its version.
     */
    template <typename Function>
    uint32_t ReadLightmap(size_t Index, uint32_t Version, Function Reader)
    {
        m_FinishedMutex.Lock();
        const Enlighten::SolvedLightmap& Lightmap = m_Finished[Index];

        if (Lightmap.m_Version != Version)
        {
            Reader(Lightmap);
        }

        const uint32_t Current = Lightmap.m_Version;
        m_FinishedMutex.Unlock();

        return Current;
    }

    /**
     * @brief Hands the probes' textures and their constants to Reader, unless the thread is at work on them; then the next frame will do.
     * What has changed in them counts as seen afterwards.
     */
    template <typename Function>
    void ReadProbes(Function Reader)
    {
        if (m_ProbeMutex.TryLock())
        {
            Reader(std::as_const(m_Probes), std::as_const(m_ProbeConstants));
            m_Probes.ForgetChanges();
            m_ProbeMutex.Unlock();
        }
    }

    /** @brief Whether the last pass found nothing to do. */
    bool HasSettled(void);

    /**
     * @brief Whether the light may be looked at: six passes have gone since the lights or their surroundings have changed. 0x14071A2F0 with
     * the ends of 0x1407201B0 (read). True without anything to light.
     */
    bool IsReadyToShow(void);

private:
    static void ThreadMain(void* Argument); // 0x140721870 (read)

    void RunPass(void);
    void WaitUntilIdle(void);
    void UpdateEnvironment(void);
    void UpdateProbes(void);

    Enlighten::CpuWorker m_Worker; // the thread's while m_bHasWork, else the callers'
    GiSettings m_Settings;
    std::vector<Enlighten::InputLight> m_Lights;

    float m_EnvironmentColor[3] = {};
    float m_EnvironmentScale = -1.0f;

    std::vector<Enlighten::SolvedLightmap> m_Finished;
    thread::Mutex m_FinishedMutex;

    float m_ProbeCenter[3] = {};
    Enlighten::PppiManager m_Probes;
    std::vector<uint32_t> m_ProbeVersions; // of the light in m_Probes, for each of the solver's sets that it was given
    rs::SystemCbLightProbe m_ProbeConstants;
    thread::Mutex m_ProbeMutex;

    thread::Thread m_Thread;
    thread::Mutex m_Mutex;
    thread::ConditionVariable m_WorkIsThere;
    thread::ConditionVariable m_WorkIsDone;
    bool m_bHasWork = false;
    bool m_bQuit = false;
    bool m_bHasSettled = false;
    int32_t m_PassesUntilShown = 0; // +0x800
    bool m_bHasChanged = false;     // +0x7FC: the lights or their surroundings, since the last pass was asked for
    size_t m_LastLightCount = 0;
    bool m_bIsRunning = false;
};

} // namespace tp::gi
