#include "TextureViewTask.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <d3dcompiler.h>

#include "capgras/Log.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::gx::GxCentral;
using tp::gx::GxRenderSystem;
using tp::gx::TexDimension;

static constexpr uint32_t kListMemorySize = 0x100000;
static constexpr uint32_t kFullScreenVertices = 3;
static constexpr float kCellGap = 8.0f;             // pixels between two cells
static constexpr float kFrameWidth = 3.0f;          // pixels around the selected cell
static constexpr float kSecondsPerVolume = 4.0f;    // once through a 3D texture

/** @brief The bits of Constants::m_Flags; the shader source below has the same numbers. */
enum ShaderFlag : uint32_t
{
    ShaderFlag_EncodeSrgb = 1,  // the sampler made the colours linear
    ShaderFlag_OneChannel = 2,  // red is a shade of grey
};

/** @brief Ours, not the game's. A triangle that covers the viewport, and ways to colour it. */
static constexpr char kShaderSource[] = R"hlsl(
struct Vertex
{
    float4 Position : SV_Position;
    float2 TexCoord : TEXCOORD0;
};

cbuffer Constants : register(b0)
{
    float Slice;
    uint Flags;
    float2 Padding;
};

static const uint EncodeSrgb = 1;
static const uint OneChannel = 2;
static const float Pi = 3.14159265;

Texture2D Flat : register(t0);
Texture3D Volume : register(t0);
TextureCube Cube : register(t0);
SamplerState PictureSampler : register(s0);

Vertex FullScreenVs(uint Index : SV_VertexID)
{
    Vertex Result;
    Result.TexCoord = float2((Index << 1) & 2, Index & 2);
    Result.Position = float4(Result.TexCoord * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    return Result;
}

// The back buffer has no sRGB format, so what the sampler made linear is encoded again (IEC 61966-2-1).
float4 Finish(float3 Color)
{
    Color = saturate((Flags & OneChannel) != 0 ? Color.rrr : Color);
    float3 Curve = 1.055 * pow(Color, 1.0 / 2.4) - 0.055;
    float3 Encoded = Color <= 0.0031308 ? Color * 12.92 : Curve;
    return float4((Flags & EncodeSrgb) != 0 ? Encoded : Color, 1.0);
}

float4 BackgroundPs(Vertex Input) : SV_Target
{
    static const float CellSize = 16.0;
    uint2 Cell = uint2(Input.Position.xy / CellSize);
    return float4((((Cell.x + Cell.y) & 1) != 0 ? 0.13 : 0.10).xxx, 1.0);
}

float4 FramePs(Vertex Input) : SV_Target
{
    return float4(0.80, 0.75, 0.62, 1.0);
}

float4 FlatPs(Vertex Input) : SV_Target
{
    return Finish(Flat.Sample(PictureSampler, Input.TexCoord).rgb);
}

float4 VolumePs(Vertex Input) : SV_Target
{
    return Finish(Volume.SampleLevel(PictureSampler, float3(Input.TexCoord, Slice), 0.0).rgb);
}

// The whole sphere around the cube's middle, longitude across and latitude down.
float4 CubePs(Vertex Input) : SV_Target
{
    float Longitude = (Input.TexCoord.x * 2.0 - 1.0) * Pi;
    float Latitude = (0.5 - Input.TexCoord.y) * Pi;
    float3 Direction = float3(sin(Longitude) * cos(Latitude), sin(Latitude), cos(Longitude) * cos(Latitude));
    return Finish(Cube.SampleLevel(PictureSampler, Direction, 0.0).rgb);
}
)hlsl";

TextureViewTask::TextureViewTask(std::string PackName, std::string FirstName, tp::fwk::Win32::Application& Owner)
    : m_PackName(std::move(PackName)), m_FirstName(std::move(FirstName)), m_Owner(Owner)
{
}

bool TextureViewTask::OnMessage(HWND, UINT Message, WPARAM wParam, LPARAM)
{
    if (Message != WM_KEYDOWN)
    {
        return true;
    }

    switch (wParam)
    {
    case VK_RIGHT:
        ++m_StepsRight;
        break;
    case VK_LEFT:
        --m_StepsRight;
        break;
    case VK_DOWN:
        ++m_StepsDown;
        break;
    case VK_UP:
        --m_StepsDown;
        break;
    case VK_RETURN:
        ++m_Toggles;
        break;
    case VK_ESCAPE:
        m_Owner.RequestClose();
        break;
    default:
        break;
    }

    return true;
}

