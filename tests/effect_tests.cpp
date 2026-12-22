/**
 * @brief Checks of the effects (tp::effect_lib) that need no game files: the numbers they draw, their curves, and a small file of our own
 * whose particles go where a sheet of paper says. Ours. A failed check prints its line; the exit code is the number of failures.
 */
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <span>
#include <vector>

#include "libtp/effect_lib/CEffectMan.h"
#include "libtp/effect_lib/EffectCurve.h"
#include "libtp/effect_lib/EffectRandom.h"
#include "libtp/effect_lib/SimplexNoise.h"
#include "libtp/eft/ResEfd.h"
#include "libtp/res/Kpk.h"
#include "libtp/rs/EffectSpriteDrawer.h"

using namespace tp;
using effect_lib::CEffect;
using effect_lib::CEffectMan;
using effect_lib::CParticleStatus;
using effect_lib::CurvePlace;
using effect_lib::EffectDrawLists;
using effect_lib::EffectVertex;
using eft::EffectRecord;
using eft::EmitterRecord;
using eft::ParticleRecord;

static int32_t s_Failures = 0;

#define CHECK(Condition) Check((Condition), #Condition, __LINE__)

static void Check(bool Passed, const char* Condition, int32_t Line)
{
    if (!Passed)
    {
        printf("line %d: %s\n", Line, Condition);
        ++s_Failures;
    }
}

static bool IsNear(float Left, float Right, float Tolerance = 1e-4f)
{
    return std::fabs(Left - Right) <= Tolerance;
}

/** @brief The records of a file with one effect, one emitter and one particle, all of which mean "nothing special". */
struct SmallFile
{
    static constexpr uint32_t kPartCount = 8;

    EffectRecord m_Effect = {};
    EmitterRecord m_Emitter = {};
    ParticleRecord m_Particle = {};
    std::vector<eft::CurveRecord> m_Curves;

    SmallFile(void)
    {
        std::fill(std::begin(m_Effect.m_Emitters), std::end(m_Effect.m_Emitters), -1);
        m_Effect.m_Emitters[0] = 0;
        m_Effect.m_Length = 100.0f;
        m_Effect.m_bLoops = 1;

        m_Emitter.m_Life = 100.0f;
        m_Emitter.m_Count = 1;
        m_Emitter.m_MaxCount = 32;
        m_Emitter.m_Width = 1.0f;
        m_Emitter.m_Height = 2.0f;
        m_Emitter.m_EmitterFacing = -1;

        // Every number of a curve, a table or an animation is -1 for none.
        for (int32_t* Number = &m_Emitter.m_CountCurve; Number <= &m_Emitter.m_BirthAnimation; ++Number)
        {
            *Number = -1;
        }

        m_Emitter.m_Textures[0] = 0;
        m_Emitter.m_FacingCurve = -1;
        m_Emitter.m_TakenOpacityCurve = -1;

        m_Particle.m_Blend = ParticleRecord::Blend_Alpha;
        m_Particle.m_DepthTest = ParticleRecord::DepthTest_InFront;
        m_Particle.m_Color = { 0.5f, 0.25f, 1.0f, 1.0f };
        std::fill(std::begin(m_Particle.m_ChildEffects), std::end(m_Particle.m_ChildEffects), -1);
        m_Particle.m_Colors = -1;
        m_Particle.m_OpacityCurve = -1;
        m_Particle.m_BrightnessCurve = -1;
        std::fill(std::begin(m_Particle.m_SizeCurves), std::end(m_Particle.m_SizeCurves), -1);
        std::fill(std::begin(m_Particle.m_SpeedCurves), std::end(m_Particle.m_SpeedCurves), ParticleRecord::kNoSpeedCurves);
        m_Particle.m_TurningCurve = -1;
        m_Particle.m_TurbulenceCurve = -1;
    }

    /** @brief The bytes of the .efd: a KPK whose tables begin with "CTFd". */
    std::vector<uint8_t> Write(void) const
    {
        static constexpr char kEffectName[32] = "small";
        static constexpr char kTextureName[64] = "dot";
        const uint32_t One = 1;

        std::vector<uint8_t> Parts[kPartCount];
        AddTable(Parts[0], &m_Effect, 1);
        AddTable(Parts[1], &m_Emitter, 1);
        AddTable(Parts[2], &m_Particle, 1);
        AddTable(Parts[3], m_Curves.data(), static_cast<uint32_t>(m_Curves.size()));
        Add(Parts[5], &One, sizeof(One));
        Add(Parts[5], kTextureName, sizeof(kTextureName));
        Add(Parts[7], &One, sizeof(One));
        Add(Parts[7], kEffectName, sizeof(kEffectName));

        const res::KpkHeader Header = { { 'K', 'P' }, res::KpkHeader::kNarrow, 0x7F, kPartCount, 137 };
        uint32_t Tables[2 * kPartCount + 1] = {}; // places, sizes, and the length of a name
        uint32_t End = sizeof(Header) + sizeof(Tables);

        for (uint32_t Index = 0; Index < kPartCount; ++Index)
        {
            Tables[Index] = Parts[Index].empty() ? 0 : End;
            Tables[kPartCount + Index] = static_cast<uint32_t>(Parts[Index].size());
            End += static_cast<uint32_t>(Parts[Index].size());
        }

        std::vector<uint8_t> File;
        Add(File, &Header, sizeof(Header));
        Add(File, Tables, sizeof(Tables));

        for (const std::vector<uint8_t>& Part : Parts)
        {
            Add(File, Part.data(), Part.size());
        }

        return File;
    }

private:
    static void Add(std::vector<uint8_t>& Target, const void* Source, size_t Size)
    {
        const auto* const First = static_cast<const uint8_t*>(Source);
        Target.insert(Target.end(), First, First + Size);
    }

    template <typename Record>
    static void AddTable(std::vector<uint8_t>& Target, const Record* Records, uint32_t Count)
    {
        const eft::EffectTableHeader Header = { { 'C', 'T', 'F', 'd' }, 0, Count, 0 };
        Add(Target, &Header, sizeof(Header));
        Add(Target, Records, Count * sizeof(Record));
    }
};

