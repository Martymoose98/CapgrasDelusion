#include "enlighten/BounceResampling.h"

namespace Enlighten
{

/** @brief Goes over the groups of pixels that the solver has marked as solved, and takes the mark away. 0x14075E8D0 (read). */
class SolvedGroups
{
public:
    SolvedGroups(std::span<const uint32_t> Starts, std::span<float> History) noexcept
        : m_Starts(Starts), m_History(History), m_Count(Starts.size() - 1)
    {
    }

    /** @brief The next one from Group on that has pixels for clusters, or the number of groups. */
    size_t Find(size_t Group) noexcept
    {
        while (Group < m_Count && !(m_History[Group] < 0.0f && m_Starts[Group + 1] != m_Starts[Group]))
        {
            ++Group;
        }

        if (Group < m_Count)
        {
            m_History[Group] = 0.0f;
        }

        return Group;
    }

    size_t GetCount(void) const noexcept { return m_Count; }

private:
    std::span<const uint32_t> m_Starts;
    std::span<float> m_History;
    size_t m_Count;
};

bool DoResampleBounce(const ResampleBounceParameters& Parameters) noexcept
{
    const ResamplingHeader* Resampling = Parameters.m_ResamplingData;
    IncidentLightingBuffer* Bounce = Parameters.m_BounceLighting;

    if (Resampling == nullptr || Resampling->m_Signature != kResamplingSignature || Resampling->m_Version != kResamplingVersion ||
        Parameters.m_Irradiance == nullptr || Bounce == nullptr || Bounce->m_ClusterCount != Resampling->m_ClusterCount ||
        Parameters.m_History.m_Values.size() + 1 < static_cast<size_t>(Resampling->m_StartCount))
    {
        return false;
    }

    const auto Pixels = Resampling->GetSinglePixels();
    const auto Starts = Resampling->GetStarts();
    const Float4 Scale = Float4::Splat(Parameters.m_IrradianceScale == 0.0f ? 1.0f : Parameters.m_IrradianceScale);
    SolvedGroups Solved(Starts, Parameters.m_History.m_Values);

    // The first round begins with the first group, solved or not, and goes on to the end of the first solved one. That is how retail does
    // it; groups that were kept only get the light that they already have.
    size_t Index = 0;

    for (size_t Group = Solved.Find(0); Group < Solved.GetCount();)
    {
        for (; Index < Starts[Group + 1]; ++Index)
        {
            const ResamplingHeader::SinglePixel& Pixel = Pixels[Index];
            const HalfColour& Light =
                Parameters.m_Irradiance[Pixel.m_X + static_cast<size_t>(Pixel.m_Y) * static_cast<size_t>(Parameters.m_IrradiancePitch)];
            const Float4 Value = UnpackHalf4(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(&Light)));

            StoreLightValue(Bounce->GetValues(), Pixel.m_Cluster, Bounce->m_Precision, Value / Scale);
        }

        Group = Solved.Find(Group + 1);
        Index = Group < Solved.GetCount() ? Starts[Group] : Index;
    }

    return true;
}

} // namespace Enlighten
