#include "libtp/rs/ColorGradingTextureUpdater.h"

#include <bit>

namespace tp::rs
{

static constexpr uint32_t kSize = gx::ColorGradingSetting::kSampleCount;
static constexpr uint32_t kChannelCount = 4; // the last one is not used

/** @brief A number from 0 to 1 with 16 bits, rounded up from the middle on. 0x140894340 (read) does it for any number. */
static uint16_t MakeHalf(float Value) noexcept
{
    static constexpr float kLeastNormal = 1.0f / 16384.0f; // 2^-14
    static constexpr float kSmallSteps = 16777216.0f;      // 2^24: below that number the steps are all alike
    static constexpr uint32_t kLostBits = 13;
    static constexpr uint32_t kRounding = 1u << (kLostBits - 1);
    static constexpr uint32_t kExponentDifference = (127u - 15u) << 23;

    if (Value < kLeastNormal)
    {
        return static_cast<uint16_t>(Value * kSmallSteps + 0.5f);
    }

    return static_cast<uint16_t>((std::bit_cast<uint32_t>(Value) - kExponentDifference + kRounding) >> kLostBits);
}

bool ColorGradingTextureUpdater::Initialize(rhi::Device& Device)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(13); // R16G16B16A16_FLOAT

    rhi::TextureDesc Desc;
    Desc.m_Type = rhi::TextureType::Texture3D;
    Desc.m_Width = kSize;
    Desc.m_Height = kSize;
    Desc.m_DepthOrArraySize = kSize;
    Desc.m_Format = kFormat;
    m_Texture = Device.CreateTexture("color_grading_lut", Desc);
    m_View = m_Texture ? Device.CreateTextureView(*m_Texture) : rhi::RefPtr<rhi::TextureView>();
    bool IsComplete = static_cast<bool>(m_View);

    Desc.m_Flags = 0;
    Desc.m_Usage = rhi::TextureUsage::Upload;

    for (rhi::RefPtr<rhi::Texture>& Copy : m_Copies)
    {
        Copy = Device.CreateTexture("color_grading_lut_upload", Desc);
        IsComplete = IsComplete && Copy;
    }

    if (!IsComplete)
    {
        *this = ColorGradingTextureUpdater();
    }

    return IsComplete;
}

/** @brief Red goes to the right, green down and blue into the depth; each colour depends on its own place alone. */
void ColorGradingTextureUpdater::Fill(rhi::Texture& Copy, const gx::ColorGradingSetting& Setting) const
{
    uint16_t Halves[kSize][3];

    for (uint32_t Index = 0; Index < kSize; ++Index)
    {
        for (uint32_t Channel = 0; Channel < 3; ++Channel)
        {
            Halves[Index][Channel] = MakeHalf(Setting.m_Samples[Index][Channel]);
        }
    }

    const rhi::SubresourceLayout& Layout = Copy.GetSubresourceLayout(0);
    uint8_t* Memory = Copy.Map() + Layout.m_Offset;

    for (uint32_t Blue = 0; Blue < kSize; ++Blue)
    {
        for (uint32_t Green = 0; Green < kSize; ++Green)
        {
            auto* Texel = reinterpret_cast<uint16_t*>(Memory + Blue * Layout.m_SlicePitch + Green * Layout.m_RowPitch);

            for (uint32_t Red = 0; Red < kSize; ++Red, Texel += kChannelCount)
            {
                Texel[0] = Halves[Red][0];
                Texel[1] = Halves[Green][1];
                Texel[2] = Halves[Blue][2];
            }
        }
    }

    Copy.Unmap();
}

const rhi::RefPtr<rhi::TextureView>& ColorGradingTextureUpdater::Record(rhi::Device& Device, rhi::CommandList& Commands,
                                                                        const gx::ColorGradingSetting& Setting, uint32_t FrameSlot)
{
    static const rhi::RefPtr<rhi::TextureView> s_Nothing;

    if (!Setting.m_bEnabled || (!m_View && !Initialize(Device)))
    {
        return s_Nothing;
    }

    if (!(m_Filled == Setting))
    {
        rhi::Texture& Copy = *m_Copies[FrameSlot];
        Fill(Copy, Setting);
        Commands.CopyTextureRegion(*m_Texture, 0, Copy, 0);
        m_Filled = Setting;
    }

    return m_View;
}

} // namespace tp::rs