/** @brief An effect of a SmallFile at work. */
class Stage
{
public:
    explicit Stage(const SmallFile& Source, const K_MATH::CMatrix& Place = {}) : m_Bytes(Source.Write())
    {
        m_File.SetHeader(fnd::HashTextPtr("small.efd"), m_Bytes);
        m_File.Init();
        LookFrom({ 0.0f, 0.0f, 10.0f });
        m_Handle = m_Manager.Create(m_File, 0, Place);
    }

    /** @brief The camera looks along -z. */
    void LookFrom(const K_MATH::CVector& Place)
    {
        K_MATH::CMatrix View;
        View.SetColumn(K_MATH::kTranslationColumn, Place * -1.0f);
        m_Manager.SetCamera(View, K_MATH::MakeProjection(1.0f, 1.0f, 0.1f, 1000.0f), 0.1f);
    }

    /** @brief The first frame passes no time. */
    void Run(int32_t Frames, float Seconds)
    {
        for (int32_t Frame = 0; Frame < Frames; ++Frame)
        {
            m_Manager.Update(Seconds);
        }
    }

    CEffect* GetEffect(void) { return m_Manager.Find(m_Handle); }

    std::vector<CParticleStatus> GetParticles(void)
    {
        std::vector<CParticleStatus> Result;

        if (GetEffect() != nullptr)
        {
            GetEffect()->GetParts()[0]->ForEach([&Result](const CParticleStatus& Particle) { Result.push_back(Particle); });
        }

        return Result;
    }

    const EffectDrawLists& Draw(void)
    {
        m_Lists.Clear();
        m_Manager.Draw(m_Lists);

        return m_Lists;
    }

    CEffectMan& GetManager(void) { return m_Manager; }
    const eft::ResEfd& GetFile(void) const { return m_File; }

private:
    std::vector<uint8_t> m_Bytes;
    eft::ResEfd m_File;
    CEffectMan m_Manager;
    effect_lib::CEffectHandle m_Handle;
    EffectDrawLists m_Lists;
};

/** @brief The first numbers of Microsoft's rand() after srand(1), which are known everywhere. */
static void TestRandom(void)
{
    effect_lib::EffectRandom Random(1);
    static constexpr uint32_t kExpected[] = { 41, 18467, 6334, 26500, 19169, 15724, 11478, 29358 };

    for (const uint32_t Number : kExpected)
    {
        CHECK(Random.Draw() == Number);
    }

    for (int32_t Index = 0; Index < 1000; ++Index)
    {
        const float Number = Random.DrawAround(2.0f);
        CHECK(Number >= -2.0f && Number <= 2.0f);
    }
}

static void TestCurve(void)
{
    eft::CurveRecord Samples = {};

    for (uint32_t Index = 0; Index < eft::CurveRecord::kSampleCount; ++Index)
    {
        Samples.m_Values[Index] = static_cast<float>(Index * Index);
    }

    CHECK(Evaluate(Samples, CurvePlace::Make(0.0f)) == 0.0f && Evaluate(Samples, CurvePlace::Make(3.0f)) == 9.0f);
    CHECK(IsNear(Evaluate(Samples, CurvePlace::Make(3.5f)), 12.5f) && Evaluate(Samples, CurvePlace::Make(31.0f)) == 961.0f);
    CHECK(Evaluate(Samples, CurvePlace::Make(200.0f)) == 961.0f && Evaluate(Samples, CurvePlace::Make(-4.0f)) == 0.0f);
    CHECK(Evaluate(Samples, CurvePlace::Make(std::numeric_limits<float>::quiet_NaN())) == 0.0f);

    // Pairs of time and value: 0 at the start, 10 in the middle, 0 at the end.
    eft::CurveRecord Keys = { 3, { 0.0f, 0.0f, 0.5f, 10.0f, 1.0f, 0.0f } };
    CHECK(IsNear(Evaluate(Keys, CurvePlace::Make(7.75f)), 5.0f) && IsNear(Evaluate(Keys, CurvePlace::Make(15.5f)), 10.0f));
}

/** @brief What every simplex noise has: nothing at the corners of its grid, and never more than 1. */
static void TestNoise(void)
{
    CHECK(IsNear(effect_lib::GetSimplexNoise(0.0f, 0.0f, 0.0f, 0.0f), 0.0f));

    effect_lib::EffectRandom Random(5);
    float Largest = 0.0f;

    for (int32_t Index = 0; Index < 20000; ++Index)
    {
        const float X = Random.DrawAround(50.0f);
        const float Y = Random.DrawAround(50.0f);
        const float Z = Random.DrawAround(50.0f);
        const float W = Random.DrawAround(50.0f);
        const float Value = effect_lib::GetSimplexNoise(X, Y, Z, W);
        Largest = std::max(Largest, std::fabs(Value));

        CHECK(IsNear(Value, effect_lib::GetSimplexNoise(X + 1e-4f, Y, Z, W), 1e-2f));
    }

    CHECK(Largest > 0.5f && Largest <= 1.0f);
}

/** @brief The speed and the acceleration of the record, without a random part: s = v t + a t t. */
static void TestFlight(void)
{
    SmallFile File;
    File.m_Emitter.m_Speed = 3.0f; // along z
    File.m_Emitter.m_Acceleration = { 0.0f, -2.0f, 0.0f, 0.0f };
    File.m_Emitter.m_Middle = { 1.0f, 2.0f, 3.0f, 0.0f };

    Stage Test(File);
    Test.Run(1, 0.1f);
    std::vector<CParticleStatus> Particles = Test.GetParticles();
    CHECK(Particles.size() == 1);

    if (Particles.size() != 1)
    {
        return;
    }

    CHECK(Particles[0].m_Age == 0.0f && IsNear(Particles[0].m_Transform.m_Rows[2][3], 3.0f));

    // The speed of a frame is that at its end, so the way is a sum: 0.1 * 2 * (0.1 + 0.2 + ... + 1.0).
    Test.Run(10, 0.1f);
    Particles = Test.GetParticles();
    CHECK(IsNear(Particles[0].m_Age, 1.0f) && IsNear(Particles[0].m_Transform.m_Rows[0][3], 1.0f));
    CHECK(IsNear(Particles[0].m_Transform.m_Rows[1][3], 2.0f - 1.1f) && IsNear(Particles[0].m_Transform.m_Rows[2][3], 6.0f));
}

