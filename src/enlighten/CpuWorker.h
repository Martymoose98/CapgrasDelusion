#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <variant>
#include <vector>

#include "enlighten/EnvironmentLighting.h"
#include "enlighten/GeoInputStream.h"
#include "enlighten/InputLight.h"
#include "enlighten/MaterialBuffers.h"
#include "enlighten/ProbeBounce.h"
#include "enlighten/ProbeSolver.h"
#include "enlighten/RadProbeSetCore.h"
#include "enlighten/SystemDataBlock.h"
#include "enlighten/Vec128.h"

namespace Enlighten
{

/** @brief A light of any of the kinds that the game has. */
using InputLight = std::variant<InputDirectionalLight, InputPointLight, InputSpotlight, InputRectangleLight>;

/** @brief A solved lightmap: a colour for each pixel, and where the light comes from. */
struct SolvedLightmap
{
    Geo::GeoGuid m_SystemId;
    int32_t m_Width = 0;
    int32_t m_Height = 0;
    std::vector<HalfColour> m_Irradiance;   // R16G16B16A16_FLOAT
    std::vector<PackedColour> m_Directions; // R8G8B8A8_UNORM
    uint32_t m_Version = 0;                 // one more with every solve that changed a pixel
};

/** @brief A set of probes and their light: that of the probes, and behind it that of the virtual ones. */
struct SolvedProbes
{
    const RadProbeSetCore& m_ProbeSet;
    std::span<const ProbeLight> m_Light;
    uint32_t m_Version; // one more with every solve that changed a probe
};

/**
 * @brief Works on the light of all systems, a pass at a time: the sky, the shadows of the suns, the light on every system, then the
 * lightmaps, each of which gives its light back for the next pass, and the probes. After retail's MultithreadCpuWorker (RTTI); the queue of
 * commands in front of it is not needed: the caller changes things between two updates.
 */
class CpuWorker
{
public:
    static constexpr size_t kEnvironmentResolution = 16; // of each side of the sky's cube; 0x14071FC70 (read)
    static constexpr size_t kEnvironmentValueCount = kCubeFaces * kEnvironmentResolution * kEnvironmentResolution;

    using Clock = std::chrono::steady_clock;

    CpuWorker(void);
    ~CpuWorker(void);

    CpuWorker(const CpuWorker&) = delete;
    CpuWorker& operator=(const CpuWorker&) = delete;

    /** @brief Takes a system of a level, a .system_sse. Part of 0x14071B7F0 (read). @return null, or what is wrong. */
    const char* AddSystem(Geo::IGeoInputStream& File);

    /** @brief The colours of a system's surfaces; without them it throws no light back. False when there is no such system. */
    bool SetAlbedo(const Geo::GeoGuid& SystemId, const TextureParams& Albedo);

    /** @brief Takes a set of probes of a level, a .ps_sse. Part of 0x14071B5B0 and 0x140778300 (read). @return null, or what is wrong. */
    const char* AddProbeSet(Geo::IGeoInputStream& File);

    /** @brief Lets go of all systems and probe sets. */
    void RemoveAll(void) noexcept;
    size_t GetSystemCount(void) const noexcept { return m_Systems.size(); }

    /** @brief All lights from now on. Those of a kind are added up in the order given. */
    void SetLights(std::vector<InputLight> Lights);

    /** @brief The light of the sky, kEnvironmentValueCount values: six sides, row after row. 0x14078D770 (read). */
    void SetEnvironment(std::span<const Float4> Values);
    void RemoveEnvironment(void) noexcept { m_Environment = {}; }

    /**
     * @brief Goes on with the pass, until it is back where it began or the time is over; then the next call takes it up. 0x14078E5E0 with
     * 0x14077E9D0, 0x14077F770, 0x14077F3B0 and 0x14077E050 (read).
     * @return whether nothing is left to do for the lights that there are: every lightmap and every probe has settled.
     */
    bool Update(Clock::duration AtMost);

    /** @brief Those systems that have a lightmap. Null behind the last. */
    size_t GetLightmapCount(void) const noexcept { return m_Lightmaps.size(); }
    const SolvedLightmap& GetLightmap(size_t Index) const noexcept { return *m_Lightmaps[Index]; }

    size_t GetProbeSetCount(void) const noexcept { return m_ProbeSets.size(); }
    SolvedProbes GetProbes(size_t Index) const noexcept;

private:
    struct CpuSystem;
    struct CpuProbeSet;

    enum class Phase : uint32_t
    {
        Environment,
        Visibility,
        InputLighting,
        SolveTasks,
    };

    void RunPhase(Clock::time_point End);
    void UpdateVisibility(CpuSystem& System) const;
    void UpdateInputLighting(CpuSystem& System);
    void UpdateProbeBounce(CpuSystem& System);
    void ListProbeSets(void);
    void SolveLightmap(CpuSystem& System);
    void SolveProbes(CpuProbeSet& Set);
    void FindInputs(void);
    std::vector<const InputLightingBuffer*> FindInputs(std::span<const Geo::GeoGuid> Systems) const;
    bool HaveSettled(std::span<const InputLightingBuffer* const> Inputs) const noexcept;
    const DirectionPalette& GetPalette(const RadProbeSetMetaData& ProbeSet);
    const InputLightingBuffer* GetEnvironment(void) const noexcept;

    std::vector<std::unique_ptr<CpuSystem>> m_Systems;
    std::vector<const SolvedLightmap*> m_Lightmaps;
    std::vector<std::unique_ptr<CpuProbeSet>> m_ProbeSets;
    std::vector<std::unique_ptr<const DirectionPalette>> m_Palettes; // for each kind of axes among the probe sets
    std::vector<InterpolationInputSet> m_InterpolationSets;          // the probe sets, for the systems without a lightmap
    uint32_t m_ProbeListVersion = 0;                                 // one more with every new list
    uint32_t m_ProbeLightVersion = 0;                                // one more whenever a probe has new light
    bool m_bHasNewProbeSets = false;

    std::vector<InputLight> m_Lights;
    std::vector<const InputLightBase*> m_LightPointers;

    struct Environment
    {
        std::vector<Float4> m_Values;
        Geo::AlignedBytes m_Buffer; // an InputLightingBuffer
    };

    Environment m_Environment;
    Geo::AlignedBytes m_Scratch;
    Phase m_Phase = Phase::Environment;
    size_t m_NextTask = 0;
    bool m_bHasSolved = false; // in this pass
};

} // namespace Enlighten
