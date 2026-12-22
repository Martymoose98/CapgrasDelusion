/**
 * @brief Checks of tp::rhi on a real device: what is recorded on one side has to come back from the GPU on the other. Ours. Needs no game
 * files; with the game's folder as its argument it also runs the game's own shaders and works out on the CPU what they should answer.
 */

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <numbers>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <DirectXPackedVector.h>
#include <d3dcompiler.h>

#include "libtp/gx/ColorFilterPass.h"
#include "libtp/gx/DiffusionFilterPass.h"
#include "libtp/gx/DofPass.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"
#include "libtp/gx/KawaseBloomPass.h"
#include "libtp/gx/LightShaftPass.h"
#include "libtp/gx/LightStreakPass.h"
#include "libtp/gx/PfxSystem.h"
#include "libtp/gx/ResShader.h"
#include "libtp/gx/ResTexture.h"
#include "libtp/math/KeyCurve.h"
#include "libtp/res/AssetArchive.h"
#include "libtp/rhi/Device.h"
#include "libtp/rhi/EventTimer.h"
#include "libtp/rs/ColorGradingTextureUpdater.h"
#include "libtp/rs/LightUnits.h"
#include "libtp/rs/DynamicResolution.h"
#include "libtp/rs/PassBombCylinder.h"
#include "libtp/rs/PassFog.h"
#include "libtp/rs/PassFurBlur.h"
#include "libtp/rs/PassGlitchNoise.h"
#include "libtp/rs/PassShadowVolumeTexture.h"
#include "libtp/rs/PassVolumeFog.h"
#include "libtp/rs/PassGroupLighting.h"
#include "libtp/rs/PassLighting.h"
#include "libtp/rs/PassTextureSky.h"
#include "libtp/rs/PassOETF.h"
#include "libtp/rs/PassPseudoLightAccumBuffer.h"
#include "libtp/rs/PassSSAOComposite.h"
#include "libtp/rs/PassSsaoCompute.h"
#include "libtp/rs/PassSsrComposite.h"
#include "libtp/rs/PassSsrCompute.h"
#include "libtp/rs/ShadowCascades.h"
#include "libtp/rs/SystemBuffers.h"

using namespace tp::rhi;

static uint32_t s_FailureCount = 0;

static void Check(bool IsTrue, const char* What, int Line)
{
    if (!IsTrue)
    {
        printf("line %d: %s\n", Line, What);
        ++s_FailureCount;
    }
}

#define CHECK(Condition) Check((Condition), #Condition, __LINE__)

static constexpr uint32_t kListSize = 0x10000;
static constexpr uint32_t kNumberCount = 64;
static constexpr uint32_t kNumberBytes = kNumberCount * sizeof(uint32_t);

static RefPtr<Shader> Compile(Device& Owner, StageMask Stage, const char* Source, const char* EntryPoint)
{
    const char* const Profile = Stage == StageMask_Compute ? "cs_5_0" : Stage == StageMask_Vertex ? "vs_5_0" : "ps_5_0";
    Microsoft::WRL::ComPtr<ID3DBlob> Code;
    Microsoft::WRL::ComPtr<ID3DBlob> Errors;

    if (FAILED(D3DCompile(Source, strlen(Source), nullptr, nullptr, nullptr, EntryPoint, Profile, 0, 0, &Code, &Errors)))
    {
        printf("%s: %s\n", EntryPoint, Errors ? static_cast<const char*>(Errors->GetBufferPointer()) : "");
        return {};
    }

    return Owner.CreateShader(Stage, { static_cast<const uint8_t*>(Code->GetBufferPointer()), Code->GetBufferSize() },
                              { { "texPicture", "texPicture_s" } });
}

/** @brief The first numbers of a buffer, by way of one that the CPU can read. */
static std::vector<uint32_t> ReadNumbers(Device& Owner, CommandList& List, Buffer& Source)
{
    const RefPtr<Buffer> Copy = Owner.CreateBuffer({ 0, Source.GetSize(), 1, nullptr, 0, BufferMemory::Readback });
    List.CopyBuffer(*Copy, Source);
    List.ReadBuffer(*Copy);
    Owner.ExecuteCommandList(List);
    Owner.KickQueue();
    Owner.WaitIdle();
    List.Reset();

    std::vector<uint32_t> Numbers(Source.GetSize() / sizeof(uint32_t));
    memcpy(Numbers.data(), Copy->GetMemory(0), Source.GetSize());

    return Numbers;
}

static constexpr char kComputeShaders[] = R"(
cbuffer CbNumbers : register(b1) { float3 Unused; uint Factor; int4 More; };
StructuredBuffer<uint> rInput : register(t2);
RWStructuredBuffer<uint> rwOutput : register(u1);
[numthreads(8, 1, 1)]
void Multiply(uint3 Id : SV_DispatchThreadID) { rwOutput[Id.x] = rInput[Id.x] * Factor; }

Texture2DArray<float> texPicture : register(t0);
[numthreads(1, 1, 1)]
void Look(uint3 Id : SV_DispatchThreadID) { rwOutput[0] = texPicture.Load(int4(1, 1, 0, 0)) * 1000; rwOutput[1] = texPicture.Load(int4(6, 1, 0, 0)) * 1000; }
)";

/** @brief A shader's names, two dispatches of which the second reads what the first wrote, and one whose size is in a buffer. */
static void TestCompute(Device& Owner, CommandList& List)
{
    const RefPtr<Shader> Multiply = Compile(Owner, StageMask_Compute, kComputeShaders, "Multiply");
    const RefPtr<PipelineState> Pipeline = Owner.CreatePipelineState(Multiply);
    CHECK(Pipeline && !Pipeline->IsGraphics());

    const ShaderReflection& Names = Multiply->GetReflection();
    CHECK(Names.m_ConstantBuffers.size() == 1 && Names.m_ConstantBuffers[0].m_Name == "CbNumbers" &&
          Names.m_ConstantBuffers[0].m_Register == 1);
    const ShaderReflection::Variable* Factor = Names.m_ConstantBuffers[0].FindVariable("Factor");
    CHECK(Factor != nullptr && Factor->m_Offset == 12 && Factor->m_Size == 4 && Factor->m_bIsInteger && Names.m_ThreadGroupSize[0] == 8);
    CHECK(Names.m_ConstantBuffers[0].FindVariable("Nothing") == nullptr && Names.m_ConstantBuffers[0].m_Size == 32);

    const auto Layout = RefPtr<DescriptorSetLayout>::Adopt(new DescriptorSetLayout(*Pipeline));
    CHECK(Layout->Has("rInput") && Layout->Has("rwOutput") && !Layout->Has("texPicture") && Layout->GetSamplerName("rInput").empty());

    // One buffer that the CPU writes, two that only the GPU sees, and the constants in two versions.
    const RefPtr<Buffer> Input = Owner.CreateBuffer({ BufferFlag_ShaderResource, kNumberBytes, 1, nullptr, sizeof(uint32_t) });
    const BufferDesc OnGpu = {
        BufferFlag_ShaderResource | BufferFlag_UnorderedAccess, kNumberBytes, 1, nullptr, sizeof(uint32_t), BufferMemory::Default
    };
    const RefPtr<Buffer> Middle = Owner.CreateBuffer(OnGpu);
    const RefPtr<Buffer> Output = Owner.CreateBuffer(OnGpu);
    const RefPtr<Buffer> Constants = Owner.CreateBuffer({ BufferFlag_Constant, 32, 2 });
    CHECK(Input && Middle && Output && Constants && OnGpu.m_Size == Output->GetSize() && Output->GetElementCount() == kNumberCount);
    CHECK(Output->GetMemory(0) == nullptr && Input->GetMemory(1) == nullptr);

    std::vector<uint32_t> Numbers(kNumberCount);
    std::iota(Numbers.begin(), Numbers.end(), 1);
    memcpy(Input->GetMemory(0), Numbers.data(), kNumberBytes);
    static constexpr uint32_t kFactors[] = { 3, 5 };

    for (uint32_t Version = 0; Version < std::size(kFactors); ++Version)
    {
        memcpy(Constants->GetMemory(Version) + Factor->m_Offset, &kFactors[Version], sizeof(uint32_t));
    }

    const auto MakeSet = [&](Buffer& Source, Buffer& Target, uint32_t Version)
    {
        auto Set = RefPtr<DescriptorSet>::Adopt(new DescriptorSet(Layout));
        CHECK(Set->GetMissing().size() == 3);
        CHECK(Set->SetTexture("rInput", Owner.CreateBufferView(Source)) &&
              Set->SetOutput("rwOutput", Owner.CreateUnorderedAccessView(Target)));
        CHECK(Set->SetConstants("CbNumbers", Owner.CreateConstantBufferView(*Constants, Version)) && !Set->SetTexture("Nothing", {}));
        CHECK(Set->GetMissing().empty());

        return Set;
    };

    const RefPtr<DescriptorSet> First = MakeSet(*Input, *Middle, 0);
    const RefPtr<DescriptorSet> Second = MakeSet(*Middle, *Output, 1);
    List.SetPipelineState(*Pipeline);
    List.SetDescriptorSet(*First);
    List.Dispatch(kNumberCount / 8, 1, 1);
    List.SetDescriptorSet(*Second);
    List.Dispatch(kNumberCount / 8, 1, 1);
    List.ResetDescriptorSet(*Second);
    CHECK(List.GetCommandCount() == 2);
    std::vector<uint32_t> Result = ReadNumbers(Owner, List, *Output);
    CHECK(Result[0] == 15 && Result[kNumberCount - 1] == kNumberCount * 15);

    // Back into the middle one, which was read last, but only the first 16 numbers.
    static constexpr uint32_t kArguments[] = { 0, 2, 1, 1 };
    const RefPtr<Buffer> Arguments = Owner.CreateBuffer({ BufferFlag_Indirect, sizeof(kArguments), 1, kArguments });
    const RefPtr<DescriptorSet> Third = MakeSet(*Output, *Middle, 1);
    List.SetPipelineState(*Pipeline);
    List.SetDescriptorSet(*Third);
    List.ExecuteIndirect(IndirectKind::Dispatch, *Arguments, sizeof(uint32_t));
    Result = ReadNumbers(Owner, List, *Middle);
    CHECK(Result[0] == 75 && Result[15] == 16 * 75 && Result[16] == 17 * 3);
}

static constexpr char kExchangeShaders[] = R"(
RWTexture2D<float> rwShown : register(u0);
[numthreads(1, 1, 1)] void WriteQuarter(void) { rwShown[uint2(0, 0)] = 0.25; }
[numthreads(1, 1, 1)] void WriteHalf(void) { rwShown[uint2(0, 0)] = 0.5; }

Texture2D<float> texShown : register(t3);
float4 Cover(uint Id : SV_VertexID) : SV_Position { return float4(Id == 1 ? 3 : -1, Id == 2 ? 3 : -1, 0.25, 1); }
float4 Show(float4 Position : SV_Position) : SV_Target { return texShown.Load(int3(0, 0, 0)); }
)";

/** @brief A draw reads what a compute shader has written, twice in one list and by the same view. */
static void TestExchange(Device& Owner, CommandList& List)
{
    static constexpr uint32_t kSize = 8;
    static constexpr Format kR32Float = static_cast<Format>(10);
    const auto MakeSet = [&](const RefPtr<PipelineState>& Pipeline)
    { return RefPtr<DescriptorSet>::Adopt(new DescriptorSet(RefPtr<DescriptorSetLayout>::Adopt(new DescriptorSetLayout(*Pipeline)))); };

    TextureDesc Picture;
    Picture.m_Width = kSize;
    Picture.m_Height = kSize;
    Picture.m_DepthOrArraySize = 1;
    Picture.m_MipCount = 1;
    Picture.m_Format = kR32Float;
    Picture.m_Flags = TextureFlag_ShaderResource | TextureFlag_UnorderedAccess;
    const RefPtr<Texture> Shown = Owner.CreateTexture("shown", Picture);
    Picture.m_DepthOrArraySize = 3;
    Picture.m_Flags = TextureFlag_ShaderResource | TextureFlag_RenderTarget;
    const RefPtr<Texture> Target = Owner.CreateTexture("target", Picture);
    const ViewRange Layer = { 0, 1, 1, 1 };
    const RefPtr<RenderTargetView> Colour = Owner.CreateRenderTargetView(*Target, Format::Unknown, Layer);
    const auto Lump = RefPtr<DrawLump>::Adopt(new DrawLump({ &Colour, 1 }, {}));
    const auto Nothing = RefPtr<DrawLump>::Adopt(new DrawLump({}, {}));
    const RefPtr<Buffer> Seen =
        Owner.CreateBuffer({ BufferFlag_UnorderedAccess, 2 * sizeof(uint32_t), 1, nullptr, sizeof(uint32_t), BufferMemory::Default });

    PipelineDesc Desc;
    Desc.m_VertexShader = Compile(Owner, StageMask_Vertex, kExchangeShaders, "Cover");
    Desc.m_PixelShader = Compile(Owner, StageMask_Pixel, kExchangeShaders, "Show");
    const RefPtr<PipelineState> Show = Owner.CreatePipelineState(Desc);
    const RefPtr<PipelineState> Quarter = Owner.CreatePipelineState(Compile(Owner, StageMask_Compute, kExchangeShaders, "WriteQuarter"));
    const RefPtr<PipelineState> Half = Owner.CreatePipelineState(Compile(Owner, StageMask_Compute, kExchangeShaders, "WriteHalf"));
    const RefPtr<PipelineState> Look = Owner.CreatePipelineState(Compile(Owner, StageMask_Compute, kComputeShaders, "Look"));

    const RefPtr<DescriptorSet> Reads = MakeSet(Show);
    const RefPtr<DescriptorSet> Writes = MakeSet(Quarter);
    const RefPtr<DescriptorSet> Looks = MakeSet(Look);
    CHECK(Reads->SetTexture("texShown", Owner.CreateTextureView(*Shown)));
    CHECK(Writes->SetOutput("rwShown", Owner.CreateUnorderedAccessView(*Shown)));
    CHECK(Looks->SetTexture("texPicture", Owner.CreateTextureView(*Target, Layer)));
    CHECK(Looks->SetOutput("rwOutput", Owner.CreateUnorderedAccessView(*Seen)));

    const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, kSize, kSize, 0.0f, 1.0f };

    for (const RefPtr<PipelineState>& Write : { Quarter, Half })
    {
        List.SetPipelineState(*Write);
        List.SetDescriptorSet(*Writes);
        List.Dispatch(1, 1, 1);
        List.ResetDescriptorSet(*Writes);

        List.BeginRenderPass(*Lump);
        List.SetPipelineState(*Show);
        List.SetDescriptorSet(*Reads);
        List.SetViewports({ &Viewport, 1 });
        List.Draw(3);
        List.EndRenderPass();
        List.BeginRenderPass(*Nothing);
        List.EndRenderPass();
    }

    List.SetPipelineState(*Look);
    List.SetDescriptorSet(*Looks);
    List.Dispatch(1, 1, 1);
    CHECK(ReadNumbers(Owner, List, *Seen)[0] == 500); // in thousandths
}

static constexpr char kLongShader[] = R"(
RWStructuredBuffer<uint> rwOutput : register(u1);
[numthreads(64, 1, 1)]
void Spin(uint3 Id : SV_DispatchThreadID)
{
    uint Value = Id.x + 1;

    for (uint Turn = 0; Turn < 20000; ++Turn)
    {
        Value = Value * 1664525 + 1013904223;
    }

    rwOutput[Id.x % 64] = Value;
}
)";

/** @brief The GPU's clock: more work takes longer, and nothing takes for ever. */
static void TestGpuTime(Device& Owner, CommandList& List)
{
    static constexpr int64_t kUsPerSecond = 1000000;
    static constexpr uint32_t kGroupCount = 200;

    const RefPtr<PipelineState> Pipeline = Owner.CreatePipelineState(Compile(Owner, StageMask_Compute, kLongShader, "Spin"));
    const RefPtr<Buffer> Output = Owner.CreateBuffer(
        { BufferFlag_ShaderResource | BufferFlag_UnorderedAccess, kNumberBytes, 1, nullptr, sizeof(uint32_t), BufferMemory::Default });
    const auto Set = RefPtr<DescriptorSet>::Adopt(new DescriptorSet());
    Set->SetOutput(1, StageMask_Compute, Owner.CreateUnorderedAccessView(*Output));

    const auto Measure = [&](uint32_t GroupCount)
    {
        if (GroupCount != 0)
        {
            List.SetPipelineState(*Pipeline);
            List.SetDescriptorSet(*Set);
            List.Dispatch(GroupCount, 1, 1);
            List.ResetDescriptorSet(*Set);
        }

        Owner.ExecuteCommandList(List);
        Owner.KickQueue();
        Owner.WaitIdle();
        List.Reset();

        return Owner.GetGpuTimeUs();
    };

    Measure(kGroupCount);
    const int64_t Nothing = Measure(0);
    const int64_t Work = Measure(kGroupCount);
    printf("the GPU's clock: %lld us for nothing, %lld us for work\n", static_cast<long long>(Nothing), static_cast<long long>(Work));
    CHECK(Nothing >= 0 && Work > Nothing && Work < kUsPerSecond);
}

/** @brief The times of named ranges: twice the work takes twice as long, and a range is as long as what is in it. */
static void TestEventTimer(Device& Owner, CommandList& List)
{
    static constexpr uint32_t kGroupCount = 200;
    static constexpr uint32_t kFrameCount = 9;
    static constexpr double kClose = 0.25; // of what is wanted

    const RefPtr<PipelineState> Pipeline = Owner.CreatePipelineState(Compile(Owner, StageMask_Compute, kLongShader, "Spin"));
    const RefPtr<Buffer> Output = Owner.CreateBuffer(
        { BufferFlag_ShaderResource | BufferFlag_UnorderedAccess, kNumberBytes, 1, nullptr, sizeof(uint32_t), BufferMemory::Default });
    const auto Set = RefPtr<DescriptorSet>::Adopt(new DescriptorSet());
    Set->SetOutput(1, StageMask_Compute, Owner.CreateUnorderedAccessView(*Output));
    const RefPtr<Buffer> Result = Owner.CreateBuffer({ 0, kNumberBytes, 1, nullptr, 0, BufferMemory::Readback });

    const auto Work = [&](const wchar_t* Name, uint32_t GroupCount)
    {
        List.BeginEvent(Name);
        List.Dispatch(GroupCount, 1, 1);
        List.EndEvent();
    };

    const auto Run = [&](void)
    {
        List.BeginEvent(L"All");
        List.SetPipelineState(*Pipeline);
        List.SetDescriptorSet(*Set);
        Work(L"One", kGroupCount);
        Work(L"Two", kGroupCount);
        List.CopyBuffer(*Result, *Output);
        List.ReadBuffer(*Result); // waits for the GPU, which counts for nobody
        Work(L"Two", kGroupCount);
        List.ResetDescriptorSet(*Set);
        List.EndEvent();

        Owner.ExecuteCommandList(List);
        Owner.KickQueue();
        Owner.WaitIdle();
        List.Reset();
    };

    EventTimer Timer;
    CHECK(Timer.Initialize(Owner, EventTimer::Kind::Work));
    Run(); // nobody measures yet
    Owner.SetEventTimer(&Timer);

    for (uint32_t Frame = 0; Frame < kFrameCount; ++Frame)
    {
        Run();
        Owner.WaitIdle(); // a second look at the same frame does not count
    }

    Owner.SetEventTimer(nullptr);
    Run();

    EventTimer Plain;
    CHECK(Plain.Initialize(Owner, EventTimer::Kind::AsRun));
    Owner.SetEventTimer(&Plain);
    Run();
    Run();
    Owner.SetEventTimer(nullptr);

    const std::vector<EventTimer::Range>& Ranges = Timer.GetRanges();
    CHECK(Ranges.size() == 3 && Timer.GetFrameTimes().size() == kFrameCount && Timer.GetReplayTimes().size() == kFrameCount);

    if (Ranges.size() != 3)
    {
        return;
    }

    const auto GetMedian = [](std::vector<double> Times)
    {
        std::nth_element(Times.begin(), Times.begin() + static_cast<ptrdiff_t>(Times.size() / 2), Times.end());

        return Times[Times.size() / 2];
    };

    const double All = GetMedian(Ranges[0].m_FrameTimes);
    const double One = GetMedian(Ranges[1].m_FrameTimes);
    const double Two = GetMedian(Ranges[2].m_FrameTimes);
    printf("the times of ranges: %.0f us for one piece of work, %.0f us for two, %.0f us for all, %.0f us for the frame\n", One, Two, All,
           GetMedian(Timer.GetFrameTimes()));

    CHECK(Ranges[0].m_Name == L"All" && Ranges[0].m_Depth == 0 && Ranges[0].m_CallCount == 1);
    CHECK(Ranges[1].m_Name == L"One" && Ranges[1].m_Parent == 0 && Ranges[1].m_Depth == 1 && Ranges[1].m_CallCount == 1);
    CHECK(Ranges[2].m_Name == L"Two" && Ranges[2].m_Parent == 0 && Ranges[2].m_CallCount == 2);
    CHECK(One > 0.0 && std::abs(Two / One - 2.0) < 2.0 * kClose && std::abs(All / (One + Two) - 1.0) < kClose);
    CHECK(GetMedian(Timer.GetFrameTimes()) >= All - 1.0); // the frame's time is in whole microseconds
    CHECK(GetMedian(Timer.GetHeadStartTimes()) > 0.0 && GetMedian(Timer.GetPauseTimes()) > GetMedian(Timer.GetHeadStartTimes()) / 2.0);
    CHECK(Plain.GetRanges().size() == Ranges.size() && GetMedian(Plain.GetFrameTimes()) > (One + Two) * (1.0 - kClose));
    CHECK(GetMedian(Plain.GetHeadStartTimes()) < GetMedian(Timer.GetHeadStartTimes()) / 10.0);
}

/** @brief One late frame takes the resolution down at once, and it needs two seconds to come back. */
static void TestDynamicResolution(void)
{
    using tp::rs::DynamicResolutionSettings;

    static constexpr float kFps = 60.5f;
    static constexpr int64_t kInTimeUs = 16000;
    static constexpr int64_t kLateUs = 16600; // 1 / 60.5 s is 16529 us

    const tp::rs::DefaultDynamicResolutionFrameDeltaTimeErrorEvaluator Evaluator;
    CHECK(std::abs(Evaluator.Evaluate({ kLateUs, 0.0f, 1.0f, kFps }) - 0.07107f) < 1e-4f);

    tp::rs::DynamicResolutionController Controller(Evaluator);
    CHECK(Controller.Update() == 1.0f);
    Controller.PushSample({ kInTimeUs, 0.0f, 1.0f, kFps });
    CHECK(Controller.Update() == 1.0f);
    Controller.PushSample({ kLateUs, 0.0f, 1.0f, kFps });
    CHECK(Controller.Update() == 0.0f && Controller.Update() == 0.0f);

    uint32_t FrameCount = 0;

    while (Controller.Update() < 1.0f && FrameCount < 1000)
    {
        Controller.PushSample({ kInTimeUs, 0.0f, 1.0f, kFps });
        Controller.Update();
        ++FrameCount;
    }

    CHECK(FrameCount == 121 || FrameCount == 122); // 0.5 / 60.5 a frame, and the last bit of the sum

    const DynamicResolutionSettings Usual = DynamicResolutionSettings::Make(true, 0.75f, 1.0f, 60.0f);
    CHECK(Usual.GetScale(0.0f) == 0.75f && Usual.GetScale(0.5f) == 0.875f && Usual.GetScale(1.0f) == 1.0f);
    CHECK(DynamicResolutionSettings().GetScale(0.0f) == 1.0f);

    const DynamicResolutionSettings Odd = DynamicResolutionSettings::Make(true, 0.0f, -3.0f, 144.0f);
    CHECK(Odd.m_LeastScale == 0.1f && Odd.m_GreatestScale == 0.1f && Odd.m_TargetFps == 60.0f);
}

static constexpr char kDrawShaders[] = R"(
float4 Cover(uint Id : SV_VertexID) : SV_Position { return float4(Id == 1 ? 3 : -1, Id == 2 ? 3 : -1, 0.25, 1); }
float4 Paint(float4 Position : SV_Position) : SV_Target { return 0.5; }
)";

/** @brief One layer and one mip of a target, cut by a scissor; then a depth without a pixel shader. Both are read as textures. */
static void TestDraw(Device& Owner, CommandList& List)
{
    static constexpr uint32_t kSize = 16;
    static constexpr Format kR32Float = static_cast<Format>(10);
    static constexpr Format kD32Float = static_cast<Format>(49);

    const RefPtr<Shader> Look = Compile(Owner, StageMask_Compute, kComputeShaders, "Look");
    const RefPtr<PipelineState> LookPipeline = Owner.CreatePipelineState(Look);
    const auto LookLayout = RefPtr<DescriptorSetLayout>::Adopt(new DescriptorSetLayout(*LookPipeline));
    const RefPtr<Buffer> Seen =
        Owner.CreateBuffer({ BufferFlag_UnorderedAccess, 2 * sizeof(uint32_t), 1, nullptr, sizeof(uint32_t), BufferMemory::Default });
    CHECK(LookPipeline && LookLayout->GetSamplerName("texPicture") == "texPicture_s");

    PipelineDesc Desc;
    Desc.m_VertexShader = Compile(Owner, StageMask_Vertex, kDrawShaders, "Cover");
    Desc.m_PixelShader = Compile(Owner, StageMask_Pixel, kDrawShaders, "Paint");
    Desc.m_bScissor = true;
    const RefPtr<PipelineState> Paint = Owner.CreatePipelineState(Desc);
    Desc.m_PixelShader.Reset();
    Desc.m_bDepthTest = true;
    Desc.m_bDepthWrite = true;
    const RefPtr<PipelineState> Deepen = Owner.CreatePipelineState(Desc);
    CHECK(Paint && Deepen && Deepen->GetShader(StageMask_Pixel) == nullptr);

    for (const bool IsDepth : { false, true })
    {
        TextureDesc Picture;
        Picture.m_Flags = TextureFlag_ShaderResource | (IsDepth ? TextureFlag_DepthStencil : TextureFlag_RenderTarget);
        Picture.m_Width = kSize;
        Picture.m_Height = kSize;
        Picture.m_DepthOrArraySize = 3;
        Picture.m_MipCount = 2;
        Picture.m_Format = IsDepth ? kD32Float : kR32Float;
        const RefPtr<Texture> Target = Owner.CreateTexture("target", Picture);
        const ViewRange Part = { 1, 1, 2, 1 };
        const RefPtr<RenderTargetView> Colour =
            !IsDepth ? Owner.CreateRenderTargetView(*Target, Format::Unknown, Part) : RefPtr<RenderTargetView>();
        const RefPtr<DepthStencilView> Depth = IsDepth ? Owner.CreateDepthStencilView(*Target, Part) : RefPtr<DepthStencilView>();
        CHECK(Target && (Colour || Depth));
        const auto Lump = RefPtr<DrawLump>::Adopt(new DrawLump({ &Colour, Colour ? size_t{ 1 } : size_t{ 0 } }, Depth));

        // The left half of the mip, which is 8 by 8.
        const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, kSize / 2, kSize / 2, 0.0f, 1.0f };
        const D3D11_RECT Left = { 0, 0, kSize / 4, kSize / 2 };

        List.BeginRenderPass(*Lump);
        IsDepth ? List.ClearDepth(*Lump, 1.0f) : List.ClearTarget(*Lump, { 0.0f, 0.0f, 0.0f, 0.0f });
        List.SetPipelineState(IsDepth ? *Deepen : *Paint);
        List.SetViewports({ &Viewport, 1 });
        List.SetScissorRects({ &Left, 1 });
        List.Draw(3);
        List.EndRenderPass();

        // The next pass takes the targets away, as it does in a frame.
        const auto Nothing = RefPtr<DrawLump>::Adopt(new DrawLump({}, {}));
        List.BeginRenderPass(*Nothing);
        List.EndRenderPass();

        const auto Set = RefPtr<DescriptorSet>::Adopt(new DescriptorSet(LookLayout));
        CHECK(Set->SetTexture("texPicture", Owner.CreateTextureView(*Target, { 1, 1, 2, 1 })));
        CHECK(Set->SetOutput("rwOutput", Owner.CreateUnorderedAccessView(*Seen)));
        List.SetPipelineState(*LookPipeline);
        List.SetDescriptorSet(*Set);
        List.Dispatch(1, 1, 1);

        std::vector<uint32_t> Result = ReadNumbers(Owner, List, *Seen);
        CHECK(Result[0] == (IsDepth ? 250u : 500u) && Result[1] == (IsDepth ? 1000u : 0u));

        // Read, drawn into right behind that, and read by the same view: Direct3D must not take the view away unnoticed.
        const D3D11_RECT Whole = { 0, 0, kSize / 2, kSize / 2 };
        List.SetPipelineState(*LookPipeline);
        List.SetDescriptorSet(*Set);
        List.Dispatch(1, 1, 1);
        List.ResetDescriptorSet(*Set);
        List.BeginRenderPass(*Lump);
        List.SetPipelineState(IsDepth ? *Deepen : *Paint);
        List.SetViewports({ &Viewport, 1 });
        List.SetScissorRects({ &Whole, 1 });
        List.Draw(3);
        List.EndRenderPass();
        List.BeginRenderPass(*Nothing);
        List.EndRenderPass();
        List.SetPipelineState(*LookPipeline);
        List.SetDescriptorSet(*Set);
        List.Dispatch(1, 1, 1);
        Result = ReadNumbers(Owner, List, *Seen);
        CHECK(Result[0] == (IsDepth ? 250u : 500u) && Result[1] == Result[0]);
    }
}