static void TestBirths(void)
{
    SmallFile File;
    File.m_Emitter.m_Count = 2;
    File.m_Emitter.m_Interval = 0.25f;
    File.m_Emitter.m_Life = 0.9f;
    File.m_Emitter.m_MaxCount = 7;

    // Two at the start and two more every quarter of a second, until there are seven; the first go after 0.9 seconds.
    Stage Test(File);
    Test.Run(1, 0.05f);
    CHECK(Test.GetParticles().size() == 2);
    Test.Run(7, 0.05f);
    CHECK(Test.GetParticles().size() == 4);
    Test.Run(9, 0.05f);
    CHECK(Test.GetParticles().size() == 7);
    Test.Run(3, 0.05f);
    CHECK(Test.GetParticles().size() == 5);

    // A stopped effect bears no more; without a time to fade it is gone at once.
    Test.GetEffect()->Stop(false);
    Test.Run(1, 0.05f);
    CHECK(Test.GetEffect() != nullptr && Test.GetEffect()->IsFinished());
    Test.Run(4, 0.05f);
    CHECK(Test.GetEffect() == nullptr && Test.GetManager().GetCount() == 0);
    CHECK(Test.GetManager().Find(Test.GetManager().Create(Test.GetFile(), 1, {})) == nullptr);
}

/** @brief The same seed gives the same, another one something else. */
static void TestSeeds(void)
{
    SmallFile File;
    File.m_Emitter.m_Count = 8;
    File.m_Emitter.m_OuterRadius = 1.0f;
    File.m_Emitter.m_Extent = { 1.0f, 1.0f, 1.0f, 0.0f };
    File.m_Emitter.m_VolumeAngles = { -3.0f, 3.0f, -3.0f, 3.0f };

    Stage First(File);
    Stage Second(File);
    First.Run(1, 0.1f);
    Second.Run(1, 0.1f);
    const std::vector<CParticleStatus> Particles = First.GetParticles();
    const std::vector<CParticleStatus> Others = Second.GetParticles();
    CHECK(Particles.size() == 8 && Others.size() == 8);

    for (size_t Index = 0; Index < std::min(Particles.size(), Others.size()); ++Index)
    {
        const effect_lib::Vector4 Place = effect_lib::GetTranslation(Particles[Index].m_Transform);
        CHECK(memcmp(&Particles[Index].m_Transform, &Others[Index].m_Transform, sizeof(K_MATH::CMatrix)) == 0);
        CHECK(effect_lib::GetLength(Place) <= 1.0001f);
        CHECK(Index == 0 || Place.m_X != effect_lib::GetTranslation(Particles[Index - 1].m_Transform).m_X);
    }
}

/** @brief A sprite seen from the side of the camera: its corners, its colour, its part of the texture. */
static void TestSprite(void)
{
    SmallFile File;
    File.m_Particle.m_Shader = static_cast<uint32_t>(effect_lib::EffectShader::Soft);
    File.m_Particle.m_TextureWidth = 0.25f;
    File.m_Particle.m_TextureHeight = 0.5f;
    File.m_Particle.m_StepU = 0.25f;
    File.m_Particle.m_StepTime = 1.0f;

    K_MATH::CMatrix Place;
    Place.SetColumn(K_MATH::kTranslationColumn, { 5.0f, 0.0f, 0.0f });
    Stage Test(File, Place);
    Test.LookFrom({ 5.0f, 0.0f, 10.0f });
    Test.GetManager().SetSceneColor({ 2.0f, 2.0f, 2.0f, 1.0f });
    Test.Run(1, 0.1f);

    const effect_lib::EffectDrawList& Blended = Test.Draw().m_Blended;
    CHECK(Blended.GetRuns().size() == 1 && Blended.GetVertices().size() == 4 && Test.Draw().m_Distortion.GetRuns().empty());

    if (Blended.GetVertices().size() != 4)
    {
        return;
    }

    const EffectVertex& LeftBelow = Blended.GetVertices()[0];
    const EffectVertex& RightAbove = Blended.GetVertices()[3];
    CHECK(IsNear(LeftBelow.m_Position.m_X, 4.0f) && IsNear(LeftBelow.m_Position.m_Y, -2.0f) && IsNear(LeftBelow.m_Position.m_Z, 0.0f));
    CHECK(IsNear(RightAbove.m_Position.m_X, 6.0f) && IsNear(RightAbove.m_Position.m_Y, 2.0f));
    CHECK(IsNear(LeftBelow.m_Texture[0], 0.0f) && IsNear(LeftBelow.m_Texture[1], 0.5f) && IsNear(RightAbove.m_Texture[0], 0.25f));
    CHECK(IsNear(RightAbove.m_Texture[1], 0.0f) && IsNear(LeftBelow.m_Color.m_X, 1.0f) && IsNear(LeftBelow.m_Color.m_Z, 2.0f));
    CHECK(Blended.GetRuns()[0].m_Kind.m_Textures[0] == 0 && Blended.GetRuns()[0].m_QuadCount == 1);

    // After five seconds it shows the second picture of the second row.
    Test.Run(50, 0.1f);
    const EffectVertex& Later = Test.Draw().m_Blended.GetVertices()[0];
    CHECK(IsNear(Later.m_Texture[0], 0.25f, 1e-3f) && IsNear(Later.m_Texture[1], 1.0f));
}

/** @brief What is not in the picture is not drawn, if the effect says so; and it goes from far to near. */
static void TestOrder(void)
{
    SmallFile File;
    File.m_Effect.m_OutOfView = EffectRecord::Unseen_NotDrawn;
    File.m_Effect.m_Radius = 1.0f;
    File.m_Emitter.m_Count = 12;
    File.m_Emitter.m_OuterRadius = 4.0f;
    File.m_Emitter.m_Extent = { 1.0f, 1.0f, 1.0f, 0.0f };
    File.m_Emitter.m_VolumeAngles = { -3.0f, 3.0f, -3.0f, 3.0f };
    File.m_Emitter.m_SortCount = 100;

    Stage Test(File);
    Test.Run(1, 0.1f);
    const std::span<const EffectVertex> Vertices = Test.Draw().m_Blended.GetVertices();
    CHECK(Vertices.size() == 48);

    const auto GetDistance = [](const EffectVertex& Vertex)
    { return effect_lib::GetLength(Vertex.m_Middle - effect_lib::Vector4{ 0.0f, 0.0f, 10.0f, 1.0f }); };

    for (size_t Index = 4; Index < Vertices.size(); Index += 4)
    {
        CHECK(GetDistance(Vertices[Index]) <= GetDistance(Vertices[Index - 4]));
    }

    // Only the first three are put in order: the three farthest.
    float Third = GetDistance(Vertices[8]);
    File.m_Emitter.m_SortCount = 3;
    Stage Partly(File);
    Partly.Run(1, 0.1f);
    CHECK(Partly.Draw().m_Blended.GetVertices().size() == 48 && GetDistance(Partly.Draw().m_Blended.GetVertices()[8]) == Third);

    Test.LookFrom({ 0.0f, 0.0f, -10.0f });
    CHECK(Test.Draw().m_Blended.GetVertices().empty());
    Test.LookFrom({ 12.0f, 0.0f, 10.0f });
    CHECK(Test.Draw().m_Blended.GetVertices().empty());

    File.m_Effect.m_FarAway = EffectRecord::Unseen_NotDrawn;
    File.m_Effect.m_SquaredDistance = 81.0f;
    Stage Far(File);
    Far.Run(1, 0.1f);
    CHECK(Far.Draw().m_Blended.GetVertices().empty());
    Far.LookFrom({ 0.0f, 0.0f, 8.0f });
    CHECK(!Far.Draw().m_Blended.GetVertices().empty());
}

