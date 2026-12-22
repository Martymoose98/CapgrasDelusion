#include "libtp/gx/DisplayMapPass.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

static constexpr float kNitsToScreen = 0.01f;     // 0x140D4F030 (read): 100 nits are 1
static constexpr float kHdrBaseLuminance = 2.0f;  // 0x140D4F098 (read)
static constexpr float kSmallestStep = 0.001f;    // 0x140ABDC10 (read)
static constexpr float kSmallestCurve = 0.00001f; // in 0x1408781D0 (read)

// ---- The constants -------------------------------------------------------------------------------------------------

uint32_t DisplayMapPass::GetPermutation(const PfxSettings& Settings) noexcept
{
    static constexpr uint32_t kKindCount = 4;
    static constexpr uint32_t kOutputCount = 3;
    static constexpr uint32_t kStepCount = 4; // encoded or not, in the colours of Rec. 2020 or not

    const DisplayMapSetting& Map = Settings.m_DisplayMap;
    const uint32_t Kind = static_cast<uint32_t>(Map.m_Kind) + (Settings.m_Gradient.m_bEnabled != 0 ? kKindCount : 0);
    const uint32_t Encodes = Map.m_EncodeStep == DisplayStep::InDisplayMap ? 1 : 0;
    const uint32_t ConvertsGamut = Map.m_GamutStep == DisplayStep::InDisplayMap ? 2 : 0;

    return (Kind * kOutputCount + static_cast<uint32_t>(Settings.m_Output)) * kStepCount + Encodes + ConvertsGamut;
}

CbTonemap DisplayMapPass::MakeTonemap(const PfxSettings& Settings, const DisplayRange& Range) noexcept
{
    const DisplayMapSetting& Map = Settings.m_DisplayMap;
    CbTonemap Result;
    Result.m_Exposure = Map.m_Exposure;
    Result.m_UserGamma = Settings.m_UserGamma;
    Result.m_MinLuminance = Range.m_Darkest * kNitsToScreen;

    if (Settings.m_Output == DisplayOutput::Srgb)
    {
        Result.m_MinLuminance = std::clamp(Result.m_MinLuminance, 0.0f, 1.0f);
    }
    else
    {
        Result.m_MaxLuminance = Range.m_Brightest * kNitsToScreen;
        Result.m_BaseLuminance = kHdrBaseLuminance;
    }

    if (Map.m_Kind == DisplayMapKind::GranTurismo)
    {
        Result.m_Contrast = Map.m_Contrast;
        Result.m_MidStart = Map.m_MidStart;
        Result.m_MidLength = Map.m_MidLength;
        Result.m_Toe = Map.m_Toe;
        Result.m_ToeOffset = Map.m_ToeOffset;
    }
    else if (Map.m_Kind == DisplayMapKind::Inui)
    {
        // The curve is m / (1 + (x * s)^-a). Behind the light at which it reaches a half, another one with the same slope there takes over.
        const float A = Map.m_InuiA;
        const float M = Map.m_InuiM;
        const float S = Map.m_InuiS;
        const float Branch = std::pow(M + M - 1.0f, -1.0f / A) / S;
        const float Power = std::pow(Branch * S, A);
        const float Sum = Power + 1.0f;

        Result.m_InuiA = A;
        Result.m_InuiM = M;
        Result.m_InuiS = S;
        Result.m_InuiBranch = Branch;
        Result.m_InuiSlope = A * M * Power / (Sum * Branch * Sum);
    }

    return Result;
}

CbFourPointToneCurve DisplayMapPass::MakeFourPointCurve(const DisplayMapSetting& Setting) noexcept
{
    // Every point lies at least a little behind the one before it, in both directions.
    float X[DisplayMapSetting::kPointCount];
    float Y[DisplayMapSetting::kPointCount];

    for (uint32_t Index = 0; Index < DisplayMapSetting::kPointCount; ++Index)
    {
        X[Index] = std::max(Setting.m_Points[Index][0], Index == 0 ? 0.0f : X[Index - 1] + kSmallestStep);
        Y[Index] = std::max(Setting.m_Points[Index][1], Index == 0 ? 0.0f : Y[Index - 1] + kSmallestStep);
    }

    struct Hyperbola
    {
        float m_OffsetX;
        float m_OffsetY;
        float m_Mul;
    };

    // Through the end of the straight line, with its slope, and through a second point that lies Width and Height away from it.
    const float Grad = (Y[1] - Y[0]) / (X[1] - X[0]);
    const auto MakeHyperbola = [Grad](float Width, float Height, float EndX, float EndY, float Side) -> Hyperbola
    {
        const float Rise = Width * Grad;
        const float Mul = std::max((Rise - Height) * (Rise - Height) / (Rise * Width * Height * Height), kSmallestCurve);

        return { std::sqrt(1.0f / (Mul * Grad)) * Side - EndX, std::sqrt(Grad / Mul) * Side + EndY, Mul };
    };

    // On which side of the line the curve bends: a toe that starts above it bends the other way. Retail compares the rounded quotient.
    const auto GetSide = [](float Quotient) { return std::floor(Quotient) >= 0.5f ? 1.0f : -1.0f; };

    const Hyperbola Toe = MakeHyperbola(X[0], Y[0], X[0], Y[0], GetSide(Y[0] / (X[0] * Grad)));
    const float Width = X[3] - X[1];
    const float Height = Y[3] - Y[1];
    const Hyperbola Shoulder = MakeHyperbola(Width, Height, X[1], Y[1], GetSide(Width * Grad / Height));
    const float Top = X[2] + Shoulder.m_OffsetX;

    CbFourPointToneCurve Result;
    Result.m_ToeOffsetX = Toe.m_OffsetX;
    Result.m_ToeOffsetY = Toe.m_OffsetY;
    Result.m_ToeMul = Toe.m_Mul;
    Result.m_MidStartX = X[0];
    Result.m_MidStartY = Y[0];
    Result.m_MidEndX = X[1];
    Result.m_MidEndY = Y[1];
    Result.m_MidGrad = Grad;
    Result.m_ShoulderOffsetX = Shoulder.m_OffsetX;
    Result.m_ShoulderOffsetY = Shoulder.m_OffsetY;
    Result.m_ShoulderMul = Shoulder.m_Mul;

    // The third point only says where the shoulder ends: from there on its tangent goes on.
    Result.m_TopStartX = X[2];
    Result.m_TopStartY = Shoulder.m_OffsetY - 1.0f / (Top * Shoulder.m_Mul);
    Result.m_TopGrad = 1.0f / (Top * Top * Shoulder.m_Mul);
    Result.m_bApplyRgbIndependent = Setting.m_bByChannel != 0 ? 1 : 0;

    return Result;
}