/** @brief A lamp in the form the tiled lighting reads: where it ends, and the sphere round its cone. */
static void TestLamps(void)
{
    const auto IsNear = [](float Value, float Wanted) { return std::abs(Value - Wanted) <= 1e-4f * std::max(1.0f, std::abs(Wanted)); };

    tp::rs::GroupLight Lamp;
    Lamp.m_Position = { 1.0f, 2.0f, 3.0f };
    Lamp.m_Color[0] = 1.0f;
    Lamp.m_Range = 10.0f;
    Lamp.m_Intensity = 1.2f * 1024.0f * 8.0f;

    // An EV of 10 leaves 8, which is down to 0.5 after 4 metres. The colour is not exposed: that is the shader's work.
    tp::rs::PointSpotLight Light = tp::rs::PassGroupLighting::MakeLight(Lamp, 10.0f);
    CHECK(IsNear(Light.m_Color[0], Lamp.m_Intensity) && Light.m_Color[1] == 0.0f && Light.m_bIsSpot == 0.0f);
    CHECK(IsNear(Light.m_Range, 4.0f) && IsNear(Light.m_InverseSquaredRange, 1.0f / 16.0f) && IsNear(Light.m_Radius, 4.0f));

    // The file's range counts when it is shorter. A cone of 60 degrees fits into a sphere of 3 / sqrt(3), a wide one into one round its end.
    Lamp.m_bIsSpot = true;
    Lamp.m_Direction = { 0.0f, -1.0f, 0.0f };
    Lamp.m_Range = 3.0f;
    Lamp.m_OuterAngle = std::numbers::pi_v<float> / 3.0f;
    Light = tp::rs::PassGroupLighting::MakeLight(Lamp, 10.0f);
    const float Root = std::sqrt(3.0f);
    CHECK(IsNear(Light.m_Range, 3.0f) && IsNear(Light.m_Radius, Root) && IsNear(Light.m_Center[1], 2.0f - Root));
    CHECK(IsNear(Light.m_CosineOuter, Root / 2.0f) && IsNear(Light.m_InverseCosineRange, 1.0f / (1.0f - Root / 2.0f)));

    Lamp.m_OuterAngle = std::numbers::pi_v<float> * 2.0f / 3.0f;
    Light = tp::rs::PassGroupLighting::MakeLight(Lamp, 10.0f);
    CHECK(IsNear(Light.m_Center[1], 0.5f) && IsNear(Light.m_Radius, 1.5f * Root));
}

/**
 * @brief The sun's shadow maps for a camera that looks along -z over a field, with the sun straight above: what each part of the picture
 * sees has to lie in its map, and nearer to the sun has to be a larger depth. Compared with retail's own code outside of this program.
 */
static void TestSunCascades(void)
{
    static constexpr uint32_t kMapSize = 2048;
    static constexpr tp::K_MATH::CVector kDown = { 0.0f, -1.0f, 0.0f };

    tp::rs::SunShadowSettings Settings;
    Settings.m_CascadeCount = 3;
    Settings.m_SplitMode = tp::rs::SunShadowSettings::SplitMode::Given;
    Settings.m_Splits = { 10.0f, 30.0f, 90.0f, 0.0f };
    Settings.m_BlendBand = 0.1f;

    const tp::rs::ShadowCamera Camera = { {}, 1.0f, 0.5f, 0.1f, 500.0f };
    const tp::K_MATH::BoundingBox Field = { { -200.0f, -5.0f, -200.0f }, { 200.0f, 5.0f, 200.0f } };
    const tp::rs::SunCascades Cascades = tp::rs::MakeSunCascades(Settings, Camera, kDown, Field, kMapSize);

    CHECK(Cascades.m_Count == 3 && Cascades.m_Splits[1] == 30.0f && std::abs(Cascades.m_BlendBands[1] - 2.0f) < 1e-5f);

    float Begin = 1.0f;

    for (uint32_t Index = 0; Index < Cascades.m_Count; ++Index)
    {
        const float End = Cascades.m_Splits[Index];
        bool IsInside = Cascades.m_bIsUsed[Index];

        for (const float Distance : { Begin, (Begin + End) / 2.0f, End })
        {
            for (const float Side : { -1.0f, 0.0f, 1.0f })
            {
                const tp::K_MATH::CVector Place = tp::K_MATH::Transform(Cascades.m_WorldToMap[Index], { Side * Distance, 0.0f, -Distance });
                IsInside = IsInside && std::abs(Place.m_X) <= 1.0f && std::abs(Place.m_Y) <= 1.0f && Place.m_Z > 0.0f && Place.m_Z < 1.0f;
            }
        }

        const float Low = tp::K_MATH::Transform(Cascades.m_WorldToMap[Index], { 0.0f, -4.0f, -Begin }).m_Z;
        const float High = tp::K_MATH::Transform(Cascades.m_WorldToMap[Index], { 0.0f, 4.0f, -Begin }).m_Z;
        CHECK(IsInside && High > Low);
        Begin = End;
    }

    // Behind the camera there is nothing to throw a shadow on.
    const tp::K_MATH::BoundingBox Behind = { { -5.0f, -5.0f, 10.0f }, { 5.0f, 5.0f, 20.0f } };
    CHECK(!tp::rs::MakeSunCascades(Settings, Camera, kDown, Behind, kMapSize).m_bIsUsed[0]);
}

/** @brief The dome of the sky: turned and stretched, but not moved, and as bright as the exposure makes it. */
static void TestTextureSky(void)
{
    static constexpr float kEv = 3.0f;
    static constexpr float kExposure = 1.0f / (1.2f * 8.0f);

    tp::rs::SceneSkySphere Sky;
    Sky.m_Scale = { 2.0f, 3.0f, 4.0f };
    Sky.m_Rotation = tp::K_MATH::MakeRotationYxz({ 0.0f, std::numbers::pi_v<float> / 2.0f, 0.0f });
    Sky.m_MultipliedColor[0] = 100.0f;
    Sky.m_AddedColor[1] = 10.0f;

    const tp::rs::CbSky Constants = tp::rs::PassTextureSky::MakeConstants(Sky, kEv);
    const auto IsNear = [](float Value, float Wanted) { return std::abs(Value - Wanted) < 1e-5f; };
    CHECK(IsNear(Constants.m_MulColor[0], 100.0f * kExposure) && IsNear(Constants.m_AddColor[1], 10.0f * kExposure));

    // x goes to -z, and z to x.
    CHECK(IsNear(Constants.m_World[2][0], -2.0f) && IsNear(Constants.m_World[1][1], 3.0f) && IsNear(Constants.m_World[0][2], 4.0f));
    CHECK(Constants.m_World[0][3] == 0.0f && Constants.m_World[1][3] == 0.0f && Constants.m_World[2][3] == 0.0f);
}

/** @brief Which lighting shader a frame gets, by what it has. */
static void TestLightingVariants(Device& Owner)
{
    using tp::rs::PassLighting;

    PassLighting::Inputs Sources;
    CHECK(PassLighting::ChooseVariant(Sources) == 1);

    Sources.m_bHasSun = true;
    CHECK(PassLighting::ChooseVariant(Sources) == 65);

    static constexpr Format kR32Float = static_cast<Format>(10);

    tp::rhi::TextureDesc Desc;
    Desc.m_Format = kR32Float;
    const RefPtr<tp::rhi::Texture> Mask = Owner.CreateTexture("mask", Desc);
    Sources.m_ShadowMask = Owner.CreateTextureView(*Mask);
    Sources.m_bHasSky = true;
    Sources.m_bHasProbes = true;
    CHECK(PassLighting::ChooseVariant(Sources) == 64 + 32 + 16 + 2 + 1);
}

// ---- The way to the screen -----------------------------------------------------------------------------------------

using tp::gx::DisplayMapKind;
using tp::gx::DisplayMapPass;

/** @brief The four-point curve as the shader evaluates it. */
static float EvaluateFourPoints(const tp::gx::CbFourPointToneCurve& Curve, float Light)
{
    if (Light >= Curve.m_TopStartX)
    {
        return Curve.m_TopStartY + (Light - Curve.m_TopStartX) * Curve.m_TopGrad;
    }

    if (Light >= Curve.m_MidEndX)
    {
        return Curve.m_ShoulderOffsetY - 1.0f / ((Light + Curve.m_ShoulderOffsetX) * Curve.m_ShoulderMul);
    }

    if (Light >= Curve.m_MidStartX)
    {
        return Curve.m_MidStartY + (Light - Curve.m_MidStartX) * Curve.m_MidGrad;
    }

    return Curve.m_ToeOffsetY - 1.0f / ((Light + Curve.m_ToeOffsetX) * Curve.m_ToeMul);
}

/** @brief The numbers behind the curves, held against what a curve has to do and not against how they are worked out. */
static void TestDisplayMap(void)
{
    static constexpr float kStep = 1e-3f;
    static constexpr float kPoints[][4][2] = {
        { { 0.03f, 0.02f }, { 0.5f, 0.52f }, { 1.5f, 1.0f }, { 3.0f, 1.0f } },
        { { 0.2f, 0.17f }, { 0.5f, 0.5f }, { 1.5f, 1.5f }, { 3.0f, 2.0f } },
        { { 0.03f, 1.0f }, { 0.5f, 1.52f }, { 1.5f, 2.0f }, { 3.0f, 2.5f } }, // a toe that starts above the line
    };

    const auto IsNear = [](float Value, float Wanted, float Tolerance) { return std::abs(Value - Wanted) <= Tolerance; };

    for (const auto& Points : kPoints)
    {
        tp::gx::DisplayMapSetting Setting;
        memcpy(Setting.m_Points, Points, sizeof(Points));
        const tp::gx::CbFourPointToneCurve Curve = DisplayMapPass::MakeFourPointCurve(Setting);
        const auto Evaluate = [&Curve](float Light) { return EvaluateFourPoints(Curve, Light); };

        // Black stays black, and the curve goes through both ends of the straight line without a jump or a bend.
        CHECK(IsNear(Evaluate(0.0f), 0.0f, 1e-3f));

        for (uint32_t Index = 0; Index < 2; ++Index)
        {
            const float X = Points[Index][0];
            const float Before = (Evaluate(X - kStep) - Evaluate(X - 2.0f * kStep)) / kStep;
            const float After = (Evaluate(X + 2.0f * kStep) - Evaluate(X + kStep)) / kStep;
            CHECK(IsNear(Evaluate(X), Points[Index][1], 1e-4f) && IsNear(Evaluate(X - 1e-5f), Points[Index][1], 1e-3f));
            CHECK(Index == 0 || IsNear(Before, After, 0.02f));
        }

        // Behind the third point the tangent goes on.
        const float Top = Points[2][0];
        CHECK(IsNear(Evaluate(Top - 1e-5f), Evaluate(Top), 1e-3f));
        CHECK(IsNear((Evaluate(Top) - Evaluate(Top - kStep)) / kStep, Curve.m_TopGrad, 0.02f));
    }

    tp::gx::PfxSettings Settings;
    Settings.m_DisplayMap.m_Kind = DisplayMapKind::Inui;
    const tp::gx::CbTonemap Inui = DisplayMapPass::MakeTonemap(Settings, {});
    const auto Evaluate = [&Inui](float Light) { return Inui.m_InuiM / (1.0f + std::pow(Light * Inui.m_InuiS, -Inui.m_InuiA)); };
    const float Slope = (Evaluate(Inui.m_InuiBranch + kStep) - Evaluate(Inui.m_InuiBranch - kStep)) / (2.0f * kStep);
    CHECK(IsNear(Evaluate(Inui.m_InuiBranch), 0.5f, 1e-5f) && IsNear(Slope, Inui.m_InuiSlope, 1e-3f));

    // The numbers of the shaders: the plainest, the last, and what retail starts with.
    CHECK(DisplayMapPass::GetPermutation(tp::gx::PfxSettings()) == 36);
    Settings.m_DisplayMap.m_Kind = DisplayMapKind::None;
    CHECK(DisplayMapPass::GetPermutation(Settings) == 0);
    Settings.m_DisplayMap = { .m_Kind = DisplayMapKind::FourPoint,
                              .m_EncodeStep = tp::gx::DisplayStep::InDisplayMap,
                              .m_GamutStep = tp::gx::DisplayStep::InDisplayMap };
    Settings.m_Output = tp::gx::DisplayOutput::Hlg;
    Settings.m_Gradient.m_bEnabled = 1;
    CHECK(DisplayMapPass::GetPermutation(Settings) == DisplayMapPass::kPermutationCount - 1);
}

/** @brief The bars round a picture of 16 to 9. */
static void TestPicturePlace(void)
{
    const auto Is = [](const tp::rs::PassOETF::Rectangle& Place, float X, float Y, float Width, float Height)
    { return Place.m_X == X && Place.m_Y == Y && Place.m_Width == Width && Place.m_Height == Height; };

    CHECK(Is(tp::rs::PassOETF::FitPicture(1920, 1080, 1920, 1080), 0.0f, 0.0f, 1920.0f, 1080.0f));
    CHECK(Is(tp::rs::PassOETF::FitPicture(1920, 1200, 1920, 1080), 0.0f, 60.0f, 1920.0f, 1080.0f));
    CHECK(Is(tp::rs::PassOETF::FitPicture(3440, 1440, 2560, 1440), 440.0f, 0.0f, 2560.0f, 1440.0f));
}

// ---- The same with the game's shaders ------------------------------------------------------------------------------

// ---- Pictures that the CPU has made --------------------------------------------------------------------------------

static constexpr auto kRgba32Float = static_cast<Format>(1);
static constexpr auto kR32Float = static_cast<Format>(10);

using Pixel = std::array<float, 4>;

/** @brief A picture in the CPU's memory. */
struct TestPicture
{
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;
    std::vector<Pixel> m_Pixels;

    TestPicture(uint32_t Width, uint32_t Height, const std::function<Pixel(uint32_t X, uint32_t Y)>& Make)
        : m_Width(Width), m_Height(Height)
    {
        for (uint32_t Y = 0; Y < Height; ++Y)
        {
            for (uint32_t X = 0; X < Width; ++X)
            {
                m_Pixels.push_back(Make(X, Y));
            }
        }
    }

    /** @brief A place outside of it is the nearest one at its edge. */
    const Pixel& At(int32_t X, int32_t Y) const noexcept
    {
        const int32_t InX = std::clamp(X, 0, static_cast<int32_t>(m_Width) - 1);
        const int32_t InY = std::clamp(Y, 0, static_cast<int32_t>(m_Height) - 1);

        return m_Pixels[static_cast<size_t>(InY) * m_Width + static_cast<size_t>(InX)];
    }
};

static constexpr char kCopyShaders[] = R"(
float4 Cover(uint Id : SV_VertexID) : SV_Position { return float4(Id == 1 ? 3 : -1, Id == 2 ? 3 : -1, 0.25, 1); }
Texture2D<float4> texPicture : register(t0);
float4 Copy(float4 Position : SV_Position) : SV_Target { return texPicture.Load(int3(Position.xy, 0)); }
)";

/** @brief Brings pictures to the GPU and back. */
class PictureExchange
{
public:
    PictureExchange(Device& Owner, CommandList& List) : m_Owner(Owner), m_List(List)
    {
        PipelineDesc Desc;
        Desc.m_VertexShader = Compile(Owner, StageMask_Vertex, kCopyShaders, "Cover");
        Desc.m_PixelShader = Compile(Owner, StageMask_Pixel, kCopyShaders, "Copy");
        m_Copy = Owner.CreatePipelineState(Desc);
    }

    /** @brief Runs what is recorded, too. */
    tp::gx::PictureTarget Upload(const TestPicture& Source)
    {
        tp::gx::PictureTarget Result;
        TextureDesc Desc;
        Desc.m_Flags = 0;
        Desc.m_Usage = TextureUsage::Upload;
        Desc.m_Width = Source.m_Width;
        Desc.m_Height = Source.m_Height;
        Desc.m_Format = kRgba32Float;
        const RefPtr<Texture> Copy = m_Owner.CreateTexture("upload", Desc);
        CHECK(Copy && Result.Initialize(m_Owner, "uploaded", kRgba32Float, Source.m_Width, Source.m_Height));

        memcpy(Copy->Map(), Source.m_Pixels.data(), Source.m_Pixels.size() * sizeof(Pixel));
        Copy->Unmap();
        m_List.CopyTextureRegion(*Result.m_Texture, 0, *Copy, 0);
        Run();

        return Result;
    }

    /** @brief The same into another format, by way of a draw: a depth has to have one that a sampler can compare with. */
    tp::gx::PictureTarget Upload(const TestPicture& Source, Format Wanted)
    {
        const tp::gx::PictureTarget Whole = Upload(Source);
        tp::gx::PictureTarget Result;
        CHECK(Result.Initialize(m_Owner, "converted", Wanted, Source.m_Width, Source.m_Height));
        Draw(Whole.m_View, Result);
        Run();

        return Result;
    }

    /** @brief The same. The picture has 32 bits a colour. */
    TestPicture Fetch(const tp::gx::PictureTarget& Source)
    {
        TextureDesc Desc = Source.m_Texture->GetDesc();
        Desc.m_Flags = 0;
        Desc.m_Usage = TextureUsage::Readback;
        const RefPtr<Texture> Copy = m_Owner.CreateTexture("readback", Desc);
        CHECK(Copy && Desc.m_Format == kRgba32Float);

        m_List.CopyTexture(*Copy, *Source.m_Texture);
        m_List.ReadTexture(*Copy);
        Run();

        TestPicture Result(Source.m_Width, Source.m_Height, [](uint32_t, uint32_t) { return Pixel(); });
        memcpy(Result.m_Pixels.data(), Copy->GetMemory(), Result.m_Pixels.size() * sizeof(Pixel));

        return Result;
    }

    /** @brief The same for a picture of any format, by way of a draw. */
    TestPicture Fetch(const RefPtr<TextureView>& Source, uint32_t Width, uint32_t Height)
    {
        tp::gx::PictureTarget Copy;
        CHECK(Copy.Initialize(m_Owner, "copy", kRgba32Float, Width, Height));
        Draw(Source, Copy);

        return Fetch(Copy);
    }

    void Run(void)
    {
        m_Owner.ExecuteCommandList(m_List);
        m_Owner.KickQueue();
        m_Owner.WaitIdle();
        m_List.Reset();
    }

private:
    void Draw(const RefPtr<TextureView>& Source, const tp::gx::PictureTarget& Into)
    {
        const auto Set = RefPtr<DescriptorSet>::Adopt(new DescriptorSet());
        Set->SetTexture(0, StageMask_Pixel, Source);

        Into.Begin(m_List);
        m_List.SetPipelineState(*m_Copy);
        m_List.SetDescriptorSet(*Set);
        m_List.Draw(3);
        m_List.EndRenderPass();
        m_List.ResetDescriptorSet(*Set);
    }

    Device& m_Owner;
    CommandList& m_List;
    RefPtr<PipelineState> m_Copy;
};

/** @brief The greatest difference of a colour, as a part of the brightest colour that is wanted. Infinite when one is not a number. */
static float ComparePictures(const TestPicture& Seen, const TestPicture& Wanted)
{
    float Worst = 0.0f;
    float Brightest = 0.0f;

    for (size_t Index = 0; Index < Wanted.m_Pixels.size(); ++Index)
    {
        for (uint32_t Channel = 0; Channel < 3; ++Channel)
        {
            const float Difference = std::abs(Seen.m_Pixels[Index][Channel] - Wanted.m_Pixels[Index][Channel]);
            Worst = std::max(Worst, std::isnan(Difference) ? std::numeric_limits<float>::infinity() : Difference);
            Brightest = std::max(Brightest, std::abs(Wanted.m_Pixels[Index][Channel]));
        }
    }

    return Worst / Brightest;
}

/** @brief A picture without two pixels alike, by a formula that no shader knows. */
static Pixel MakeNoise(uint32_t X, uint32_t Y)
{
    const auto GetPart = [X, Y](float Factor)
    {
        const float Value = std::sin(static_cast<float>(X) * 12.9898f + static_cast<float>(Y) * 78.233f) * Factor;

        return Value - std::floor(Value);
    };

    return { GetPart(437.5f), GetPart(91.7f), GetPart(173.3f), 1.0f };
}

/** @brief There and back again, with rows whose length is not a round number. */
static void TestTextures(Device& Owner, CommandList& List)
{
    const TestPicture Source(5, 3, MakeNoise);
    PictureExchange Exchange(Owner, List);
    const tp::gx::PictureTarget Uploaded = Exchange.Upload(Source);
    CHECK(Exchange.Fetch(Uploaded).m_Pixels == Source.m_Pixels);
}

/** @brief The bytes of a texture on the GPU, rows without gaps. */
static std::vector<uint8_t> ReadTexture(Device& Owner, CommandList& List, Texture& Source)
{
    TextureDesc Desc = Source.GetDesc();
    Desc.m_Flags = 0;
    Desc.m_Usage = TextureUsage::Readback;
    const RefPtr<Texture> Copy = Owner.CreateTexture("readback", Desc);
    CHECK(static_cast<bool>(Copy));

    List.CopyTexture(*Copy, Source);
    List.ReadTexture(*Copy);
    Owner.ExecuteCommandList(List);
    Owner.KickQueue();
    Owner.WaitIdle();
    List.Reset();

    const SubresourceLayout& Layout = Copy->GetSubresourceLayout(0);

    return { Copy->GetMemory(), Copy->GetMemory() + Layout.m_SlicePitch * Layout.m_Depth };
}

/** @brief Boxes of a volume, from one place to another; what lies round them has to stay. And one texel of blocks, which is a block. */
static void TestTextureBoxes(Device& Owner, CommandList& List)
{
    static constexpr auto kRgba8 = static_cast<Format>(28);
    static constexpr auto kBc1 = static_cast<Format>(52);
    static constexpr uint32_t kWidth = 7;
    static constexpr uint32_t kHeight = 5;
    static constexpr uint32_t kDepth = 4;

    struct BoxCopy
    {
        TexelOffset m_Target;
        TexelOffset m_Source;
        TexelExtent m_Size;
    };

    static constexpr BoxCopy kCopies[] = {
        { { 0, 0, 0 }, { 0, 0, 0 }, { kWidth, kHeight, kDepth } },
        { { 3, 1, 2 }, { 1, 2, 0 }, { 4, 3, 2 } },
        { { 2, 0, 1 }, { 6, 4, 3 }, { 1, 1, 1 } },
        { { 0, 2, 3 }, { 2, 0, 1 }, { 5, 2, 1 } },
    };

    TextureDesc Desc;
    Desc.m_Type = TextureType::Texture3D;
    Desc.m_Width = kWidth;
    Desc.m_Height = kHeight;
    Desc.m_DepthOrArraySize = kDepth;
    Desc.m_Format = kRgba8;
    const RefPtr<Texture> Target = Owner.CreateTexture("boxes", Desc);
    Desc.m_Flags = 0;
    Desc.m_Usage = TextureUsage::Upload;

    std::vector<uint32_t> Wanted(size_t{ kWidth } * kHeight * kDepth);
    std::vector<RefPtr<Texture>> Sources;

    for (const BoxCopy& Copy : kCopies)
    {
        // Every texel of every source has a number of its own.
        const RefPtr<Texture>& Source = Sources.emplace_back(Owner.CreateTexture("box source", Desc));
        std::vector<uint32_t> Texels(Wanted.size());
        std::iota(Texels.begin(), Texels.end(), static_cast<uint32_t>(Sources.size() * Wanted.size()));
        memcpy(Source->Map(), Texels.data(), Texels.size() * sizeof(uint32_t));
        Source->Unmap();
        List.CopyTextureRegion(*Target, 0, Copy.m_Target, *Source, 0, Copy.m_Source, Copy.m_Size);

        for (uint32_t Index = 0; Index < Copy.m_Size.m_Width * Copy.m_Size.m_Height * Copy.m_Size.m_Depth; ++Index)
        {
            const uint32_t X = Index % Copy.m_Size.m_Width;
            const uint32_t Y = Index / Copy.m_Size.m_Width % Copy.m_Size.m_Height;
            const uint32_t Z = Index / Copy.m_Size.m_Width / Copy.m_Size.m_Height;
            const auto GetIndex = [X, Y, Z](const TexelOffset& Place)
            { return ((Place.m_Z + Z) * kHeight + Place.m_Y + Y) * kWidth + Place.m_X + X; };
            Wanted[GetIndex(Copy.m_Target)] = Texels[GetIndex(Copy.m_Source)];
        }
    }

    const std::vector<uint8_t> Seen = ReadTexture(Owner, List, *Target);
    CHECK(Seen.size() == Wanted.size() * sizeof(uint32_t) && memcmp(Seen.data(), Wanted.data(), Seen.size()) == 0);

    // Two by two blocks of 8 bytes.
    static constexpr uint32_t kBlocksWidth = 8;
    static constexpr uint32_t kBlockTexels = 4;

    Desc = {};
    Desc.m_Width = Desc.m_Height = kBlocksWidth;
    Desc.m_Format = kBc1;
    const RefPtr<Texture> Blocks = Owner.CreateTexture("blocks", Desc);
    Desc.m_Flags = 0;
    Desc.m_Usage = TextureUsage::Upload;
    const RefPtr<Texture> Source = Owner.CreateTexture("block source", Desc);
    std::array<uint64_t, 4> Numbers = { 1, 2, 3, 4 };
    memcpy(Source->Map(), Numbers.data(), sizeof(Numbers));
    Source->Unmap();
    List.CopyTextureRegion(*Blocks, 0, {}, *Source, 0, {}, { kBlocksWidth, kBlocksWidth, 1 });
    List.CopyTextureRegion(*Blocks, 0, { 0, kBlockTexels, 0 }, *Source, 0, { kBlockTexels, 0, 0 }, { 1, 1, 1 });

    Numbers[2] = Numbers[1];
    const std::vector<uint8_t> SeenBlocks = ReadTexture(Owner, List, *Blocks);
    CHECK(SeenBlocks.size() == sizeof(Numbers) && memcmp(SeenBlocks.data(), Numbers.data(), sizeof(Numbers)) == 0);
}