/** @brief A particle starts an effect after a quarter of a second, here the same one again, whose particle does the same. */
static void TestChildren(void)
{
    SmallFile File;
    File.m_Emitter.m_Speed = 1.0f;
    File.m_Particle.m_ChildEffects[0] = 0;
    File.m_Particle.m_ChildDelays[0] = 0.25f;

    Stage Test(File);
    Test.Run(3, 0.1f);
    CHECK(Test.GetManager().GetCount() == 1);
    Test.Run(1, 0.1f);
    CHECK(Test.GetManager().GetCount() == 2);
    Test.Run(3, 0.1f);
    CHECK(Test.GetManager().GetCount() == 3);

    // It starts where the particle is by then, 0.3 metres along z.
    std::vector<float> Places;
    Test.GetManager().ForEach([&Places](const CEffect& Effect) { Places.push_back(Effect.GetTransform().m_Rows[2][3]); });
    CHECK(Places.size() == 3 && IsNear(Places[0], 0.0f) && IsNear(Places[1], 0.3f) && IsNear(Places[2], 0.6f));
}

static void TestModel(void)
{
    SmallFile File;
    File.m_Particle.m_Kind = ParticleRecord::Kind_Model;
    File.m_Particle.m_Facing = ParticleRecord::Facing_Space;
    File.m_Particle.m_Size[0] = 2.0f;
    File.m_Particle.m_Size[1] = 3.0f;
    File.m_Particle.m_Size[2] = 4.0f;
    File.m_Emitter.m_Middle = { 1.0f, 0.0f, 0.0f, 0.0f };
    strcpy_s(File.m_Particle.m_MeshName, "msh_cube");

    Stage Test(File);
    Test.Run(1, 0.1f);
    const EffectDrawLists& Lists = Test.Draw();
    CHECK(Lists.m_Models.size() == 1 && Lists.m_Blended.GetVertices().empty());

    if (Lists.m_Models.size() == 1)
    {
        const float(&Rows)[4][4] = Lists.m_Models[0].m_World.m_Rows;
        CHECK(strcmp(Lists.m_Models[0].m_MeshName, "msh_cube") == 0 && Rows[0][3] == 1.0f);
        CHECK(IsNear(Rows[0][0], 2.0f) && IsNear(Rows[1][1], 3.0f) && IsNear(Rows[2][2], 4.0f) && IsNear(Rows[0][1], 0.0f));
    }

    // The scene decides about a mesh, even if the effect has left the picture; a sprite is gone with it.
    File.m_Effect.m_OutOfView = EffectRecord::Unseen_NotDrawn;
    Stage Aside(File);
    Aside.LookFrom({ 1000.0f, 0.0f, 10.0f });
    Aside.Run(1, 0.1f);
    CHECK(Aside.GetEffect() != nullptr && !Aside.GetEffect()->IsSeen() && Aside.Draw().m_Models.size() == 1);

    // Drawing bears a mesh that faces the camera, if it is due and the last frame came too early for it; one that stands in space waits.
    File.m_Effect.m_OutOfView = EffectRecord::Unseen_Drawn;
    File.m_Emitter.m_Delay = 0.15f;

    for (const bool bFacesCamera : { true, false })
    {
        File.m_Particle.m_Facing = bFacesCamera ? ParticleRecord::Facing_Camera : ParticleRecord::Facing_Space;
        Stage Due(File);
        Due.Run(3, 0.1f);
        CHECK(Due.GetParticles().empty() && Due.Draw().m_Models.size() == (bFacesCamera ? 1u : 0u));
    }

    File.m_Emitter.m_Delay = 0.0f;

    // Without a mesh it is not even born.
    File.m_Particle.m_MeshName[0] = '\0';
    Stage Nameless(File);
    Nameless.Run(1, 0.1f);
    CHECK(Nameless.Draw().m_Models.empty() && Nameless.GetParticles().empty());
}

/** @brief A lamp that takes a second to get bright and is gone after two. */
static void TestLight(void)
{
    SmallFile File;
    File.m_Effect.m_bLights = 1;
    File.m_Emitter.m_Middle = { 0.0f, 1.0f, 0.0f, 0.0f };
    File.m_Emitter.m_LightLength = 2.0f;
    File.m_Emitter.m_LightIntensity = 10.0f;
    File.m_Emitter.m_LightRange = 3.0f;
    File.m_Emitter.m_LightFadeIn = 1.0f;
    File.m_Emitter.m_LightColors = -1;
    File.m_Emitter.m_LightIntensityCurve = -1;
    File.m_Emitter.m_LightRangeCurve = -1;

    Stage Test(File);
    Test.GetEffect()->SetScale({ 2.0f, 2.0f, 2.0f, 2.0f });
    Test.Run(6, 0.1f);
    const std::vector<effect_lib::EffectLight> Lights = Test.Draw().m_Lights;
    CHECK(Lights.size() == 1);

    if (Lights.size() == 1)
    {
        CHECK(IsNear(Lights[0].m_Intensity, 5.0f) && IsNear(Lights[0].m_Range, 6.0f) && IsNear(Lights[0].m_Position.m_Y, 2.0f));
        CHECK(Lights[0].m_Color.m_X == 1.0f);
    }

    Test.Run(10, 0.1f);
    CHECK(Test.Draw().m_Lights.size() == 1 && IsNear(Test.Draw().m_Lights[0].m_Intensity, 10.0f));
    Test.Run(8, 0.1f);
    CHECK(Test.Draw().m_Lights.empty());
}

