#include "TextureViewTask.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <d3dcompiler.h>

#include "capgras/Log.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::gx::GxRenderSystem;
using tp::gx::tpGxTexHead;
using tp::res::PackHeader;

static constexpr uint32_t kListMemorySize = 0x10000;
static constexpr uint32_t kFullScreenVertices = 3;

/** @brief Ours, not the game's. A triangle that covers the viewport, and three ways to colour it. */
static constexpr char kShaderSource[] = R"hlsl(
struct Vertex
{
    float4 Position : SV_Position;
    float2 TexCoord : TEXCOORD0;
};

Vertex FullScreenVs(uint Index : SV_VertexID)
{
    Vertex Result;
    Result.TexCoord = float2((Index << 1) & 2, Index & 2);
    Result.Position = float4(Result.TexCoord * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    return Result;
}

Texture2D Picture : register(t0);
SamplerState PictureSampler : register(s0);

float4 BackgroundPs(Vertex Input) : SV_Target
{
    static const float CellSize = 16.0;
    static const float Dark = 0.10;
    static const float Light = 0.13;

    uint2 Cell = uint2(Input.Position.xy / CellSize);
    return float4(((Cell.x + Cell.y) & 1) != 0 ? Light.xxx : Dark.xxx, 1.0);
}

float4 LinearPs(Vertex Input) : SV_Target
{
    return float4(Picture.Sample(PictureSampler, Input.TexCoord).rgb, 1.0);
}

// The back buffer has no sRGB format, so what the sampler made linear is encoded again (IEC 61966-2-1).
float4 SrgbPs(Vertex Input) : SV_Target
{
    float3 Color = saturate(Picture.Sample(PictureSampler, Input.TexCoord).rgb);
    float3 Curve = 1.055 * pow(Color, 1.0 / 2.4) - 0.055;
    return float4(Color <= 0.0031308 ? Color * 12.92 : Curve, 1.0);
}
)hlsl";

TextureViewTask::TextureViewTask(std::string Folder, std::string PackName, std::string FirstName, tp::fwk::Win32::Application& Owner)
    : m_Folder(std::move(Folder)), m_PackName(std::move(PackName)), m_FirstName(std::move(FirstName)), m_Owner(Owner)
{
}

bool TextureViewTask::OnMessage(HWND, UINT Message, WPARAM wParam, LPARAM)
{
    if (Message != WM_KEYDOWN)
    {
        return true;
    }

    if (wParam == VK_RIGHT)
    {
        ++m_Steps;
    }
    else if (wParam == VK_LEFT)
    {
        --m_Steps;
    }
    else if (wParam == VK_ESCAPE)
    {
        m_Owner.RequestClose();
    }

    return true;
}

bool TextureViewTask::OnInitialize(State)
{
    if (!LoadPack() || !CreatePipelines())
    {
        m_bFailed = true;
        m_Owner.RequestClose();
    }

    return true;
}

bool TextureViewTask::LoadPack(void)
{
    Game Installed;

    if (!Installed.Open(m_Folder.c_str()))
    {
        capgras::Log("cannot open the game in %s", m_Folder.c_str());
        return false;
    }

    const Game::FoundFile Found = Installed.Find(m_PackName.c_str());

    if (Found.m_pFile == nullptr)
    {
        capgras::Log("no PACK is called %s", m_PackName.c_str());
        return false;
    }

    std::vector<uint8_t> Unpacked;
    std::string Error;
    m_Pack = std::make_unique<tp::res::ResourcePack>(tp::fnd::HashTextPtr(m_PackName.c_str()));

    if (!Found.m_pArchive->ReadFile(*Found.m_pFile, Unpacked, Error) || !m_Pack->Load(std::move(Unpacked), Error))
    {
        capgras::Log("%s: %s", m_PackName.c_str(), Error.c_str());
        return false;
    }

    m_Sampler = GxRenderSystem::GetInstance().GetDevice().CreateSampler(tp::rhi::SamplerDesc());

    for (const PackHeader::File& File : m_Pack->GetFiles())
    {
        if (!AddTexture(File))
        {
            return false;
        }
    }

    if (m_Textures.empty())
    {
        capgras::Log("%s has no 2D texture", m_PackName.c_str());
        return false;
    }

    const auto IsWanted = [this](const std::unique_ptr<ShownTexture>& Shown) { return Shown->m_Name.starts_with(m_FirstName); };
    const auto First = std::find_if(m_Textures.begin(), m_Textures.end(), IsWanted);

    if (First == m_Textures.end())
    {
        capgras::Log("%s has no 2D texture called %s", m_PackName.c_str(), m_FirstName.c_str());
        return false;
    }

    m_Current = static_cast<size_t>(First - m_Textures.begin());

    return true;
}