/** @brief The smallest .rtex document: a picture of 4 x 4 texels with 8 bits a colour, one mip. */
struct SmallTexture
{
    static constexpr uint32_t kSize = 4;
    static constexpr uint32_t kRowPitch = kSize * sizeof(uint32_t);
    static constexpr uint8_t kRgba8 = 7; // the format's place in the table of TexHead.cpp

    tp::xon::BxonHeader m_Header = {};
    char m_TypeName[12] = "tpGxTexHead";
    tp::gx::tpGxTexHead m_Head = {};
    uint32_t m_Padding = 0;
    tp::gx::tpGxTexHead::Subresource m_Part = { 0, kRowPitch, kRowPitch * kSize, kSize, kSize, 1, kSize };
    std::array<uint32_t, kSize * kSize> m_Texels = {};

    explicit SmallTexture(uint32_t FirstTexel)
    {
        memcpy(m_Header.m_Magic, tp::xon::kBxonMagic, sizeof(m_Header.m_Magic));
        m_Header.m_Version = tp::xon::kBxonVersion;
        m_Header.m_TypeId = tp::gx::tpGxTexHead::kTypeId;
        PointTo(m_Header.m_TypeName, m_TypeName);
        PointTo(m_Header.m_Payload, &m_Head);

        m_Head.m_Width = m_Head.m_Height = kSize;
        m_Head.m_Depth = m_Head.m_MipCount = m_Head.m_SubresourceCount = 1;
        m_Head.m_DataSize = sizeof(m_Texels);
        m_Head.m_DataWord = tp::gx::tpGxTexHead::kHasDataBit;
        m_Head.m_Format = kRgba8;
        m_Head.m_Dimension = tp::gx::TexDimension::Tex2D;
        PointTo(m_Head.m_Subresources, &m_Part);
        std::iota(m_Texels.begin(), m_Texels.end(), FirstTexel);
    }

    SmallTexture(const SmallTexture&) = delete;
    SmallTexture& operator=(const SmallTexture&) = delete;

    std::span<const uint8_t> GetDocument(void) const { return { reinterpret_cast<const uint8_t*>(this), offsetof(SmallTexture, m_Texels) }; }
    std::span<const uint8_t> GetPixels(void) const { return { reinterpret_cast<const uint8_t*>(m_Texels.data()), sizeof(m_Texels) }; }

private:
    /** @brief These pointers count from where they are. */
    template <typename Pointer>
    static void PointTo(Pointer& From, const void* pTarget)
    {
        static_assert(sizeof(Pointer) == sizeof(int32_t));
        const auto Way = static_cast<int32_t>(reinterpret_cast<const uint8_t*>(pTarget) - reinterpret_cast<const uint8_t*>(&From));
        memcpy(static_cast<void*>(&From), &Way, sizeof(Way));
    }
};

/**
 * @brief Every task that draws asks for the copies of new textures. What one of them has recorded has to stay until it is replayed, however
 * many ask in the same frame: uploads that went earlier have crashed the game.
 */
static void TestUploadsOfAFrame(Device& Owner, CommandList& List)
{
    static constexpr int32_t kTaskCount = 3;
    static constexpr uint32_t kFirstTexel = 0x01020304;

    tp::gx::GxCentral& Central = tp::gx::GxCentral::GetInstance();
    Central.Initialize(Owner);

    const SmallTexture File(kFirstTexel);
    tp::gx::ResTexture Texture;
    Texture.SetHeader(tp::fnd::HashTextPtr("small.rtex"), File.GetDocument());
    Texture.SetData(File.GetPixels());
    Texture.Init();
    CHECK(Texture.GetTexture().Get() != nullptr && Central.GetUploadCount() == 0);

    for (int32_t Task = 0; Task < kTaskCount; ++Task)
    {
        Central.RecordInitCommands(List);
        CHECK(Central.GetUploadCount() == 1);
    }

    // The frame ends before its lists are replayed.
    Central.ReadyToNextFrame();
    CHECK(Central.GetUploadCount() == 1);

    if (Central.GetUploadCount() == 1)
    {
        const std::vector<uint8_t> Seen = ReadTexture(Owner, List, *Texture.GetTexture());
        CHECK(Seen.size() == sizeof(File.m_Texels) && memcmp(Seen.data(), File.m_Texels.data(), Seen.size()) == 0);
    }

    List.Reset();
    Central.ReadyToNextFrame();
    CHECK(Central.GetUploadCount() == 0);

    Texture.Release();
    Central.Finalize();
}

/** @brief What the passes hand to their shaders. */
static void TestEffectConstants(void)
{
    using tp::gx::KawaseBloomPass;

    for (const uint32_t SampleCount : { 5u, 7u, 15u })
    {
        const tp::gx::CbBlur Across = KawaseBloomPass::MakeGauss(SampleCount, 100, 50, false, 2.0f);
        const tp::gx::CbBlur Down = KawaseBloomPass::MakeGauss(SampleCount, 100, 50, true, 2.0f);
        const uint32_t SideCount = SampleCount / 2;
        float Sum = 0.0f;
        float Spread = 0.0f;

        for (uint32_t Index = 0; Index < tp::gx::CbBlur::kMaxSamples; ++Index)
        {
            Sum += Across.m_Weights[Index];
            Spread += Across.m_Offsets[Index][0] * Across.m_Weights[Index];
            CHECK(Across.m_Offsets[Index][1] == 0.0f && Down.m_Offsets[Index][0] == 0.0f);
            CHECK(std::abs(Down.m_Offsets[Index][1] - 2.0f * Across.m_Offsets[Index][0]) < 1e-6f);
            CHECK(Index < SampleCount || Across.m_Weights[Index] == 0.0f);
        }

        // It goes as far to one side as to the other, and falls as a bell does: e^(-1/8) at one pixel, for a deviation of 2.
        CHECK(std::abs(Sum - 1.0f) < 1e-5f && std::abs(Spread) < 1e-6f);
        CHECK(std::abs(Across.m_Weights[1] / Across.m_Weights[0] - 0.8824969f) < 1e-5f);
        CHECK(std::abs(Across.m_Offsets[SideCount][0] - (static_cast<float>(SideCount) - 0.5f) / 100.0f) < 1e-6f);
    }

    CHECK(KawaseBloomPass::GetWeightSum(2.0f) == 15.0f && KawaseBloomPass::GetWeightSum(1.0f) == 4.0f);

    tp::gx::LuminanceMeasure Measure;
    Measure.m_Center[0] = -1.0f;
    Measure.m_Area = 0.0f;
    Measure.m_CenterWeight = 0.0f;
    const tp::gx::CbLumaMeasure Limited = tp::gx::LumaPass::MakeConstants(Measure);
    CHECK(Limited.m_Center[0] == 0.0f && Limited.m_Center[1] == 0.5f && Limited.m_Area == 0.001f && Limited.m_CenterWeight == 1.0f);
}

// ---- The game's shaders --------------------------------------------------------------------------------------------

static constexpr uint32_t kRampSize = 256;
static constexpr float kRampEnd = 4.0f; // the light at the right end

static constexpr char kRampShaders[] = R"(
float4 Cover(uint Id : SV_VertexID) : SV_Position { return float4(Id == 1 ? 3 : -1, Id == 2 ? 3 : -1, 0.25, 1); }
float4 Ramp(float4 Position : SV_Position) : SV_Target { return float4(float3(1, 0.5, 0.25) * (Position.x / 256 * 4), 1); }

Texture2D<float4> texPicture : register(t0);
RWStructuredBuffer<float4> rwPixels : register(u1);
[numthreads(8, 1, 1)]
void Fetch(uint3 Id : SV_DispatchThreadID) { rwPixels[Id.x] = texPicture.Load(int3(Id.x, 0, 0)); }
)";

/** @brief Runs a pass over a row of ever brighter pixels and brings back what it makes of them. */
class RampTest
{
public:
    RampTest(Device& Owner, CommandList& List) : m_Owner(Owner), m_List(List)
    {
        PipelineDesc Desc;
        Desc.m_VertexShader = Compile(Owner, StageMask_Vertex, kRampShaders, "Cover");
        Desc.m_PixelShader = Compile(Owner, StageMask_Pixel, kRampShaders, "Ramp");
        m_Ramp = Owner.CreatePipelineState(Desc);
        m_Fetch = Owner.CreatePipelineState(Compile(Owner, StageMask_Compute, kRampShaders, "Fetch"));
        m_Pixels =
            Owner.CreateBuffer({ BufferFlag_UnorderedAccess, kRampSize * sizeof(Pixel), 1, nullptr, sizeof(Pixel), BufferMemory::Default });
        CHECK(m_Source.Initialize(Owner, "ramp", kRgba32Float, kRampSize, 1));

        m_Source.Begin(List);
        List.SetPipelineState(*m_Ramp);
        List.Draw(3);
        List.EndRenderPass();
        m_Input = Fetch(m_Source);
    }

    const tp::gx::PictureTarget& GetSource(void) const noexcept { return m_Source; }
    const std::vector<Pixel>& GetInput(void) const noexcept { return m_Input; }

    /** @brief Runs what is recorded, too. */
    std::vector<Pixel> Fetch(const tp::gx::PictureTarget& Picture)
    {
        const auto Nothing = RefPtr<DrawLump>::Adopt(new DrawLump({}, {}));
        const auto Set = RefPtr<DescriptorSet>::Adopt(new DescriptorSet());
        Set->SetTexture(0, StageMask_Compute, Picture.m_View);
        Set->SetOutput(1, StageMask_Compute, m_Owner.CreateUnorderedAccessView(*m_Pixels));

        m_List.BeginRenderPass(*Nothing);
        m_List.EndRenderPass();
        m_List.SetPipelineState(*m_Fetch);
        m_List.SetDescriptorSet(*Set);
        m_List.Dispatch(kRampSize / 8, 1, 1);
        m_List.ResetDescriptorSet(*Set);
        const std::vector<uint32_t> Numbers = ReadNumbers(m_Owner, m_List, *m_Pixels);

        std::vector<Pixel> Result(kRampSize);
        memcpy(Result.data(), Numbers.data(), Numbers.size() * sizeof(uint32_t));

        return Result;
    }

    /** @brief The greatest distance of a channel from what Wanted says for the same pixel of the ramp. */
    float Compare(const std::vector<Pixel>& Seen, const std::function<Pixel(const Pixel&, float Place)>& Wanted) const
    {
        float Worst = 0.0f;

        for (uint32_t Index = 0; Index < kRampSize; ++Index)
        {
            const Pixel Right = Wanted(m_Input[Index], (static_cast<float>(Index) + 0.5f) / static_cast<float>(kRampSize));

            for (uint32_t Channel = 0; Channel < 3; ++Channel)
            {
                Worst = std::max(Worst, std::abs(Seen[Index][Channel] - Right[Channel]));
            }
        }

        return Worst;
    }

private:
    Device& m_Owner;
    CommandList& m_List;
    RefPtr<PipelineState> m_Ramp;
    RefPtr<PipelineState> m_Fetch;
    RefPtr<Buffer> m_Pixels;
    tp::gx::PictureTarget m_Source;
    std::vector<Pixel> m_Input;
};

/** @brief A curve that is applied to the brightness: the colour keeps its shade. */
static Pixel MapBrightness(const Pixel& Color, const std::function<float(float)>& Curve)
{
    const float Brightness = Color[0] * 0.2126f + Color[1] * 0.7152f + Color[2] * 0.0722f;
    const float Factor = Curve(Brightness) / Brightness;

    return { Color[0] * Factor, Color[1] * Factor, Color[2] * Factor, 1.0f };
}

/** @brief The "Gran Turismo" curve as it was published ("HDR Theory and Practice", 2017), for a screen that ends at 1. */
static float EvaluateGranTurismo(const tp::gx::DisplayMapSetting& Setting, float Light)
{
    const float A = Setting.m_Contrast;
    const float M = Setting.m_MidStart;
    const float LinearEnd = (1.0f - M) * Setting.m_MidLength / A;
    const float ShoulderStart = M + LinearEnd;
    const float ShoulderHeight = M + A * LinearEnd;
    const float C2 = A / (1.0f - ShoulderHeight);
    const float T = std::clamp(Light / M, 0.0f, 1.0f);
    const float ToeWeight = 1.0f - T * T * (3.0f - 2.0f * T);
    const float ShoulderWeight = Light >= ShoulderStart ? 1.0f : 0.0f;
    const float Toe = M * std::pow(Light / M, Setting.m_Toe) + Setting.m_ToeOffset;
    const float Shoulder = 1.0f - (1.0f - ShoulderHeight) * std::exp(-C2 * (Light - ShoulderStart));

    return Toe * ToeWeight + (M + A * (Light - M)) * (1.0f - ToeWeight - ShoulderWeight) + Shoulder * ShoulderWeight;
}

static float EncodeSrgb(float Value) // IEC 61966-2-1
{
    return Value <= 0.0031308f ? Value * 12.92f : 1.055f * std::pow(Value, 1.0f / 2.4f) - 0.055f;
}

/** @brief The display map with each of its curves, and the transfer function behind it into a window's format. */
static void TestPostEffects(Device& Owner, CommandList& List, const tp::res::ResourcePack& Shaders,
                            const tp::res::ResourcePack& ResidentShaders)
{
    static constexpr float kTolerance = 2e-3f;
    static constexpr float kColorStep = 1.0f / 255.0f;
    static constexpr auto kRgb10A2 = static_cast<Format>(41);
    static constexpr auto kRgba8 = static_cast<Format>(28);

    RampTest Ramp(Owner, List);
    tp::gx::PfxSystem Effects;
    tp::gx::PictureTarget Picture;
    CHECK(Effects.Initialize(Owner, Shaders, ResidentShaders) && Picture.Initialize(Owner, "picture", kRgba32Float, kRampSize, 1));
    tp::gx::PfxSettings& Settings = Effects.GetSettings();
    tp::gx::DisplayMapSetting& Map = Settings.m_DisplayMap;
    Settings.m_Taa.m_bEnabled = false;
    Settings.m_Fxaa.m_bEnabled = false;
    tp::gx::PfxSystem::Inputs Sources;
    Sources.m_Color = Ramp.GetSource();

    const auto Run = [&](void)
    {
        Effects.Render(List, Sources, Picture, 0);

        return Ramp.Fetch(Picture);
    };

    // Without a curve only the player's gamma counts; without the effects not even that.
    Map.m_Kind = DisplayMapKind::None;
    Settings.m_UserGamma = 1.2f;
    CHECK(Ramp.Compare(Run(), [](const Pixel& Color, float) -> Pixel
                       { return { std::pow(Color[0], 1.2f), std::pow(Color[1], 1.2f), std::pow(Color[2], 1.2f) }; }) < kTolerance);
    Settings.m_bEnabled = false;
    CHECK(Ramp.Compare(Run(), [](const Pixel& Color, float) { return Color; }) == 0.0f);
    Settings.m_bEnabled = true;
    Settings.m_UserGamma = 1.0f;

    Map.m_Kind = DisplayMapKind::GranTurismo;
    CHECK(Ramp.Compare(Run(), [&Map](const Pixel& Color, float)
                       { return MapBrightness(Color, [&Map](float Light) { return EvaluateGranTurismo(Map, Light); }); }) < kTolerance);

    for (const bool IsByChannel : { false, true })
    {
        Map.m_Kind = DisplayMapKind::FourPoint;
        Map.m_bByChannel = IsByChannel ? 1 : 0;
        const tp::gx::CbFourPointToneCurve Curve = DisplayMapPass::MakeFourPointCurve(Map);
        const auto Evaluate = [&Curve](float Light) { return EvaluateFourPoints(Curve, Light); };
        CHECK(Ramp.Compare(Run(),
                           [&](const Pixel& Color, float) -> Pixel
                           {
                               return IsByChannel ? Pixel{ Evaluate(Color[0]), Evaluate(Color[1]), Evaluate(Color[2]) }
                                                  : MapBrightness(Color, Evaluate);
                           }) < kTolerance);
    }

    // A green light that grows from the middle to the right end.
    Map.m_Kind = DisplayMapKind::None;
    Settings.m_Gradient.m_bEnabled = 1;
    Settings.m_Gradient.m_bShines = 1;
    Settings.m_Gradient.m_Direction[0] = 3.0f;
    Settings.m_Gradient.m_Direction[1] = 0.0f;
    Settings.m_Gradient.m_Color[1] = 0.5f;
    CHECK(Ramp.Compare(Run(),
                       [](const Pixel& Color, float Place) -> Pixel
                       {
                           const float Rate = std::clamp(2.0f * (Place - 0.5f), 0.0f, 1.0f);
                           return { Color[0], Color[1] + Rate * 0.5f * std::max(1.0f - Color[1], 0.0f), Color[2] };
                       }) < kTolerance);
    Settings.m_Gradient.m_bEnabled = 0;

    // As in a frame: ten bits of linear light, then a window of eight bits. It is wider than the picture, so there are bars at the sides.
    static constexpr uint32_t kWindowWidth = kRampSize;
    static constexpr uint32_t kWindowHeight = 72;
    static constexpr uint32_t kPictureWidth = kWindowHeight * 16 / 9;
    static constexpr uint32_t kBarWidth = (kWindowWidth - kPictureWidth) / 2;

    tp::gx::PictureTarget Linear;
    tp::gx::PictureTarget Window;
    tp::rs::PassOETF Oetf;
    CHECK(Linear.Initialize(Owner, "linear", kRgb10A2, kPictureWidth, kWindowHeight) && Oetf.Initialize(Owner, Effects));
    CHECK(Window.Initialize(Owner, "window", kRgba8, kWindowWidth, kWindowHeight));
    Effects.Render(List, Sources, Linear, 1);
    Oetf.Record(List, Effects, Linear, *Window.m_Lump, kWindowWidth, kWindowHeight, 1);
    const std::vector<Pixel> Shown = Ramp.Fetch(Window);
    float Worst = 0.0f;
    float WorstBar = 0.0f;

    for (uint32_t X = 0; X < kWindowWidth; ++X)
    {
        const bool IsBar = X < kBarWidth || X >= kBarWidth + kPictureWidth;
        const float Light = (static_cast<float>(X - kBarWidth) + 0.5f) / static_cast<float>(kPictureWidth) * kRampEnd;
        static constexpr float kShades[] = { 1.0f, 0.5f, 0.25f };

        for (uint32_t Channel = 0; Channel < std::size(kShades); ++Channel)
        {
            // Half a step of ten bits is up to 1.6 steps of eight in the dark, where the curve is steep.
            const float Wanted = IsBar ? 0.0f : EncodeSrgb(std::min(Light * kShades[Channel], 1.0f));
            float& Limit = IsBar ? WorstBar : Worst;
            Limit = std::max(Limit, std::abs(Shown[X][Channel] - Wanted));
        }
    }

    CHECK(WorstBar == 0.0f && Worst <= 2.5f * kColorStep);
    printf("the way to the screen: at most %.2f steps of 255 beside the sRGB curve\n", Worst / kColorStep);
}

/** @brief Runs the chain over a picture with some of its passes, and gives back what comes out of it before the screen's limits. */
class ChainTest
{
public:
    ChainTest(Device& Owner, CommandList& List, const tp::res::ResourcePack& Shaders, const tp::res::ResourcePack& ResidentShaders)
        : m_Owner(Owner), m_List(List), m_Exchange(Owner, List)
    {
        CHECK(m_Effects.Initialize(Owner, Shaders, ResidentShaders));
        GetSettings().m_DisplayMap.m_Kind = DisplayMapKind::None;
        GetSettings().m_Taa.m_bEnabled = false;
        GetSettings().m_Fxaa.m_bEnabled = false;
    }

    tp::gx::PfxSettings& GetSettings(void) noexcept { return m_Effects.GetSettings(); }
    tp::gx::PfxSystem& GetEffects(void) noexcept { return m_Effects; }
    PictureExchange& GetExchange(void) noexcept { return m_Exchange; }

    /** @brief What the next pictures know about distances: one everywhere, from the near plane (0) to the far one (1). */
    void SetDistance(uint32_t Width, uint32_t Height, float Distance, float Near, float Far)
    {
        const float LinearDepth = (Distance - Near) / (Far - Near); // the shaders turn it round
        m_LinearDepth = m_Exchange.Upload(TestPicture(Width, Height, [&](uint32_t, uint32_t) { return Pixel{ LinearDepth }; }));
        m_Near = Near;
        m_Far = Far;
    }

    /** @brief How long a picture lasts from now on; 0 for pictures that stand by themselves. */
    void SetFrameSeconds(float Seconds) noexcept { m_FrameSeconds = Seconds; }

    /** @param Scale the part of Color's width and height that is the picture; the rest is not to be seen. */
    TestPicture Run(const TestPicture& Color, const TestPicture* Depth = nullptr, float Scale = 1.0f)
    {
        const tp::rs::CbDynamicResolution Resolution = tp::rs::CbDynamicResolution::Make(Color.m_Width, Color.m_Height, Scale);
        const RefPtr<Buffer> Constants = m_Owner.CreateBuffer({ BufferFlag_Constant, sizeof(Resolution), 1, &Resolution });
        tp::gx::PictureTarget Result;
        CHECK(Constants && Result.Initialize(m_Owner, "result", kRgba32Float, Color.m_Width, Color.m_Height));

        tp::gx::PfxSystem::Inputs Sources;
        Sources.m_Color = m_Exchange.Upload(Color);
        Sources.m_Depth = Depth != nullptr ? m_Exchange.Upload(*Depth, kR32Float) : tp::gx::PictureTarget();
        Sources.m_MeasuredColor = Sources.m_Color;
        Sources.m_Resolution = m_Owner.CreateConstantBufferView(*Constants, 0);
        Sources.m_ResolutionScale = Resolution.m_Downscale[0];
        Sources.m_LinearDepth = m_LinearDepth;
        Sources.m_NearClip = m_Near;
        Sources.m_FarClip = m_Far;
        Sources.m_DeltaSeconds = m_FrameSeconds;
        m_Effects.Render(m_List, Sources, Result, m_Frame++ % tp::gx::PfxSystem::kFramesInFlight);

        return m_Exchange.Fetch(Result);
    }

private:
    Device& m_Owner;
    CommandList& m_List;
    PictureExchange m_Exchange;
    tp::gx::PictureTarget m_LinearDepth;
    float m_Near = 0.0f;
    float m_Far = 0.0f;
    float m_FrameSeconds = 0.0f;
    tp::gx::PfxSystem m_Effects;
    uint32_t m_Frame = 0;
};

static constexpr float kHalfFloatStep = 1.0f / 1024.0f; // of a number of 16 bits

/** @brief The mixing over time as pfx_taa_low_p does it, from the shader's code: the pixel and its four neighbours across the corners. */
static Pixel MixWithLast(const TestPicture& Now, const TestPicture& Last, const tp::gx::TaaSetting& Setting, int32_t X, int32_t Y)
{
    static constexpr int32_t kPlaces[][2] = { { 0, 0 }, { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } };

    Pixel Result = {};

    for (uint32_t Channel = 0; Channel < 3; ++Channel)
    {
        double Sum = 0.0;
        double SquareSum = 0.0;

        for (const auto& Place : kPlaces)
        {
            const double Value = Now.At(X + Place[0], Y + Place[1])[Channel];
            Sum += Value;
            SquareSum += Value * Value;
        }

        const double Mean = Sum / std::size(kPlaces);
        const double Reach = Setting.m_Gamma * std::sqrt(std::max(SquareSum / std::size(kPlaces) - Mean * Mean, 0.0));
        const double Kept = std::clamp<double>(Last.At(X, Y)[Channel], Mean - Reach, Mean + Reach);
        const double Current = Now.At(X, Y)[Channel];
        Result[Channel] = static_cast<float>(Current + Setting.m_LerpFactor * (Kept - Current));
    }

    return Result;
}

static void TestTaa(ChainTest& Chain)
{
    static constexpr uint32_t kSize = 32;
    static constexpr float kTolerance = 4.0f * kHalfFloatStep;

    tp::gx::TaaSetting& Setting = Chain.GetSettings().m_Taa;
    Setting = tp::gx::TaaSetting();

    // The first picture is mixed with itself, and the second one with what came of the first.
    const TestPicture First(kSize, kSize, MakeNoise);
    const TestPicture Second(kSize, kSize, [](uint32_t X, uint32_t Y) { return MakeNoise(X + 17, Y + 5); });
    const auto Mix = [&Setting](const TestPicture& Now, const TestPicture& Last)
    {
        return TestPicture(Now.m_Width, Now.m_Height, [&](uint32_t X, uint32_t Y)
                           { return MixWithLast(Now, Last, Setting, static_cast<int32_t>(X), static_cast<int32_t>(Y)); });
    };

    const TestPicture WantedFirst = Mix(First, First);
    const TestPicture WantedSecond = Mix(Second, WantedFirst);
    const TestPicture SeenFirst = Chain.Run(First);
    const TestPicture SeenSecond = Chain.Run(Second);
    const float WorstMix = std::max(ComparePictures(SeenFirst, WantedFirst), ComparePictures(SeenSecond, WantedSecond));
    CHECK(WorstMix < kTolerance);

    // The test can tell one from the other: without the memory of the first picture the second one looks different.
    CHECK(ComparePictures(SeenSecond, Mix(Second, Second)) > 0.05f);

    // Switched off for a frame, it has forgotten the last picture.
    Setting.m_bEnabled = false;
    CHECK(ComparePictures(Chain.Run(First), First) < kTolerance);
    Setting.m_bEnabled = true;
    CHECK(ComparePictures(Chain.Run(Second), Mix(Second, Second)) < kTolerance);

    // The next quality follows the velocity. Its shader takes 0.5 for none and one pixel for every 0.5 beyond it, which VelocityPass does not
    // give; that must be why retail never uses it (inferred). A camera whose picture jumps by three halves of the screen to the right and
    // by half of it upwards makes it look two pixels to the right, in the same row.
    Setting.m_bEnabled = false;
    Chain.Run(First);
    Setting = { true, 1, 1000.0f, 1.0f };
    Chain.GetSettings().m_Camera.m_PreviousViewProjection.SetColumn(tp::K_MATH::kTranslationColumn, { -3.0f, -1.0f, 0.0f });
    const TestPicture Depth(kSize, kSize, [](uint32_t, uint32_t) -> Pixel { return { 0.5f, 0.0f, 0.0f, 1.0f }; });
    const TestPicture Moved(kSize, kSize,
                            [&First](uint32_t X, uint32_t Y) { return First.At(static_cast<int32_t>(X) + 2, static_cast<int32_t>(Y)); });
    const float WorstMove = ComparePictures(Chain.Run(First, &Depth), Moved);
    CHECK(WorstMove < kTolerance);
    printf("TAA: at most %.5f beside the formula, %.5f for a picture that has moved\n", WorstMix, WorstMove);

    Setting = tp::gx::TaaSetting();
    Setting.m_bEnabled = false;
}