/** @brief What the shader makes of a channel of the light, for a surface that looks along Normal. */
static float Shade(const effect_lib::EffectHarmonicConstants& Light, uint32_t Channel, const effect_lib::Vector4& Normal)
{
    const float X = -Normal.m_X;
    const float Y = -Normal.m_Y;
    const float Z = -Normal.m_Z;
    const float(&A)[4] = Light.m_A[Channel];
    const float(&B)[4] = Light.m_B[Channel];

    return A[0] * X + A[1] * Y + A[2] * Z + A[3] + B[0] * Y * X + B[1] * Z * Y + B[2] * Z * Z + B[3] * X * Z +
           Light.m_C[Channel] * (X * X - Y * Y);
}

/** @brief A light from one side gives its colour to what faces it and next to nothing to what looks away; one from everywhere is even. */
static void TestHarmonics(void)
{
    using effect_lib::EffectHarmonicConstants;
    using effect_lib::EffectHarmonics;

    static constexpr float kBehind = 1.0f / 17.0f; // what the nine functions leave of 0
    const effect_lib::Vector4 Color = { 2.0f, 3.0f, 4.0f, 1.0f };

    const effect_lib::Vector4 Ways[] = { { 0.0f, 1.0f, 0.0f, 0.0f }, { 0.6f, 0.0f, -0.8f, 0.0f }, { 0.48f, -0.64f, 0.6f, 0.0f } };

    for (const effect_lib::Vector4& ToLight : Ways)
    {
        const auto Light = EffectHarmonicConstants::Make(EffectHarmonics::MakeDirectional(ToLight, Color), 0.5f);
        CHECK(IsNear(Shade(Light, 0, ToLight), 1.0f) && IsNear(Shade(Light, 1, ToLight), 1.5f) && IsNear(Shade(Light, 2, ToLight), 2.0f));
        CHECK(IsNear(Shade(Light, 0, ToLight * -1.0f), kBehind));
    }

    const auto Everywhere = EffectHarmonicConstants::Make(EffectHarmonics::MakeConstant(Color), 1.0f);
    CHECK(IsNear(Shade(Everywhere, 2, { 0.0f, 0.0f, 1.0f, 0.0f }), 4.0f) && IsNear(Shade(Everywhere, 2, { 0.6f, 0.8f, 0.0f, 0.0f }), 4.0f));
}

/** @brief The corners of a lit sprite look away from its middle, and one switch says where the sun's shadow comes from. */
static void TestLitSprite(void)
{
    SmallFile File;
    File.m_Particle.m_Shader = static_cast<uint32_t>(effect_lib::EffectShader::Lit);
    File.m_Particle.m_Facing = ParticleRecord::Facing_Space;
    File.m_Particle.m_NormalX = std::asin(0.6f);
    File.m_Particle.m_bMiddleNegative = 1;

    Stage Test(File);
    Test.Run(1, 0.1f);
    const auto Corners = Test.Draw().m_Blended.GetVertices();
    CHECK(Corners.size() == effect_lib::EffectDrawList::kCornerCount);

    if (Corners.size() == effect_lib::EffectDrawList::kCornerCount)
    {
        // Left below, left above, right below, right above.
        const float Heights[] = { -0.6f, 0.6f, -0.6f, 0.6f };

        for (size_t Index = 0; Index < Corners.size(); ++Index)
        {
            const float(&Normal)[3] = Corners[Index].m_Detail;
            CHECK(IsNear(Normal[0], 0.0f) && IsNear(Normal[1], Heights[Index]) && IsNear(Normal[2], 0.8f));
            CHECK(Corners[Index].m_Middle.m_W == -1.0f);
        }
    }
}

/** @brief A picture that flows begins again after each of its cycles. */
static void TestFlow(void)
{
    static constexpr float kStep = 0.1f;

    SmallFile File;
    File.m_Particle.m_Shader = static_cast<uint32_t>(effect_lib::EffectShader::Flow);
    File.m_Particle.m_CycleLength = 0.4f;
    File.m_Particle.m_CycleStrength = 0.25f;

    Stage Test(File);
    Test.Run(1, kStep);
    float Phase = -1.0f;
    int32_t Restarts = 0;

    for (int32_t Step = 0; Step < 8; ++Step)
    {
        const auto Corners = Test.Draw().m_Blended.GetVertices();
        CHECK(Corners.size() == effect_lib::EffectDrawList::kCornerCount);

        if (Corners.empty())
        {
            return;
        }

        const float Next = Corners[0].m_Detail[0];
        CHECK(Next >= 0.0f && Next < 1.0f && IsNear(Corners[3].m_Detail[0], Next) && IsNear(Corners[0].m_Detail[1], 0.25f));

        if (Phase >= 0.0f)
        {
            const float Change = Next - Phase;
            Restarts += Change < 0.0f ? 1 : 0;
            CHECK(IsNear(Change < 0.0f ? Change + 1.0f : Change, 0.25f));
        }

        Phase = Next;
        Test.Run(1, kStep);
    }

    CHECK(Restarts >= 1);
}

/** @brief Two pictures in the light need both the normal and the next picture; a texture with normals wants the axes of the sprite. */
static void TestLitPictures(void)
{
    using effect_lib::EffectShader;

    const auto Show = [](EffectShader Shader)
    {
        SmallFile File;
        File.m_Particle.m_Shader = static_cast<uint32_t>(Shader);
        File.m_Particle.m_Facing = ParticleRecord::Facing_Space;
        File.m_Particle.m_NormalX = std::asin(0.6f);

        Stage Test(File);
        Test.Run(1, 0.1f);
        const auto Corners = Test.Draw().m_Blended.GetVertices();

        return std::vector<EffectVertex>(Corners.begin(), Corners.end());
    };

    const std::vector<EffectVertex> Blended = Show(EffectShader::SoftBlended);
    const std::vector<EffectVertex> Lit = Show(EffectShader::Lit);
    const std::vector<EffectVertex> Both = Show(EffectShader::BlendedLit);
    const std::vector<EffectVertex> Mapped = Show(EffectShader::MappedLit);
    CHECK(Blended.size() == effect_lib::EffectDrawList::kCornerCount && Lit.size() == Blended.size() && Both.size() == Blended.size() &&
          Mapped.size() == Blended.size());

    for (size_t Index = 0; Index < std::min({ Blended.size(), Lit.size(), Both.size(), Mapped.size() }); ++Index)
    {
        CHECK(std::ranges::equal(Both[Index].m_Tangent, Blended[Index].m_Detail));
        CHECK(std::ranges::equal(Both[Index].m_Detail, Lit[Index].m_Detail));

        const float(&Normal)[3] = Mapped[Index].m_Detail;
        const float(&Tangent)[3] = Mapped[Index].m_Tangent;
        CHECK(IsNear(Normal[0], 0.0f) && IsNear(Normal[1], 0.0f) && IsNear(Normal[2], 1.0f));
        CHECK(IsNear(Tangent[0], 1.0f) && IsNear(Tangent[1], 0.0f) && IsNear(Tangent[2], 0.0f));
    }
}

