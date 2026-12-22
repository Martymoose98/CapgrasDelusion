#include "libtp/gi/RuntimeManager.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iterator>
#include <limits>
#include <numbers>
#include <utility>

#include "capgras/Log.h"
#include "libtp/rs/PassGroupLighting.h"
#include "libtp/rs/SceneLights.h"

namespace tp::gi
{

// From the numbers of the game's lights to those of the solver.
static constexpr float kLuxToRadiance = std::numbers::inv_pi_v<float>; // 0x140CCBF6C, for every kind and the sky
static constexpr float kSolverScale = 0.001f;                          // RuntimeManager +0x6838: the light has to fit into half floats
static constexpr float kLeastIntensity = 1.0e-7f;                      // below it a light is left out
static constexpr size_t kMaxLights = 2048;

static constexpr auto kPassTime = std::chrono::milliseconds(200); // Enlighten::FixedTimeLimiter in 0x140717FB0

// ---- the lights ----------------------------------------------------------------------------------------------------

/** @brief The colour times the light's strength; the fourth is the strength without the stage's part. */
static void SetColour(float (&Target)[4], const float (&Color)[3], float Intensity, float StageScale) noexcept
{
    const float Scale = Intensity * StageScale;

    std::transform(std::begin(Color), std::end(Color), Target, [Scale](float Channel) { return Scale * Channel; });
    Target[3] = Intensity;
}

static void SetVector(float (&Target)[4], const K_MATH::CVector& Source, float Fourth) noexcept
{
    Target[0] = Source.m_X;
    Target[1] = Source.m_Y;
    Target[2] = Source.m_Z;
    Target[3] = Fourth;
}

/** @brief Every lamp keeps its strength up to here, and none ends before it. */
static constexpr float kFadeStart = 0.1f;

void RuntimeManager::AddLight(const rs::SunLight& Sun)
{
    const float Intensity = Sun.m_Intensity * kLuxToRadiance * kSolverScale;

    if (!(Intensity >= kLeastIntensity) || m_Lights.size() >= kMaxLights)
    {
        return;
    }

    const K_MATH::CVector& Direction = Sun.m_Direction;
    const float LengthSquared = Direction.m_Y * Direction.m_Y + Direction.m_X * Direction.m_X + Direction.m_Z * Direction.m_Z;
    const float Scale = LengthSquared > 0.0f ? 1.0f / sqrtf(LengthSquared) : 0.0f;
    const K_MATH::CVector Way = { Scale * Direction.m_X, Scale * Direction.m_Y, Scale * Direction.m_Z };

    Enlighten::InputDirectionalLight Light{};
    Light.m_Type = Light.kType;
    SetVector(Light.m_Direction, LengthSquared > 0.0f ? Way : K_MATH::CVector{ 0.0f, -1.0f, 0.0f }, 0.0f);
    SetColour(Light.m_Colour, Sun.m_Color, Intensity, m_Settings.m_SunScale);
    Light.m_ClusterVisibilityMask = UINT32_MAX;
    m_Lights.push_back(Light);
}

void RuntimeManager::AddLight(const rs::GroupLight& Lamp)
{
    const float Intensity = Lamp.m_Intensity * kLuxToRadiance * kSolverScale;

    if (!(Intensity >= kLeastIntensity) || m_Lights.size() >= kMaxLights)
    {
        return;
    }

    const float Range = std::max(Lamp.m_Range, kFadeStart);

    if (Lamp.m_bIsSpot)
    {
        Enlighten::InputSpotlight Light{};
        Light.m_Type = Light.kType;
        SetVector(Light.m_Position, Lamp.m_Position, 1.0f);
        SetVector(Light.m_Direction, Lamp.m_Direction, 0.0f);
        SetColour(Light.m_Colour, Lamp.m_Color, Intensity, m_Settings.m_SpotLightScale);
        Light.m_FadeStart = kFadeStart;
        Light.m_Range = Range;
        Light.m_OuterAngle = Lamp.m_OuterAngle;
        Light.m_InnerAngle = Lamp.m_InnerAngle;
        m_Lights.push_back(Light);
    }
    else
    {
        Enlighten::InputPointLight Light{};
        Light.m_Type = Light.kType;
        SetVector(Light.m_Position, Lamp.m_Position, 1.0f);
        SetColour(Light.m_Colour, Lamp.m_Color, Intensity, m_Settings.m_PointLightScale);
        Light.m_FadeStart = kFadeStart;
        Light.m_Range = Range;
        m_Lights.push_back(Light);
    }
}

void RuntimeManager::AddLight(const RectangleLight& Source)
{
    static constexpr float kLeastArea = 1.0e-7f;
    static constexpr float kIntensityPerArea = 10000.0f; // the area counts in square centimetres (inferred)

    const float Area = Source.m_Width * Source.m_Height;
    const float PerArea = Area > kLeastArea ? 1.0f / Area : 0.0f;
    const float Intensity = PerArea * kIntensityPerArea * Source.m_Intensity * kLuxToRadiance * kSolverScale;

    if (!(Intensity >= kLeastIntensity) || m_Lights.size() >= kMaxLights)
    {
        return;
    }

    const auto [X, Y, Z, W] = Source.m_Rotation;
    const K_MATH::CVector AxisX = { X * X + W * W - Z * Z - Y * Y, 2.0f * (W * Z + Y * X), 2.0f * (Z * X - W * Y) };
    const K_MATH::CVector AxisY = { 2.0f * (Y * X - W * Z), Y * Y + W * W - X * X - Z * Z, 2.0f * (W * X + Z * Y) };
    const K_MATH::CVector AxisZ = { 2.0f * (W * Y + Z * X), 2.0f * (Z * Y - W * X), Z * Z + W * W - Y * Y - X * X };

    Enlighten::InputRectangleLight Light{};
    Light.m_Type = Light.kType;
    SetVector(Light.m_Position, Source.m_Position, 1.0f);
    SetColour(Light.m_Colour, Source.m_Color, Intensity, m_Settings.m_RectangleLightScale);
    SetVector(Light.m_Right, AxisX, 0.0f);
    SetVector(Light.m_Up, AxisZ, 0.0f);
    SetVector(Light.m_Forward, AxisY, 0.0f);
    Light.m_Width = Source.m_Width;
    Light.m_Height = Source.m_Height;
    m_Lights.push_back(Light);
}

float RuntimeManager::GetLightEvaluateScale(void) const noexcept
{
    return 1.0f / kSolverScale * m_Settings.m_Strength;
}

/** @brief 0x14071FC70 with 0x14071D110 (read). The sky of the solver is one colour from all sides, not the picture that is seen. */
void RuntimeManager::UpdateEnvironment(void)
{
    static constexpr float kLeastChange = 1.0e-5f; // of the brightness, and of the square of the way between two colours
    static constexpr float kGreatestScale = 60000.0f;

    if (!m_Settings.m_bSky)
    {
        m_Worker.RemoveEnvironment();
        m_EnvironmentScale = -1.0f;
        return;
    }

    const float Scale = std::clamp(m_Settings.m_SkyIntensity * kLuxToRadiance * kSolverScale, 0.0f, kGreatestScale);
    float Way = 0.0f;

    for (size_t Channel = 0; Channel < std::size(m_EnvironmentColor); ++Channel)
    {
        const float Change = m_Settings.m_SkyColor[Channel] - m_EnvironmentColor[Channel];
        Way += Change * Change;
    }

    if (Way < kLeastChange && fabsf(Scale - m_EnvironmentScale) <= kLeastChange)
    {
        return;
    }

    std::copy(std::begin(m_Settings.m_SkyColor), std::end(m_Settings.m_SkyColor), m_EnvironmentColor);
    m_EnvironmentScale = Scale;
    m_bHasChanged = true;

    const Enlighten::Float4 Colour(m_EnvironmentColor[0], m_EnvironmentColor[1], m_EnvironmentColor[2], 1.0f);
    const std::vector<Enlighten::Float4> Values(Enlighten::CpuWorker::kEnvironmentValueCount, Colour * Enlighten::Float4::Splat(Scale));
    m_Worker.SetEnvironment(Values);
}

// ---- what there is to light ----------------------------------------------------------------------------------------

bool RuntimeManager::AddSystem(std::span<const uint8_t> File, const char* Name)
{
    WaitUntilIdle();

    Geo::GeoMemoryStream Stream(File);

    if (const char* Fault = m_Worker.AddSystem(Stream); Fault != nullptr)
    {
        capgras::Log("%s: %s", Name, Fault);
        return false;
    }

    // Pictures of it for the renderer, which are empty until the first pass is over.
    m_Finished.clear();

    for (size_t Index = 0; Index < m_Worker.GetLightmapCount(); ++Index)
    {
        m_Finished.push_back(m_Worker.GetLightmap(Index));
    }

    return true;
}

bool RuntimeManager::AddProbeSet(std::span<const uint8_t> File, const char* Name)
{
    WaitUntilIdle();

    Geo::GeoMemoryStream Stream(File);
    const char* Fault = m_Worker.AddProbeSet(Stream);

    if (Fault != nullptr)
    {
        capgras::Log("%s: %s", Name, Fault);
    }

    return Fault == nullptr;
}

bool RuntimeManager::AddAlbedo(const AlbedoMap& Map)
{
    WaitUntilIdle();

    return m_Worker.SetAlbedo(Map.m_SystemId.Get(), { Map.GetRow(0).data(), Map.m_Width, Map.m_Height, Map.m_RowPitch });
}

void RuntimeManager::RemoveAll(void)
{
    WaitUntilIdle();

    for (size_t Index = 0; Index < m_ProbeVersions.size(); ++Index)
    {
        m_Probes.RemoveProbeSet(m_Worker.GetProbes(Index).m_ProbeSet);
    }

    m_ProbeVersions.clear();
    m_Worker.RemoveAll();
    m_Worker.RemoveEnvironment();
    m_EnvironmentScale = -1.0f;
    m_Finished.clear();
    m_bHasSettled = false;
    m_PassesUntilShown = 0;
    m_bHasChanged = false;
    m_LastLightCount = 0;
}

// ---- the thread ----------------------------------------------------------------------------------------------------

bool RuntimeManager::Initialize(void)
{
    if (!m_bIsRunning)
    {
        m_bQuit = false;
        m_bIsRunning = m_Thread.Start(&ThreadMain, this, "EnlUpdateThread");
    }

    return m_bIsRunning;
}

void RuntimeManager::Finalize(void)
{
    if (!m_bIsRunning)
    {
        return;
    }

    m_Mutex.Lock();
    m_bQuit = true;
    m_WorkIsThere.NotifyOne();
    m_Mutex.Unlock();

    m_Thread.Join();
    m_bIsRunning = false;
    m_bHasWork = false;
    RemoveAll();
}

bool RuntimeManager::BeginLights(void)
{
    if (!m_bIsRunning || (m_Worker.GetSystemCount() == 0 && m_Worker.GetProbeSetCount() == 0))
    {
        return false;
    }

    m_Mutex.Lock();
    const bool bIsBusy = m_bHasWork;
    m_Mutex.Unlock();

    if (bIsBusy)
    {
        return false;
    }

    m_Lights.clear();

    return true;
}

void RuntimeManager::EndLights(const K_MATH::CMatrix& View)
{
    static constexpr int kZAxis = 2;

    static constexpr int32_t kPassesUntilShown = 6; // 0x1407202F8

    UpdateEnvironment();
    m_Worker.SetLights(m_Lights);
    m_bHasChanged = m_bHasChanged || m_Lights.size() != m_LastLightCount;
    m_LastLightCount = m_Lights.size();

    // The camera looks along -z, so this is behind it; but so it is read.
    const K_MATH::CMatrix Camera = Inverse(View);
    const K_MATH::CVector Center = Camera.GetColumn(K_MATH::kTranslationColumn) + Camera.GetColumn(kZAxis) * m_Settings.m_ProbeDistance;
    m_ProbeCenter[0] = Center.m_X;
    m_ProbeCenter[1] = Center.m_Y;
    m_ProbeCenter[2] = Center.m_Z;

    m_Mutex.Lock();

    if (std::exchange(m_bHasChanged, false))
    {
        m_PassesUntilShown = kPassesUntilShown;
    }

    m_bHasWork = true;
    m_WorkIsThere.NotifyOne();
    m_Mutex.Unlock();
}

void RuntimeManager::WaitUntilIdle(void)
{
    m_Mutex.Lock();

    while (m_bHasWork)
    {
        m_WorkIsDone.Wait(m_Mutex);
    }

    m_Mutex.Unlock();
}

bool RuntimeManager::HasSettled(void)
{
    m_Mutex.Lock();
    const bool bHasSettled = m_bHasSettled;
    m_Mutex.Unlock();

    return bHasSettled;
}

/**
 * As it was read, retail only counts the passes of a level with probes, and would wait for ever for one that has lightmaps alone. Ours
 * counts them for that, too.
 */
bool RuntimeManager::IsReadyToShow(void)
{
    if (!m_bIsRunning || (m_Worker.GetSystemCount() == 0 && m_Worker.GetProbeSetCount() == 0))
    {
        return true;
    }

    m_Mutex.Lock();
    const bool bIsReady = m_LastLightCount != 0 && !m_bHasChanged && m_PassesUntilShown == 0;
    m_Mutex.Unlock();

    return bIsReady;
}

/** @brief Where the shaders find the light in the probes' textures. In 0x1407201B0 (read). */
static rs::SystemCbLightProbe MakeProbeConstants(const Enlighten::PppiManager& Probes) noexcept
{
    static constexpr auto kWindowSize = static_cast<float>(Enlighten::PppiManager::kWindowSize);
    static constexpr float kBlockSize = 3.0f; // probes to a side
    const float Scale = 1.0f / (kWindowSize * Probes.GetVoxelSize());
    const Enlighten::GridPoint& Center = Probes.GetCenter();

    rs::SystemCbLightProbe Result;
    Result.m_IndirectionClipmapScale = { Scale, Scale, Scale };
    Result.m_IndirectionClipmapOrigin = { static_cast<float>(Center.m_X) / kWindowSize, static_cast<float>(Center.m_Y) / kWindowSize,
                                          static_cast<float>(Center.m_Z) / kWindowSize };
    std::ranges::fill(Result.m_IndirectionTextureSize, kWindowSize);
    std::ranges::fill(Result.m_AtlasBlockScale, kBlockSize / static_cast<float>(Enlighten::PppiManager::kAtlasSize));

    // A setting can have the shaders take larger nodes from some distance on; the game leaves it off (0x14130B9DC).
    Result.m_LodDistance = std::numeric_limits<float>::max();

    return Result;
}

/**
 * @brief The probes' textures. The second half of 0x1407201B0 (read). Retail skips the sets that the camera does not see; that changes
 * nothing in the textures, since it only does so when the light of a set is in them already.
 */
void RuntimeManager::UpdateProbes(void)
{
    const size_t Count = m_Worker.GetProbeSetCount();

    if (Count == 0)
    {
        return;
    }

    m_ProbeMutex.Lock();
    m_Probes.UpdateIndirection(m_ProbeCenter);

    // New sets come in here and not with their file, since it takes a while.
    while (m_ProbeVersions.size() < Count)
    {
        const Enlighten::SolvedProbes Solved = m_Worker.GetProbes(m_ProbeVersions.size());

        if (const char* Fault = m_Probes.AddProbeSet(Solved.m_ProbeSet); Fault != nullptr)
        {
            capgras::Log("probe set %016llX is left out: %s", Solved.m_ProbeSet.m_MetaData.m_ProbeSetId.m_Low, Fault);
        }

        m_ProbeVersions.push_back(Solved.m_Version);
    }

    for (size_t Index = 0; Index < Count; ++Index)
    {
        const Enlighten::SolvedProbes Solved = m_Worker.GetProbes(Index);
        const bool bIsNew = std::exchange(m_ProbeVersions[Index], Solved.m_Version) != Solved.m_Version;
        m_Probes.UpdateAtlas(Solved.m_ProbeSet, Solved.m_Light, bIsNew);
    }

    if (m_Probes.GetProbeSetCount() != 0)
    {
        m_ProbeConstants = MakeProbeConstants(m_Probes);
    }

    m_ProbeMutex.Unlock();
}

/** @brief One pass, or as much of it as there is time for. What it has finished goes to where the renderer can fetch it. */
void RuntimeManager::RunPass(void)
{
    const bool bHasSettled = m_Worker.Update(kPassTime);

    m_FinishedMutex.Lock();

    for (size_t Index = 0; Index < m_Finished.size(); ++Index)
    {
        if (const Enlighten::SolvedLightmap& Solved = m_Worker.GetLightmap(Index); Solved.m_Version != m_Finished[Index].m_Version)
        {
            m_Finished[Index] = Solved;
        }
    }

    m_FinishedMutex.Unlock();
    UpdateProbes();

    m_Mutex.Lock();
    m_bHasSettled = bHasSettled;
    m_PassesUntilShown = std::max(m_PassesUntilShown - 1, 0);
    m_bHasWork = false;
    m_WorkIsDone.NotifyOne();
    m_Mutex.Unlock();
}

void RuntimeManager::ThreadMain(void* Argument)
{
    RuntimeManager& Manager = *static_cast<RuntimeManager*>(Argument);

    while (true)
    {
        Manager.m_Mutex.Lock();

        while (!Manager.m_bHasWork && !Manager.m_bQuit)
        {
            Manager.m_WorkIsThere.Wait(Manager.m_Mutex);
        }

        const bool bQuit = Manager.m_bQuit;
        Manager.m_Mutex.Unlock();

        if (bQuit)
        {
            return;
        }

        Manager.RunPass();
    }
}

} // namespace tp::gi
