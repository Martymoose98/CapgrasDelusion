#include "enlighten/CpuWorker.h"

#include <algorithm>
#include <cstring>

#include "capgras/Log.h"
#include "enlighten/BounceResampling.h"
#include "enlighten/DirectInputLighting.h"
#include "enlighten/DirectionalVisibility.h"
#include "enlighten/IndirectInputLighting.h"
#include "enlighten/IrradianceSolver.h"
#include "enlighten/SolverParts.h"

namespace Enlighten
{

// What the game sets for its worker, 0x140715D00 and 0x140717FB0 (read).
static constexpr PrecisionHint kPrecision = PrecisionHint::Full;
static constexpr float kOutputScale = 1.0f;
static constexpr float kBounceScale = 0.9f; // 0x14130B9D8
static constexpr float kCoherenceThreshold = 0.01f;
static constexpr float kSolveAll = -1.0f;
static constexpr float kLeastLight = 1.0e-4f; // in 0x14077F3B0
static constexpr bool kWithRebalancing = true;

// ---- a system ------------------------------------------------------------------------------------------------------

/** @brief A system at work. Retail's CpuSystem and CpuSystemSolutionSpace (RTTI) in one: the game never has more than one solution. */
struct CpuWorker::CpuSystem
{
    /** @brief How much of the system a sun reaches, and for which direction that was worked out. */
    struct SunShadow
    {
        float m_Direction[4];
        std::vector<uint8_t> m_Visibility;
    };

    SystemDataBlock m_Data;
    Geo::AlignedBytes m_AlbedoMemory;
    Geo::AlignedBytes m_EmissiveMemory;
    Geo::AlignedBytes m_DirectMemory;
    Geo::AlignedBytes m_BounceMemory;
    Geo::AlignedBytes m_InputMemory;
    std::unique_ptr<PrecomputedVisibilityWorkspace> m_pVisibility;
    std::vector<SunShadow> m_Shadows; // one for each light, empty for those that are no suns
    bool m_bHasToSum = true;          // something that goes into the sum is new

    // With a lightmap.
    const RadSystemCore* m_pCore = nullptr;
    SolvedLightmap m_Lightmap;
    std::vector<float> m_History;
    std::vector<const InputLightingBuffer*> m_Inputs; // for each system that the lightmap names
    float m_InputHash = 0.0f;
    bool m_bIsNew = true; // never solved

    AlbedoBuffer* GetAlbedo(void) noexcept { return reinterpret_cast<AlbedoBuffer*>(m_AlbedoMemory.data()); }
    EmissiveBuffer* GetEmissive(void) noexcept { return reinterpret_cast<EmissiveBuffer*>(m_EmissiveMemory.data()); }
    IncidentLightingBuffer* GetDirect(void) noexcept { return reinterpret_cast<IncidentLightingBuffer*>(m_DirectMemory.data()); }
    IncidentLightingBuffer* GetBounce(void) noexcept { return reinterpret_cast<IncidentLightingBuffer*>(m_BounceMemory.data()); }
    InputLightingBuffer* GetInput(void) noexcept { return reinterpret_cast<InputLightingBuffer*>(m_InputMemory.data()); }