/** @brief A flat picture stays as it is, an edge that runs across the pixels gets softer, and no colour appears that was not there. */
/** @brief A picture that lies in the corner comes out at its whole size, without what lies beside it. */
static void TestSmallerScene(ChainTest& Chain)
{
    static constexpr uint32_t kSize = 64;
    static constexpr uint32_t kDrawn = 48;
    static constexpr float kScale = static_cast<float>(kDrawn) / kSize;
    static constexpr uint32_t kFrameCount = 8;
    static constexpr int32_t kBorder = 2; // in the last pixels the filter reaches over the edge of the drawn part
    static constexpr float kTolerance = 0.01f;

    const auto MakeWave = [](uint32_t X, uint32_t Y, uint32_t Size) -> Pixel
    {
        const float U = (static_cast<float>(X) + 0.5f) / static_cast<float>(Size);
        const float V = (static_cast<float>(Y) + 0.5f) / static_cast<float>(Size);

        return { 0.5f + 0.4f * std::sin(3.0f * U), 0.5f + 0.4f * std::cos(2.0f * V), U * V, 1.0f };
    };
    const TestPicture Corner(kSize, kSize, [&](uint32_t X, uint32_t Y)
                             { return X < kDrawn && Y < kDrawn ? MakeWave(X, Y, kDrawn) : Pixel{ 9.0f, 9.0f, 9.0f, 1.0f }; });

    Chain.GetSettings().m_Taa = tp::gx::TaaSetting();
    TestPicture Result = Chain.Run(Corner, &Corner, kScale);

    for (uint32_t Frame = 1; Frame < kFrameCount; ++Frame)
    {
        Result = Chain.Run(Corner, &Corner, kScale);
    }

    float Worst = 0.0f;

    for (int32_t Y = 0; Y < static_cast<int32_t>(kSize) - kBorder; ++Y)
    {
        for (int32_t X = 0; X < static_cast<int32_t>(kSize) - kBorder; ++X)
        {
            const Pixel Wanted = MakeWave(static_cast<uint32_t>(X), static_cast<uint32_t>(Y), kSize);

            for (uint32_t Channel = 0; Channel < 3; ++Channel)
            {
                Worst = std::max(Worst, std::abs(Result.At(X, Y)[Channel] - Wanted[Channel]));
            }
        }
    }

    printf("a scene drawn at %.2f of its size: at most %.4f beside the whole one\n", kScale, Worst);
    CHECK(Worst < kTolerance);
    Chain.GetSettings().m_Taa.m_bEnabled = false;
}

static void TestFxaa(ChainTest& Chain)
{
    static constexpr uint32_t kSize = 64;
    static constexpr float kDark = 0.1f;
    static constexpr float kBright = 0.9f;
    static constexpr int32_t kReach = 4; // pixels beside the edge that may change

    // An edge that climbs one pixel in four.
    const auto GetHeight = [](int32_t X, int32_t Y) { return X - 4 * (Y - static_cast<int32_t>(kSize) / 4); };
    const TestPicture Source(kSize, kSize,
                             [&](uint32_t X, uint32_t Y) -> Pixel
                             {
                                 const float Value = GetHeight(static_cast<int32_t>(X), static_cast<int32_t>(Y)) > 0 ? kBright : kDark;

                                 return { Value, Value, Value, 1.0f };
                             });

    for (uint8_t Quality = 0; Quality < 4; ++Quality)
    {
        Chain.GetSettings().m_Fxaa = { true, Quality };
        const TestPicture Seen = Chain.Run(Source);
        uint32_t SoftCount = 0;
        bool IsInRange = true;
        bool IsFlatKept = true;

        for (uint32_t Y = 0; Y < kSize; ++Y)
        {
            for (uint32_t X = 0; X < kSize; ++X)
            {
                const float Value = Seen.At(static_cast<int32_t>(X), static_cast<int32_t>(Y))[0];
                const float Before = Source.At(static_cast<int32_t>(X), static_cast<int32_t>(Y))[0];
                const bool IsChanged = std::abs(Value - Before) > 2.0f * kHalfFloatStep;
                const bool IsNear = std::abs(GetHeight(static_cast<int32_t>(X), static_cast<int32_t>(Y))) <= 4 * kReach;

                SoftCount += IsChanged ? 1 : 0;
                IsInRange = IsInRange && Value > kDark - kHalfFloatStep && Value < kBright + kHalfFloatStep;
                IsFlatKept = IsFlatKept && (IsNear || !IsChanged);
            }
        }

        CHECK(SoftCount > kSize / 4 && IsInRange && IsFlatKept);
        printf("FXAA of quality %u: %u of %u pixels are softer\n", Quality, SoftCount, kSize * kSize);
    }

    Chain.GetSettings().m_Fxaa.m_bEnabled = false;
}

static void TestBloom(ChainTest& Chain)
{
    static constexpr uint32_t kSize = 128;
    static constexpr float kTolerance = 0.02f; // eleven bits and ten for the blurred pictures, and twelve steps

    tp::gx::BloomSetting& Setting = Chain.GetSettings().m_Bloom;
    Setting.m_Intensity = 0.5f;
    Setting.m_Threshold = 1.0f;
    Setting.m_UpperLimit = 4.0f;
    Setting.m_Deviation = 1.5f;
    Setting.m_BlurRate = 0.75f;
    Setting.m_BaseRate = 0.9f;
    Setting.m_LevelWeight = 1.5f;
    Setting.m_Kind = tp::gx::BloomKind::Kawase;

    for (uint8_t Quality = 0; Quality < 4; ++Quality)
    {
        Setting.m_Quality = Quality;

        // One colour everywhere: the blur changes nothing, and what is added is the light above the threshold, up to the limit.
        for (const float Light : { 0.5f, 2.0f, 9.0f })
        {
            const Pixel Color = { Light, 0.5f * Light, 0.25f * Light, 1.0f };
            const float Brightness = Color[0] * 0.2126f + Color[1] * 0.7152f + Color[2] * 0.0722f;
            const float Part = std::clamp(Brightness - Setting.m_Threshold, 0.0f, Setting.m_UpperLimit - Setting.m_Threshold) / Brightness;
            const float Factor = Setting.m_BaseRate + Part * Setting.m_Intensity * Setting.m_BlurRate;
            const TestPicture Wanted(kSize, kSize, [&](uint32_t, uint32_t) -> Pixel
                                     { return { Color[0] * Factor, Color[1] * Factor, Color[2] * Factor }; });
            CHECK(ComparePictures(Chain.Run(TestPicture(kSize, kSize, [&](uint32_t, uint32_t) { return Color; })), Wanted) < kTolerance);
        }
    }

    // A bright square, away from the middle: the light round it is centred on it, fades with the distance, and does not get lost. The
    // largest sizes hardly count here, because their light reaches the edges of the picture.
    static constexpr uint32_t kLeft = 40;
    static constexpr uint32_t kTop = 72;
    static constexpr uint32_t kSide = 16;
    Setting.m_Quality = 1;
    Setting.m_BaseRate = 0.0f;
    Setting.m_LevelWeight = 0.1f;
    const TestPicture Halo = Chain.Run(TestPicture(kSize, kSize,
                                                   [](uint32_t X, uint32_t Y) -> Pixel
                                                   {
                                                       const bool IsIn = X - kLeft < kSide && Y - kTop < kSide;

                                                       return IsIn ? Pixel{ 3.0f, 3.0f, 3.0f, 1.0f } : Pixel{ 0.0f, 0.0f, 0.0f, 1.0f };
                                                   }));
    double Sum = 0.0;
    double CenterX = 0.0;
    double CenterY = 0.0;

    for (uint32_t Y = 0; Y < kSize; ++Y)
    {
        for (uint32_t X = 0; X < kSize; ++X)
        {
            const double Value = Halo.At(static_cast<int32_t>(X), static_cast<int32_t>(Y))[0];
            Sum += Value;
            CenterX += Value * (X + 0.5);
            CenterY += Value * (Y + 0.5);
        }
    }

    CHECK(std::abs(CenterX / Sum - (kLeft + kSide / 2.0)) < 1.0 && std::abs(CenterY / Sum - (kTop + kSide / 2.0)) < 1.0);

    // Of a light of 3, 2 are above the threshold.
    const double Wanted = double{ kSide * kSide } * 2.0 * Setting.m_Intensity * Setting.m_BlurRate;
    CHECK(std::abs(Sum / Wanted - 1.0) < 0.05);
    printf("bloom: %.4f of the light that goes in, centred on (%.2f %.2f)\n", Sum / Wanted, CenterX / Sum, CenterY / Sum);
    const int32_t Row = kTop + kSide / 2;
    CHECK(Halo.At(48, Row)[0] > Halo.At(60, Row)[0] && Halo.At(60, Row)[0] > Halo.At(70, Row)[0] && Halo.At(70, Row)[0] > 0.0f);

    Setting = tp::gx::BloomSetting();
}

/** @brief The mean that the CPU gets, and when it gets it. */
static void TestLuminance(ChainTest& Chain)
{
    static constexpr float kTolerance = 0.01f;

    const auto IsNear = [](std::optional<float> Seen, float Wanted) { return Seen && std::abs(*Seen - Wanted) < kTolerance * Wanted; };
    const auto MakeFlat = [](float Light)
    { return TestPicture(64, 32, [Light](uint32_t, uint32_t) { return Pixel{ Light, Light, Light, 1.0f }; }); };
    const tp::gx::PfxSystem& Effects = Chain.GetEffects();
    tp::gx::LuminanceMeasure& Measure = Chain.GetSettings().m_Measure;

    Measure.m_bEnabled = false;
    Chain.Run(MakeFlat(1.0f));
    CHECK(Effects.GetMeasuredLuminance() == 0.0f);

    Measure.m_bEnabled = true;
    Chain.Run(MakeFlat(1.0f));
    CHECK(!Effects.GetMeasuredLuminance());
    Chain.Run(MakeFlat(2.0f));
    CHECK(!Effects.GetMeasuredLuminance());
    Chain.Run(MakeFlat(3.0f));
    CHECK(IsNear(Effects.GetMeasuredLuminance(), 1.0f));
    Chain.Run(MakeFlat(3.0f));
    CHECK(IsNear(Effects.GetMeasuredLuminance(), 2.0f));

    // Dark on the left, bright on the right: all of it, then the left half, then all of it with most of the places near the right edge.
    const TestPicture Halves(64, 32, [](uint32_t X, uint32_t) -> Pixel
                             { return X < 32 ? Pixel{ 1.0f, 1.0f, 1.0f, 1.0f } : Pixel{ 3.0f, 3.0f, 3.0f, 1.0f }; });
    const auto MeasureHalves = [&](void)
    {
        for (uint32_t Frame = 0; Frame <= tp::gx::PfxSystem::kFramesInFlight; ++Frame)
        {
            Chain.Run(Halves);
        }

        return Effects.GetMeasuredLuminance();
    };

    CHECK(IsNear(MeasureHalves(), 2.0f));
    Measure.m_Center[0] = 0.25f;
    Measure.m_Area = 0.45f;
    CHECK(IsNear(MeasureHalves(), 1.0f));

    // Around 0.75 with a power of 2 over all of the width: a place at the distance d of the 0.5 on either side lies at d * d * 2 from it.
    // Those of the left half have d above the root of an eighth, so 0.5 - 0.3536 of them are dark.
    Measure.m_Center[0] = 0.75f;
    Measure.m_Area = 1.0f;
    Measure.m_CenterWeight = 2.0f;
    const float DarkPart = 0.5f - std::sqrt(0.125f);
    const std::optional<float> Weighted = MeasureHalves();
    CHECK(Weighted && std::abs(*Weighted - (3.0f - 2.0f * DarkPart)) < 0.02f);
    printf("luminance: %.4f measured, %.4f by the formula\n", Weighted.value_or(0.0f), 3.0f - 2.0f * DarkPart);

    Measure = tp::gx::LuminanceMeasure();
}

/** @brief Where the surface's colour is taken out of the light, where it is not, and what the sky and the brightest pixels count for. */
static void TestPseudoLight(Device& Owner, CommandList& List, PictureExchange& Exchange, const tp::res::ResourcePack& Shaders,
                            const tp::res::ResourcePack& ResidentShaders)
{
    static constexpr uint32_t kCaseCount = 6;
    static constexpr float kLight = 0.36f;
    static constexpr float kMiddleGrey = 0.18f;
    static constexpr float kSkyDepth = 1.0f;

    struct Surface
    {
        float m_Color;
        float m_Material; // the number that the G-buffer has for the kind of material, as a part of 255
        float m_Metal;
        float m_Depth;
        float m_Wanted;
    };

    // Kinds 0, 8, 9 and 12 keep their light, and so do metals and what is nearly black.
    static constexpr Surface kCases[kCaseCount] = {
        { 0.5f, 1.0f, 0.0f, 0.5f, kLight / 0.5f * kMiddleGrey },
        { 0.5f, 0.0f, 0.0f, 0.5f, kLight },
        { 0.5f, 9.0f, 0.0f, 0.5f, kLight },
        { 0.5f, 1.0f, 1.0f, 0.5f, kLight },
        { 0.02f, 1.0f, 0.0f, 0.5f, kLight },
        { 0.09f, 1.0f, 0.0f, kSkyDepth, kLight / 0.09f * kMiddleGrey },
    };

    const auto MakePicture = [](const std::function<Pixel(const Surface&)>& Make)
    { return TestPicture(2 * kCaseCount, 2, [&Make](uint32_t X, uint32_t) { return Make(kCases[X / 2]); }); };

    const tp::rs::CbDynamicResolution Resolution = tp::rs::CbDynamicResolution::Make(2 * kCaseCount, 2, 1.0f);
    const RefPtr<Buffer> Constants = Owner.CreateBuffer({ BufferFlag_Constant, sizeof(Resolution), 1, &Resolution });
    const tp::gx::PictureTarget Light = Exchange.Upload(MakePicture([](const Surface&) { return Pixel{ kLight, kLight, kLight, 1.0f }; }));
    const tp::gx::PictureTarget Depth = Exchange.Upload(MakePicture([](const Surface& Case) { return Pixel{ Case.m_Depth }; }));
    const tp::gx::PictureTarget Color = Exchange.Upload(MakePicture(
        [](const Surface& Case) { return Pixel{ Case.m_Color, Case.m_Color, Case.m_Color, (Case.m_Material + 0.5f) / 255.0f }; }));
    const tp::gx::PictureTarget Rest =
        Exchange.Upload(MakePicture([](const Surface& Case) { return Pixel{ 0.0f, 0.0f, Case.m_Metal, 0.0f }; }));

    tp::rs::PassPseudoLightAccumBuffer Pass;
    CHECK(Pass.Initialize(Owner, Shaders, ResidentShaders) && Pass.CreateTargets(Owner, 2 * kCaseCount, 2));
    const tp::rs::PassPseudoLightAccumBuffer::Inputs Sources = { Light.m_View, Depth.m_View, Color.m_View, Rest.m_View,
                                                                 Owner.CreateConstantBufferView(*Constants, 0) };

    const auto Run = [&](const tp::gx::LuminanceMeasure& Measure, float Exposure)
    {
        static uint32_t s_Frame = 0;
        Pass.Record(List, Sources, Measure, Exposure, s_Frame++ % 2);
        TextureDesc Desc = Pass.GetResult().m_Texture->GetDesc();
        Desc.m_Flags = 0;
        Desc.m_Usage = TextureUsage::Readback;
        const RefPtr<Texture> Copy = Owner.CreateTexture("readback", Desc);
        List.CopyTexture(*Copy, *Pass.GetResult().m_Texture);
        List.ReadTexture(*Copy);
        Exchange.Run();

        std::array<float, kCaseCount> Result = {};

        for (uint32_t Index = 0; Index < kCaseCount; ++Index)
        {
            uint16_t Half = 0;
            memcpy(&Half, Copy->GetMemory() + size_t{ Index } * 4 * sizeof(Half), sizeof(Half));
            Result[Index] = DirectX::PackedVector::XMConvertHalfToFloat(Half);
        }

        return Result;
    };

    const std::array<float, kCaseCount> Plain = Run({}, 1.0f);

    for (uint32_t Index = 0; Index < kCaseCount; ++Index)
    {
        CHECK(std::abs(Plain[Index] - kCases[Index].m_Wanted) < 0.005f);
    }

    // An exposure value of 5 is a luminance of 4; nothing counts for more than 0.3.
    tp::gx::LuminanceMeasure Measure;
    Measure.m_SkyEv = 5.0f;
    CHECK(std::abs(Run(Measure, 0.25f)[kCaseCount - 1] - 1.0f) < 0.005f);
    Measure.m_PixelLimit = 0.3f;
    const std::array<float, kCaseCount> Capped = Run(Measure, 0.25f);
    CHECK(std::abs(Capped[0] - kCases[0].m_Wanted) < 0.005f && std::abs(Capped[1] - 0.3f) < 0.005f);
    CHECK(std::abs(Capped[kCaseCount - 1] - 0.3f) < 0.005f);
}

/** @brief A floor one metre below the camera and a wall three metres in front of it, as the G-buffer has them. The camera looks along -z. */
struct RoomTest
{
    static constexpr uint32_t kWidth = 256;
    static constexpr uint32_t kHeight = 144;
    static constexpr float kNear = 0.1f;
    static constexpr float kFar = 100.0f;
    static constexpr float kWall = 3.0f;
    static constexpr float kFloor = 1.0f;
    static constexpr float kFieldOfView = 1.0f;

    tp::rs::SystemCbScene m_Scene;

    RoomTest(void)
    {
        const float Aspect = static_cast<float>(kWidth) / static_cast<float>(kHeight);
        const tp::K_MATH::CMatrix Projection = tp::K_MATH::MakeProjection(kFieldOfView, Aspect, kNear, kFar);
        m_Scene.SetCamera({}, Projection, kNear, kFar, true);
    }

    /** @brief How much a ray falls for every metre that it goes forward. */
    static float GetFall(uint32_t Y, uint32_t Height)
    {
        const float Place = (static_cast<float>(Y) + 0.5f) / static_cast<float>(Height); // from the upper edge

        return (2.0f * Place - 1.0f) * std::tan(kFieldOfView / 2.0f);
    }

    static float GetDistance(uint32_t Y, uint32_t Height)
    {
        const float Fall = GetFall(Y, Height);

        return Fall > 0.0f ? std::min(kFloor / Fall, kWall) : kWall;
    }

    static bool IsFloor(uint32_t Y, uint32_t Height) { return GetDistance(Y, Height) < kWall; }

    static TestPicture MakeDepth(void)
    {
        return TestPicture(kWidth / 2, kHeight / 2, [](uint32_t, uint32_t Y) { return Pixel{ GetDistance(Y, kHeight / 2) / kFar }; });
    }

    static TestPicture MakeNormal(void)
    {
        return TestPicture(kWidth, kHeight, [](uint32_t, uint32_t Y)
                           { return IsFloor(Y, kHeight) ? Pixel{ 0.5f, 1.0f, 0.5f, 1.0f } : Pixel{ 0.5f, 0.5f, 1.0f, 1.0f }; });
    }
};

/** @brief The corner between floor and wall is darker than what is far from it, and a wall alone is not dark at all. */
static void TestOcclusion(Device& Owner, CommandList& List, PictureExchange& Exchange, const tp::gx::PfxSystem& Effects,
                          const tp::res::ResourcePack& ResidentShaders)
{
    static constexpr uint32_t kWidth = RoomTest::kWidth / 2;
    static constexpr uint32_t kHeight = RoomTest::kHeight / 2;

    const RoomTest Room;
    tp::rs::PassSsaoCompute Pass;
    CHECK(Pass.Initialize(Owner, ResidentShaders) && Pass.CreateTargets(Owner, RoomTest::kWidth, RoomTest::kHeight));
    tp::gx::SsaoSetting Setting;
    Setting.m_Radius = 1.0f;

    const auto Run = [&](const TestPicture& Depth)
    {
        static uint32_t s_Frame = 0;
        const tp::gx::PictureTarget Uploaded = Exchange.Upload(Depth);
        const tp::rs::PassSsaoCompute::Inputs Sources = { Uploaded.m_View,
                                                          { Room.m_Scene.m_UvToView[0], Room.m_Scene.m_UvToView[1] },
                                                          Room.m_Scene.m_Projection.m_Rows[1][1],
                                                          RoomTest::kNear,
                                                          RoomTest::kFar };
        Pass.Record(List, Sources, Setting, s_Frame++ % 2);

        return Exchange.Fetch(Pass.GetResult(), kWidth, kHeight);
    };

    const TestPicture Wall = Run(TestPicture(kWidth, kHeight, [](uint32_t, uint32_t) { return Pixel{ 0.1f }; }));
    const TestPicture Seen = Run(RoomTest::MakeDepth());
    std::array<float, kHeight> Rows = {}; // the mean of the middle part of each
    float DarkestWall = 1.0f;

    for (uint32_t Y = 0; Y < kHeight; ++Y)
    {
        for (uint32_t X = kWidth / 4; X < 3 * kWidth / 4; ++X)
        {
            Rows[Y] += Seen.At(static_cast<int32_t>(X), static_cast<int32_t>(Y))[0] / static_cast<float>(kWidth / 2);
            const bool IsInside = Y > kHeight / 4 && Y < 3 * kHeight / 4;
            DarkestWall = IsInside ? std::min(DarkestWall, Wall.At(static_cast<int32_t>(X), static_cast<int32_t>(Y))[0]) : DarkestWall;
        }
    }

    // The wall ends where a ray falls by a third.
    const auto CornerRow = static_cast<uint32_t>((RoomTest::kFloor / RoomTest::kWall / std::tan(RoomTest::kFieldOfView / 2.0f) + 1.0f) /
                                                 2.0f * static_cast<float>(kHeight));
    printf("occlusion: a wall alone %.3f, far up the wall %.3f, in the corner %.3f, near the camera %.3f\n", DarkestWall, Rows[4],
           Rows[CornerRow], Rows[kHeight - 6]);
    CHECK(DarkestWall > 0.99f && Rows[4] > 0.99f && Rows[kHeight - 6] > 0.9f);
    CHECK(Rows[CornerRow] < 0.8f && Rows[CornerRow] < Rows[CornerRow - 6] && Rows[CornerRow] < Rows[CornerRow + 6]);

    // Laid over a light of 2, it is that times the mask.
    const tp::rs::CbDynamicResolution Resolution = tp::rs::CbDynamicResolution::Make(kWidth, kHeight, 1.0f);
    const RefPtr<Buffer> Constants = Owner.CreateBuffer({ BufferFlag_Constant, sizeof(Resolution), 1, &Resolution });
    const tp::gx::PictureTarget Light =
        Exchange.Upload(TestPicture(kWidth, kHeight, [](uint32_t, uint32_t) { return Pixel{ 2.0f, 2.0f, 2.0f, 1.0f }; }));
    tp::rs::PassSSAOComposite Composite;
    CHECK(Composite.Initialize(Owner, Effects));
    Composite.Record(List, Pass.GetResult(), Owner.CreateConstantBufferView(*Constants, 0), *Light.m_Lump, kWidth, kHeight);
    const TestPicture Wanted(kWidth, kHeight,
                             [&Seen](uint32_t X, uint32_t Y) -> Pixel
                             {
                                 const float Light = 2.0f * Seen.At(static_cast<int32_t>(X), static_cast<int32_t>(Y))[0];

                                 return { Light, Light, Light, 1.0f };
                             });
    CHECK(ComparePictures(Exchange.Fetch(Light), Wanted) < 0.001f);
}

/** @brief A floor that mirrors the wall: where the rays end is known, and so is the colour that is there. */
static void TestReflections(Device& Owner, CommandList& List, PictureExchange& Exchange, const tp::res::ResourcePack& Shaders,
                            const tp::res::ResourcePack& ResidentShaders)
{
    static constexpr uint32_t kHalfWidth = RoomTest::kWidth / 2;
    static constexpr uint32_t kHalfHeight = RoomTest::kHeight / 2;
    static constexpr float kBaseColor = 0.5f;

    const RoomTest Room;
    const tp::rs::CbDynamicResolution Resolution = tp::rs::CbDynamicResolution::Make(RoomTest::kWidth, RoomTest::kHeight, 1.0f);
    const RefPtr<Buffer> Constants = Owner.CreateBuffer({ BufferFlag_Constant, sizeof(Resolution), 1, &Resolution });
    const RefPtr<ConstantBufferView> ResolutionView = Owner.CreateConstantBufferView(*Constants, 0);
    const tp::gx::PictureTarget Depth = Exchange.Upload(RoomTest::MakeDepth());
    const tp::gx::PictureTarget Normal = Exchange.Upload(RoomTest::MakeNormal());
    const auto MakeFlat = [&Exchange](const Pixel& Color)
    { return Exchange.Upload(TestPicture(RoomTest::kWidth, RoomTest::kHeight, [&Color](uint32_t, uint32_t) { return Color; })); };
    const tp::gx::PictureTarget Base = MakeFlat({ kBaseColor, kBaseColor, kBaseColor, 1.0f });
    const tp::gx::PictureTarget Metal = MakeFlat({ 0.0f, 0.0f, 1.0f, 1.0f }); // smooth metal

    // Every place has a colour of its own.
    const TestPicture Scene(
        RoomTest::kWidth, RoomTest::kHeight, [](uint32_t X, uint32_t Y) -> Pixel
        { return { static_cast<float>(X) / RoomTest::kWidth, static_cast<float>(Y) / RoomTest::kHeight, 0.5f, 1.0f }; });
    const tp::gx::PictureTarget Light = Exchange.Upload(Scene);

    tp::rs::PassSsrCompute Rays;
    tp::rs::PassSsrComposite Composite;
    CHECK(Rays.Initialize(Owner, ResidentShaders) && Rays.CreateTargets(Owner, RoomTest::kWidth, RoomTest::kHeight));
    CHECK(Composite.Initialize(Owner, Shaders, ResidentShaders) && Composite.CreateTargets(Owner, RoomTest::kWidth, RoomTest::kHeight));

    for (int32_t Quality = 0; Quality < 4; ++Quality)
    {
        tp::gx::SsrSetting Setting;
        Setting.m_Quality = Quality;
        Setting.m_RayStridePixel = 4;
        Setting.m_MinThickness = 0.5f;
        Setting.m_MaxThickness = 0.5f;
        Rays.Record(List, { &Room.m_Scene, ResolutionView, Depth.m_View, Normal.m_View }, Setting, static_cast<uint32_t>(Quality) % 2);
        const TestPicture Seen = Exchange.Fetch(Rays.GetResult(), kHalfWidth, kHalfHeight);
        uint32_t WantedCount = 0;
        uint32_t HitCount = 0;
        float Worst = 0.0f;

        for (uint32_t Y = 0; Y < kHalfHeight; ++Y)
        {
            const float Distance = RoomTest::GetDistance(Y, kHalfHeight);

            // The mirrored ray climbs as fast as the other one falls, and is one metre below the camera where it starts.
            const float Climb = (RoomTest::kWall - Distance) * RoomTest::GetFall(Y, kHalfHeight) - RoomTest::kFloor;
            const float Place = 0.5f - 0.5f * Climb / RoomTest::kWall / std::tan(RoomTest::kFieldOfView / 2.0f);

            // Every second ray ends where it starts: its first look goes back by the pixel that its start is off, onto itself. That is
            // retail's shader with retail's depth of half the size (read). The others start half a step further on.
            for (uint32_t X = kHalfWidth / 4; X < 3 * kHalfWidth / 4 && Distance < RoomTest::kWall - 0.2f; ++X)
            {
                if ((X + Y) % 2 == 0)
                {
                    continue;
                }

                const Pixel& Ray = Seen.At(static_cast<int32_t>(X), static_cast<int32_t>(Y));
                ++WantedCount;

                if (Ray[2] > 0.0f)
                {
                    ++HitCount;
                    const float WantedX = (static_cast<float>(X) + 0.5f) / static_cast<float>(kHalfWidth);
                    Worst = std::max({ Worst, std::abs(Ray[1] - Place) * kHalfHeight, std::abs(Ray[0] - WantedX) * kHalfWidth });
                }
            }
        }

        printf("reflections of quality %d: %u of %u rays hit, at most %.2f pixels beside the place\n", Quality, HitCount, WantedCount,
               Worst);
        CHECK(Worst < 4.0f && (Quality == 0 ? HitCount >= WantedCount / 2 : HitCount == WantedCount));
    }

    // There was no last picture to mix it with: what is found is darker than what is there.
    const tp::rs::PassSsrComposite::Inputs Sources = {
        &Room.m_Scene, ResolutionView, Light.m_View,  Rays.GetResult(),
        Base.m_View,   Metal.m_View,   Normal.m_View, { RoomTest::kWidth, RoomTest::kHeight }
    };
    Composite.Record(List, Sources, *Light.m_Lump, tp::gx::SsrSetting(), 0);
    const TestPicture Found = Exchange.Fetch(Composite.GetResult(), kHalfWidth, kHalfHeight);
    const TestPicture Mixed = Exchange.Fetch(Light);
    float Worst = 0.0f;
    float Greatest = 0.0f;

    // What is added: the light that was found, between the pixels, times the mirror's colour by Schlick's formula, times the intensity.
    for (uint32_t Y = RoomTest::kHeight * 7 / 8; Y < RoomTest::kHeight - 2; ++Y)
    {
        const uint32_t X = RoomTest::kWidth / 2;
        const float Fall = RoomTest::GetFall(Y, RoomTest::kHeight);
        const float Side = 1.0f / static_cast<float>(RoomTest::kWidth) / Room.m_Scene.m_Projection.m_Rows[0][0];
        const float Facing = Fall / std::sqrt(1.0f + Fall * Fall + Side * Side);
        const float Mirror = kBaseColor + (1.0f - kBaseColor) * std::pow(1.0f - Facing, 5.0f);
        const float PlaceX = (static_cast<float>(X) + 0.5f) / 2.0f - 0.5f;
        const float PlaceY = (static_cast<float>(Y) + 0.5f) / 2.0f - 0.5f;
        const auto Left = static_cast<int32_t>(PlaceX);
        const auto Top = static_cast<int32_t>(PlaceY);
        const float PartX = PlaceX - static_cast<float>(Left);
        const float PartY = PlaceY - static_cast<float>(Top);

        for (uint32_t Channel = 0; Channel < 3; ++Channel)
        {
            const auto Mix = [&](int32_t Row)
            { return Found.At(Left, Row)[Channel] * (1.0f - PartX) + Found.At(Left + 1, Row)[Channel] * PartX; };
            const float Wanted = (Mix(Top) * (1.0f - PartY) + Mix(Top + 1) * PartY) * Mirror * tp::gx::SsrSetting().m_Intensity;
            const float Added = Mixed.At(static_cast<int32_t>(X), static_cast<int32_t>(Y))[Channel] -
                                Scene.At(static_cast<int32_t>(X), static_cast<int32_t>(Y))[Channel];
            Worst = std::max(Worst, std::abs(Added - Wanted));
            Greatest = std::max(Greatest, Wanted);
        }
    }

    printf("reflected light: up to %.3f added, at most %.4f beside the formula\n", Greatest, Worst);
    CHECK(Greatest > 0.1f && Worst < 0.02f * Greatest);
}