/** @brief A solid sprite is lit on the side that one sees, whichever it is: SolidMain turns the normal of what counts as the front. */
static void TestSolidFaces(void)
{
    SmallFile File;
    File.m_Particle.m_Shader = static_cast<uint32_t>(effect_lib::EffectShader::Solid);
    File.m_Particle.m_Facing = ParticleRecord::Facing_Space;

    Stage Test(File);
    Test.Run(1, 0.1f);
    const auto Corners = Test.Draw().m_GBuffer.GetVertices();
    CHECK(Corners.size() == effect_lib::EffectDrawList::kCornerCount);

    if (Corners.size() != effect_lib::EffectDrawList::kCornerCount)
    {
        return;
    }

    const effect_lib::Vector4 Turning = effect_lib::Cross(Corners[1].m_Position - Corners[0].m_Position,
                                                          Corners[2].m_Position - Corners[0].m_Position);
    const bool FrontIsCounterClockwise = rs::EffectSpriteDrawer::MakeState({}, 1).m_bFrontCounterClockwise;

    for (const float Viewer : { 1.0f, -1.0f })
    {
        const bool IsCounterClockwise = Turning.m_Z * Viewer > 0.0f;
        const bool IsFront = IsCounterClockwise == FrontIsCounterClockwise;
        const float Normal = Corners[0].m_Detail[2] * (IsFront ? -1.0f : 1.0f);
        CHECK(Normal * Viewer > 0.0f);
    }
}

/** @brief The cushion turns with the sprite on the screen; only that of Facing_CameraLit stands as the particle does. */
static void TestLitFacing(void)
{
    SmallFile File;
    File.m_Particle.m_Shader = static_cast<uint32_t>(effect_lib::EffectShader::Lit);
    File.m_Particle.m_Facing = ParticleRecord::Facing_CameraSpeed;
    File.m_Particle.m_NormalX = std::asin(0.6f);
    File.m_Emitter.m_Acceleration = { 1.0f, 0.0f, 0.0f, 0.0f };

    Stage Flying(File);
    Flying.Run(2, 0.1f);
    const std::span<const EffectVertex> Along = Flying.Draw().m_Blended.GetVertices();
    CHECK(Along.size() == effect_lib::EffectDrawList::kCornerCount);

    if (Along.size() == effect_lib::EffectDrawList::kCornerCount)
    {
        // It flies to the right, so its upper corners are there.
        CHECK(IsNear(Along[1].m_Position.m_X - Along[0].m_Position.m_X, 4.0f));
        CHECK(IsNear(Along[0].m_Detail[0], -0.6f) && IsNear(Along[1].m_Detail[0], 0.6f) && IsNear(Along[1].m_Detail[2], 0.8f));
    }

    // An effect whose z looks along x.
    K_MATH::CMatrix Turned;
    Turned.SetColumn(0, { 0.0f, 0.0f, -1.0f });
    Turned.SetColumn(2, { 1.0f, 0.0f, 0.0f });
    File.m_Particle.m_Facing = ParticleRecord::Facing_CameraLit;
    File.m_Emitter.m_Acceleration = {};

    Stage Standing(File, Turned);
    Standing.Run(1, 0.1f);
    const std::span<const EffectVertex> Own = Standing.Draw().m_Blended.GetVertices();
    CHECK(Own.size() == effect_lib::EffectDrawList::kCornerCount);

    if (Own.size() == effect_lib::EffectDrawList::kCornerCount)
    {
        CHECK(IsNear(Own[1].m_Position.m_Z, 0.0f) && IsNear(Own[1].m_Detail[0], 0.8f) && IsNear(Own[1].m_Detail[2], 0.0f));
    }
}

/** @brief A sprite about its own axis keeps that upright, and shows its face however the effect was turned about it. */
static void TestAxisFacing(void)
{
    SmallFile File;
    File.m_Particle.m_Facing = ParticleRecord::Facing_SpaceAxis;

    for (const float Angle : { -2.0f, 0.0f, 0.7f, 3.0f })
    {
        // An effect whose z looks up.
        K_MATH::CMatrix Upright;
        Upright.SetColumn(0, { std::cos(Angle), 0.0f, -std::sin(Angle) });
        Upright.SetColumn(1, { -std::sin(Angle), 0.0f, -std::cos(Angle) });
        Upright.SetColumn(2, { 0.0f, 1.0f, 0.0f });

        Stage Test(File, Upright);
        Test.Run(1, 0.1f);
        const std::span<const EffectVertex> Corners = Test.Draw().m_Blended.GetVertices();
        CHECK(Corners.size() == effect_lib::EffectDrawList::kCornerCount);

        if (Corners.size() == effect_lib::EffectDrawList::kCornerCount)
        {
            const effect_lib::Vector4 Up = Corners[1].m_Position - Corners[0].m_Position;
            const effect_lib::Vector4 Side = Corners[2].m_Position - Corners[0].m_Position;
            CHECK(IsNear(std::fabs(Up.m_Y), 4.0f) && IsNear(Up.m_X, 0.0f) && IsNear(Up.m_Z, 0.0f));
            CHECK(IsNear(std::fabs(Side.m_X), 2.0f) && IsNear(Side.m_Y, 0.0f) && IsNear(Side.m_Z, 0.0f));
        }
    }
}

