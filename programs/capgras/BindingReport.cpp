#include "BindingReport.h"

#include <cstdio>
#include <iterator>

#include "capgras/Log.h"
#include "libtp/rhi/Device.h"

using tp::rhi::BindingAudit;

static const char* GetKindName(BindingAudit::Kind Kind) noexcept
{
    static constexpr const char* kNames[] = { "texture",       "sampler", "constants", "constants too short",
                                              "constant is 0", "output",  "vertices" };
    static_assert(std::size(kNames) == static_cast<size_t>(BindingAudit::Kind::Count));

    return kNames[static_cast<size_t>(Kind)];
}

void BindingReport::Update(tp::rhi::Device& Device, uint64_t DrawnFrames)
{
    if (m_Path.empty() || m_bIsDone)
    {
        return;
    }

    if (!m_Audit.has_value())
    {
        Device.SetBindingAudit(&m_Audit.emplace());
    }
    else if (DrawnFrames >= m_FrameCount)
    {
        Device.SetBindingAudit(nullptr);
        m_bIsDone = true;
        m_bHasFailed = !Write();
        m_Audit.reset(); // before the device is gone
    }
}

bool BindingReport::Write(void) const
{
    FILE* File = nullptr;

    if (fopen_s(&File, m_Path.c_str(), "w") != 0 || File == nullptr)
    {
        capgras::Log("cannot write what the shaders miss");
        return false;
    }

    const std::vector<BindingAudit::Input> Missing = m_Audit->GetMissing();
    fprintf(File, "pass,kind,name,draws,draws_without,shaders,one_of_them\n");

    for (const BindingAudit::Input& One : Missing)
    {
        fprintf(File, "%ls,%s,%s,%llu,%llu,%zu,%s\n", One.m_Pass.c_str(), GetKindName(One.m_Kind), One.m_Name.c_str(), One.m_WantedCount,
                One.m_MissingCount, One.m_Shaders.size(), One.m_Shaders.begin()->c_str());
    }

    fclose(File);
    capgras::Log("%llu draws and dispatches have been looked at: %zu things are missing", m_Audit->GetCheckedCount(), Missing.size());

    return true;
}