/** @brief How much of the light behind is covered at a distance: the three ways in which a fog gets denser. */
static float GetFogShare(const tp::gx::SceneFog& Fog, float Distance)
{
    const float Way = (Distance - Fog.m_StartDistance) / (Fog.m_EndDistance - Fog.m_StartDistance);
    const float Depth = std::max(Way, 0.0f) * Fog.m_Density;

    if (Fog.m_ClipDistance >= 0.0f && Distance >= Fog.m_ClipDistance)
    {
        return 0.0f;
    }

    return Fog.m_Mode == tp::gx::FogMode::Linear        ? std::clamp(Way, 0.0f, 1.0f)
           : Fog.m_Mode == tp::gx::FogMode::Exponential ? 1.0f - std::exp(-Depth)
                                                        : 1.0f - std::exp(-Depth * Depth);
}

/** @brief What a layer of ground fog lets through on the way to a point, seen from the origin. All powers are those of 2. */
static float GetTransmittance(const tp::gx::SceneHeightFog::Layer& Layer, const tp::K_MATH::CVector& Point)
{
    const float Length = std::sqrt(Point.m_X * Point.m_X + Point.m_Y * Point.m_Y + Point.m_Z * Point.m_Z);
    const float Start = Layer.m_StartDistance / Length;
    const float Falloff = Layer.m_HeightFalloff / 1000.0f;
    const float Density = Layer.m_Density / 1000.0f * std::min(std::exp2(-Falloff * (Start * Point.m_Y - Layer.m_Height)), 1.0f);

    // The mean along the ray, step by step instead of by the integral.
    static constexpr int32_t kStepCount = 1000;
    double Mean = 0.0;

    for (int32_t Step = 0; Step < kStepCount; ++Step)
    {
        const double Part = (Step + 0.5) / kStepCount;
        Mean += std::exp2(-Falloff * Point.m_Y * (1.0f - Start) * Part) / kStepCount;
    }

    const double Depth = Density * Mean * std::numbers::ln2 * Length * (1.0f - Start);

    return std::max(static_cast<float>(std::exp2(-Depth)), 1.0f - Layer.m_MaxOpacity);
}

/** @brief Each fog by itself and both together, over the floor and the wall; and nothing where nothing has been drawn. */
/** @brief A cube map whose six sides have a colour each, in the order +x, -x, +y, -y, +z, -z. */
struct ColoredCube
{
    static constexpr uint32_t kSideCount = 6;
    static constexpr float kColors[kSideCount][4] = { { 0.9f, 0.1f, 0.2f, 1.0f }, { 0.1f, 0.8f, 0.3f, 1.0f }, { 0.2f, 0.3f, 1.0f, 1.0f },
                                                      { 0.7f, 0.7f, 0.1f, 1.0f }, { 0.1f, 0.6f, 0.7f, 1.0f }, { 0.6f, 0.2f, 0.8f, 1.0f } };

    RefPtr<Texture> m_Texture;
    RefPtr<TextureView> m_View;

    ColoredCube(Device& Owner, CommandList& List, PictureExchange& Exchange)
    {
        static constexpr uint32_t kSize = 64;

        TextureDesc Desc;
        Desc.m_Type = TextureType::Cube;
        Desc.m_Width = kSize;
        Desc.m_Height = kSize;
        Desc.m_Format = kRgba32Float;
        m_Texture = Owner.CreateTexture("cube", Desc);
        m_View = Owner.CreateTextureView(*m_Texture);

        Desc.m_Flags = 0;
        Desc.m_Usage = TextureUsage::Upload;
        const RefPtr<Texture> Copy = Owner.CreateTexture("cube upload", Desc);
        uint8_t* Memory = Copy->Map();

        for (uint32_t Side = 0; Side < kSideCount; ++Side)
        {
            const SubresourceLayout& Layout = Copy->GetSubresourceLayout(Side);

            for (uint32_t Texel = 0; Texel < kSize * kSize; ++Texel)
            {
                memcpy(Memory + Layout.m_Offset + Texel / kSize * Layout.m_RowPitch + Texel % kSize * sizeof(Pixel), kColors[Side],
                       sizeof(Pixel));
            }

            List.CopyTextureRegion(*m_Texture, Side, *Copy, Side);
        }

        Copy->Unmap();
        Exchange.Run();
    }

    /** @brief The side that a direction meets; none so close to an edge that the neighbour is mixed in. */
    static std::optional<uint32_t> FindSide(const float (&Direction)[3])
    {
        static constexpr float kEdge = 0.95f;

        const float Lengths[] = { std::abs(Direction[0]), std::abs(Direction[1]), std::abs(Direction[2]) };
        const auto Axis = static_cast<uint32_t>(std::max_element(std::begin(Lengths), std::end(Lengths)) - std::begin(Lengths));
        const float Second = std::max(Lengths[(Axis + 1) % 3], Lengths[(Axis + 2) % 3]);

        return Second < kEdge * Lengths[Axis] ? std::optional(2 * Axis + (Direction[Axis] < 0.0f ? 1 : 0)) : std::nullopt;
    }
};

/** @brief How much of the fog of a cube map covers a point: apply_cubemap_fog_*, from the shaders' code. */
static float GetCubemapFogShare(const tp::gx::SceneCubemapFog& Fog, float Away, float Height)
{
    const float Way = std::max((Away - Fog.m_StartDistance) / (Fog.m_EndDistance - Fog.m_StartDistance), 0.0f);
    const float Dense = Way * Fog.m_Density;
    const float Turned = Fog.m_LightFalloff * (0.5f - 0.5f * Height); // the light comes straight from above, as in the game

    switch (Fog.m_Mode)
    {
    case tp::gx::FogMode::Linear:
        return std::min(Way, 1.0f) * Fog.m_Density * std::exp(-Turned * Turned);
    case tp::gx::FogMode::Exponential:
        return (1.0f - std::exp(-Dense)) * std::exp(-Turned * Turned);
    default:
        return (1.0f - std::exp(-Dense * Dense)) * std::exp(-Turned * Turned);
    }
}

static void TestFogs(Device& Owner, CommandList& List, PictureExchange& Exchange, const tp::res::ResourcePack& ResidentShaders,
                     const tp::res::ResourcePack& EffectShaders)
{
    static constexpr float kSeen = 0.5f; // in the depth buffer; what counts is that it is not the far plane
    static constexpr auto kDepthFormat = static_cast<Format>(49);

    const RoomTest Room;
    const tp::rs::CbDynamicResolution Resolution = tp::rs::CbDynamicResolution::Make(RoomTest::kWidth, RoomTest::kHeight, 1.0f);
    const RefPtr<Buffer> Constants = Owner.CreateBuffer({ BufferFlag_Constant, sizeof(Resolution), 1, &Resolution });
    const TestPicture Scene(RoomTest::kWidth, RoomTest::kHeight, MakeNoise);
    const tp::gx::PictureTarget Distance =
        Exchange.Upload(TestPicture(RoomTest::kWidth, RoomTest::kHeight, [](uint32_t, uint32_t Y)
                                    { return Pixel{ RoomTest::GetDistance(Y, RoomTest::kHeight) / RoomTest::kFar }; }));

    TextureDesc Desc;
    Desc.m_Flags = TextureFlag_DepthStencil;
    Desc.m_Width = RoomTest::kWidth;
    Desc.m_Height = RoomTest::kHeight;
    Desc.m_Format = kDepthFormat;
    const RefPtr<Texture> Depth = Owner.CreateTexture("depth", Desc);
    const RefPtr<DepthStencilView> DepthView = Owner.CreateDepthStencilView(*Depth);

    tp::rs::PassFog Pass;
    tp::rs::FogBuffers Buffers;
    CHECK(Pass.Initialize(Owner, ResidentShaders, EffectShaders) && Pass.CreateTargets(Owner, RoomTest::kWidth, RoomTest::kHeight) &&
          Buffers.Initialize(Owner));

    // The sky has a quarter of the size. Its colours change in straight lines, which no blur bends.
    static constexpr uint32_t kSkyDivisor = 4;
    const auto GetSkyColor = [](float U, float V) -> Pixel { return { 0.2f + 0.6f * U, 0.3f, 0.9f - 0.5f * V, 1.0f }; };
    const tp::gx::PictureTarget Sky =
        Exchange.Upload(TestPicture(RoomTest::kWidth / kSkyDivisor, RoomTest::kHeight / kSkyDivisor,
                                    [&](uint32_t X, uint32_t Y)
                                    {
                                        return GetSkyColor((static_cast<float>(X) + 0.5f) * kSkyDivisor / RoomTest::kWidth,
                                                           (static_cast<float>(Y) + 0.5f) * kSkyDivisor / RoomTest::kHeight);
                                    }));

    const auto Run = [&](const tp::gx::SceneFogs& Fogs, float DepthValue)
    {
        static uint32_t s_Frame = 0;
        const uint32_t FrameSlot = s_Frame++ % 2;
        const tp::gx::PictureTarget Light = Exchange.Upload(Scene);
        const auto Lump = RefPtr<DrawLump>::Adopt(new DrawLump(Light.m_Lump->GetTargets(), DepthView));
        Buffers.Update(Fogs, RoomTest::kFar, FrameSlot);
        const tp::rs::PassFog::Inputs Sources = { &Room.m_Scene,           &Fogs,
                                                  &Buffers.GetConstants(), Owner.CreateConstantBufferView(*Constants, 0),
                                                  Distance.m_View,         Sky.m_View };
        List.ClearDepth(*Lump, DepthValue);
        Pass.Record(List, Sources, *Lump, RoomTest::kWidth, RoomTest::kHeight, FrameSlot);

        return Exchange.Fetch(Light);
    };

    const auto MakeWanted = [&](const tp::gx::SceneFogs& Fogs)
    {
        return TestPicture(RoomTest::kWidth, RoomTest::kHeight,
                           [&](uint32_t X, uint32_t Y) -> Pixel
                           {
                               const float Away = RoomTest::GetDistance(Y, RoomTest::kHeight);
                               const float Side = (2.0f * (static_cast<float>(X) + 0.5f) / static_cast<float>(RoomTest::kWidth) - 1.0f) /
                                                  Room.m_Scene.m_Projection.m_Rows[0][0];
                               const tp::K_MATH::CVector Point = { Side * Away, -RoomTest::GetFall(Y, RoomTest::kHeight) * Away, -Away };
                               const float Share = Fogs.m_Fog.m_bIsVisible ? GetFogShare(Fogs.m_Fog, Away) : 0.0f;
                               const bool HasGroundFog = Fogs.m_HeightFog.m_bIsVisible;
                               const float Covered = HasGroundFog ? 1.0f - GetTransmittance(Fogs.m_HeightFog.m_Layers[0], Point) : 0.0f;
                               Pixel Result = Scene.At(static_cast<int32_t>(X), static_cast<int32_t>(Y));

                               for (uint32_t Channel = 0; Channel < 3; ++Channel)
                               {
                                   // The shader of the ground fog multiplies its colour with what is covered, and so does the mixing.
                                   const float Ground = std::pow(Fogs.m_HeightFog.m_Layers[0].m_Color[Channel], 2.2f) * Covered;
                                   const float Fogged = Result[Channel] * (1.0f - Share) + Fogs.m_Fog.m_Color[Channel] * Share;
                                   Result[Channel] = Fogged * (1.0f - Covered) + Ground * Covered;
                               }

                               return Result;
                           });
    };

    tp::gx::SceneFogs Fogs;
    float Worst = ComparePictures(Run(Fogs, kSeen), Scene);
    CHECK(Worst == 0.0f);

    for (const tp::gx::FogMode Mode : { tp::gx::FogMode::Linear, tp::gx::FogMode::Exponential, tp::gx::FogMode::ExponentialSquared })
    {
        Fogs.m_Fog = { true, Mode, { 0.9f, 0.6f, 0.3f, 1.0f }, 1.0f, 4.0f, 2.8f, 2.5f };
        Fogs.m_HeightFog = {};
        const TestPicture Fogged = Run(Fogs, kSeen);
        Worst = std::max(Worst, ComparePictures(Fogged, MakeWanted(Fogs)));
        CHECK(ComparePictures(Fogged, Scene) > 0.1f);

        // Without a distance of its own it goes on to the camera's far plane.
        Fogs.m_Fog.m_ClipDistance = -1.0f;
        Worst = std::max(Worst, ComparePictures(Run(Fogs, kSeen), MakeWanted(Fogs)));

        Fogs.m_HeightFog.m_bIsVisible = true;
        Fogs.m_HeightFog.m_Layers[0] = { true, { 0.3f, 0.8f, 0.9f, 1.0f }, 400.0f, -0.2f, 900.0f, 0.5f, 100.0f, 0.8f };
        Worst = std::max(Worst, ComparePictures(Run(Fogs, kSeen), MakeWanted(Fogs)));
        CHECK(ComparePictures(Run(Fogs, 1.0f), Scene) == 0.0f);

        Fogs.m_Fog.m_bIsVisible = false;
        const TestPicture Grounded = Run(Fogs, kSeen);
        Worst = std::max(Worst, ComparePictures(Grounded, MakeWanted(Fogs)));
        CHECK(ComparePictures(Grounded, Scene) > 0.1f);
    }

    // The comparison has to notice a layer that is one part in a hundred denser.
    tp::gx::SceneFogs Denser = Fogs;
    Denser.m_HeightFog.m_Layers[0].m_Density *= 1.01f;
    const float Noticed = ComparePictures(Run(Fogs, kSeen), MakeWanted(Denser));

    printf("fogs: at most %.7f beside the formulas, %.7f beside a layer that is a hundredth denser\n", Worst, Noticed);
    CHECK(Worst < 0.0001f && Noticed > 0.0005f);

    // The fog of the sky. Near the borders the picture on the other side comes in, so there only the colour counts that is the same
    // everywhere.
    static constexpr uint32_t kSideBorder = RoomTest::kWidth / 5;
    static constexpr uint32_t kEndBorder = RoomTest::kHeight / 3;
    static constexpr uint32_t kSameChannel = 1;
    float WorstSky = 0.0f;
    float GreatestShare = 0.0f;

    for (const tp::gx::FogMode Mode : { tp::gx::FogMode::Linear, tp::gx::FogMode::Exponential, tp::gx::FogMode::ExponentialSquared })
    {
        for (const float Clip : { 2.8f, 10.0f })
        {
            tp::gx::SceneFogs SkyFogs;
            SkyFogs.m_SkyTextureFog = { true, Mode, 1.0f, 4.0f, Clip, 0.7f };
            const TestPicture Seen = Run(SkyFogs, kSeen);
            CHECK(ComparePictures(Run(SkyFogs, 1.0f), Scene) == 0.0f);

            // The same numbers as those of a plain fog, but the straight one is multiplied with its density here.
            const tp::gx::SceneFog Same = { true, Mode, {}, 1.0f, 4.0f, Clip, 0.7f };
            const float Factor = Mode == tp::gx::FogMode::Linear ? Same.m_Density : 1.0f;

            for (uint32_t Y = 0; Y < RoomTest::kHeight; ++Y)
            {
                const float Share = GetFogShare(Same, RoomTest::GetDistance(Y, RoomTest::kHeight)) * Factor;
                GreatestShare = std::max(GreatestShare, Share);

                for (uint32_t X = 0; X < RoomTest::kWidth; ++X)
                {
                    const bool IsInside =
                        X - kSideBorder < RoomTest::kWidth - 2 * kSideBorder && Y - kEndBorder < RoomTest::kHeight - 2 * kEndBorder;
                    const Pixel Color =
                        GetSkyColor((static_cast<float>(X) + 0.5f) / RoomTest::kWidth, (static_cast<float>(Y) + 0.5f) / RoomTest::kHeight);
                    const Pixel& Below = Scene.At(static_cast<int32_t>(X), static_cast<int32_t>(Y));
                    const Pixel& Got = Seen.At(static_cast<int32_t>(X), static_cast<int32_t>(Y));

                    for (uint32_t Channel = 0; Channel < 3; ++Channel)
                    {
                        const float Difference = std::abs(Got[Channel] - std::lerp(Below[Channel], Color[Channel], Share));
                        WorstSky = std::max(WorstSky, IsInside || Channel == kSameChannel ? Difference : 0.0f);
                    }
                }
            }
        }
    }

    printf("the fog of the sky: up to %.2f of it, at most %.5f beside the formula\n", GreatestShare, WorstSky);
    CHECK(WorstSky < 0.002f && GreatestShare > 0.3f);

    // The fog of a cube map, which is turned; so everybody looks at more than one of its sides.
    const ColoredCube Cube(Owner, List, Exchange);
    const tp::K_MATH::CQuaternion Turn = tp::K_MATH::MakeRotationYxz({ 0.6f, 0.9f, 0.2f });
    const tp::K_MATH::CVector Axes[] = { tp::K_MATH::Rotate(Turn, { 1.0f, 0.0f, 0.0f }), tp::K_MATH::Rotate(Turn, { 0.0f, 1.0f, 0.0f }),
                                         tp::K_MATH::Rotate(Turn, { 0.0f, 0.0f, 1.0f }) };
    float WorstCube = 0.0f;
    std::array<uint32_t, ColoredCube::kSideCount> SideCounts = {};

    for (const tp::gx::FogMode Mode : { tp::gx::FogMode::Linear, tp::gx::FogMode::Exponential, tp::gx::FogMode::ExponentialSquared })
    {
        tp::gx::SceneFogs CubeFogs;
        CubeFogs.m_CubemapFog = { true, Mode, 1.0f, 3.5f, 0.8f, 0.7f, {}, Turn, Cube.m_View };
        const TestPicture Seen = Run(CubeFogs, kSeen);

        for (uint32_t Y = 0; Y < RoomTest::kHeight; ++Y)
        {
            for (uint32_t X = 0; X < RoomTest::kWidth; ++X)
            {
                const float Side = (2.0f * (static_cast<float>(X) + 0.5f) / static_cast<float>(RoomTest::kWidth) - 1.0f) /
                                   Room.m_Scene.m_Projection.m_Rows[0][0];
                const float Fall = RoomTest::GetFall(Y, RoomTest::kHeight);
                const float Length = std::sqrt(Side * Side + Fall * Fall + 1.0f);
                const tp::K_MATH::CVector Way = { Side / Length, -Fall / Length, -1.0f / Length };
                const auto GetPart = [&Way](const tp::K_MATH::CVector& Axis)
                { return Way.m_X * Axis.m_X + Way.m_Y * Axis.m_Y + Way.m_Z * Axis.m_Z; };
                const float InCube[] = { GetPart(Axes[0]), GetPart(Axes[1]), GetPart(Axes[2]) };
                const std::optional<uint32_t> Met = ColoredCube::FindSide(InCube);

                if (!Met)
                {
                    continue;
                }

                ++SideCounts[*Met];
                const float Share = GetCubemapFogShare(CubeFogs.m_CubemapFog, RoomTest::GetDistance(Y, RoomTest::kHeight), Way.m_Y);
                const Pixel& Below = Scene.At(static_cast<int32_t>(X), static_cast<int32_t>(Y));

                for (uint32_t Channel = 0; Channel < 3; ++Channel)
                {
                    const float Wanted = std::lerp(Below[Channel], ColoredCube::kColors[*Met][Channel], Share);
                    WorstCube = std::max(WorstCube, std::abs(Seen.At(static_cast<int32_t>(X), static_cast<int32_t>(Y))[Channel] - Wanted));
                }
            }
        }
    }

    const auto SeenSides = std::count_if(SideCounts.begin(), SideCounts.end(), [](uint32_t Pixels) { return Pixels > 1000; });
    printf("the fog of a cube map: %d of its sides, at most %.5f beside the formula\n", static_cast<int>(SeenSides), WorstCube);
    CHECK(WorstCube < 0.0005f && SeenSides > 1);

    // What materials get: all of it at once, and the second branch without any.
    Fogs.m_Fog.m_bIsVisible = true;
    Fogs.m_SkyTextureFog.m_bIsVisible = true;
    const tp::rs::SystemCbFogsBranch Branch = tp::rs::FogBuffers::MakeBranch(Fogs);
    CHECK(Branch.m_FogEnabled == 1 && Branch.m_FogMode == 2 && Branch.m_HeightFogEnabled == 1 && Branch.m_SkyTextureDownScale == 4.0f);
    CHECK(Branch.m_SkyTextureFogEnabled == 1 && Branch.m_CubemapFogEnabled == 0);
    const tp::rs::FogConstants& All = Buffers.GetConstants();
    CHECK(All.m_Branch && All.m_NoFogsBranch && All.m_Fog && All.m_HeightFog && All.m_SkyTextureFog && All.m_CubemapFog && All.m_Cubemap);
}

/** @brief A shadow map of one cascade, in whose shadow lies all that is to the left of the camera. */
struct HalfShadow
{
    tp::rs::SunShadowViews m_Views;
    RefPtr<DrawLump> m_Lump; // has to be there when the list is executed

    HalfShadow(Device& Owner, CommandList& List)
    {
        static constexpr float kBorder = 0.5f;  // what the map holds everywhere; what is nearer to the sun has more
        static constexpr float kSlope = 0.001f; // of the depth, for each metre to the right
        static constexpr float kFarAway = 1000.0f;

        TextureDesc Desc;
        Desc.m_Flags = TextureFlag_ShaderResource | TextureFlag_DepthStencil;
        Desc.m_Width = 16;
        Desc.m_Height = 16;
        Desc.m_Format = static_cast<Format>(49);
        const RefPtr<Texture> Map = Owner.CreateTexture("map", Desc);
        m_Lump = RefPtr<DrawLump>::Adopt(new DrawLump({}, Owner.CreateDepthStencilView(*Map)));
        List.ClearDepth(*m_Lump, kBorder);

        tp::rs::CbShadow Constants;
        Constants.m_SplitCount = 1;
        std::fill(std::begin(Constants.m_SplitPosition), std::end(Constants.m_SplitPosition), kFarAway);
        Constants.m_ShadowLimit[1] = kFarAway;
        Constants.m_WorldToTexture[0] = {
            { { 0.0f, 0.0f, 0.0f, 0.5f }, { 0.0f, 0.0f, 0.0f, 0.5f }, { kSlope, 0.0f, 0.0f, kBorder }, { 0.0f, 0.0f, 0.0f, 1.0f } }
        };
        const RefPtr<Buffer> Numbers = Owner.CreateBuffer({ BufferFlag_Constant, sizeof(Constants), 1, &Constants });
        m_Views.m_Constants = Owner.CreateConstantBufferView(*Numbers, 0);
        m_Views.m_Maps.fill(Owner.CreateTextureView(*Map));
        m_Views.m_CascadeCount = 1;
    }
};

/** @brief The light that the air scatters on the way through a pixel, as the shader adds it up: 64 steps, closer to each other in front. */
static float GetScattered(const tp::gx::VolumeFogSetting& Setting, float CosineToSun, float Distance)
{
    static constexpr int32_t kStepCount = 64;

    const float Square = Setting.m_Anisotropy * Setting.m_Anisotropy;
    const float Phase = (1.0f - Square) / std::pow(1.0f + Square - 2.0f * Setting.m_Anisotropy * std::max(CosineToSun, 0.0f), 1.5f) *
                        std::numbers::pi_v<float> / 4.0f;
    float Last = 0.0f;

    for (int32_t Step = 0; Step < kStepCount; ++Step)
    {
        const float Part = static_cast<float>(Step) / static_cast<float>(kStepCount - 1);
        const float Way = Part * Part * Setting.m_Range;

        if (Way > Distance)
        {
            break;
        }

        Last = Way;
    }

    return Phase * Last * Setting.m_Scattering / static_cast<float>(kStepCount);
}

/** @brief Adds a part of one pixel to another. */
static void AddPart(Pixel& Target, const Pixel& Source, float Weight)
{
    std::transform(Target.begin(), Target.end(), Source.begin(), Target.begin(),
                   [Weight](float Old, float Value) { return Old + Value * Weight; });
}

/** @brief The blur over 17 pixels, along one side. The shader begins with the middle one and then adds it again: it counts twice. */
static TestPicture BlurAlong(const TestPicture& Source, int32_t StepX, int32_t StepY)
{
    static constexpr int32_t kReach = 8;
    static constexpr float kDeviation = 4.5f;

    const auto GetWeight = [](int32_t Step)
    { return Step == 0 ? 2.0f : std::exp(-static_cast<float>(Step * Step) / (2.0f * kDeviation * kDeviation)); };
    float Weights = 0.0f;

    for (int32_t Step = -kReach; Step <= kReach; ++Step)
    {
        Weights += GetWeight(Step);
    }

    return TestPicture(Source.m_Width, Source.m_Height,
                       [&](uint32_t X, uint32_t Y)
                       {
                           Pixel Sum = {};

                           for (int32_t Step = -kReach; Step <= kReach; ++Step)
                           {
                               AddPart(Sum, Source.At(static_cast<int32_t>(X) + Step * StepX, static_cast<int32_t>(Y) + Step * StepY),
                                       GetWeight(Step) / Weights);
                           }

                           return Sum;
                       });
}