/**
 * @brief Adds a file if it is a texture this task can show. False only when something went wrong.
 */
bool TextureViewTask::AddTexture(const PackHeader::File& File)
{
    const tpGxTexHead* Head = m_Pack->GetPayload<tpGxTexHead>(File);

    if (Head == nullptr)
    {
        return true;
    }

    const char* Name = File.m_Name.m_Text.Get();

    if (Head->m_Dimension != tp::gx::TexDimension::Tex2D || Head->m_Depth != 1)
    {
        capgras::Log("%s: %s textures are not shown yet", Name, tp::gx::GetDimensionName(Head->m_Dimension));
        return true;
    }

    if (!Head->IsIntact(m_Pack->GetHeaderPart()) || Head->GetFormat() == tp::rhi::Format::Unknown)
    {
        capgras::Log("%s: damaged header", Name);
        return false;
    }

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    auto Shown = std::make_unique<ShownTexture>();
    Shown->m_Name = Name;
    Shown->m_bSrgb = tp::rhi::IsSrgbFormat(tp::rhi::GetDxgiFormat(Head->GetFormat()));

    if (!Shown->m_Texture.CreateTexture(Device, Name, *Head, m_Pack->GetData(File)))
    {
        return false;
    }

    Shown->m_Descriptors = tp::rhi::RefPtr<tp::rhi::DescriptorSet>::Adopt(new tp::rhi::DescriptorSet());
    Shown->m_Descriptors->SetTexture(0, tp::rhi::StageMask_Pixel, Shown->m_Texture.GetTextureView());
    Shown->m_Descriptors->SetSampler(0, tp::rhi::StageMask_Pixel, m_Sampler);
    m_Textures.push_back(std::move(Shown));

    return true;
}

static tp::rhi::RefPtr<tp::rhi::Shader> CompileShader(tp::rhi::Device& Device, tp::rhi::StageMask Stage, const char* Entry)
{
    const char* Target = Stage == tp::rhi::StageMask_Vertex ? "vs_5_0" : "ps_5_0";
    Microsoft::WRL::ComPtr<ID3DBlob> Bytecode;
    Microsoft::WRL::ComPtr<ID3DBlob> Errors;
    const HRESULT Result = D3DCompile(kShaderSource, sizeof(kShaderSource) - 1, "texture_view", nullptr, nullptr, Entry, Target,
                                      D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_WARNINGS_ARE_ERRORS, 0, &Bytecode, &Errors);

    if (FAILED(Result))
    {
        capgras::Log("%s: %s", Entry, Errors != nullptr ? static_cast<const char*>(Errors->GetBufferPointer()) : "no compiler");
        return {};
    }

    return Device.CreateShader(Stage, { static_cast<const uint8_t*>(Bytecode->GetBufferPointer()), Bytecode->GetBufferSize() });
}

bool TextureViewTask::CreatePipelines(void)
{
    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    const auto Vertex = CompileShader(Device, tp::rhi::StageMask_Vertex, "FullScreenVs");
    const auto Background = CompileShader(Device, tp::rhi::StageMask_Pixel, "BackgroundPs");
    const auto Linear = CompileShader(Device, tp::rhi::StageMask_Pixel, "LinearPs");
    const auto Srgb = CompileShader(Device, tp::rhi::StageMask_Pixel, "SrgbPs");

    if (!m_Sampler || !Vertex || !Background || !Linear || !Srgb)
    {
        return false;
    }

    m_BackgroundPipeline = Device.CreatePipelineState(*Vertex, *Background);
    m_LinearPipeline = Device.CreatePipelineState(*Vertex, *Linear);
    m_SrgbPipeline = Device.CreatePipelineState(*Vertex, *Srgb);

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List = Device.CreateCommandList(kListMemorySize);
    }

    return m_BackgroundPipeline && m_LinearPipeline && m_SrgbPipeline;
}