bool TextureViewTask::FailWith(const char* Reason)
{
    capgras::Log("%s: %s", m_PackName.empty() ? "the resident textures" : m_PackName.c_str(), Reason);
    m_bFailed = true;
    m_Owner.RequestClose();

    return true; // there is nothing to wait for
}

/** @brief Called every frame until the pack is there, as the task manager does for retail's tasks. */
bool TextureViewTask::OnInitialize(State)
{
    if (!m_Pack)
    {
        m_Pack = m_PackName.empty() ? m_ResidentPack : tp::fwk::ResourceManager::GetInstance().Load(m_PackName.c_str());

        if (!m_Pack || !CreatePipelines())
        {
            return FailWith("the view could not start");
        }
    }

    if (m_Pack->IsLoading())
    {
        return false;
    }

    if (!m_Pack->IsReady())
    {
        return FailWith(tp::res::GetStateName(m_Pack->GetState()));
    }

    CollectTextures(*m_Pack);

    if (m_Textures.empty())
    {
        return FailWith("no textures in it");
    }

    if (!m_FirstName.empty())
    {
        const auto IsWanted = [this](const std::unique_ptr<ShownTexture>& Shown)
        { return std::string(Shown->m_pTexture->GetName()).starts_with(m_FirstName); };
        const auto First = std::find_if(m_Textures.begin(), m_Textures.end(), IsWanted);

        if (First == m_Textures.end())
        {
            return FailWith("no texture of that name");
        }

        m_Selected = static_cast<size_t>(First - m_Textures.begin());
        m_bShowsAll = false;
    }

    ChooseGrid();
    ReportSelection();

    return true;
}

void TextureViewTask::CollectTextures(const tp::res::ResourcePack& Pack)
{
    for (const std::unique_ptr<tp::res::Resource>& Part : Pack.GetResources())
    {
        const auto* Texture = dynamic_cast<const tp::gx::ResTexture*>(Part.get());

        if (Texture != nullptr && Texture->GetTexHead() != nullptr && !AddTexture(*Texture))
        {
            capgras::Log("%s is not shown", Texture->GetName());
        }
    }

    for (const tp::res::ResourcePack::Depend& Needed : Pack.GetDepends())
    {
        CollectTextures(*Needed.m_Pack);
    }
}

bool TextureViewTask::AddTexture(const tp::gx::ResTexture& Texture)
{
    const auto IsSame = [&Texture](const std::unique_ptr<ShownTexture>& Other) { return Other->m_pTexture == &Texture; };

    // Two packs may depend on the same third one.
    if (std::any_of(m_Textures.begin(), m_Textures.end(), IsSame))
    {
        return true;
    }

    // The flat shader has no layers to choose from; no texture seen so far has any.
    if (Texture.GetTexHead()->m_Dimension == TexDimension::Tex2D && Texture.GetTexHead()->m_Depth != 1)
    {
        return false;
    }

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    const DXGI_FORMAT Format = tp::rhi::GetDxgiFormat(Texture.GetTexHead()->GetFormat());
    auto Shown = std::make_unique<ShownTexture>();
    Shown->m_pTexture = &Texture;
    Shown->m_Flags |= tp::rhi::IsSrgbFormat(Format) ? ShaderFlag_EncodeSrgb : 0;
    Shown->m_Flags |= Format == DXGI_FORMAT_R8_UNORM || Format == DXGI_FORMAT_BC4_UNORM ? ShaderFlag_OneChannel : 0;
    Shown->m_Constants = Device.CreateBuffer({ tp::rhi::BufferKind::Constant, sizeof(Constants), kFramesInFlight });

    if (!Shown->m_Constants)
    {
        return false;
    }

    for (uint32_t Slot = 0; Slot < kFramesInFlight; ++Slot)
    {
        auto Set = tp::rhi::RefPtr<tp::rhi::DescriptorSet>::Adopt(new tp::rhi::DescriptorSet());
        Set->SetConstants(0, tp::rhi::StageMask_Pixel, Device.CreateConstantBufferView(*Shown->m_Constants, Slot));
        Set->SetTexture(0, tp::rhi::StageMask_Pixel, Texture.GetTextureView());
        Set->SetSampler(0, tp::rhi::StageMask_Pixel, m_Sampler);
        Shown->m_Descriptors[Slot] = std::move(Set);
    }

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
    m_Sampler = Device.CreateSampler(tp::rhi::SamplerDesc());

    const auto CreatePipeline = [&Device, &Vertex](const char* Entry)
    {
        tp::rhi::PipelineDesc Desc;
        Desc.m_VertexShader = Vertex;
        Desc.m_PixelShader = CompileShader(Device, tp::rhi::StageMask_Pixel, Entry);

        return Device.CreatePipelineState(Desc);
    };

    m_BackgroundPipeline = CreatePipeline("BackgroundPs");
    m_FramePipeline = CreatePipeline("FramePs");
    m_FlatPipeline = CreatePipeline("FlatPs");
    m_VolumePipeline = CreatePipeline("VolumePs");
    m_CubePipeline = CreatePipeline("CubePs");

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List = Device.CreateCommandList(kListMemorySize);
    }

    return m_Sampler && m_BackgroundPipeline && m_FramePipeline && m_FlatPipeline && m_VolumePipeline && m_CubePipeline;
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
    m_FramePipeline.Reset();
    m_FlatPipeline.Reset();
    m_VolumePipeline.Reset();
    m_CubePipeline.Reset();
    m_Sampler.Reset();
    m_Pack.Reset();
    m_ResidentPack.Reset();

    return true;
}