/** @brief A place in a picture from 0 to 1, mixed from the four pixels round it. */
static Pixel SampleLinear(const TestPicture& Source, float U, float V)
{
    const float X = U * static_cast<float>(Source.m_Width) - 0.5f;
    const float Y = V * static_cast<float>(Source.m_Height) - 0.5f;
    const float ShareX = X - std::floor(X);
    const float ShareY = Y - std::floor(Y);
    Pixel Result = {};

    for (int32_t Corner = 0; Corner < 4; ++Corner)
    {
        const int32_t Right = Corner & 1;
        const int32_t Down = Corner >> 1;
        const float Weight = (Right != 0 ? ShareX : 1.0f - ShareX) * (Down != 0 ? ShareY : 1.0f - ShareY);
        AddPart(Result, Source.At(static_cast<int32_t>(std::floor(X)) + Right, static_cast<int32_t>(std::floor(Y)) + Down), Weight);
    }

    return Result;
}

/** @brief What PassVolumeFog has to add to the room, worked out on the CPU: rays at a quarter of the size, two blurs, and back again. */
static TestPicture MakeVolumeFog(const RoomTest& Room, const TestPicture& Depth, const tp::gx::VolumeFogSetting& Setting,
                                 const tp::K_MATH::CVector& SunDirection, bool HasShadow)
{
    static constexpr uint32_t kDownscale = 4;
    static constexpr uint32_t kSmallWidth = RoomTest::kWidth / kDownscale;
    static constexpr uint32_t kSmallHeight = RoomTest::kHeight / kDownscale;

    const TestPicture Rays(kSmallWidth, kSmallHeight,
                           [&](uint32_t X, uint32_t Y) -> Pixel
                           {
                               const float U = (static_cast<float>(X) + 0.5f) / kSmallWidth;
                               const float V = (static_cast<float>(Y) + 0.5f) / kSmallHeight;
                               const float Side = (2.0f * U - 1.0f) / Room.m_Scene.m_Projection.m_Rows[0][0];
                               const float Up = -RoomTest::GetFall(Y, kSmallHeight);
                               const float Cosine = (Up * -SunDirection.m_Y + SunDirection.m_Z) / std::sqrt(Side * Side + Up * Up + 1.0f);
                               const float Distance = SampleLinear(Depth, U, V)[0] * RoomTest::kFar;
                               const float Light = HasShadow && Side < 0.0f ? 0.0f : GetScattered(Setting, Cosine, Distance);

                               return { Setting.m_Color[0] * Light, Setting.m_Color[1] * Light, Setting.m_Color[2] * Light };
                           });
    const TestPicture Blurred = BlurAlong(BlurAlong(Rays, 1, 0), 0, 1);

    return TestPicture(RoomTest::kWidth, RoomTest::kHeight,
                       [&](uint32_t X, uint32_t Y)
                       {
                           const float U = (static_cast<float>(X) + 0.5f) / RoomTest::kWidth;
                           const float V = (static_cast<float>(Y) + 0.5f) / RoomTest::kHeight;
                           Pixel Sum = {};

                           for (int32_t Corner = 0; Corner < 4; ++Corner)
                           {
                               AddPart(Sum,
                                       SampleLinear(Blurred, U + (static_cast<float>(Corner & 1) - 0.5f) / kSmallWidth,
                                                    V + (static_cast<float>(Corner >> 1) - 0.5f) / kSmallHeight),
                                       0.25f);
                           }

                           return Sum;
                       });
}

/** @brief Everything in the sun, then the left half in the shadow; and that it is added to what is there. */
static void TestVolumeFog(Device& Owner, CommandList& List, PictureExchange& Exchange, const tp::res::ResourcePack& Shaders,
                          const tp::res::ResourcePack& EffectShaders)
{
    const RoomTest Room;
    const tp::rs::CbDynamicResolution Resolution = tp::rs::CbDynamicResolution::Make(RoomTest::kWidth, RoomTest::kHeight, 1.0f);
    const RefPtr<Buffer> ResolutionBuffer = Owner.CreateBuffer({ BufferFlag_Constant, sizeof(Resolution), 1, &Resolution });
    const RefPtr<Buffer> SceneBuffer = Owner.CreateBuffer({ BufferFlag_Constant, sizeof(Room.m_Scene), 1, &Room.m_Scene });
    const TestPicture Depth(RoomTest::kWidth, RoomTest::kHeight,
                            [](uint32_t, uint32_t Y) { return Pixel{ RoomTest::GetDistance(Y, RoomTest::kHeight) / RoomTest::kFar }; });
    const tp::gx::PictureTarget Distance = Exchange.Upload(Depth);
    const HalfShadow Half(Owner, List);
    const TestPicture Dark(RoomTest::kWidth, RoomTest::kHeight, [](uint32_t, uint32_t) { return Pixel(); });
    const TestPicture Noise(RoomTest::kWidth, RoomTest::kHeight, MakeNoise);

    tp::rs::PassVolumeFog Pass;
    CHECK(Pass.Initialize(Owner, Shaders, EffectShaders) && Pass.CreateTargets(Owner, RoomTest::kWidth, RoomTest::kHeight));

    tp::gx::VolumeFogSetting Setting = { { 0.9f, 0.6f, 0.3f, 1.0f }, 6.0f, 0.4f, 5.0f, 1.0f, 1 };
    const tp::K_MATH::CVector SunDirection = { 0.0f, -0.6f, 0.8f }; // from the front and above
    uint32_t Frame = 0;

    const auto Run = [&](const TestPicture& Scene, bool HasShadow)
    {
        const tp::gx::PictureTarget Light = Exchange.Upload(Scene);
        const tp::rs::PassVolumeFog::Inputs Sources = { &Room.m_Scene,
                                                        Owner.CreateConstantBufferView(*SceneBuffer, 0),
                                                        Owner.CreateConstantBufferView(*ResolutionBuffer, 0),
                                                        Distance.m_View,
                                                        HasShadow ? Half.m_Views : tp::rs::SunShadowViews(),
                                                        SunDirection,
                                                        { RoomTest::kWidth, RoomTest::kHeight } };
        Pass.Record(List, Sources, Setting, *Light.m_Lump, Frame++ % 2);

        return Exchange.Fetch(Light);
    };

    // Three pictures one after the other, whose colours lose what does not fit into 6 bits; blue has 5, but there is little of it here.
    static constexpr float kTolerance = 3.0f / 64.0f;

    tp::gx::VolumeFogSetting Thicker = Setting;
    Thicker.m_Scattering *= 1.1f;
    const TestPicture Sunny = Run(Dark, false);
    const TestPicture Halved = Run(Dark, true);
    const float Plain = ComparePictures(Sunny, MakeVolumeFog(Room, Depth, Setting, SunDirection, false));
    const float Shadowed = ComparePictures(Halved, MakeVolumeFog(Room, Depth, Setting, SunDirection, true));
    const float Noticed = ComparePictures(Sunny, MakeVolumeFog(Room, Depth, Thicker, SunDirection, false));
    printf("volume fog: at most %.4f beside the formula in the sun, %.4f half in the shadow, %.4f beside a tenth more\n", Plain, Shadowed,
           Noticed);
    CHECK(Plain < kTolerance && Shadowed < kTolerance && Noticed > kTolerance);
    CHECK(Halved.At(0, 0)[0] == 0.0f && Sunny.At(0, 0)[0] > 0.0f && ComparePictures(Halved, Sunny) > 0.5f);

    // It is added to what is there, and nothing happens without its switch.
    const TestPicture Wanted(RoomTest::kWidth, RoomTest::kHeight,
                             [&](uint32_t X, uint32_t Y)
                             {
                                 Pixel Sum = Noise.At(static_cast<int32_t>(X), static_cast<int32_t>(Y));
                                 AddPart(Sum, Sunny.At(static_cast<int32_t>(X), static_cast<int32_t>(Y)), 1.0f);

                                 return Sum;
                             });
    static constexpr float kLastBit = 0.002f; // the first run differs in it here and there; the later ones are equal to each other
    CHECK(ComparePictures(Run(Noise, false), Wanted) < kLastBit);
    Setting.m_bEnabled = 0;
    CHECK(ComparePictures(Run(Noise, false), Noise) == 0.0f);
}

/** @brief How far a value is from the middle of a ring, as 1 in the middle and 0 at its sides. */
static float GetRing(float Value, float Middle, float HalfWidth)
{
    return std::clamp(1.0f - std::abs(Value - Middle) / HalfWidth, 0.0f, 1.0f);
}

/** @brief The colour and the cover of a point in a bomb's reach, by what the shaders do; ToAxis and ToMiddle are its distances. */
static Pixel PaintBomb(const tp::rs::SceneBomb& Bomb, float ToAxis, float ToMiddle, bool IsSphere)
{
    const tp::rs::BombMaterial& Material = Bomb.m_Material;
    const float HalfLine = Material.m_LineWidth / 2.0f;
    const float LineRadius = Bomb.m_Radius - HalfLine;
    const float LineHeight = Bomb.m_Height - HalfLine;

    if (ToAxis > Bomb.m_Radius || (!IsSphere && ToMiddle > Bomb.m_Height))
    {
        return {};
    }

    const float Side = GetRing(ToAxis, LineRadius, HalfLine) * Material.m_LineColor[3];
    const float End = IsSphere ? 0.0f : GetRing(ToMiddle, LineHeight, HalfLine) * Material.m_LineColor[3];
    const bool IsAtSide = ToAxis >= LineRadius;
    const bool IsAtEnd = !IsSphere && ToMiddle >= LineHeight;
    const float Gradient = std::pow(std::clamp(ToAxis / LineRadius, 0.0f, 1.0f), Material.m_GradientFalloff) * Material.m_GradientColor[3];
    const float Inner =
        std::pow(GetRing(ToAxis, Bomb.m_Radius * Material.m_InnerCenter, Bomb.m_Radius * Material.m_InnerWidth), Material.m_InnerFalloff);
    Pixel Result = {};

    for (uint32_t Channel = 0; Channel < 3; ++Channel)
    {
        const float Line = std::pow(Material.m_LineColor[Channel], 2.2f);
        const float Under =
            std::lerp(std::pow(Material.m_GradientColor[Channel], 2.2f) * Gradient, std::pow(Material.m_InnerColor[Channel], 2.2f), Inner);
        Result[Channel] = IsAtSide || IsAtEnd ? Line : std::lerp(Under, Line, Side);
    }

    Result[3] = IsAtEnd ? End * (IsAtSide ? Side : 1.0f) : IsAtSide ? Side : std::max({ Side, Gradient, Inner * Material.m_InnerColor[3] });

    return Result;
}

/** @brief A ball and a cylinder where the wall meets the floor, against the formulas; and nothing where the scene is behind them. */
static void TestBombs(Device& Owner, CommandList& List, PictureExchange& Exchange, const tp::res::ResourcePack& Shaders)
{
    const RoomTest Room;
    const tp::rs::CbDynamicResolution Resolution = tp::rs::CbDynamicResolution::Make(RoomTest::kWidth, RoomTest::kHeight, 1.0f);
    const RefPtr<Buffer> ResolutionBuffer = Owner.CreateBuffer({ BufferFlag_Constant, sizeof(Resolution), 1, &Resolution });
    const RefPtr<Buffer> SceneBuffer = Owner.CreateBuffer({ BufferFlag_Constant, sizeof(Room.m_Scene), 1, &Room.m_Scene });
    const TestPicture Noise(RoomTest::kWidth, RoomTest::kHeight, MakeNoise);
    const tp::gx::PictureTarget Distance =
        Exchange.Upload(TestPicture(RoomTest::kWidth, RoomTest::kHeight, [](uint32_t, uint32_t Y)
                                    { return Pixel{ RoomTest::GetDistance(Y, RoomTest::kHeight) / RoomTest::kFar }; }));

    TextureDesc Desc;
    Desc.m_Flags = TextureFlag_DepthStencil;
    Desc.m_Width = RoomTest::kWidth;
    Desc.m_Height = RoomTest::kHeight;
    Desc.m_Format = static_cast<Format>(49);
    const RefPtr<Texture> Depth = Owner.CreateTexture("depth", Desc);
    const RefPtr<DepthStencilView> DepthView = Owner.CreateDepthStencilView(*Depth);

    tp::rs::PassBombCylinder Pass;
    CHECK(Pass.Initialize(Owner, Shaders));

    tp::rs::SceneBomb Bomb = { { 0.3f, -0.8f, -2.6f }, 0.9f, 0.5f, {} };
    Bomb.m_Material.m_LineWidth = 0.2f;

    const auto Run = [&](bool IsSphere, float DepthValue)
    {
        const tp::gx::PictureTarget Light = Exchange.Upload(Noise);
        const auto Lump = RefPtr<DrawLump>::Adopt(new DrawLump(Light.m_Lump->GetTargets(), DepthView));
        const std::span<const tp::rs::SceneBomb> One(&Bomb, 1);
        const tp::rs::PassBombCylinder::Inputs Sources = { Owner.CreateConstantBufferView(*SceneBuffer, 0),
                                                           Owner.CreateConstantBufferView(*ResolutionBuffer, 0),
                                                           Distance.m_View,
                                                           IsSphere ? std::span<const tp::rs::SceneBomb>() : One,
                                                           IsSphere ? One : std::span<const tp::rs::SceneBomb>(),
                                                           { RoomTest::kWidth, RoomTest::kHeight } };
        List.ClearDepth(*Lump, DepthValue);
        Pass.Record(List, Owner, Sources, *Lump, 0);

        return Exchange.Fetch(Light);
    };

    for (const bool IsSphere : { false, true })
    {
        uint32_t PaintedCount = 0;
        const TestPicture Wanted(RoomTest::kWidth, RoomTest::kHeight,
                                 [&](uint32_t X, uint32_t Y)
                                 {
                                     const float Away = RoomTest::GetDistance(Y, RoomTest::kHeight);
                                     const float Side =
                                         (2.0f * (static_cast<float>(X) + 0.5f) / static_cast<float>(RoomTest::kWidth) - 1.0f) /
                                         Room.m_Scene.m_Projection.m_Rows[0][0] * Away;
                                     const float DeltaX = Side - Bomb.m_Center.m_X;
                                     const float DeltaY = -RoomTest::GetFall(Y, RoomTest::kHeight) * Away - Bomb.m_Center.m_Y;
                                     const float DeltaZ = -Away - Bomb.m_Center.m_Z;
                                     const float ToAxis =
                                         std::sqrt(DeltaX * DeltaX + DeltaZ * DeltaZ + (IsSphere ? DeltaY * DeltaY : 0.0f));
                                     const Pixel Paint = PaintBomb(Bomb, ToAxis, std::abs(DeltaY), IsSphere);
                                     Pixel Result = Noise.At(static_cast<int32_t>(X), static_cast<int32_t>(Y));
                                     PaintedCount += Paint[3] > 0.0f ? 1 : 0;

                                     for (uint32_t Channel = 0; Channel < 3; ++Channel)
                                     {
                                         Result[Channel] = std::lerp(Result[Channel], Paint[Channel], Paint[3]);
                                     }

                                     return Result;
                                 });

        const TestPicture Seen = Run(IsSphere, 0.0f); // everything is in front of the far side
        const float Worst = ComparePictures(Seen, Wanted);
        printf("%s: %u pixels painted, at most %.5f beside the formula\n", IsSphere ? "a bomb's ball" : "a bomb's cylinder", PaintedCount,
               Worst);
        CHECK(Worst < 0.001f && PaintedCount > 1000 && ComparePictures(Seen, Noise) > 0.1f);
        CHECK(ComparePictures(Run(IsSphere, 1.0f), Noise) == 0.0f);
    }
}

/** @brief A fur in the middle of the picture. Retail's two shaders do not fit together, so the light stays as it is. */
static void TestFurBlur(Device& Owner, CommandList& List, PictureExchange& Exchange, const tp::res::ResourcePack& Shaders,
                        const tp::res::ResourcePack& EffectShaders, const tp::res::ResourcePack& ResidentShaders)
{
    static constexpr float kByte = 255.0f;
    static constexpr uint32_t kSolid = 1;

    const RoomTest Room;
    const tp::rs::CbDynamicResolution Resolution = tp::rs::CbDynamicResolution::Make(RoomTest::kWidth, RoomTest::kHeight, 1.0f);
    const RefPtr<Buffer> ResolutionBuffer = Owner.CreateBuffer({ BufferFlag_Constant, sizeof(Resolution), 1, &Resolution });
    const TestPicture Noise(RoomTest::kWidth, RoomTest::kHeight, MakeNoise);
    const auto IsFur = [](uint32_t X) { return X > RoomTest::kWidth / 4 && X < RoomTest::kWidth / 2; };

    tp::rs::PassFurBlur Pass;
    CHECK(Pass.Initialize(Owner, Shaders, EffectShaders, ResidentShaders) &&
          Pass.CreateTargets(Owner, RoomTest::kWidth, RoomTest::kHeight));

    for (const float Alpha : { 0.0f, 1.0f / 3.0f, 1.0f })
    {
        const tp::gx::PictureTarget Kind = Exchange.Upload(TestPicture(
            RoomTest::kWidth, RoomTest::kHeight, [&](uint32_t X, uint32_t) -> Pixel
            { return { 0.0f, 0.0f, 0.0f, static_cast<float>(IsFur(X) ? tp::rs::PassFurBlur::kFurMaterial : kSolid) / kByte }; }));
        const tp::gx::PictureTarget Hairs = Exchange.Upload(
            TestPicture(RoomTest::kWidth, RoomTest::kHeight, [&](uint32_t, uint32_t) -> Pixel { return { 1.0f, 0.25f, 0.75f, Alpha }; }));
        const tp::gx::PictureTarget Light = Exchange.Upload(Noise);
        const tp::rs::PassFurBlur::Inputs Sources = { &Room.m_Scene, Owner.CreateConstantBufferView(*ResolutionBuffer, 0),
                                                      Light.m_View,  Kind.m_View,
                                                      Hairs.m_View,  { RoomTest::kWidth, RoomTest::kHeight } };
        Pass.Record(List, Sources, *Light.m_Lump, 0);
        CHECK(ComparePictures(Exchange.Fetch(Light), Noise) < kHalfFloatStep);
    }

    // The room is seen with 1 radian from the lower to the upper edge.
    const tp::rs::CbFurBlur Constants = tp::rs::PassFurBlur::MakeConstants(Room.m_Scene);
    CHECK(std::abs(Constants.m_FovScale - std::numbers::pi_v<float> / 4.0f) < 1e-5f && Constants.m_MaxFurLength == 5.0f);
}

// ---- What changes the colours, and the depth of field -----------------------------------------------------------------

/** @brief The numbers that are wanted come from the game's own code, 0x1407CD690, run on the same points. */
static void TestKeyCurve(void)
{
    static constexpr uint32_t kMostKeys = 5;
    static constexpr float kStep = std::numeric_limits<float>::max(); // a direction that stands for a step at the point itself
    static constexpr float kTolerance = 1e-6f;

    /** @brief As in a file: the points right behind the curve. */
    struct FileCurve
    {
        uint8_t m_Kinds[4] = { 0, 0, 1, 0 };
        int32_t m_KeyCount = 0;
        int32_t m_Offset = sizeof(int32_t);
        float m_Keys[kMostKeys][6] = {};
    };
    static_assert(offsetof(FileCurve, m_Keys) == sizeof(tp::K_MATH::KeyCurve));

    const auto Evaluate = [](const FileCurve& Curve, float Time)
    { return reinterpret_cast<const tp::K_MATH::KeyCurve*>(&Curve)->Evaluate(Time); };

    const FileCurve Steps = { .m_KeyCount = 5,
                              .m_Keys = { { 0.1f, 0.2f, 0.0f, 0.0f, 0.5f, 0.25f },
                                          { 0.4f, 0.6f, 0.5f, -0.25f, 0.0f, 0.0f },
                                          { 0.6f, 0.3f, 0.0f, 0.0f, kStep, kStep },
                                          { 0.8f, 0.9f, 0.3f, 0.6f, 0.0f, 0.4f },
                                          { 1.0f, 0.5f, 1.0f, 2.0f, 0.0f, 0.0f } } };
    static constexpr float kStepValues[][2] = { { 0.0f, 0.2f },  { 0.1f, 0.2f }, { 0.25f, 0.4375f }, { 0.4f, 0.6f },
                                                { 0.5f, 0.6f },  { 0.6f, 0.3f }, { 0.7f, 0.9f },     { 0.8f, 0.9f },
                                                { 0.9f, 0.65f }, { 1.0f, 0.5f }, { 1.5f, 0.5f } };

    for (const auto& [Time, Wanted] : kStepValues)
    {
        CHECK(std::abs(Evaluate(Steps, Time) - Wanted) < kTolerance);
    }

    const FileCurve Bent = { .m_KeyCount = 2,
                             .m_Keys = { { 0.0f, 0.1f, 0.0f, 0.0f, 0.7f, 0.2f }, { 0.8f, 0.7f, 0.3f, 0.9f, 0.0f, 0.0f } } };
    CHECK(std::abs(Evaluate(Bent, 0.3f) - 0.11238842f) < kTolerance);
    CHECK(std::abs(Evaluate(Bent, 0.77f) - 0.61446494f) < kTolerance);
    CHECK(Evaluate(FileCurve(), 0.5f) == 0.0f);

    // Beyond its ends, by what each kind means, for a line from 1 to 3 that takes two seconds.
    using Outside = tp::K_MATH::KeyCurve::Outside;
    static constexpr float kNear = 1e-5f;

    const auto MakeLine = [](Outside Kind) -> FileCurve
    {
        const auto Number = static_cast<uint8_t>(Kind);

        return { .m_Kinds = { Number, Number, 1, 0 },
                 .m_KeyCount = 2,
                 .m_Keys = { { 1.0f, 1.0f, 1.0f, 0.5f, 1.0f, 1.0f }, { 3.0f, 3.0f, 1.0f, 1.0f, 1.0f, 2.0f } } };
    };

    const FileCurve Again = MakeLine(Outside::Repeats);
    CHECK(std::abs(Evaluate(Again, 5.5f) - 1.5f) < kNear && std::abs(Evaluate(Again, -1.5f) - 2.5f) < kNear);

    const FileCurve OnTop = MakeLine(Outside::RepeatsOnTop);
    CHECK(std::abs(Evaluate(OnTop, 5.5f) - 5.5f) < kNear && std::abs(Evaluate(OnTop, -1.5f) + 1.5f) < kNear);

    const FileCurve Swing = MakeLine(Outside::Swings);
    CHECK(std::abs(Evaluate(Swing, 3.5f) - 2.5f) < kNear && std::abs(Evaluate(Swing, 5.5f) - 1.5f) < kNear);
    CHECK(std::abs(Evaluate(Swing, 0.5f) - 1.5f) < kNear && std::abs(Evaluate(Swing, -1.5f) - 2.5f) < kNear);

    const FileCurve On = MakeLine(Outside::GoesOn);
    CHECK(std::abs(Evaluate(On, 4.0f) - 5.0f) < kNear && std::abs(Evaluate(On, 0.0f) - 0.5f) < kNear);
}

/** @brief The same way: what 0x1408FBEE0 makes of numbers that are all different, with both of retail's mistakes in it. */
static void TestColorMatrix(void)
{
    static constexpr float kTolerance = 1e-5f;

    /** @brief Some settings and the three rows that the game makes of them. */
    struct Known
    {
        tp::gx::ColorFilterSetting m_Setting;
        float m_Rows[3][4];
    };

    static const Known kKnown[] = {
        { {}, { { 1.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f, 0.0f } } },
        { { 0.2f, 30.0f, 0.6f, 1.5f, 0.25f, 0.4f, 4500.0f, 7000.0f, { 0.01f, -0.02f, 0.03f }, { 1.1f, 0.9f, 0.8f }, 0.01f, -0.015f, 1, 0 },
          { { 0.6731081f, 0.6910339f, 0.3555408f, -0.08928382f },
            { 0.2976742f, 1.208563f, 0.04370716f, -0.1102079f },
            { 0.02227726f, 0.3117643f, 0.2653878f, -0.02246587f } } },
        { { -0.3f, -75.0f, 1.4f, 0.7f, 0.0f, 0.1f, 3500.0f, 9000.0f, { 0.0f, 0.0f, 0.05f }, { 1.0f, 1.0f, 1.2f }, -0.02f, 0.05f, 1, 1 },
          { { -11.60874f, -20.97852f, 17.18747f, 27.25857f },
            { 0.00808465f, -0.1953922f, -0.122072f, 0.5592205f },
            { -0.1673295f, -0.1184994f, -0.04196988f, 0.2789681f } } },
    };

    for (const Known& Case : kKnown)
    {
        const tp::K_MATH::CMatrix Seen = tp::gx::ColorFilterPass::MakeMatrix(Case.m_Setting);
        float Greatest = 0.0f;
        float Worst = 0.0f;

        for (uint32_t Row = 0; Row < std::size(Case.m_Rows); ++Row)
        {
            for (uint32_t Column = 0; Column < std::size(Case.m_Rows[Row]); ++Column)
            {
                Greatest = std::max(Greatest, std::abs(Case.m_Rows[Row][Column]));
                Worst = std::max(Worst, std::abs(Seen.m_Rows[Row][Column] - Case.m_Rows[Row][Column]));
            }
        }

        CHECK(Worst < kTolerance * Greatest);
    }
}

/** @brief The weights that 0x1408F5350 gives, and those of the disk add up to 1. */
static void TestFocusConstants(void)
{
    static constexpr float kTolerance = 1e-6f;
    static constexpr float kWanted[][5] = { { 0.1f, 0.5f, 0.0f, 0.0f, 0.0f },
                                            { 1.0f, 0.35207665f, 0.12952176f, 0.017528864f, 0.00087271078f },
                                            { 5.0f, 0.13757664f, 0.13218218f, 0.12201954f, 0.10822162f } };

    for (const auto& Row : kWanted)
    {
        const tp::gx::CbDofGauss Seen = tp::gx::DofPass::MakeGauss(Row[0]);

        for (uint32_t Pair = 0; Pair < tp::gx::CbDofGauss::kPairCount; ++Pair)
        {
            CHECK(std::abs(Seen.m_Weights[Pair] - Row[Pair + 1]) < kTolerance);
        }
    }

    float Sums[3] = {};

    for (const auto& Sample : tp::gx::DofPass::MakeDisk(100, 50).m_Samples)
    {
        for (uint32_t Index = 0; Index < std::size(Sums); ++Index)
        {
            Sums[Index] += Sample[Index];
        }
    }

    CHECK(std::abs(Sums[0]) < kTolerance && std::abs(Sums[1]) < kTolerance && std::abs(Sums[2] - 1.0f) < 2.0f * kTolerance);
}