/** @brief The render system is idle by now, so nothing recorded is still in use. */
bool TextureViewTask::OnFinalize(void)
{
    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List.Reset();
    }

    m_Textures.clear();
    m_BackgroundPipeline.Reset();
    m_LinearPipeline.Reset();
    m_SrgbPipeline.Reset();
    m_Sampler.Reset();
    m_Pack.reset();

    return true;
}

void TextureViewTask::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bFailed)
    {
        return;
    }

    const int32_t Steps = m_Steps.exchange(0);
    const int64_t Count = static_cast<int64_t>(m_Textures.size());

    if (Steps == 0 && Frame.m_Index != 0)
    {
        return;
    }

    m_Current = static_cast<size_t>(((static_cast<int64_t>(m_Current) + Steps) % Count + Count) % Count);

    const ShownTexture& Shown = *m_Textures[m_Current];
    const tp::rhi::TextureDesc& Desc = Shown.m_Texture.GetTexture()->GetDesc();
    const D3D11_VIEWPORT Viewport = GetViewport(Shown);

    capgras::Log("showing %zu of %zu: %s, %u x %u %s, at %.0f, %.0f as %.0f x %.0f", m_Current + 1, m_Textures.size(), Shown.m_Name.c_str(),
                 Desc.m_Width, Desc.m_Height, tp::rhi::GetDxgiFormatName(tp::rhi::GetDxgiFormat(Desc.m_Format)), Viewport.TopLeftX,
                 Viewport.TopLeftY, Viewport.Width, Viewport.Height);
}

/** @brief The middle of the window, on whole pixels: a texture that fits is shown pixel for pixel. */
D3D11_VIEWPORT TextureViewTask::GetViewport(const ShownTexture& Shown) const
{
    const tp::rhi::SwapchainDesc& Window = GxRenderSystem::GetInstance().GetSwapchain().GetDesc();
    const tp::rhi::TextureDesc& Desc = Shown.m_Texture.GetTexture()->GetDesc();
    const float WindowWidth = static_cast<float>(Window.m_Width);
    const float WindowHeight = static_cast<float>(Window.m_Height);
    const float Width = static_cast<float>(Desc.m_Width);
    const float Height = static_cast<float>(Desc.m_Height);
    const float Scale = std::min({ 1.0f, WindowWidth / Width, WindowHeight / Height });

    D3D11_VIEWPORT Viewport = {};
    Viewport.Width = std::max(std::floor(Width * Scale), 1.0f);
    Viewport.Height = std::max(std::floor(Height * Scale), 1.0f);
    Viewport.TopLeftX = std::floor((WindowWidth - Viewport.Width) / 2.0f);
    Viewport.TopLeftY = std::floor((WindowHeight - Viewport.Height) / 2.0f);
    Viewport.MaxDepth = 1.0f;

    return Viewport;
}

void TextureViewTask::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bFailed)
    {
        return;
    }

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    const tp::rhi::SwapchainDesc& Window = Graphics.GetSwapchain().GetDesc();
    ShownTexture& Shown = *m_Textures[m_Current];
    tp::rhi::CommandList& List = *m_Lists[Frame.m_Index % kListCount];

    List.Reset();
    List.BeginEvent(L"TextureView");

    if (!Shown.m_Texture.CopyToGpu(Graphics.GetDevice(), List))
    {
        m_bFailed = true;
        m_Owner.RequestClose();

        return;
    }

    D3D11_VIEWPORT WholeWindow = {};
    WholeWindow.Width = static_cast<float>(Window.m_Width);
    WholeWindow.Height = static_cast<float>(Window.m_Height);
    WholeWindow.MaxDepth = 1.0f;

    List.BeginRenderPass(Graphics.GetBackBufferTargets());
    List.SetViewports({ &WholeWindow, 1 });
    List.SetPipelineState(*m_BackgroundPipeline);
    List.Draw(kFullScreenVertices);

    const D3D11_VIEWPORT Picture = GetViewport(Shown);
    List.SetViewports({ &Picture, 1 });
    List.SetPipelineState(Shown.m_bSrgb ? *m_SrgbPipeline : *m_LinearPipeline);
    List.SetDescriptorSet(*Shown.m_Descriptors);
    List.Draw(kFullScreenVertices);
    List.EndRenderPass();
    List.EndEvent();

    Graphics.GetDevice().ExecuteCommandList(List);
}