CbTonemapPostProcess DisplayMapPass::MakeGradient(const ScreenGradientSetting& Setting) noexcept
{
    const float X = Setting.m_Direction[0];
    const float Y = Setting.m_Direction[1];
    const float SquaredLength = X * X + Y * Y;
    const float Scale = SquaredLength > 0.0f ? 1.0f / std::sqrt(SquaredLength) : 0.0f;

    CbTonemapPostProcess Result;
    Result.m_Direction[0] = SquaredLength > 0.0f ? X * Scale : 1.0f; // no direction: to the right, 0x14130D918 (read)
    Result.m_Direction[1] = Y * Scale;
    Result.m_Offset = Setting.m_Offset;
    Result.m_InverseBandRange = 1.0f / std::max(Setting.m_BandRange, kSmallestStep);
    Result.m_Exponent = std::max(Setting.m_Exponent, 0.0f);
    Result.m_bShines = Setting.m_bShines;

    for (size_t Channel = 0; Channel < std::size(Result.m_Color); ++Channel)
    {
        Result.m_Color[Channel] = std::clamp(Setting.m_Color[Channel], 0.0f, 1.0f);
    }

    return Result;
}

// ---- The pass ------------------------------------------------------------------------------------------------------

bool DisplayMapPass::Initialize(PfxSystem& Owner)
{
    static constexpr uint32_t kVersions = PfxSystem::kFramesInFlight;

    rhi::Device& Device = Owner.GetDevice();
    m_Tonemap = Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(CbTonemap), kVersions });
    m_FourPointCurve = Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(CbFourPointToneCurve), kVersions });
    m_Gradient = Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(CbTonemapPostProcess), kVersions });

    return m_Tonemap && m_FourPointCurve && m_Gradient;
}

void DisplayMapPass::Finalize(void)
{
    m_Programs = {};
    m_Tonemap.Reset();
    m_FourPointCurve.Reset();
    m_Gradient.Reset();
}

void DisplayMapPass::Execute(PfxSystem& Owner, rhi::CommandList& Commands)
{
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    rhi::Device& Device = Owner.GetDevice();
    const PfxSettings& Settings = Owner.GetSettings();
    const uint32_t FrameSlot = Owner.GetFrameSlot();
    const uint32_t Permutation = GetPermutation(Settings);
    rs::ScreenProgram& Program = m_Programs[Permutation];

    if (!Program.m_State)
    {
        char Name[64];
        snprintf(Name, sizeof(Name), "pfx_displaymap_p.%u.shbin", Permutation);

        if (!Owner.CreateProgram(Program, Name))
        {
            return;
        }
    }

    const CbTonemap Tonemap = MakeTonemap(Settings, Owner.GetDisplayRange());
    const CbFourPointToneCurve Curve = MakeFourPointCurve(Settings.m_DisplayMap);
    const CbTonemapPostProcess Gradient = MakeGradient(Settings.m_Gradient);
    memcpy(m_Tonemap->GetMemory(FrameSlot), &Tonemap, sizeof(Tonemap));
    memcpy(m_FourPointCurve->GetMemory(FrameSlot), &Curve, sizeof(Curve));
    memcpy(m_Gradient->GetMemory(FrameSlot), &Gradient, sizeof(Gradient));

    // Retail also fills a CbCasConst for sharpening, which none of the 96 shaders has.
    const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
    Set->SetTexture("tex_Color", m_Inputs[0]->m_View, GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp));
    Set->SetConstants("CbTonemap", Device.CreateConstantBufferView(*m_Tonemap, FrameSlot));
    Set->SetConstants("CbFourPointToneCurve", Device.CreateConstantBufferView(*m_FourPointCurve, FrameSlot));
    Set->SetConstants("CbTonemapPostProcess", Device.CreateConstantBufferView(*m_Gradient, FrameSlot));

    Commands.BeginEvent(L"DisplayMap");
    Owner.GetOutput().Begin(Commands);
    Program.Draw(Commands, *Set, Owner.GetTriangle());
    Commands.EndRenderPass();
    Commands.EndEvent();
}

} // namespace tp::gx