/** @brief pfx_color_filter_p.19 on the CPU, from the shader's code: the matrix, the row of colours, the curves. */
static Pixel FilterColor(const Pixel& In, const tp::gx::PfxSettings& Settings, const TestPicture& Map)
{
    static constexpr double kM1 = 0.1593017578125; // the code of HDR10, SMPTE ST 2084
    static constexpr double kM2 = 78.84375;
    static constexpr double kC1 = 0.8359375;
    static constexpr double kC2 = 18.8515625;
    static constexpr double kC3 = 18.6875;

    const tp::K_MATH::CMatrix Matrix = tp::gx::ColorFilterPass::MakeMatrix(Settings.m_ColorFilter);
    Pixel Color = {};

    for (uint32_t Row = 0; Row < 3; ++Row)
    {
        const float (&Factors)[4] = Matrix.m_Rows[Row];
        Color[Row] = std::max(Factors[0] * In[0] + Factors[1] * In[1] + Factors[2] * In[2] + Factors[3] * In[3], 0.0f);
    }

    const tp::gx::GradationMapSetting& Gradation = Settings.m_Gradation;
    const float Luma =
        std::clamp(0.299f * Color[0] + 0.587f * Color[1] + 0.114f * Color[2], Gradation.m_LeastLuma, Gradation.m_GreatestLuma);
    const float U = std::min(std::pow(Luma, Gradation.m_Gamma) / Gradation.m_GreatestLuma, 1.0f);
    const float Place = U * static_cast<float>(Map.m_Width) - 0.5f;
    const auto Left = static_cast<int32_t>(std::floor(Place));
    const float Part = Place - static_cast<float>(Left);

    for (uint32_t Channel = 0; Channel < 3; ++Channel)
    {
        const float Painted = std::lerp(Map.At(Left, 0)[Channel], Map.At(Left + 1, 0)[Channel], Part);
        const float Mixed = std::lerp(Color[Channel], Painted, Gradation.m_BlendFactor);

        const double Power = std::pow(Mixed / Settings.m_Grading.m_MaxRange, kM1);
        const double Code = std::pow((kC1 + kC2 * Power) / (1.0 + kC3 * Power), kM2);
        const double Step = Code * (tp::gx::ColorGradingSetting::kSampleCount - 1);
        const auto Index = static_cast<uint32_t>(Step);
        const uint32_t Next = std::min(Index + 1, tp::gx::ColorGradingSetting::kSampleCount - 1);
        const double Graded =
            std::lerp<double>(Settings.m_Grading.m_Samples[Index][Channel], Settings.m_Grading.m_Samples[Next][Channel], Step - Index);
        const double Root = std::pow(Graded, 1.0 / kM2);
        Color[Channel] =
            static_cast<float>(std::pow(std::max(Root - kC1, 0.0) / (kC2 - kC3 * Root), 1.0 / kM1) * Settings.m_Grading.m_MaxRange);
    }

    return Color;
}

static void TestColorFilter(ChainTest& Chain, Device& Owner, CommandList& List)
{
    static constexpr uint32_t kSize = 32;
    static constexpr uint32_t kMapWidth = 256;
    static constexpr float kTolerance = 0.012f; // the sampler of a table has 8 bits between two entries, and the code is steep at its end

    tp::gx::PfxSettings& Settings = Chain.GetSettings();
    const TestPicture Source(kSize, kSize, MakeNoise);
    CHECK(ComparePictures(Chain.Run(Source), Source) < kHalfFloatStep);

    Settings.m_ColorFilter = { 0.2f, 30.0f, 0.6f, 1.5f, 0.1f, 0.2f, 5500.0f, 7000.0f, { 0.01f, 0.0f, 0.03f }, { 1.1f, 0.9f, 0.8f } };
    Settings.m_ColorFilter.m_bEnabled = 1;

    // The numbers that do nothing, but the part of the shader runs.
    Settings.m_Gradation = { 1.0f, 0.0f, 0.0f, 1.0f, 1 };
    const auto MakeCurves = [&Settings](const std::function<float(float, uint32_t)>& Curve)
    {
        for (uint32_t Sample = 0; Sample < tp::gx::ColorGradingSetting::kSampleCount; ++Sample)
        {
            for (uint32_t Channel = 0; Channel < 3; ++Channel)
            {
                Settings.m_Grading.m_Samples[Sample][Channel] =
                    Curve(static_cast<float>(Sample) / (tp::gx::ColorGradingSetting::kSampleCount - 1), Channel);
            }
        }
    };
    Settings.m_Grading.m_bEnabled = true;
    MakeCurves([](float In, uint32_t) { return In; });

    const TestPicture Map(kMapWidth, 1,
                          [](uint32_t X, uint32_t) -> Pixel
                          {
                              const float U = (static_cast<float>(X) + 0.5f) / kMapWidth;

                              return { U * U, 1.0f - U, 0.5f + 0.5f * std::sin(9.0f * U), 1.0f };
                          });
    const tp::gx::PictureTarget MapPicture = Chain.GetExchange().Upload(Map);
    Chain.GetEffects().SetGradationMap(MapPicture.m_View);

    tp::rs::ColorGradingTextureUpdater Updater;
    const auto Compare = [&]
    {
        Chain.GetEffects().SetGradingTable(Updater.Record(Owner, List, Settings.m_Grading, 0));
        const TestPicture Wanted(kSize, kSize, [&](uint32_t X, uint32_t Y)
                                 { return FilterColor(Source.At(static_cast<int32_t>(X), static_cast<int32_t>(Y)), Settings, Map); });

        return ComparePictures(Chain.Run(Source), Wanted);
    };

    const float WorstMatrix = Compare();
    Settings.m_Gradation = { 0.8f, 0.05f, 0.4f, 1.3f, 1 };
    MakeCurves([](float In, uint32_t Channel) { return std::pow(In, 1.0f + 0.2f * static_cast<float>(Channel)); });
    const float WorstAll = Compare();
    printf("colour filter: at most %.5f beside the formula with straight curves, %.5f with bent ones and a row of colours\n", WorstMatrix,
           WorstAll);
    CHECK(WorstMatrix < kTolerance && WorstAll < kTolerance);

    // The test can tell: without the curves the picture is another.
    Settings.m_Grading.m_bEnabled = false;
    const TestPicture WithoutCurves = Chain.Run(Source);
    Settings.m_Grading.m_bEnabled = true;
    CHECK(ComparePictures(WithoutCurves, Chain.Run(Source)) > 0.05f);

    Chain.GetEffects().SetGradingTable({});
    Chain.GetEffects().SetGradationMap({});
    Settings.m_ColorFilter = {};
    Settings.m_Gradation = {};
    Settings.m_Grading = {};
}

/** @brief The shaders of the depth of field on the CPU, from their code. The scene fills the whole picture. */
class FocusFormula
{
public:
    static constexpr float kNear = 0.1f;
    static constexpr float kFar = 1000.0f;

    FocusFormula(const TestPicture& Color, const TestPicture& Depth, const tp::gx::DofSetting& Setting)
        : m_Color(Color), m_Depth(Depth), m_Setting(Setting), m_Sides{ MakeSide(false), MakeSide(true) }
    {}

    static float GetDepth(float Distance) noexcept { return (kNear * kFar / Distance - kFar) / (kNear - kFar); }

    Pixel GetColor(uint32_t X, uint32_t Y) const
    {
        static constexpr float kSharpPart = 0.25f; // of the way to the complete blur, in which the sharp picture still shows
        static constexpr float kFrontWeight = 5.0f;

        const Pixel& Sharp = m_Color.At(static_cast<int32_t>(X), static_cast<int32_t>(Y));
        Pixel Result = Sharp;

        if (m_Setting.m_Sides != tp::gx::DofSides::Front)
        {
            const Pixel Behind = SampleHalf(m_Sides[0], X, Y);
            const float Blurred = GetBlur(false, static_cast<int32_t>(X), static_cast<int32_t>(Y));
            const float Kept = std::max((kSharpPart - Blurred) / kSharpPart, 0.0f);
            const float Weight = Behind[3] * (3.0f - 2.0f * std::sqrt(Behind[3]));
            Result = Mix(Result, Divide(Behind, Sharp), Weight);
            Result = Mix(Result, Sharp, Kept * Kept);
        }

        if (m_Setting.m_Sides != tp::gx::DofSides::Back)
        {
            const Pixel Before = SampleHalf(m_Sides[1], X, Y);
            Result = Mix(Result, Divide(Before, Sharp), std::min(kFrontWeight * Before[3], 1.0f));
        }

        return Result;
    }

private:
    static Pixel Mix(const Pixel& From, const Pixel& To, float Part) noexcept
    {
        Pixel Result = {};
        std::transform(From.begin(), From.end(), To.begin(), Result.begin(), [Part](float A, float B) { return A + Part * (B - A); });

        return Result;
    }

    /** @brief The colour without its weight. */
    static Pixel Divide(const Pixel& Weighted, const Pixel& Sharp) noexcept
    {
        static constexpr float kLeast = 0.0001f;

        Pixel Result = {};
        std::transform(Weighted.begin(), Weighted.end(), Sharp.begin(), Result.begin(),
                       [&Weighted](float Value, float Other) { return (Value + kLeast * Other) / (Weighted[3] + kLeast); });

        return Result;
    }

    static Pixel SampleHalf(const TestPicture& Half, uint32_t X, uint32_t Y)
    {
        return Sample(Half, 0.5f * (static_cast<float>(X) + 0.5f), 0.5f * (static_cast<float>(Y) + 0.5f));
    }

    /** @brief At a place in pixels, between the four nearest. */
    static Pixel Sample(const TestPicture& Source, float X, float Y)
    {
        const float Left = std::floor(X - 0.5f);
        const float Top = std::floor(Y - 0.5f);
        const float PartX = X - 0.5f - Left;
        const float PartY = Y - 0.5f - Top;
        const auto At = [&](int32_t StepX, int32_t StepY) -> const Pixel&
        { return Source.At(static_cast<int32_t>(Left) + StepX, static_cast<int32_t>(Top) + StepY); };

        return Mix(Mix(At(0, 0), At(1, 0), PartX), Mix(At(0, 1), At(1, 1), PartX), PartY);
    }

    float GetBlur(bool IsFront, int32_t X, int32_t Y) const
    {
        const float Distance = kNear * kFar / (m_Depth.At(X, Y)[0] * (kNear - kFar) + kFar);
        const float Middle = 0.5f * m_Setting.m_FocalRange;
        const float Beyond = IsFront ? (m_Setting.m_FocalDistance - Middle - Distance) / m_Setting.m_FrontRange
                                     : (Distance - m_Setting.m_FocalDistance - Middle) / m_Setting.m_BackRange;

        return std::clamp(Beyond, 0.0f, 1.0f);
    }

    /** @brief One pixel of half the size: four colours, each a pixel further right and down than the depth that it goes with. */
    Pixel Split(bool IsFront, int32_t X, int32_t Y) const
    {
        Pixel Colors[4];
        float Weights[4];
        std::array<float, 4> Lumas;

        for (int32_t Index = 0; Index < 4; ++Index)
        {
            const int32_t StepX = Index % 2;
            const int32_t StepY = Index / 2;
            Colors[Index] = m_Color.At(2 * X + 1 + StepX, 2 * Y + 1 + StepY);
            Weights[Index] = GetBlur(IsFront, 2 * X + StepX, 2 * Y + StepY);
            Limit(Colors[Index], m_Setting.m_LuminanceLimit);
            Lumas[Index] = GetLuma(Colors[Index]);
        }

        std::sort(Lumas.begin(), Lumas.end());
        Pixel Sum = {};

        for (uint32_t Index = 0; Index < 4; ++Index)
        {
            Limit(Colors[Index], Lumas[2]);
            Colors[Index][3] = 1.0f;

            for (uint32_t Channel = 0; Channel < 4; ++Channel)
            {
                Sum[Channel] += 0.25f * Weights[Index] * Colors[Index][Channel];
            }
        }

        return Sum;
    }

    static float GetLuma(const Pixel& Color) noexcept { return 0.2126f * Color[0] + 0.7152f * Color[1] + 0.0722f * Color[2]; }

    static void Limit(Pixel& Color, float Greatest) noexcept
    {
        const float Factor = std::min(Greatest / GetLuma(Color), 1.0f);
        std::for_each(Color.begin(), Color.begin() + 3, [Factor](float& Channel) { Channel *= Factor; });
    }

    /** @brief All of one side, blurred and back at half the size. */
    TestPicture MakeSide(bool IsFront) const
    {
        const uint32_t HalfWidth = m_Color.m_Width / 2;
        const uint32_t HalfHeight = m_Color.m_Height / 2;
        const TestPicture Half(HalfWidth, HalfHeight,
                               [&](uint32_t X, uint32_t Y) { return Split(IsFront, static_cast<int32_t>(X), static_cast<int32_t>(Y)); });
        const TestPicture Quarter(HalfWidth / 2, HalfHeight / 2, [&Half](uint32_t X, uint32_t Y)
                                  { return Sample(Half, 2.0f * static_cast<float>(X) + 1.0f, 2.0f * static_cast<float>(Y) + 1.0f); });
        const TestPicture Blurred =
            m_Setting.m_Kind == tp::gx::DofKind::Disk ? BlurDisk(Quarter) : BlurGauss(BlurGauss(Quarter, 1.0f, 0.0f), 0.0f, 1.0f);

        return TestPicture(HalfWidth, HalfHeight,
                           [&Blurred](uint32_t X, uint32_t Y)
                           {
                               const float PlaceX = 0.5f * (static_cast<float>(X) + 0.5f);
                               const float PlaceY = 0.5f * (static_cast<float>(Y) + 0.5f);
                               const Pixel Top =
                                   Mix(Sample(Blurred, PlaceX - 0.5f, PlaceY - 0.5f), Sample(Blurred, PlaceX + 0.5f, PlaceY - 0.5f), 0.5f);
                               const Pixel Bottom =
                                   Mix(Sample(Blurred, PlaceX - 0.5f, PlaceY + 0.5f), Sample(Blurred, PlaceX + 0.5f, PlaceY + 0.5f), 0.5f);

                               return Mix(Top, Bottom, 0.5f);
                           });
    }

    TestPicture BlurGauss(const TestPicture& Source, float StepX, float StepY) const
    {
        const tp::gx::CbDofGauss Gauss = tp::gx::DofPass::MakeGauss(m_Setting.m_Deviation);

        return Gather(Source,
                      [&](const std::function<void(float, float, float)>& Add)
                      {
                          for (uint32_t Pair = 0; Pair < tp::gx::CbDofGauss::kPairCount; ++Pair)
                          {
                              const float Way = static_cast<float>(Pair) + 0.5f;
                              Add(StepX * Way, StepY * Way, Gauss.m_Weights[Pair]);
                              Add(-StepX * Way, -StepY * Way, Gauss.m_Weights[Pair]);
                          }
                      });
    }

    TestPicture BlurDisk(const TestPicture& Source) const
    {
        const tp::gx::CbDofDisk Disk = tp::gx::DofPass::MakeDisk(m_Color.m_Width, m_Color.m_Height);

        return Gather(Source,
                      [&](const std::function<void(float, float, float)>& Add)
                      {
                          for (const auto& Sample : Disk.m_Samples)
                          {
                              Add(Sample[0] * static_cast<float>(Source.m_Width), Sample[1] * static_cast<float>(Source.m_Height),
                                  Sample[2]);
                          }
                      });
    }

    /** @param Visit tells of every sample: the way to it in pixels, and its weight. */
    static TestPicture Gather(const TestPicture& Source, const std::function<void(const std::function<void(float, float, float)>&)>& Visit)
    {
        return TestPicture(Source.m_Width, Source.m_Height,
                           [&](uint32_t X, uint32_t Y)
                           {
                               Pixel Sum = {};
                               Visit(
                                   [&](float WayX, float WayY, float Weight)
                                   {
                                       const Pixel Here =
                                           Sample(Source, static_cast<float>(X) + 0.5f + WayX, static_cast<float>(Y) + 0.5f + WayY);
                                       std::transform(Sum.begin(), Sum.end(), Here.begin(), Sum.begin(),
                                                      [Weight](float Value, float Added) { return Value + Weight * Added; });
                                   });

                               return Sum;
                           });
    }

    const TestPicture& m_Color;
    const TestPicture& m_Depth;
    const tp::gx::DofSetting m_Setting;
    const TestPicture m_Sides[2]; // behind the focus, before it
};

static void TestDepthOfField(ChainTest& Chain, Device& Owner, CommandList& List)
{
    using tp::gx::DofKind;
    using tp::gx::DofSides;

    static constexpr uint32_t kWidth = 64;
    static constexpr uint32_t kHeight = 48;
    static constexpr float kTolerance = 0.01f; // a sampler has 8 bits between two pixels
    static constexpr float kSmaller = 0.5f;

    PictureExchange& Exchange = Chain.GetExchange();
    tp::gx::DofSetting& Setting = Chain.GetSettings().m_Dof;
    uint32_t Frame = 0;

    // From 1 metre at the left to 60 at the right, and a single light that is much too bright.
    const TestPicture Color(kWidth, kHeight, [](uint32_t X, uint32_t Y)
                            { return X == 50 && Y == 20 ? Pixel{ 40.0f, 30.0f, 20.0f, 1.0f } : MakeNoise(X, Y); });
    const TestPicture Depth(kWidth, kHeight,
                            [](uint32_t X, uint32_t Y) -> Pixel
                            {
                                const float Distance = 1.0f + 59.0f * static_cast<float>(X) / kWidth + 0.1f * static_cast<float>(Y);

                                return { FocusFormula::GetDepth(Distance), 0.0f, 0.0f, 1.0f };
                            });

    const auto Run = [&](float Scale)
    {
        const tp::rs::CbDynamicResolution Resolution = tp::rs::CbDynamicResolution::Make(kWidth, kHeight, Scale);
        const RefPtr<Buffer> Constants = Owner.CreateBuffer({ BufferFlag_Constant, sizeof(Resolution), 1, &Resolution });
        const tp::gx::PictureTarget DepthPicture = Exchange.Upload(Depth);
        tp::gx::DofPass::Inputs Sources;
        Sources.m_Color = Exchange.Upload(Color);
        Sources.m_Depth = DepthPicture.m_View;
        Sources.m_Resolution = Owner.CreateConstantBufferView(*Constants, 0);
        Sources.m_Viewport = { 0.0f, 0.0f, Scale * kWidth, Scale * kHeight, 0.0f, 1.0f };
        Sources.m_NearClip = FocusFormula::kNear;
        Sources.m_FarClip = FocusFormula::kFar;
        Chain.GetEffects().RenderDepthOfField(List, Sources, Frame++ % tp::gx::PfxSystem::kFramesInFlight);

        return Exchange.Fetch(Sources.m_Color);
    };

    // The picture's own brightest light must not hide how far the others are off.
    const auto Compare = [](const TestPicture& Seen, const TestPicture& Wanted)
    {
        float Worst = 0.0f;

        for (size_t Index = 0; Index < Wanted.m_Pixels.size(); ++Index)
        {
            for (uint32_t Channel = 0; Channel < 3; ++Channel)
            {
                const float Value = Wanted.m_Pixels[Index][Channel];
                const float Difference = std::abs(Seen.m_Pixels[Index][Channel] - Value) / std::max(Value, 1.0f);
                Worst = std::max(Worst, std::isnan(Difference) ? std::numeric_limits<float>::infinity() : Difference);
            }
        }

        return Worst;
    };

    Setting = {};
    CHECK(Compare(Run(1.0f), Color) == 0.0f); // off

    Setting = { 25.0f, 10.0f, 10.0f, 20.0f, 1.0f, 100.0f, 1 };
    float Worst = 0.0f;

    for (const DofKind Kind : { DofKind::Gauss, DofKind::Disk })
    {
        for (const DofSides Sides : { DofSides::Both, DofSides::Front, DofSides::Back })
        {
            Setting.m_Kind = Kind;
            Setting.m_Sides = Sides;
            const FocusFormula Formula(Color, Depth, Setting);
            const TestPicture Wanted(kWidth, kHeight, [&Formula](uint32_t X, uint32_t Y) { return Formula.GetColor(X, Y); });
            const TestPicture Seen = Run(1.0f);
            const float Difference = Compare(Seen, Wanted);
            printf("depth of field, kind %u, sides %u: at most %.5f beside the formula\n", static_cast<uint32_t>(Kind),
                   static_cast<uint32_t>(Sides), Difference);
            Worst = std::max(Worst, Difference);
            CHECK(Compare(Seen, Color) > 0.1f);
        }
    }

    CHECK(Worst < kTolerance);

    // Everything in focus, at half the size: the scene's part stays as it was, and so does what lies beside it. But drawing the edge out
    // takes the last row and column from the border to the ones before them.
    static constexpr uint32_t kDrawnWidth = kWidth / 2;
    static constexpr uint32_t kDrawnHeight = kHeight / 2;

    const TestPicture Stretched(kWidth, kHeight,
                                [&Color](uint32_t X, uint32_t Y)
                                {
                                    const auto Column = static_cast<int32_t>(X);
                                    const auto Row = static_cast<int32_t>(Y);
                                    const int32_t StepX = X == kDrawnWidth - 1 && Y < kDrawnHeight ? 1 : 0;
                                    const int32_t StepY = Y == kDrawnHeight - 1 && X < kDrawnWidth ? 1 : 0;
                                    Pixel Sum = {};

                                    for (const Pixel& Part : { Color.At(Column, Row), Color.At(Column - StepX, Row),
                                                               Color.At(Column, Row - StepY), Color.At(Column - StepX, Row - StepY) })
                                    {
                                        std::transform(Sum.begin(), Sum.end(), Part.begin(), Sum.begin(),
                                                       [](float Value, float Added) { return Value + 0.25f * Added; });
                                    }

                                    return Sum;
                                });
    Setting = { 500.0f, 999.0f, 1.0f, 1.0f, 1.0f, 100.0f, 1 };
    CHECK(Compare(Run(kSmaller), Stretched) < 2.0f * kHalfFloatStep);
    Setting = {};
}

/** @brief Whether numbers are those that the game's own code gives, as closely as a float has them. */
static bool IsClose(float Seen, float Wanted)
{
    static constexpr float kTolerance = 2e-5f;

    return std::abs(Seen - Wanted) <= kTolerance * std::max(std::abs(Wanted), 0.01f);
}

/** @brief The numbers come from the game's own code, 0x1408FD860 and 0x1408FACB0, run with the same settings on 1920 x 1080 pixels. */
static void TestLightConstants(void)
{
    using tp::gx::LightShaftPass;
    using tp::gx::LightStreakPass;

    static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;
    static constexpr float kFieldOfView = 45.0f * kRadiansPerDegree;
    static constexpr float kAspect = 16.0f / 9.0f;

    /** @brief A camera, a light, and where the game finds it. */
    struct KnownPlace
    {
        float m_Yaw;
        float m_Pitch;
        float m_Zenith;
        float m_Azimuth;
        float m_Center[2];
        float m_Strength;
    };

    static constexpr KnownPlace kPlaces[] = { { 55.0f, 35.0f, 40.0f, -39.0f, { -0.21775854f, -0.58601487f }, 1.0f },
                                              { -150.0f, 20.0f, 60.0f, 30.0f, { -0.050837278f, 2.1426802f }, 0.34142873f },
                                              { 110.0f, -15.0f, 110.0f, -10.0f, { 0.61278045f, 0.61163032f }, 1.0f },
                                              { 25.0f, -10.0f, 95.0f, 120.0f, { 1.458879f, 0.47202897f }, 1.0f } };
    const tp::K_MATH::CMatrix Projection = tp::K_MATH::MakeProjection(kFieldOfView, kAspect, 0.1f, 5000.0f);
    tp::gx::LightShaftSetting Shaft;
    LightShaftPass::Place Light;

    const auto GetPlace = [&](const KnownPlace& Known)
    {
        const tp::K_MATH::CMatrix Camera =
            tp::K_MATH::MakeRotationY(Known.m_Yaw * kRadiansPerDegree) * tp::K_MATH::MakeRotationX(Known.m_Pitch * kRadiansPerDegree);
        Shaft.m_Zenith = Known.m_Zenith;
        Shaft.m_Azimuth = Known.m_Azimuth;

        return LightShaftPass::Locate(Shaft, tp::K_MATH::Inverse(Camera), Projection);
    };

    for (const KnownPlace& Known : kPlaces)
    {
        Light = GetPlace(Known);
        CHECK(IsClose(Light.m_Center[0], Known.m_Center[0]) && IsClose(Light.m_Center[1], Known.m_Center[1]) &&
              IsClose(Light.m_Strength, Known.m_Strength));
    }

    // From the side there is no place for it on the screen.
    CHECK(GetPlace({ 0.0f, 0.0f, 90.0f, 0.0f, {}, 0.0f }).m_Strength == 0.0f);

    Light = GetPlace(kPlaces[1]);
    Shaft.m_Intensity = 1.1f;
    Shaft.m_Radius = 2.0f;
    Shaft.m_Decay = 0.9f;
    const tp::gx::CbLightShaftBlur First = LightShaftPass::MakeBlur(0, Shaft, Light, 240, 135);
    const tp::gx::CbLightShaftBlur Third = LightShaftPass::MakeBlur(2, Shaft, Light, 240, 135);
    CHECK(IsClose(First.m_SquaredRadius, 0.00027777781f) && IsClose(First.m_Aspect, 1.7777778f) && IsClose(First.m_Samples[0][3], 1.1f));
    CHECK(IsClose(First.m_Samples[0][2], 0.17558253f) && IsClose(First.m_Samples[1][0], 0.0074074073f));
    CHECK(IsClose(First.m_Samples[7][1], 0.05185185f) && IsClose(First.m_Samples[7][2], 0.083980568f));
    CHECK(IsClose(Third.m_Samples[1][1], 0.11851852f) && IsClose(Third.m_Samples[1][2], 0.15096535f));

    /** @brief A pass of a line, and what the game gives its samples. */
    struct KnownStreak
    {
        tp::gx::LightStreakSetting m_Setting;
        uint32_t m_Line;
        uint32_t m_Pass;
        uint32_t m_Width;
        uint32_t m_Height;
        float m_Third[3]; // the way and the weight of the third sample
        float m_SecondColor[3];
        float m_FourthColor[3];
    };

    static constexpr KnownStreak kStreaks[] = { { { 4, 0.6f, 0.45f, 1, 3 },
                                                  1,
                                                  1,
                                                  768,
                                                  432,
                                                  { -0.0090210969f, -0.0092592631f, 0.016796166f },
                                                  { 0.666125f, 0.559875f, 0.559875f },
                                                  { 0.602375f, 0.538625f, 0.623625f } },
                                                { { 2, 0.9f, 0.01f, 1, 1 },
                                                  0,
                                                  1,
                                                  480,
                                                  270,
                                                  { -0.016666668f, 0.0f, 0.43046713f },
                                                  { 0.515f, 0.515f, 0.74f },
                                                  { 0.415f, 0.415f, 0.715f } },
                                                { { 5, 0.8f, 0.2f, 1, 2 },
                                                  1,
                                                  1,
                                                  480,
                                                  270,
                                                  { -0.015225758f, -0.012051458f, 0.16777217f },
                                                  { 0.666125f, 0.559875f, 0.559875f },
                                                  { 0.602375f, 0.538625f, 0.623625f } } };

    for (const KnownStreak& Known : kStreaks)
    {
        const tp::gx::CbLightStreak Seen =
            LightStreakPass::MakeConstants(Known.m_Setting, Known.m_Line, Known.m_Pass, Known.m_Width, Known.m_Height);

        for (uint32_t Index = 0; Index < std::size(Known.m_Third); ++Index)
        {
            CHECK(IsClose(Seen.m_Before[2][Index], Known.m_Third[Index]) && IsClose(Seen.m_Colors[1][Index], Known.m_SecondColor[Index]) &&
                  IsClose(Seen.m_Colors[3][Index], Known.m_FourthColor[Index]));
        }

        CHECK(Seen.m_Behind[2][0] == -Seen.m_Before[2][0] && Seen.m_Behind[2][2] == Seen.m_Before[2][2]);
    }
}

