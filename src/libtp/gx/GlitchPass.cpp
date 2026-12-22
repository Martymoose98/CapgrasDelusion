#include "libtp/gx/GlitchPass.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

uint32_t GlitchRandom::Advance(void) noexcept
{
    const uint32_t Mixed = m_State[0] ^ (m_State[0] << 11);
    const uint32_t Last = m_State[3];
    m_State = { m_State[1], m_State[2], Last, Mixed ^ Last ^ ((Mixed ^ (Last >> 11)) >> 8) };

    return m_State[3];
}

float GlitchRandom::GetPart(void) noexcept
{
    static constexpr uint32_t kSteps = 1u << 24;

    return static_cast<float>(Advance() % (kSteps + 1)) / static_cast<float>(kSteps);
}

uint32_t GlitchRandom::GetNumber(uint32_t Least, uint32_t Greatest) noexcept
{
    return Least + Advance() % (Greatest - Least + 1);
}

bool GlitchPass::Initialize(PfxSystem& Owner)
{
    return Owner.CreateProgram(m_Program, "pfx_glitch_p.shbin") && m_Constants.Initialize(Owner.GetDevice());
}

/** @brief All bare numbers of this function are retail's, and nothing says what they were called. */
CbGlitch GlitchPass::Update(const GlitchSetting& Setting, float Seconds, float DeltaSeconds, uint32_t Width, uint32_t Height) noexcept
{
    static constexpr float kUsualFps = 60.0f;
    static constexpr uint32_t kGreatestStride = 32;
    static constexpr float kFullTurn = 2.0f * std::numbers::pi_v<float>;
    static constexpr auto Cube = [](float Value) { return Value * Value * Value; };

    m_JumpPlace += DeltaSeconds * Setting.m_Jump * 11.3f;
    m_BlockTime += DeltaSeconds * kUsualFps * 0.5f;

    if (m_BlockTime > 1.0f)
    {
        m_BlockSeed1 += m_Random.GetPart() < 0.99f ? 251 : 0;
        m_BlockSeed2 += m_Random.GetPart() < 0.299f ? 373 : 0;

        if (m_Random.GetPart() < 0.25f)
        {
            m_BlockStride = m_Random.GetNumber(1, kGreatestStride);
        }

        m_BlockTime = 0.0f;
    }

    CbGlitch Result;
    Result.m_Drift[0] = std::fmod(Seconds * 606.11f, kFullTurn);
    Result.m_Drift[1] = Setting.m_Drift * 0.04f;
    Result.m_Jitter[0] = std::max(1.001f - Setting.m_Jitter * 1.2f, 0.0f);
    Result.m_Jitter[1] = Cube(Setting.m_Jitter) * 0.05f + 0.002f;
    Result.m_Jump[0] = m_JumpPlace;
    Result.m_Jump[1] = Setting.m_Jump;
    Result.m_Shake = Setting.m_Shake * 0.2f;
    Result.m_Seed = static_cast<uint32_t>(static_cast<int32_t>(Seconds * 10000.0f));
    Result.m_ScreenSize[0] = static_cast<float>(Width);
    Result.m_ScreenSize[1] = static_cast<float>(Height);
    Result.m_ScreenSizeInverse[0] = 1.0f / Result.m_ScreenSize[0];
    Result.m_ScreenSizeInverse[1] = 1.0f / Result.m_ScreenSize[1];
    Result.m_BlockSize = static_cast<uint32_t>(std::max(Setting.m_BlockSize, 1.0f));
    Result.m_BlockSizeSub = static_cast<uint32_t>(std::max(Setting.m_BlockSizeSub, 1.0f));
    Result.m_BlockStrength = Cube(Setting.m_BlockStrength);
    Result.m_BlockStrengthSub = Cube(Setting.m_BlockStrengthSub);
    Result.m_BlockStride = m_BlockStride;
    Result.m_BlockSeed1 = m_BlockSeed1;
    Result.m_BlockSeed2 = m_BlockSeed2;

    return Result;
}

void GlitchPass::Execute(const PfxSystem& Owner, rhi::CommandList& Commands, const PictureTarget& Source, const PictureTarget& Target,
                         float Seconds, float DeltaSeconds, uint32_t FrameSlot)
{
    const CbGlitch Constants = Update(Owner.GetSettings().m_Glitch, Seconds, DeltaSeconds, Source.m_Width, Source.m_Height);
    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Program.CreateSet();
    Set->SetConstants("CbGlitch", m_Constants.Write(FrameSlot, Constants));
    Set->SetTexture("ColorMap", Source.m_View);

    Commands.BeginEvent(L"Glitch");
    Owner.Draw(Commands, Target, m_Program, *Set);
    Commands.EndEvent();
}

} // namespace tp::gx