/** @brief Births that are due more often than there are frames: all at once along the way of the emitter, or one a frame. */
static void TestSpreadBirths(void)
{
    SmallFile File;
    File.m_Emitter.m_Interval = 0.02f;
    File.m_Particle.m_bWorld = 1;

    for (const bool bSpreads : { false, true })
    {
        File.m_Emitter.m_bSpreadBirths = bSpreads ? 1 : 0;
        Stage Test(File);
        Test.Run(1, 0.1f);

        K_MATH::CMatrix Moved;
        Moved.SetColumn(K_MATH::kTranslationColumn, { 4.0f, 0.0f, 0.0f });
        Test.GetEffect()->SetTransform(Moved);
        const size_t Before = Test.GetParticles().size();
        Test.Run(1, 0.1f);
        std::vector<float> Places;

        for (const CParticleStatus& Particle : Test.GetParticles())
        {
            Places.push_back(Particle.m_Transform.m_Rows[0][3]);
        }

        // Late by 0.08 seconds, which is four intervals: five of them, from the last place to the new one.
        const size_t Born = Places.size() - Before;
        CHECK(bSpreads ? Born >= 4 && Born <= 5 : Born == 1);
        CHECK(IsNear(*std::max_element(Places.begin(), Places.end()), 4.0f));
        CHECK(!bSpreads || std::count_if(Places.begin(), Places.end(), [](float Place) { return Place > 0.5f && Place < 3.5f; }) >= 2);
    }
}

/** @brief Which of the five lists a sprite goes to. What fades is no longer solid, but a surface of the G-buffer stays one. */
static void TestLists(void)
{
    struct Case
    {
        effect_lib::EffectShader m_Shader;
        int32_t m_Blend;
        float m_Opacity; // of the effect
        effect_lib::EffectDrawList EffectDrawLists::*m_List;
    };

    using effect_lib::EffectShader;
    static constexpr Case kCases[] = {
        { EffectShader::Plain, ParticleRecord::Blend_None, 1.0f, &EffectDrawLists::m_Solid },
        { EffectShader::Plain, ParticleRecord::Blend_None, 0.5f, &EffectDrawLists::m_Blended },
        { EffectShader::Plain, ParticleRecord::Blend_DepthOnly, 1.0f, &EffectDrawLists::m_DepthOnly },
        { EffectShader::Distortion, ParticleRecord::Blend_Alpha, 1.0f, &EffectDrawLists::m_Distortion },
        { EffectShader::Solid, ParticleRecord::Blend_None, 0.5f, &EffectDrawLists::m_GBuffer },
    };

    for (const Case& Next : kCases)
    {
        SmallFile File;
        File.m_Particle.m_Shader = static_cast<uint32_t>(Next.m_Shader);
        File.m_Particle.m_Blend = Next.m_Blend;

        Stage Test(File);
        Test.GetEffect()->SetColor({ 1.0f, 1.0f, 1.0f, Next.m_Opacity });
        Test.Run(1, 0.1f);
        const EffectDrawLists& Lists = Test.Draw();
        size_t Quads = 0;

        for (const auto* List : { &Lists.m_DepthOnly, &Lists.m_Solid, &Lists.m_Blended, &Lists.m_Distortion, &Lists.m_GBuffer })
        {
            Quads += List->GetVertices().size() / effect_lib::EffectDrawList::kCornerCount;
        }

        CHECK(Quads == 1 && (Lists.*Next.m_List).GetRuns().size() == 1);
    }
}

/** @brief A sprite for the G-buffer has four textures, the kind of its surface, and tangents that stand at right angles to its normals. */
static void TestSurface(void)
{
    SmallFile File;
    File.m_Particle.m_Shader = static_cast<uint32_t>(effect_lib::EffectShader::Solid);
    File.m_Particle.m_Blend = ParticleRecord::Blend_None;
    File.m_Particle.m_NormalX = std::asin(0.6f);
    File.m_Emitter.m_Surface = 1;

    for (int32_t Index = 0; Index < 4; ++Index)
    {
        File.m_Emitter.m_Textures[Index] = Index;
    }

    for (size_t Index = 4; Index < std::size(File.m_Emitter.m_Textures); ++Index)
    {
        File.m_Emitter.m_Textures[Index] = -1;
    }

    Stage Test(File);
    Test.Run(1, 0.1f);
    const effect_lib::EffectDrawList& Surfaces = Test.Draw().m_GBuffer;
    CHECK(Surfaces.GetVertices().size() == effect_lib::EffectDrawList::kCornerCount && Surfaces.GetRuns().size() == 1);

    if (Surfaces.GetRuns().size() == 1)
    {
        CHECK((Surfaces.GetRuns()[0].m_Kind.m_Textures == std::array<int32_t, 4>{ 0, 1, 2, 3 }));
    }

    for (const EffectVertex& Corner : Surfaces.GetVertices())
    {
        const float(&Normal)[3] = Corner.m_Detail;
        const float(&Tangent)[3] = Corner.m_Tangent;
        CHECK(Corner.m_Middle.m_X == 11.0f && IsNear(Normal[2], 0.8f) && Tangent[0] > 0.0f);
        CHECK(IsNear(Normal[0] * Tangent[0] + Normal[1] * Tangent[1] + Normal[2] * Tangent[2], 0.0f));
    }
}

/** @brief Where a particle that begins on the x axis is after a hundredth of a second near a point that pulls. */
static float GetPulledPlace(float Start, float Strength)
{
    SmallFile File;
    File.m_Emitter.m_Middle = { Start, 0.0f, 0.0f, 0.0f };
    File.m_Emitter.m_bTurbulence = 1;
    File.m_Emitter.m_PullInnerRadius = 1.0f;
    File.m_Emitter.m_PullOuterRadius = 5.0f;
    File.m_Emitter.m_PullStrength = Strength;

    Stage Test(File);
    Test.Run(1, 0.01f);
    Test.Run(1, 0.01f);
    const std::vector<CParticleStatus> Particles = Test.GetParticles();
    CHECK(Particles.size() == 1);

    return Particles.empty() ? 0.0f : Particles[0].m_Transform.m_Rows[0][3];
}

