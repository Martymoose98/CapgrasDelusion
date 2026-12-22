/**
 * @brief Checks of tp::rhi on a real device: what is recorded on one side has to come back from the GPU on the other. Ours. Needs no game
 * files.
 */

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <numbers>
#include <numeric>
#include <vector>

#include <d3dcompiler.h>

#include "libtp/rhi/Device.h"
#include "libtp/rs/PassGroupLighting.h"
#include "libtp/rs/PassLighting.h"
#include "libtp/rs/ShadowCascades.h"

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

        const std::vector<uint32_t> Result = ReadNumbers(Owner, List, *Seen);
        CHECK(Result[0] == (IsDepth ? 250u : 500u) && Result[1] == (IsDepth ? 1000u : 0u));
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

int main(void)
{
    Device Owner;

    if (!Owner.Initialize(true))
    {
        printf("rhi_tests: no Direct3D 11 device\n");
        return 1;
    }

    const RefPtr<CommandList> List = Owner.CreateCommandList(kListSize);
    TestCompute(Owner, *List);
    TestDraw(Owner, *List);
    TestLamps();
    TestLightingVariants(Owner);
    TestSunCascades();
    CHECK(Owner.ReportDebugMessages() == 0);
    printf("rhi_tests: %u failures\n", s_FailureCount);

    return s_FailureCount == 0 ? 0 : 1;
}