    void CreateBuffers(void);
};

void CpuWorker::CpuSystem::CreateBuffers(void)
{
    const InputWorkspace* Workspace = m_Data.GetInputWorkspace();

    m_AlbedoMemory = Geo::AlignedBytes(AlbedoBuffer::GetSize(Workspace));
    m_EmissiveMemory = Geo::AlignedBytes(EmissiveBuffer::GetSize(Workspace));
    m_DirectMemory = Geo::AlignedBytes(IncidentLightingBuffer::GetSize(Workspace, kPrecision));
    m_BounceMemory = Geo::AlignedBytes(IncidentLightingBuffer::GetSize(Workspace, kPrecision));
    m_InputMemory = Geo::AlignedBytes(InputLightingBuffer::GetSize(Workspace, kPrecision));

    AlbedoBuffer::Create(Workspace, m_AlbedoMemory.data());
    EmissiveBuffer::Create(Workspace, m_EmissiveMemory.data());
    IncidentLightingBuffer::Create(m_DirectMemory.data(), *Workspace, kPrecision);
    IncidentLightingBuffer::Create(m_BounceMemory.data(), *Workspace, kPrecision);
    InputLightingBuffer::Create(m_InputMemory.data(), *Workspace, kPrecision);

    if (const VisibilityHeader* Visibility = m_Data.GetVisibilityData(); Visibility != nullptr)
    {
        m_pVisibility = std::make_unique<PrecomputedVisibilityWorkspace>(*Visibility, GetInputWorkspaceHeader(Workspace)->m_ClusterCount);
    }

    m_pCore = m_Data.GetRadSystemCore(0);

    if (m_pCore == nullptr)
    {
        return;
    }

    const auto* Radiosity = m_pCore->m_RadiosityPrecomp.Get<RadiosityHeader>();
    const size_t PixelCount = size_t{ Radiosity->m_Width } * Radiosity->m_Height;

    m_Lightmap.m_SystemId = m_Data.GetId();
    m_Lightmap.m_Width = Radiosity->m_Width;
    m_Lightmap.m_Height = Radiosity->m_Height;
    m_Lightmap.m_Irradiance.resize(PixelCount);
    m_Lightmap.m_Directions.resize(PixelCount);
    m_History.resize(SolverHistory::GetCount(*Radiosity));
}

// ---- what there is to light ----------------------------------------------------------------------------------------

CpuWorker::CpuWorker(void) = default;
CpuWorker::~CpuWorker(void) = default;

const char* CpuWorker::AddSystem(Geo::IGeoInputStream& File)
{
    auto System = std::make_unique<CpuSystem>();
    const char* Fault = System->m_Data.Load(File);
    Fault = Fault != nullptr ? Fault : System->m_Data.FindFault();

    if (Fault != nullptr)
    {
        return Fault;
    }

    const auto HasSameId = [&System](const auto& Other) { return Other->m_Data.GetId() == System->m_Data.GetId(); };

    if (std::ranges::any_of(m_Systems, HasSameId))
    {
        return "the system is there already";
    }

    System->CreateBuffers();

    if (System->m_pCore != nullptr)
    {
        m_Lightmaps.push_back(&System->m_Lightmap);
    }

    m_Systems.push_back(std::move(System));
    FindInputs();

    return nullptr;
}

bool CpuWorker::SetAlbedo(const Geo::GeoGuid& SystemId, const TextureParams& Albedo)
{
    const auto Found = std::ranges::find_if(m_Systems, [&SystemId](const auto& System) { return System->m_Data.GetId() == SystemId; });

    if (Found == m_Systems.end())
    {
        return false;
    }

    CpuSystem& System = **Found;
    System.m_bHasToSum = true;

    return InitialiseAlbedoBufferFromTexture(*System.m_Data.GetMaterialData(), Albedo, *System.GetAlbedo());
}

void CpuWorker::RemoveAllSystems(void) noexcept
{
    m_Systems.clear();
    m_Lightmaps.clear();
    m_Phase = Phase::Environment;
    m_NextTask = 0;
}

/** @brief The light of the systems that each lightmap names. A new system may be one that another was waiting for. 0x14078F650 (read). */
void CpuWorker::FindInputs(void)
{
    for (const auto& System : m_Systems)
    {
        if (System->m_pCore == nullptr)
        {
            continue;
        }

        System->m_Inputs.clear();

        for (const Geo::GeoGuid& Id : System->m_pCore->m_RadiosityPrecomp.Get<RadiosityHeader>()->GetSystems())
        {
            const auto Found = std::ranges::find_if(m_Systems, [&Id](const auto& Other) { return Other->m_Data.GetId() == Id; });
            System->m_Inputs.push_back(Found != m_Systems.end() ? (*Found)->GetInput() : nullptr);
        }
    }
}

void CpuWorker::SetLights(std::vector<InputLight> Lights)
{
    m_Lights = std::move(Lights);
    m_LightPointers.clear();

    for (const InputLight& Light : m_Lights)
    {
        m_LightPointers.push_back(std::visit([](const auto& Kind) -> const InputLightBase* { return &Kind; }, Light));
    }
}

void CpuWorker::SetEnvironment(std::span<const Float4> Values)
{
    if (m_Environment.m_Buffer.empty())
    {
        m_Environment.m_Buffer = Geo::AlignedBytes(GetEnvironmentBufferSize(kEnvironmentResolution, kPrecision));
        CreateEnvironmentInputLightingBuffer(m_Environment.m_Buffer.data(), kEnvironmentResolution, kPrecision);
    }

    m_Environment.m_Values.assign(Values.begin(), Values.end());
}

const InputLightingBuffer* CpuWorker::GetEnvironment(void) const noexcept
{
    return m_Environment.m_Buffer.empty() ? nullptr : reinterpret_cast<const InputLightingBuffer*>(m_Environment.m_Buffer.data());
}

// ---- a pass --------------------------------------------------------------------------------------------------------

bool CpuWorker::Update(Clock::duration AtMost)
{
    const Clock::time_point End = Clock::now() + AtMost;
    const Phase Begin = m_Phase;

    do
    {
        RunPhase(End);
    } while (m_Phase != Begin && Clock::now() < End);

    return m_Phase == Phase::Environment && !m_bHasSolved;
}

void CpuWorker::RunPhase(Clock::time_point End)
{
    // The tasks of a phase, one for each system. Retail shares them out to a group of threads; the game's group is one thread.
    const auto RunTasks = [this, End](auto Task, Phase Next)
    {
        while (m_NextTask < m_Systems.size())
        {
            (this->*Task)(*m_Systems[m_NextTask++]);

            if (Clock::now() >= End)
            {
                break;
            }
        }

        if (m_NextTask >= m_Systems.size())
        {
            m_NextTask = 0;
            m_Phase = Next;
        }
    };

    switch (m_Phase)
    {
    case Phase::Environment:
        m_bHasSolved = false;

        // Also when it is the same as before: that is how a sky that was new becomes one that has not changed.
        if (!m_Environment.m_Buffer.empty())
        {
            SetEnvironmentLightValues(*reinterpret_cast<InputLightingBuffer*>(m_Environment.m_Buffer.data()), m_Environment.m_Values,
                                      kEnvironmentResolution);
        }

        m_Phase = Phase::Visibility;
        break;

    case Phase::Visibility:
        for (const auto& System : m_Systems)
        {
            UpdateVisibility(*System);
        }

        m_Phase = Phase::InputLighting;
        break;

    case Phase::InputLighting:
        RunTasks(&CpuWorker::UpdateInputLighting, Phase::SolveTasks);
        break;

    case Phase::SolveTasks:
        RunTasks(&CpuWorker::SolveLightmap, Phase::Environment);
        break;
    }
}

/** @brief 0x14077A990 with 0x14078C2B0 (read): only for a sun whose direction is another than the last time. */
void CpuWorker::UpdateVisibility(CpuSystem& System) const
{
    System.m_Shadows.resize(m_Lights.size());

    for (size_t Index = 0; Index < m_Lights.size(); ++Index)
    {
        const auto* Sun = std::get_if<InputDirectionalLight>(&m_Lights[Index]);
        CpuSystem::SunShadow& Shadow = System.m_Shadows[Index];

        if (Sun == nullptr || System.m_pVisibility == nullptr)
        {
            Shadow.m_Visibility.clear();
            continue;
        }

        const bool bIsNew = Shadow.m_Visibility.empty();

        if (!bIsNew && std::ranges::equal(Shadow.m_Direction, Sun->m_Direction))
        {
            continue;
        }

        const InputWorkspace& Workspace = *System.m_Data.GetInputWorkspace();
        std::ranges::copy(Sun->m_Direction, Shadow.m_Direction);
        Shadow.m_Visibility.resize(CalcLightVisibilitySize(Workspace, InputLightType::Directional));
        SetDirectionalVisibility(Workspace, *System.m_pVisibility, Sun->m_Direction, Shadow.m_Visibility);
    }
}

/** @brief The light of the lamps on a system, and the sum of all that it shines with. 0x14077E9D0 (read). */
void CpuWorker::UpdateInputLighting(CpuSystem& System)
{
    const InputWorkspace* Workspace = System.m_Data.GetInputWorkspace();
    std::vector<const uint8_t*> Visibility;

    for (const CpuSystem::SunShadow& Shadow : System.m_Shadows)
    {
        // Without a shadow a light reaches everything: so it is for all lamps but the sun, see SetDirectionalVisibility.
        Visibility.push_back(Shadow.m_Visibility.empty() ? nullptr : Shadow.m_Visibility.data());
    }

    if (const size_t Needed = GetDirectInputLightingScratchSize(m_LightPointers); m_Scratch.size() < Needed)
    {
        m_Scratch = Geo::AlignedBytes(Needed);
    }

    DoDirectInputLighting({ Workspace, m_LightPointers, Visibility.data(), System.GetDirect() }, { m_Scratch.data(), m_Scratch.size() });

    if (!System.m_bHasToSum && !System.GetDirect()->HasChanged() && System.GetInput()->HasSettled())
    {
        return;
    }

    const IncidentLightingBuffer* const Direct[] = { System.GetDirect() };
    DoIndirectInputLighting({ Workspace, Direct, System.GetBounce(), nullptr, System.GetAlbedo(), System.GetEmissive(), kBounceScale },
                            *System.GetInput());
    System.m_bHasToSum = false;
}

/** @brief 0x1407291D0 (read). */
bool CpuWorker::HaveInputsSettled(const CpuSystem& System) const noexcept
{
    const auto IsSettled = [](const InputLightingBuffer* Input) { return Input == nullptr || Input->HasSettled(); };

    return std::ranges::all_of(System.m_Inputs, IsSettled) && IsSettled(GetEnvironment());
}

/** @brief 0x14077F770 with 0x14077F3B0 (read). */
void CpuWorker::SolveLightmap(CpuSystem& System)
{
    if (System.m_pCore == nullptr)
    {
        return;
    }

    // The sky may come and go; the hash of the others changes with FindInputs.
    std::vector<const InputLightingBuffer*> Inputs = System.m_Inputs;
    Inputs.push_back(GetEnvironment());
    const bool bAreSameInputs = UpdateInputHash(Inputs, System.m_InputHash);

    if (bAreSameInputs && !System.m_bIsNew && HaveInputsSettled(System))
    {
        return;
    }

    if (const size_t Needed = GetIrradianceScratchSize(*System.m_pCore); m_Scratch.size() < Needed)
    {
        m_Scratch = Geo::AlignedBytes(Needed);
    }

    SolvedLightmap& Lightmap = System.m_Lightmap;
    const float Threshold = System.m_bIsNew ? kSolveAll : kCoherenceThreshold;
    const IrradianceTask Task = { System.m_pCore,
                                  System.m_Inputs,
                                  GetEnvironment(),
                                  Lightmap.m_Irradiance.data(),
                                  Lightmap.m_Width,
                                  Lightmap.m_Directions.data(),
                                  Lightmap.m_Width,
                                  { System.m_History },
                                  kOutputScale,
                                  Threshold,
                                  kLeastLight,
                                  kWithRebalancing };
    uint32_t SolvedPixels = 0;

    if (const char* Fault = SolveIrradiance(Task, { m_Scratch.data(), m_Scratch.size() }, SolvedPixels); Fault != nullptr)
    {
        capgras::Log("a lightmap cannot be solved: %s", Fault);
        return;
    }

    System.m_bIsNew = false;
    m_bHasSolved = true;
    Lightmap.m_Version += SolvedPixels != 0 ? 1 : 0;

    DoResampleBounce({ System.m_pCore->m_ResamplingData.Get<ResamplingHeader>(), Lightmap.m_Irradiance.data(), Lightmap.m_Width,
                       { System.m_History }, kOutputScale, System.GetBounce() });
    System.m_bHasToSum = true;
}

} // namespace Enlighten