/** @brief How far a pull that lasts has brought a particle after half a second. */
static float GetPulledWay(float FrameRate, float Kept)
{
    static constexpr float kSeconds = 0.5f;
    static constexpr float kStart = 200.0f;

    SmallFile File;
    File.m_Emitter.m_Middle = { kStart, 0.0f, 0.0f, 0.0f };
    File.m_Emitter.m_bTurbulence = 1;
    File.m_Emitter.m_TurbulenceKept = Kept;
    File.m_Emitter.m_PullInnerRadius = 1.0f;
    File.m_Emitter.m_PullOuterRadius = 5.0f;
    File.m_Emitter.m_PullStrength = 0.05f;

    Stage Test(File);
    Test.Run(static_cast<int32_t>(kSeconds * FrameRate) + 1, 1.0f / FrameRate);
    const std::vector<CParticleStatus> Particles = Test.GetParticles();

    return Particles.size() == 1 ? kStart - Particles[0].m_Transform.m_Rows[0][3] : 0.0f;
}

/** @brief The same way at any frame rate, whether the push is kept from frame to frame or not. */
static void TestPullAtAnyFrameRate(void)
{
    static constexpr float kTolerance = 0.06f; // the steps of 60 frames a second are not fine either

    for (const float Kept : { 0.0f, 0.5f, 0.9f, 1.0f })
    {
        const float Way = GetPulledWay(60.0f, Kept);
        CHECK(Way > 0.0f);

        for (const float FrameRate : { 144.0f, 240.0f })
        {
            CHECK(std::fabs(GetPulledWay(FrameRate, Kept) / Way - 1.0f) < kTolerance);
        }
    }
}

/** @brief Nothing within the inner radius, all of it from the outer one on, and the other way round for one that pushes. */
static void TestPull(void)
{
    CHECK(IsNear(GetPulledPlace(0.5f, 2.0f), 0.5f));
    CHECK(IsNear(GetPulledPlace(3.0f, 2.0f), 2.0f)); // half of 2 metres a hundredth of a second
    CHECK(IsNear(GetPulledPlace(10.0f, 2.0f), 8.0f));
    CHECK(IsNear(GetPulledPlace(3.0f, -2.0f), 4.0f));
    CHECK(IsNear(GetPulledPlace(10.0f, -2.0f), 10.0f));
}

/** @brief A stripe between two points: its quads, the colours of its edges, and that it forgets its oldest points. */
static void TestTwoPointTrace(void)
{
    static constexpr size_t kCorners = effect_lib::EffectDrawList::kCornerCount;

    SmallFile File;
    File.m_Particle.m_Kind = ParticleRecord::Kind_TwoPointTrace;
    File.m_Particle.m_StripePoints = 2.0f; // of which it keeps twice as many
    File.m_Particle.m_StripeOpacityCurve = -1;
    File.m_Particle.m_Shader = static_cast<uint32_t>(effect_lib::EffectShader::Soft);

    Stage Test(File);
    Test.GetManager().SetSceneColor({ 1.0f, 1.0f, 1.0f, 1.0f });
    Test.Run(1, 0.1f);
    CHECK(Test.Draw().m_Blended.GetVertices().empty());

    Test.GetEffect()->SetTraceColors({ 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 0.5f });

    const auto Add = [&Test](float X) { Test.GetEffect()->SetTracePoints({ { X, 0.0f, 0.0f, 1.0f }, { X, 1.0f, 0.0f, 1.0f } }); };
    Add(0.0f);
    Add(1.0f);
    Add(2.0f);

    const std::span<const EffectVertex> Corners = Test.Draw().m_Blended.GetVertices();
    CHECK(Corners.size() == 2 * kCorners);

    if (Corners.size() != 2 * kCorners)
    {
        return;
    }

    // The second point's edge comes first, the older cut before the newer one; the texture runs upwards out of its area.
    CHECK(IsNear(Corners[0].m_Position.m_X, 0.0f) && IsNear(Corners[0].m_Position.m_Y, 1.0f) && IsNear(Corners[0].m_Color.m_W, 0.5f));
    CHECK(IsNear(Corners[3].m_Position.m_X, 1.0f) && IsNear(Corners[3].m_Position.m_Y, 0.0f) && IsNear(Corners[3].m_Color.m_W, 1.0f));
    CHECK(IsNear(Corners[4].m_Texture[1] - Corners[5].m_Texture[1], Corners[0].m_Texture[1] - Corners[1].m_Texture[1]));

    Add(3.0f);
    Add(4.0f);
    CHECK(Test.Draw().m_Blended.GetVertices().size() == 3 * kCorners);
    CHECK(IsNear(Test.Draw().m_Blended.GetVertices()[0].m_Position.m_X, 1.0f));
}

/** @brief An effect that goes a metre in every frame: two particles for each picture, where it is and half of its way back. */
static void TestAlongWay(void)
{
    static constexpr int32_t kFrames = 60;

    SmallFile File;
    File.m_Particle.m_bWorld = 1;
    File.m_Particle.m_bAlongWay = 1;
    File.m_Particle.m_AlongWayCount = 2;
    File.m_Particle.m_AlongWayLength = 1.0f;

    Stage Test(File);

    for (int32_t Frame = 1; Frame <= kFrames; ++Frame)
    {
        K_MATH::CMatrix Place;
        Place.SetColumn(K_MATH::kTranslationColumn, { static_cast<float>(Frame), 0.0f, 0.0f });
        Test.GetEffect()->SetTransform(Place);
        Test.Run(1, 0.1f);
    }

    std::vector<float> Places;

    for (const CParticleStatus& Particle : Test.GetParticles())
    {
        Places.push_back(Particle.m_Transform.m_Rows[0][3]);
    }

    // The last place that it knows is that of the frame before; half of the 32 spans are 16 frames.
    std::ranges::sort(Places);
    CHECK(Places.size() == 2 && IsNear(Places.front(), kFrames - 1.0f - 16.0f) && IsNear(Places.back(), kFrames - 1.0f));
}

int main(void)
{
    TestRandom();
    TestCurve();
    TestNoise();
    TestFlight();
    TestBirths();
    TestSeeds();
    TestSprite();
    TestOrder();
    TestChildren();
    TestModel();
    TestLight();
    TestHarmonics();
    TestLitSprite();
    TestFlow();
    TestLitPictures();
    TestSolidFaces();
    TestLitFacing();
    TestAxisFacing();
    TestSpreadBirths();
    TestLists();
    TestSurface();
    TestPull();
    TestPullAtAnyFrameRate();
    TestTwoPointTrace();
    TestAlongWay();

    printf("effect_tests: %d failures\n", s_Failures);

    return s_Failures;
}