/** @brief As many columns as make the cells as large as possible, for square cells. */
void TextureViewTask::ChooseGrid(void)
{
    const tp::rhi::SwapchainDesc& Window = GxRenderSystem::GetInstance().GetSwapchain().GetDesc();
    float BestSize = 0.0f;

    for (size_t Columns = 1; Columns <= m_Textures.size(); ++Columns)
    {
        const size_t Rows = (m_Textures.size() + Columns - 1) / Columns;
        const float Size = std::min(static_cast<float>(Window.m_Width) / static_cast<float>(Columns),
                                    static_cast<float>(Window.m_Height) / static_cast<float>(Rows));

        if (Size > BestSize)
        {
            BestSize = Size;
            m_Columns = Columns;
        }
    }
}

void TextureViewTask::ReportSelection(void)
{
    const tp::gx::ResTexture& Texture = *m_Textures[m_Selected]->m_pTexture;
    const tp::gx::tpGxTexHead& Head = *Texture.GetTexHead();
    char Line[256];

    snprintf(Line, sizeof(Line), "%zu of %zu: %s, %s %u x %u x %u, %s, %u mips", m_Selected + 1, m_Textures.size(), Texture.GetName(),
             tp::gx::GetDimensionName(Head.m_Dimension), Head.m_Width, Head.m_Height, Head.m_Depth,
             tp::rhi::GetDxgiFormatName(tp::rhi::GetDxgiFormat(Head.GetFormat())), Head.m_MipCount);

    capgras::Log("%s", Line);
    SetWindowTextA(m_Owner.GetWindow(), (std::string("Capgras Delusion - ") + Line).c_str());
}

void TextureViewTask::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bFailed)
    {
        return;
    }

    m_Seconds += Frame.m_DeltaSeconds;
    m_bShowsAll = m_Toggles.exchange(0) % 2 != 0 ? !m_bShowsAll : m_bShowsAll;

    const int64_t Steps = m_StepsRight.exchange(0) + m_StepsDown.exchange(0) * static_cast<int64_t>(m_Columns);

    if (Steps != 0)
    {
        const int64_t Last = static_cast<int64_t>(m_Textures.size()) - 1;
        m_Selected = static_cast<size_t>(std::clamp<int64_t>(static_cast<int64_t>(m_Selected) + Steps, 0, Last));
        ReportSelection();
    }
}

TextureViewTask::Rectangle TextureViewTask::GetCell(size_t Index) const
{
    const tp::rhi::SwapchainDesc& Window = GxRenderSystem::GetInstance().GetSwapchain().GetDesc();
    const size_t Rows = (m_Textures.size() + m_Columns - 1) / m_Columns;
    const float Width = static_cast<float>(Window.m_Width) / static_cast<float>(m_Columns);
    const float Height = static_cast<float>(Window.m_Height) / static_cast<float>(Rows);
    const float Column = static_cast<float>(Index % m_Columns);
    const float Row = static_cast<float>(Index / m_Columns);

    return { Column * Width + kCellGap / 2.0f, Row * Height + kCellGap / 2.0f, Width - kCellGap, Height - kCellGap };
}