/** @brief Mean of a channel over a part of a picture. */
static float GetMean(const TestPicture& Source, uint32_t Channel, uint32_t Left, uint32_t Top, uint32_t Width, uint32_t Height)
{
    float Sum = 0.0f;

    for (uint32_t Y = Top; Y < Top + Height; ++Y)
    {
        for (uint32_t X = Left; X < Left + Width; ++X)
        {
            Sum += Source.At(static_cast<int32_t>(X), static_cast<int32_t>(Y))[Channel];
        }
    }

    return Sum / static_cast<float>(Width * Height);
}

/**
 * @brief A plain sky on the left, something near on the right, and the light straight ahead. The mask multiplies the light by chance with 0
 * to the setting's number, so what comes out can only be compared as a mean.
 */
static void TestLightShafts(ChainTest& Chain)
{
    static constexpr uint32_t kSize = 128;
    static constexpr uint32_t kPart = 32;
    static constexpr float kSky = 0.5f;
    static constexpr float kTolerance = 0.05f;

    tp::gx::PfxSettings& Settings = Chain.GetSettings();
    Settings.m_Bloom.m_UpperLimit = 100.0f;
    Settings.m_LightShaft = { 90.0f, 90.0f, 1.0f, 0.9f, 0.0f, 0.5f, 2.0f, 1, 3 };
    Settings.m_View = {};
    Settings.m_Projection = tp::K_MATH::MakeProjection(1.0f, 1.0f, 0.1f, 100.0f);

    const TestPicture Color(kSize, kSize, [](uint32_t, uint32_t) { return Pixel{ kSky, 0.5f * kSky, 0.0f, 1.0f }; });
    const TestPicture Depth(kSize, kSize, [](uint32_t X, uint32_t) { return Pixel{ X < kSize / 2 ? 1.0f : 0.5f, 0.0f, 0.0f, 1.0f }; });
    const TestPicture Seen = Chain.Run(Color, &Depth);

    // Each of the four blurs multiplies the light with the intensity, and the chance is half of its greatest number in the mean.
    const float Wanted = kSky * std::pow(Settings.m_LightShaft.m_Intensity, static_cast<float>(tp::gx::LightShaftPass::kBlurCount));
    const float Added = GetMean(Seen, 0, kPart / 2, kSize / 4, kPart, kSize / 2) - kSky;
    const float AddedGreen = GetMean(Seen, 1, kPart / 2, kSize / 4, kPart, kSize / 2) - 0.5f * kSky;
    const float Behind = GetMean(Seen, 0, kSize - kPart, kSize / 4, kPart, kSize / 2) - kSky;
    printf("light shafts: %.4f added where the sky is, %.4f wanted, %.4f where it is not\n", Added, Wanted, Behind);
    CHECK(std::abs(Added - Wanted) < kTolerance * Wanted && std::abs(AddedGreen - 0.5f * Wanted) < kTolerance * Wanted);
    CHECK(std::abs(Behind) < 0.01f * Wanted);

    // The light from the side changes nothing.
    Settings.m_LightShaft.m_Azimuth = 0.0f;
    CHECK(ComparePictures(Chain.Run(Color, &Depth), Color) < kHalfFloatStep);
    Settings.m_LightShaft = {};
    Settings.m_Bloom = {};
}

/** @brief In a plain picture every sample finds the same light, so the lines add up to a number; round a light they show their angles. */
static void TestLightStreaks(ChainTest& Chain)
{
    static constexpr uint32_t kSize = 160;
    static constexpr uint32_t kPart = 8;
    static constexpr float kPlain = 0.25f;

    tp::gx::PfxSettings& Settings = Chain.GetSettings();
    Settings.m_Bloom.m_UpperLimit = 100.0f;

    for (const uint8_t Quality : { uint8_t(1), uint8_t(3) })
    {
        Settings.m_LightStreak = { 4, 0.2f, 0.4f, 1, Quality };
        const TestPicture Plain(kSize, kSize, [](uint32_t, uint32_t) { return Pixel{ kPlain, kPlain, kPlain, 1.0f }; });
        const TestPicture Seen = Chain.Run(Plain);
        const uint32_t PassCount = tp::gx::LightStreakPass::GetPassCount(Settings.m_LightStreak);
        float Wanted[3] = { kPlain, kPlain, kPlain };

        for (uint32_t Pass = 0; Pass < PassCount; ++Pass)
        {
            const tp::gx::CbLightStreak Constants = tp::gx::LightStreakPass::MakeConstants(Settings.m_LightStreak, 0, Pass, kSize, kSize);
            float Sums[3] = {};

            for (uint32_t Sample = 0; Sample < tp::gx::CbLightStreak::kSampleCount; ++Sample)
            {
                for (uint32_t Channel = 0; Channel < std::size(Sums); ++Channel)
                {
                    Sums[Channel] += 2.0f * Constants.m_Before[Sample][2] * Constants.m_Colors[Sample][Channel];
                }
            }

            std::transform(std::begin(Wanted), std::end(Wanted), std::begin(Sums), std::begin(Wanted),
                           [&Constants](float Value, float Sum) { return Value * Sum * Constants.m_Exposure; });
        }

        const uint32_t Middle = (kSize - kPart) / 2;
        float Worst = 0.0f;

        for (uint32_t Channel = 0; Channel < std::size(Wanted); ++Channel)
        {
            const float Added = GetMean(Seen, Channel, Middle, Middle, kPart, kPart) - kPlain;
            Worst = std::max(Worst, std::abs(Added - 2.0f * Wanted[Channel]));
        }

        printf("light streaks of quality %u: %.4f added to a plain picture, at most %.5f beside the formula\n", Quality, 2.0f * Wanted[0],
               Worst);
        CHECK(Worst < 0.001f && Wanted[0] > 0.001f);
    }

    // Two lines through the light, at 120 and 210 degrees to the right and down, and nothing halfway between them.
    static constexpr float kAngles[] = { 120.0f, 210.0f, 300.0f, 30.0f };
    static constexpr float kWay = 40.0f; // pixels
    static constexpr int32_t kReach = 6;

    Settings.m_LightStreak = { 4, 0.95f, 0.5f, 1, 3 };
    const TestPicture Light(kSize, kSize,
                            [](uint32_t X, uint32_t Y)
                            {
                                const bool IsLight = X - (kSize / 2 - kReach) < 2 * kReach && Y - (kSize / 2 - kReach) < 2 * kReach;

                                return IsLight ? Pixel{ 10.0f, 10.0f, 10.0f, 1.0f } : Pixel{ 0.0f, 0.0f, 0.0f, 1.0f };
                            });
    const TestPicture Star = Chain.Run(Light);
    const auto GetAt = [&Star](float Degrees)
    {
        const float Angle = Degrees * std::numbers::pi_v<float> / 180.0f;

        return Star.At(static_cast<int32_t>(kSize / 2 + kWay * std::cos(Angle)),
                       static_cast<int32_t>(kSize / 2 + kWay * std::sin(Angle)))[0];
    };

    for (const float Angle : kAngles)
    {
        CHECK(GetAt(Angle) > 0.05f && GetAt(Angle + 45.0f) < 0.01f * GetAt(Angle));
    }

    Settings.m_LightStreak = {};
    Settings.m_LightStreak.m_bEnabled = 0;
    Settings.m_Bloom = {};
}

/** @brief The last picture shines through the next ones, and it takes as long to go whatever the frame rate is. */
static void TestFeedbackBlur(ChainTest& Chain)
{
    static constexpr uint32_t kSize = 32;
    static constexpr float kStrength = 0.75f;
    static constexpr float kTolerance = 4.0f * kHalfFloatStep;
    static constexpr float kFrameRates[] = { 60.0f, 240.0f };
    static constexpr float kSeconds = 0.1f;

    const TestPicture First(kSize, kSize, MakeNoise);
    const TestPicture Second(kSize, kSize, [](uint32_t X, uint32_t Y) { return MakeNoise(X + 17, Y + 5); });
    tp::gx::FeedbackBlurSetting& Setting = Chain.GetSettings().m_FeedbackBlur;

    for (const float FrameRate : kFrameRates)
    {
        Setting = { kStrength, 1 };
        Chain.SetFrameSeconds(1.0f / FrameRate);
        CHECK(ComparePictures(Chain.Run(First), First) < kTolerance);

        const auto Count = static_cast<int32_t>(kSeconds * FrameRate + 0.5f);
        TestPicture Seen = First;

        for (int32_t Frame = 0; Frame < Count; ++Frame)
        {
            Seen = Chain.Run(Second);
        }

        const float Left = std::pow(kStrength, kSeconds * kFrameRates[0]);
        const TestPicture Wanted(kSize, kSize,
                                 [&](uint32_t X, uint32_t Y)
                                 {
                                     Pixel Result = Second.At(static_cast<int32_t>(X), static_cast<int32_t>(Y));

                                     for (uint32_t Channel = 0; Channel < 3; ++Channel)
                                     {
                                         const float Before = First.At(static_cast<int32_t>(X), static_cast<int32_t>(Y))[Channel];
                                         Result[Channel] += Left * (Before - Result[Channel]);
                                     }

                                     return Result;
                                 });
        CHECK(ComparePictures(Seen, Wanted) < 4.0f * kTolerance);

        // Off for a picture, so that the next frame rate begins anew.
        Setting = {};
        Chain.Run(First);
    }

    Chain.SetFrameSeconds(0.0f);
}

/** @brief Along a direction, a pixel a step: the seven samples of the shader with their weights. */
static void TestDirectionBlur(ChainTest& Chain)
{
    static constexpr uint32_t kSize = 64;
    static constexpr int32_t kSteps = 7;
    static constexpr float kOwnWeight = 0.22f;
    static constexpr float kFirstWeight = 0.01f; // of the farthest, and each nearer one has so much more:
    static constexpr float kNextWeight = 0.03f;
    static constexpr float kSum = 0.92f;
    static constexpr float kPartOfLength = 8.0f; // a step is an eighth
    static constexpr float kBlend = 0.5f;

    const TestPicture Source(kSize, kSize, MakeNoise);
    Chain.GetSettings().m_RadialBlur = { { 1.0f, 0.0f }, kPartOfLength / static_cast<float>(kSize), 1.0f, kBlend, 1, 1 };

    const TestPicture Wanted(kSize, kSize,
                             [&](uint32_t X, uint32_t Y)
                             {
                                 const auto Row = static_cast<int32_t>(Y);
                                 Pixel Result = Source.At(static_cast<int32_t>(X), Row);

                                 for (uint32_t Channel = 0; Channel < 3; ++Channel)
                                 {
                                     const float Own = Result[Channel];
                                     float Sum = kOwnWeight * Own;

                                     for (int32_t Step = kSteps; Step > 0; --Step)
                                     {
                                         const auto Place = static_cast<int32_t>((X + static_cast<uint32_t>(Step)) % kSize);
                                         Sum += (kFirstWeight + kNextWeight * static_cast<float>(kSteps - Step)) * Source.At(Place, Row)[Channel];
                                     }

                                     Result[Channel] = Own + kBlend * (Sum / kSum - Own);
                                 }

                                 return Result;
                             });
    const float Worst = ComparePictures(Chain.Run(Source), Wanted);
    CHECK(Worst < 0.02f);
    printf("the blur along a direction: at most %.5f beside its samples\n", Worst);

    Chain.GetSettings().m_RadialBlur = {};
}

/** @brief The curve, and what becomes of a picture of one colour: the shaders work with squares. */
static void TestDiffusion(ChainTest& Chain)
{
    static constexpr uint32_t kSize = 32;
    static constexpr float kColor = 0.5f;
    static constexpr float kVariance = 8.0f;
    static constexpr float kBlend = 0.6f;

    const tp::gx::CbDiffusion Curve = tp::gx::DiffusionFilterPass::MakeConstants(kSize, true, kVariance, kBlend);
    float Sum = 0.0f;

    for (const float Weight : Curve.m_Weights)
    {
        Sum += Weight;
    }

    CHECK(std::fabs(Sum - 1.0f) < 1.0e-5f && Curve.m_Offsets[1][1] == 0.5f / kSize && Curve.m_Offsets[8][1] == -0.5f / kSize);
    CHECK(Curve.m_Offsets[7][1] == 6.5f / kSize && Curve.m_Offsets[7][0] == 0.0f && Curve.m_Weights[7] < Curve.m_Weights[1]);

    Chain.GetSettings().m_Diffusion = { kVariance, kBlend, 1 };

    const float Square = kColor * kColor;
    const float Soft = Square * Square;
    const float Both = Square + Soft - Square * Soft;
    const float Wanted = kColor + kBlend * (std::max(Both, Square) - kColor);
    const TestPicture Seen = Chain.Run(TestPicture(kSize, kSize, [](uint32_t, uint32_t) { return Pixel{ kColor, kColor, kColor, 1.0f }; }));
    CHECK(std::fabs(Seen.At(kSize / 2, kSize / 2)[0] - Wanted) < 4.0f * kHalfFloatStep);

    Chain.GetSettings().m_Diffusion = {};
}

/** @brief Waves that are the same everywhere move the whole picture, by a part of the strength that goes by the distance. */
static void TestHeatShimmer(ChainTest& Chain)
{
    static constexpr uint32_t kSize = 64;
    static constexpr float kNear = 0.1f;
    static constexpr float kFar = 100.0f;
    static constexpr float kWave = 0.75f;              // the way is twice of it less one: a half
    static constexpr float kPixels[] = { 8.0f, 4.0f }; // to the right and down, times that half and the distance's part

    tp::gx::PfxSettings& Settings = Chain.GetSettings();
    const TestPicture Source(kSize, kSize, MakeNoise);
    const tp::gx::PictureTarget Waves = Chain.GetExchange().Upload(TestPicture(4, 4, [](uint32_t, uint32_t) { return Pixel{ kWave }; }));
    Chain.GetEffects().SetShimmerWaves(Waves.m_View);

    Settings.m_HeatShimmer = {
        { 1.0f, 2.0f }, { 3.0f, 1.0f }, { 0.1f, 0.2f }, { kPixels[0] / kSize, kPixels[1] / kSize }, 20.0f, 40.0f, 1
    };

    // Half of the way to where it is as strong as it gets, then all of it, then closer than its start.
    const std::pair<float, float> kParts[] = { { 40.0f, 0.5f }, { 80.0f, 1.0f }, { 15.0f, 0.0f } };

    for (const auto& [Distance, Part] : kParts)
    {
        Chain.SetDistance(kSize, kSize, Distance, kNear, kFar);
        const auto StepX = static_cast<int32_t>(kPixels[0] * 0.5f * Part);
        const auto StepY = static_cast<int32_t>(kPixels[1] * 0.5f * Part);
        const TestPicture Moved(kSize, kSize, [&](uint32_t X, uint32_t Y)
                                { return Source.At(static_cast<int32_t>(X) + StepX, static_cast<int32_t>(Y) + StepY); });
        const float Difference = ComparePictures(Chain.Run(Source), Moved);
        printf("heat shimmer at %.0f m: at most %.5f beside the moved picture\n", Distance, Difference);
        CHECK(Difference < 0.002f);
    }

    Settings.m_HeatShimmer = {};
    Chain.GetEffects().SetShimmerWaves({});
}

/** @brief Off, at 0 and at work. */
static void TestGlitch(ChainTest& Chain, Device& Owner, CommandList& List)
{
    static constexpr uint32_t kSize = 128;
    static constexpr float kStep = 1.0f / 1023.0f; // of a colour of 10 bits
    static constexpr float kFrame = 1.0f / 60.0f;

    PictureExchange& Exchange = Chain.GetExchange();
    tp::gx::GlitchSetting& Setting = Chain.GetSettings().m_Glitch;
    const TestPicture Noise(kSize, kSize, MakeNoise);
    tp::rs::PassGlitchNoise Pass;
    CHECK(Pass.Initialize(Chain.GetEffects()) && Pass.CreateTargets(Owner, kSize, kSize));

    const auto Run = [&](void)
    {
        const tp::gx::PictureTarget Picture = Exchange.Upload(Noise);
        Pass.Record(List, Chain.GetEffects(), Picture, 1.0f, kFrame, 0);

        return Exchange.Fetch(Picture);
    };

    Setting.m_Drift = 1.0f;
    CHECK(ComparePictures(Run(), Noise) == 0.0f);
    Setting = tp::gx::GlitchSetting();
    Setting.m_bEnabled = 1;
    CHECK(ComparePictures(Run(), Noise) < kStep);
    Setting.m_Shake = 0.5f;
    const TestPicture Shaken = Run();
    CHECK(ComparePictures(Shaken, Noise) > 0.1f);

    // A shake moves the whole picture to one side.
    int32_t Shift = -1;

    for (int32_t Offset = 0; Offset < static_cast<int32_t>(kSize) && Shift < 0; ++Offset)
    {
        const bool IsSame = std::abs(Shaken.At(0, 40)[1] - Noise.At(Offset, 40)[1]) < kStep &&
                            std::abs(Shaken.At(1, 90)[1] - Noise.At((Offset + 1) % static_cast<int32_t>(kSize), 90)[1]) < kStep;
        Shift = IsSame ? Offset : -1;
    }

    printf("glitch: the shaken picture has moved by %d of %u pixels\n", Shift, kSize);
    CHECK(Shift > 0);
    Setting = tp::gx::GlitchSetting();

    // Every second frame the blocks may change.
    tp::gx::GlitchPass Glitch;
    tp::gx::CbGlitch Last;

    for (uint32_t Frame = 0; Frame < 2; ++Frame)
    {
        Last = Glitch.Update(Setting, 0.0f, kFrame, kSize, kSize);
    }

    CHECK(Last.m_BlockSeed1 == 71 && Last.m_BlockSeed2 == 113 && Last.m_BlockStride == 1 && Last.m_BlockSize == 16);
    Last = Glitch.Update(Setting, 0.0f, kFrame, kSize, kSize);
    CHECK((Last.m_BlockSeed1 - 71) % 251 == 0 && (Last.m_BlockSeed2 - 113) % 373 == 0 && Last.m_BlockStride <= 32);
    CHECK(Last.m_Jitter[0] == 1.001f && Last.m_ScreenSizeInverse[0] == 1.0f / kSize);
}

static constexpr char kVolumeShader[] = R"(
Texture3D<float> texPicture : register(t0);
RWStructuredBuffer<float> rwOutput : register(u0);
[numthreads(1, 1, 1)]
void Read(uint3 Id : SV_DispatchThreadID) { rwOutput[Id.x] = texPicture.Load(int4(Id, 0)); }
)";

/** @brief The border of the shadow between the two middle columns, spread by the blur, and what stays from one frame to the next. */
static void TestShadowVolume(Device& Owner, CommandList& List, const tp::res::ResourcePack& ResidentShaders)
{
    using Pass = tp::rs::PassShadowVolumeTexture;

    static constexpr float kStep = 1.0f / 255.0f; // of a colour of 8 bits
    static constexpr float kKept = 0.85f;

    const RoomTest Room;
    const RefPtr<Buffer> SceneBuffer = Owner.CreateBuffer({ BufferFlag_Constant, sizeof(Room.m_Scene), 1, &Room.m_Scene });
    const RefPtr<ConstantBufferView> SceneView = Owner.CreateConstantBufferView(*SceneBuffer, 0);
    const HalfShadow Half(Owner, List);
    const RefPtr<PipelineState> Reader = Owner.CreatePipelineState(Compile(Owner, StageMask_Compute, kVolumeShader, "Read"));
    const RefPtr<Buffer> Row = Owner.CreateBuffer({ BufferFlag_ShaderResource | BufferFlag_UnorderedAccess, Pass::kWidth * sizeof(float), 1,
                                                    nullptr, sizeof(float), BufferMemory::Default });

    Pass Volume;
    CHECK(Volume.Initialize(Owner, ResidentShaders));

    const auto ReadRow = [&](void)
    {
        const auto Set = RefPtr<DescriptorSet>::Adopt(new DescriptorSet());
        Set->SetTexture(0, StageMask_Compute, Volume.GetResult());
        Set->SetOutput(0, StageMask_Compute, Owner.CreateUnorderedAccessView(*Row));
        List.SetPipelineState(*Reader);
        List.SetDescriptorSet(*Set);
        List.Dispatch(Pass::kWidth, 1, 1);
        List.ResetDescriptorSet(*Set);

        const std::vector<uint32_t> Numbers = ReadNumbers(Owner, List, *Row);
        std::vector<float> Result(Numbers.size());
        std::transform(Numbers.begin(), Numbers.end(), Result.begin(), [](uint32_t Bits) { return std::bit_cast<float>(Bits); });

        return Result;
    };

    // Of the five columns round a cell, so many are to the right of the middle. The shader adds up 125 cells, but begins to count at 1:
    // it divides by 126, so that not even full sun is quite 1.
    const auto GetLit = [](uint32_t Column)
    {
        return static_cast<float>(std::clamp(static_cast<int32_t>(Column) - static_cast<int32_t>(Pass::kWidth) / 2 + 3, 0, 5)) * 25.0f /
               126.0f;
    };

    Volume.Record(List, SceneView, Room.m_Scene, Half.m_Views, 0);
    const std::vector<float> First = ReadRow();
    Volume.Record(List, SceneView, Room.m_Scene, {}, 1);
    const std::vector<float> Second = ReadRow();
    float Worst = 0.0f;

    for (uint32_t Column = 0; Column < Pass::kWidth; ++Column)
    {
        Worst = std::max(Worst, std::abs(First[Column] - GetLit(Column)));
        Worst = std::max(Worst, std::abs(Second[Column] - (GetLit(Column) * kKept + GetLit(Pass::kWidth) * (1.0f - kKept))));
    }

    printf("shadow volume: %.3f %.3f %.3f %.3f across the border, at most %.4f beside the formula\n", First[38], First[39], First[40],
           First[41], Worst);
    CHECK(Worst < 1.5f * kStep);
}

/** @brief A PACK of the game's with its shaders and nothing else. */
static std::unique_ptr<tp::res::ResourcePack> LoadShaders(tp::res::AssetArchive& Archive, const char* Name)
{
    const tp::fnd::HashTextPtr Key(Name);
    const tp::res::tpArchiveFileParam::File* File = Archive.Find(Key);
    auto Pack = std::make_unique<tp::res::ResourcePack>(Key);
    std::vector<uint8_t> Bytes;
    std::string Error = "not in the archives";

    if (File == nullptr || !Archive.ReadFile(*File, Bytes, Error) || !Pack->Load(std::move(Bytes), Error))
    {
        printf("%s: %s\n", Name, Error.c_str());
        return {};
    }

    tp::res::ResourceFactory Factory;
    Factory.Register("shbin", [](void) { return std::make_unique<tp::gx::ResShader>(); });
    Pack->CreateResources(Factory);
    Pack->InitResources();

    return Pack;
}

/** @brief Everything that needs the game. Its shaders are made by GxRenderSystem's device, which wants a window; it is never shown. */
static void TestWithGame(const char* GameFolder)
{
    static constexpr uint32_t kWindowSize = 64;

    tp::gx::GxRenderSystemDesc Desc;
    Desc.m_Swapchain.m_Width = kWindowSize;
    Desc.m_Swapchain.m_Height = kWindowSize;
    Desc.m_Swapchain.m_Format = static_cast<Format>(28);
    Desc.m_Swapchain.m_hWindow = CreateWindowExW(0, L"STATIC", L"rhi_tests", WS_OVERLAPPEDWINDOW, 0, 0, kWindowSize, kWindowSize, nullptr,
                                                 nullptr, GetModuleHandleW(nullptr), nullptr);
    Desc.m_bDebugLayer = true;

    tp::gx::GxRenderSystem& Graphics = tp::gx::GxRenderSystem::GetInstance();
    tp::res::AssetArchive Archive;
    std::string Error;
    const bool IsOpen = Archive.Open((std::string(GameFolder) + "/data/").c_str(), nullptr, Error);
    CHECK(IsOpen && Graphics.Initialize(Desc));

    if (!IsOpen)
    {
        printf("%s\n", Error.c_str());
        return;
    }

    {
        const auto Effects = LoadShaders(Archive, tp::gx::PfxSystem::kShaderPackName);
        const auto Resident = LoadShaders(Archive, "system/graphic/libtp/resident_shader");
        const auto Renderer = LoadShaders(Archive, "system/graphic/libtp/rs_shader");
        CHECK(Effects && Resident && Renderer);

        if (Effects && Resident && Renderer)
        {
            const RefPtr<CommandList> List = Graphics.GetDevice().CreateCommandList(kListSize);
            tp::gx::GxCentral::GetInstance().Initialize(Graphics.GetDevice());
            TestPostEffects(Graphics.GetDevice(), *List, *Effects, *Resident);

            {
                ChainTest Chain(Graphics.GetDevice(), *List, *Effects, *Resident);
                TestTaa(Chain);
                TestSmallerScene(Chain);
                TestFxaa(Chain);
                TestBloom(Chain);
                TestLuminance(Chain);
                TestPseudoLight(Graphics.GetDevice(), *List, Chain.GetExchange(), *Renderer, *Resident);
                TestOcclusion(Graphics.GetDevice(), *List, Chain.GetExchange(), Chain.GetEffects(), *Resident);
                TestReflections(Graphics.GetDevice(), *List, Chain.GetExchange(), *Renderer, *Resident);
                TestFogs(Graphics.GetDevice(), *List, Chain.GetExchange(), *Resident, *Effects);
                TestVolumeFog(Graphics.GetDevice(), *List, Chain.GetExchange(), *Renderer, *Effects);
                TestShadowVolume(Graphics.GetDevice(), *List, *Resident);
                TestBombs(Graphics.GetDevice(), *List, Chain.GetExchange(), *Renderer);
                TestFurBlur(Graphics.GetDevice(), *List, Chain.GetExchange(), *Renderer, *Effects, *Resident);
                TestGlitch(Chain, Graphics.GetDevice(), *List);
                TestColorFilter(Chain, Graphics.GetDevice(), *List);
                TestDepthOfField(Chain, Graphics.GetDevice(), *List);
                TestLightShafts(Chain);
                TestLightStreaks(Chain);
                TestHeatShimmer(Chain);
                TestFeedbackBlur(Chain);
                TestDirectionBlur(Chain);
                TestDiffusion(Chain);
            }

            tp::gx::GxCentral::GetInstance().Finalize();
        }

        CHECK(Graphics.GetDevice().ReportDebugMessages() == 0);
    }

    Graphics.Finalize();
    DestroyWindow(Desc.m_Swapchain.m_hWindow);
}

int main(int Count, char** Arguments)
{
    setvbuf(stdout, nullptr, _IONBF, 0); // a crash must not swallow what was found before it

    Device Owner;

    if (!Owner.Initialize(true))
    {
        printf("rhi_tests: no Direct3D 11 device\n");
        return 1;
    }

    const RefPtr<CommandList> List = Owner.CreateCommandList(kListSize);
    TestCompute(Owner, *List);
    TestDraw(Owner, *List);
    TestExchange(Owner, *List);
    TestGpuTime(Owner, *List);
    TestEventTimer(Owner, *List);
    TestDynamicResolution();
    TestLamps();
    TestLightingVariants(Owner);
    TestSunCascades();
    TestTextureSky();
    TestDisplayMap();
    TestPicturePlace();
    TestTextures(Owner, *List);
    TestTextureBoxes(Owner, *List);
    TestUploadsOfAFrame(Owner, *List);
    TestEffectConstants();
    TestKeyCurve();
    TestColorMatrix();
    TestFocusConstants();
    TestLightConstants();
    CHECK(Owner.ReportDebugMessages() == 0);

    if (Count > 1)
    {
        TestWithGame(Arguments[1]);
    }

    printf("rhi_tests: %u failures\n", s_FailureCount);

    return s_FailureCount == 0 ? 0 : 1;
}
