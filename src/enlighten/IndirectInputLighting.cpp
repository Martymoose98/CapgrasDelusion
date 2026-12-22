#include "enlighten/IndirectInputLighting.h"

#include <algorithm>
#include <cstring>

#include "capgras/Log.h"

namespace Enlighten
{

static const ClusterTreeHeader& GetTree(const InputWorkspaceHeader& Workspace) noexcept
{
    return *reinterpret_cast<const ClusterTreeHeader*>(reinterpret_cast<const uint8_t*>(&Workspace) + Workspace.m_TreeOffset);
}

// ---- the buffer ----------------------------------------------------------------------------------------------------

uint32_t InputLightingBuffer::GetSize(const InputWorkspace* Workspace, PrecisionHint Precision) noexcept
{
    const InputWorkspaceHeader* Header = GetInputWorkspaceHeader(Workspace);

    if (Header == nullptr)
    {
        return UINT32_MAX;
    }

    const ClusterTreeHeader& Tree = GetTree(*Header);
    const size_t Count = static_cast<size_t>(Tree.m_ClusterCount) + static_cast<size_t>(Tree.m_InnerNodeCount) + 1;

    return static_cast<uint32_t>(sizeof(InputLightingBuffer) + GetLightValueSize(Precision) * Count);
}

InputLightingBuffer* InputLightingBuffer::Create(void* Memory, const InputWorkspace& Workspace, PrecisionHint Precision) noexcept
{
    const InputWorkspaceHeader* Header = GetInputWorkspaceHeader(&Workspace);

    if (Header == nullptr || Memory == nullptr)
    {
        return nullptr;
    }

    auto* Buffer = static_cast<InputLightingBuffer*>(Memory);
    Buffer->m_SystemId = Workspace.m_SystemId;
    Buffer->m_ClusterCount = Header->m_ClusterCount;
    Buffer->m_Size = GetSize(&Workspace, Precision);
    Buffer->m_Unknown18 = 0;
    Buffer->m_Precision = Precision;
    memset(Buffer->GetValues(), 0, Buffer->m_Size - sizeof(InputLightingBuffer));

    return Buffer;
}

size_t InputLightingBuffer::GetValueCount(void) const noexcept
{
    return (m_Size - sizeof(InputLightingBuffer)) / GetLightValueSize(m_Precision);
}

bool InputLightingBuffer::HasSettled(void) const noexcept
{
    static constexpr float kLeastChange = 1.0e-10f;
    static constexpr float kLeastChangeOfHalves = 1.0e-4f;

    const size_t Root = GetValueCount() - 2; // the last one is always 0
    const float Change = LoadLightValue(GetValues(), Root, m_Precision).Splat<3>().GetX();

    return (m_Precision == PrecisionHint::Half ? kLeastChangeOfHalves : kLeastChange) > Change;
}

// ---- the sum -------------------------------------------------------------------------------------------------------

void FillClusterTree(const InputWorkspaceHeader& Workspace, InputLightingBuffer& Lighting) noexcept
{
    static constexpr float kByteScale = 1.0f / 255.0f;
    const ClusterTreeHeader& Tree = GetTree(Workspace);
    const uint8_t* ClusterSizes = reinterpret_cast<const uint8_t*>(&Tree + 1);
    const uint8_t* ChildCounts = ClusterSizes + Tree.m_ClusterCount;
    const uint8_t* Weights = ChildCounts + Tree.m_InnerNodeCount;
    size_t Child = 0;
    size_t Node = static_cast<size_t>(Tree.m_ClusterCount);

    for (int32_t Index = 0; Index < Tree.m_InnerNodeCount; ++Index, ++Node)
    {
        Float4 Sum = Float4::Zero();

        for (uint32_t Left = ChildCounts[Index]; Left > 0; --Left, ++Child)
        {
            const Float4 Weight = Float4::Splat(static_cast<float>(Weights[Child]));
            Sum = Sum + LoadLightValue(Lighting.GetValues(), Child, Lighting.m_Precision) * Weight;
        }

        StoreLightValue(Lighting.GetValues(), Node, Lighting.m_Precision, Sum * Float4::Splat(kByteScale));
    }

    StoreLightValue(Lighting.GetValues(), Node, Lighting.m_Precision, Float4::Zero());
}

bool DoIndirectInputLighting(const IndirectInputLightingParameters& Parameters, InputLightingBuffer& Output) noexcept
{
    static constexpr float kThird = 1.0f / 3.0f;
    const InputWorkspaceHeader* Header = GetInputWorkspaceHeader(Parameters.m_InputWorkspace);

    if (Parameters.m_Emissive == nullptr)
    {
        capgras::NotBuilt(0x140770E70, "input lighting without an emissive buffer");
    }

    if (Header == nullptr || Parameters.m_BounceLighting == nullptr || Parameters.m_Albedo == nullptr || Parameters.m_Emissive == nullptr)
    {
        return false;
    }

    const int32_t ClusterCount = Header->m_ClusterCount;
    const auto DoesFit = [ClusterCount](const auto* Buffer) { return Buffer->m_ClusterCount == ClusterCount; };

    if (!std::ranges::all_of(Parameters.m_DirectLighting, DoesFit) || !DoesFit(Parameters.m_Albedo) || !DoesFit(Parameters.m_Emissive))
    {
        return false;
    }

    const auto Load = [](const IncidentLightingBuffer& Buffer, size_t Cluster)
    { return LoadLightValue(Buffer.GetValues(), Cluster, Buffer.m_Precision); };
    const Float4 BounceScale = Float4::Splat(Parameters.m_BounceScale);
    const Float4 ChangeWeights = KeepXyz(Float4::Splat(kThird));

    for (size_t Cluster = 0; Cluster < static_cast<size_t>(ClusterCount); ++Cluster)
    {
        Float4 Direct = Float4::Zero();

        for (const IncidentLightingBuffer* Buffer : Parameters.m_DirectLighting)
        {
            Direct = Direct + Load(*Buffer, Cluster);
        }

        Float4 Bounce = Load(*Parameters.m_BounceLighting, Cluster);

        if (Parameters.m_SecondBounceLighting != nullptr)
        {
            Bounce = Bounce + Load(*Parameters.m_SecondBounceLighting, Cluster);
        }

        const Float4 Albedo = Parameters.m_Albedo->GetValues()[Cluster].Unpack();
        const Float4 Emissive =
            UnpackHalf4(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(Parameters.m_Emissive->GetValues() + Cluster)));
        const Float4 Light = (Bounce * BounceScale + Direct) * Albedo + Emissive;

        const Float4 Before = LoadLightValue(Output.GetValues(), Cluster, Output.m_Precision);
        const Float4 Change = Dot4(Absolute(Before - Light), ChangeWeights);

        StoreLightValue(Output.GetValues(), Cluster, Output.m_Precision, Select(MaskXyz(), Light, Change));
    }

    FillClusterTree(*Header, Output);
    Output.m_Unknown18 = 0;

    return true;
}

} // namespace Enlighten