/** @brief The middle of an area, on whole pixels: at its own size, or smaller, or as large as fits if Enlarge is set. */
TextureViewTask::Rectangle TextureViewTask::FitInto(const Rectangle& Area, const ShownTexture& Shown, bool Enlarge) const
{
    const tp::gx::tpGxTexHead& Head = *Shown.m_pTexture->GetTexHead();
    const bool IsCube = Head.m_Dimension == TexDimension::Cube;
    const float Width = static_cast<float>(Head.m_Width) * (IsCube ? 4.0f : 1.0f); // a cube goes around four sides ...
    const float Height = static_cast<float>(Head.m_Height) * (IsCube ? 2.0f : 1.0f); // ... and from pole to pole over two
    const float Largest = std::min(Area.m_Width / Width, Area.m_Height / Height);
    const float Scale = Enlarge ? Largest : std::min(Largest, 1.0f);

    Rectangle Result;
    Result.m_Width = std::max(std::floor(Width * Scale), 1.0f);
    Result.m_Height = std::max(std::floor(Height * Scale), 1.0f);
    Result.m_Left = std::floor(Area.m_Left + (Area.m_Width - Result.m_Width) / 2.0f);
    Result.m_Top = std::floor(Area.m_Top + (Area.m_Height - Result.m_Height) / 2.0f);

    return Result;
}

void TextureViewTask::SetViewport(tp::rhi::CommandList& List, const Rectangle& Area)
{
    const D3D11_VIEWPORT Viewport = { Area.m_Left, Area.m_Top, Area.m_Width, Area.m_Height, 0.0f, 1.0f };
    List.SetViewports({ &Viewport, 1 });
}

void TextureViewTask::DrawTexture(tp::rhi::CommandList& List, size_t Index, const Rectangle& Area, size_t FrameSlot)
{
    ShownTexture& Shown = *m_Textures[Index];
    const TexDimension Dimension = Shown.m_pTexture->GetTexHead()->m_Dimension;

    Constants Values;
    Values.m_Slice = std::fmod(m_Seconds / kSecondsPerVolume, 1.0f);
    Values.m_Flags = Shown.m_Flags;
    memcpy(Shown.m_Constants->GetMemory(static_cast<uint32_t>(FrameSlot)), &Values, sizeof(Values));

    SetViewport(List, Area);
    List.SetPipelineState(Dimension == TexDimension::Cube    ? *m_CubePipeline
                          : Dimension == TexDimension::Tex3D ? *m_VolumePipeline
                                                             : *m_FlatPipeline);
    List.SetDescriptorSet(*Shown.m_Descriptors[FrameSlot]);
    List.Draw(kFullScreenVertices);
}

void TextureViewTask::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bFailed)
    {
        return;
    }

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    const tp::rhi::SwapchainDesc& Window = Graphics.GetSwapchain().GetDesc();
    const Rectangle WholeWindow = { 0.0f, 0.0f, static_cast<float>(Window.m_Width), static_cast<float>(Window.m_Height) };
    const size_t FrameSlot = Frame.m_Index % kFramesInFlight;
    tp::rhi::CommandList& List = *m_Lists[FrameSlot];

    List.Reset();
    List.BeginEvent(L"TextureView");
    GxCentral::GetInstance().RecordInitCommands(List);

    List.BeginRenderPass(Graphics.GetBackBufferTargets());
    SetViewport(List, WholeWindow);
    List.SetPipelineState(*m_BackgroundPipeline);
    List.Draw(kFullScreenVertices);

    if (m_bShowsAll)
    {
        for (size_t Index = 0; Index < m_Textures.size(); ++Index)
        {
            const Rectangle Area = FitInto(GetCell(Index), *m_Textures[Index], true);

            if (Index == m_Selected)
            {
                SetViewport(List, { Area.m_Left - kFrameWidth, Area.m_Top - kFrameWidth, Area.m_Width + 2.0f * kFrameWidth,
                                    Area.m_Height + 2.0f * kFrameWidth });
                List.SetPipelineState(*m_FramePipeline);
                List.Draw(kFullScreenVertices);
            }

            DrawTexture(List, Index, Area, FrameSlot);
        }
    }
    else
    {
        DrawTexture(List, m_Selected, FitInto(WholeWindow, *m_Textures[m_Selected], false), FrameSlot);
    }

    List.EndRenderPass();
    List.EndEvent();

    Graphics.GetDevice().ExecuteCommandList(List);
    ++m_DrawnFrames;
}
