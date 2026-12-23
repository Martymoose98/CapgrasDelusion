/**
 * @brief Checks of the bones that swing, without game files. Ours. A failed check prints its line; the exit code is the number of failures.
 */
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "game/ActorPhysics.h"
#include "game/CChainCollision.h"
#include "game/CModelMotionManager.h"
#include "game/CPhysicalChainModelBase.h"
#include "game/PhysicalChainTables.h"
#include "game/PhysicsBoneParam.h"
#include "game/SnowBonePhysicsBinder.h"
#include "game/StageWind.h"
#include "game/WindAreaSettingMan.h"
#include "libtp/fnd/Hash.h"
#include "libtp/mot/CMotionManagerBase.h"
#include "libtp/mot/Pbc.h"
#include "libtp/mot/Pbs.h"
#include "libtp/res/CtfTable.h"
#include "libtp/res/Kpk.h"
#include "libtp/xon/Bxon.h"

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

/** @brief A file that is put together piece by piece. */
class FileBuilder
{
public:
    template <typename T>
    size_t Add(const T& Value)
    {
        const size_t Place = m_Bytes.size();
        const auto* Begin = reinterpret_cast<const uint8_t*>(&Value);
        m_Bytes.insert(m_Bytes.end(), Begin, Begin + sizeof(T));

        return Place;
    }

    size_t AddText(const char* Text)
    {
        const size_t Place = m_Bytes.size();
        m_Bytes.insert(m_Bytes.end(), Text, Text + strlen(Text) + 1);

        return Place;
    }

    size_t AddZeros(size_t Count)
    {
        const size_t Place = m_Bytes.size();
        m_Bytes.resize(m_Bytes.size() + Count);

        return Place;
    }

    void Align(void) { m_Bytes.resize((m_Bytes.size() + kAlignment - 1) / kAlignment * kAlignment); }

    template <typename T>
    void Write(size_t Place, const T& Value)
    {
        memcpy(m_Bytes.data() + Place, &Value, sizeof(T));
    }

    /** @brief Lets the relative pointer at Place point to Target. */
    void Link(size_t Place, size_t Target)
    {
        Write(Place, static_cast<int32_t>(static_cast<int64_t>(Target) - static_cast<int64_t>(Place)));
    }

    std::vector<uint8_t>& GetBytes(void) noexcept { return m_Bytes; }
    size_t GetSize(void) const noexcept { return m_Bytes.size(); }

private:
    static constexpr size_t kAlignment = 4;

    std::vector<uint8_t> m_Bytes;
};

static void AddCtfHeader(FileBuilder& File, char Kind, uint32_t Version, uint32_t Count)
{
    File.Add(tp::res::CtfHeader{ { 'C', 'T', 'F' }, Kind, Version, Count, 0 });
}

/** @brief Whether a reader refuses the file as soon as a byte is missing at its end, and does not read past it. */
template <typename Reader>
static bool RefusesEveryShorterFile(const std::vector<uint8_t>& File, Reader Accepts)
{
    for (size_t Size = 0; Size < File.size(); ++Size)
    {
        const std::vector<uint8_t> Shorter(File.begin(), File.begin() + static_cast<ptrdiff_t>(Size)); // so that a sanitizer sees its end

        if (Accepts(std::span<const uint8_t>(Shorter)))
        {
            return false;
        }
    }

    return true;
}

static void TestPbs(void)
{
    using tp::mot::PbsBone;
    using tp::mot::ReadPbs;

    FileBuilder File;
    AddCtfHeader(File, 'i', 0, 2);

    for (const char* Name : { "hair_01", "hair_02" })
    {
        PbsBone Bone = {};
        strcpy_s(Bone.m_Joint, Name);
        Bone.m_Damping = 0.75f;
        File.Add(Bone);
    }

    const std::span<const PbsBone> Bones = ReadPbs(File.GetBytes());

    CHECK(Bones.size() == 2 && strcmp(Bones[1].m_Joint, "hair_02") == 0 && Bones[1].m_Damping == 0.75f);
    CHECK(RefusesEveryShorterFile(File.GetBytes(), [](std::span<const uint8_t> Shorter) { return !ReadPbs(Shorter).empty(); }));

    // A name without an end, and a table of another kind.
    std::vector<uint8_t> Damaged = File.GetBytes();
    memset(Damaged.data() + sizeof(tp::res::CtfHeader), 'x', PbsBone::kNameSize);
    CHECK(ReadPbs(Damaged).empty());

    Damaged = File.GetBytes();
    Damaged[3] = '\0';
    CHECK(ReadPbs(Damaged).empty());
}

/** @brief A .pbc with two points on two joints, a capsule between them that "belt" may go through, and a sphere on the second. */
static std::vector<uint8_t> MakePbc(const char* FirstJoint, const char* SecondJoint)
{
    using tp::mot::tpMotPhyBoneCollision;

    FileBuilder File;
    const size_t Header = File.Add(std::array<uint8_t, 4>{ 'B', 'X', 'O', 'N' });
    File.Add(uint32_t{ 3 });
    File.Add(tpMotPhyBoneCollision::kTypeId);
    const size_t TypeName = File.AddZeros(4);
    const size_t Payload = File.AddZeros(4);
    CHECK(Header == 0);

    File.Link(Payload, File.GetSize());
    const size_t Friction = File.Add(0.8f);
    File.Add(int32_t{ 2 });
    const size_t Points = File.AddZeros(4);
    File.Add(int32_t{ 2 });
    const size_t Shapes = File.AddZeros(4);
    File.Add(int32_t{ 1 });
    const size_t AfterLimits = File.AddZeros(4);
    CHECK(File.GetSize() - Friction == sizeof(tpMotPhyBoneCollision));

    File.Link(Points, File.GetSize());
    const size_t FirstPoint = File.AddZeros(sizeof(tpMotPhyBoneCollision::Point));
    const size_t SecondPoint = File.AddZeros(sizeof(tpMotPhyBoneCollision::Point));

    File.Link(Shapes, File.GetSize());
    const size_t ShapeList = File.AddZeros(8);

    File.Link(ShapeList, File.GetSize());
    File.Add(tpMotPhyBoneCollision::Shape::Type_Capsule);
    File.Add(0.25f);
    File.Add(std::array<uint8_t, 4>{ 0, 1, 0, 0 });
    File.Add(int32_t{ 1 });
    const size_t Spared = File.AddZeros(4);
    File.Link(Spared, File.GetSize());
    const size_t SparedName = File.AddZeros(4);

    File.Link(ShapeList + 4, File.GetSize());
    File.Add(tpMotPhyBoneCollision::Shape::Type_Sphere);
    File.Add(0.5f);
    File.Add(std::array<uint8_t, 4>{ 1, 0, 0, 0 });
    File.AddZeros(8);

    File.Link(AfterLimits, File.GetSize());
    const size_t AfterLimitsName = File.AddZeros(4);

    File.Link(TypeName, File.AddText("tpMotPhyBoneCollision"));
    File.Link(FirstPoint, File.AddText(FirstJoint));
    File.Link(SecondPoint, File.AddText(SecondJoint));
    File.Link(AfterLimitsName, File.AddText("hair_01"));
    File.Link(SparedName, File.AddText("belt"));

    return File.GetBytes();
}

static void TestPbc(void)
{
    using tp::mot::ReadPbc;
    using tp::mot::tpMotPhyBoneCollision;

    const std::vector<uint8_t> File = MakePbc("hips", "chest");
    const tpMotPhyBoneCollision* Data = ReadPbc(File);

    CHECK(Data != nullptr);

    if (Data == nullptr)
    {
        return;
    }

    const auto* Capsule = static_cast<const tpMotPhyBoneCollision::ShapeOfRadius*>(Data->m_Shapes.Get()[0].Get());

    CHECK(Data->m_Friction == 0.8f && strcmp(Data->m_Points.Get()[1].m_Joint.Get(), "chest") == 0);
    CHECK(Capsule->m_Type == tpMotPhyBoneCollision::Shape::Type_Capsule && Capsule->m_Points[1] == 1 && Capsule->m_Radius == 0.25f);
    CHECK(Capsule->m_Spared.m_Count == 1 && strcmp(Capsule->m_Spared.m_Names.Get()[0].Get(), "belt") == 0);
    CHECK(strcmp(Data->m_AfterLimits.m_Names.Get()[0].Get(), "hair_01") == 0);
    CHECK(RefusesEveryShorterFile(File, [](std::span<const uint8_t> Shorter) { return ReadPbc(Shorter) != nullptr; }));

    // A shape on a point that is not there.
    std::vector<uint8_t> Damaged = File;
    const ptrdiff_t PointNumber = Capsule->m_Points - File.data();
    Damaged[static_cast<size_t>(PointNumber)] = 2;
    CHECK(ReadPbc(Damaged) == nullptr);
}

/** @brief A KPK of parts; an empty one is not there. */
static std::vector<uint8_t> MakeKpk(const std::vector<std::vector<uint8_t>>& Parts)
{
    FileBuilder File;
    File.Add(tp::res::KpkHeader{ { 'K', 'P' }, tp::res::KpkHeader::kNarrow, 'y', static_cast<uint32_t>(Parts.size()), 0 });
    const size_t Offsets = File.AddZeros(Parts.size() * sizeof(uint32_t));
    const size_t Sizes = File.AddZeros(Parts.size() * sizeof(uint32_t));

    for (size_t Index = 0; Index < Parts.size(); ++Index)
    {
        if (!Parts[Index].empty())
        {
            File.Write(Offsets + Index * sizeof(uint32_t), static_cast<uint32_t>(File.GetSize()));
            File.Write(Sizes + Index * sizeof(uint32_t), static_cast<uint32_t>(Parts[Index].size()));
            File.GetBytes().insert(File.GetBytes().end(), Parts[Index].begin(), Parts[Index].end());
            File.Align();
        }
    }

    return File.GetBytes();
}

static void TestChainTables(void)
{
    static constexpr uint32_t kVersion = 102;

    ChainRecord Chain = {};
    strcpy_s(Chain.m_FirstJoint, "TAIL1");
    Chain.m_JointCount = 3;
    FileBuilder Chains;
    AddCtfHeader(Chains, '\0', kVersion, 1);
    Chains.Add(Chain);

    ChainShapeRecord Shape = {};
    strcpy_s(Shape.m_Joint, "HIPS");
    Shape.m_Kind = ChainShapeRecord::Kind_Capsule;
    FileBuilder Shapes;
    AddCtfHeader(Shapes, '\0', kVersion, 1);
    Shapes.Add(Shape);

    const auto MakeModel = [](const std::vector<uint8_t>& ChainTable, const std::vector<uint8_t>& ShapeTable)
    { return MakeKpk({ {}, MakeKpk({ {}, {}, MakeKpk({ {}, ChainTable, ShapeTable }) }) }); };

    const std::vector<uint8_t> Model = MakeModel(Chains.GetBytes(), Shapes.GetBytes());
    const PhysicalChainTables Tables = PhysicalChainTables::Read(tp::res::Kpk(Model));

    CHECK(Tables.m_GroundFeet.empty() && Tables.m_Chains.size() == 1 && Tables.m_Shapes.size() == 1);
    CHECK(Tables.m_Chains[0].m_JointCount == 3 && Tables.m_Shapes[0].m_Kind == ChainShapeRecord::Kind_Capsule);
    CHECK(PhysicalChainTables::CountDamaged(tp::res::Kpk(Model)) == 0);

    // The game does not look at the fourth letter.
    std::vector<uint8_t> OfOtherKind = Chains.GetBytes();
    OfOtherKind[offsetof(tp::res::CtfHeader, m_Kind)] = 'g';
    CHECK(PhysicalChainTables::Read(tp::res::Kpk(MakeModel(OfOtherKind, Shapes.GetBytes()))).m_Chains.size() == 1);
    CHECK(tp::res::GetCtfRecords<ChainRecord>(OfOtherKind, 'g', kVersion).size() == 1);
    CHECK(tp::res::GetCtfRecords<ChainRecord>(OfOtherKind, '\0', kVersion).empty());

    // Another version has other records; without tables there is nothing to read and nothing wrong.
    std::vector<uint8_t> Other = Chains.GetBytes();
    Other[offsetof(tp::res::CtfHeader, m_Version)] = kVersion + 1;
    const std::vector<uint8_t> OtherModel = MakeModel(Other, Shapes.GetBytes());
    CHECK(PhysicalChainTables::Read(tp::res::Kpk(OtherModel)).m_Chains.empty());
    CHECK(PhysicalChainTables::CountDamaged(tp::res::Kpk(OtherModel)) == 1);

    const std::vector<uint8_t> Bare = MakeKpk({ { 1, 2, 3 }, {} });
    CHECK(PhysicalChainTables::Read(tp::res::Kpk(Bare)).m_Chains.empty() && PhysicalChainTables::CountDamaged(tp::res::Kpk(Bare)) == 0);
}

static void TestPhysicsBoneParam(void)
{
    using snow::physics_bone_param_package;

    // Two models with wind; the list is sorted by the hashes of their names.
    const char* Names[] = { "nier010", "kaine010" };

    if (tp::fnd::HashText(Names[0]) > tp::fnd::HashText(Names[1]))
    {
        std::swap(Names[0], Names[1]);
    }

    FileBuilder File;
    File.AddZeros(offsetof(physics_bone_param_package, m_BoneModels));
    File.Add(int32_t{ 2 });
    const size_t Models = File.AddZeros(sizeof(physics_bone_param_package) - offsetof(physics_bone_param_package, m_BoneModels) - 4);

    File.Link(Models, File.GetSize());
    size_t Entries[2];

    for (size_t& Entry : Entries)
    {
        Entry = File.AddZeros(sizeof(physics_bone_param_package::BoneModel));
    }

    for (size_t Index = 0; Index < 2; ++Index)
    {
        static constexpr size_t kPointerInName = 4;
        static constexpr size_t kPointerInList = 4;

        const size_t Joints = Entries[Index] + offsetof(physics_bone_param_package::BoneModel, m_Joints);
        File.Write(Joints, int32_t{ 1 });
        File.Link(Joints + kPointerInList, File.GetSize());
        File.Add(tp::fnd::HashText("hair"));
        const size_t JointName = File.AddZeros(4);
        File.Add(static_cast<float>(Index) + 0.5f);
        File.Link(JointName, File.AddText("hair"));
        File.Write(Entries[Index], tp::fnd::HashText(Names[Index]));
        File.Link(Entries[Index] + kPointerInName, File.AddText(Names[Index]));
        File.Align();
    }

    const auto* Package = reinterpret_cast<const physics_bone_param_package*>(File.GetBytes().data());

    CHECK(Package->IsIntact(File.GetBytes()));
    CHECK(!Package->IsIntact({ File.GetBytes().data(), Entries[1] }));

    for (size_t Index = 0; Index < 2; ++Index)
    {
        const physics_bone_param_package::BoneModel* Model = Package->FindBoneModel(Names[Index]);
        CHECK(Model != nullptr && Model->m_Joints.Get()[0].m_Response == static_cast<float>(Index) + 0.5f);
    }

    CHECK(Package->FindBoneModel("nier011") == nullptr && Package->FindChainModel("nier010") == nullptr);
}

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kFrame = 1.0f / 60.0f;
static constexpr float kHeight = 10.0f; // far above the floor, which is where the model stands

static bool IsNear(const CVector& Place, float X, float Y, float Z, float Tolerance = 0.001f)
{
    return fabsf(Place.m_X - X) < Tolerance && fabsf(Place.m_Y - Y) < Tolerance && fabsf(Place.m_Z - Z) < Tolerance;
}

static CVector GetPlace(const CMatrix& Matrix) { return Matrix.GetColumn(tp::K_MATH::kTranslationColumn); }

static CMatrix MakePlace(float X, float Y, float Z)
{
    CMatrix Place;
    Place.SetColumn(tp::K_MATH::kTranslationColumn, { X, Y, Z });

    return Place;
}

/** @brief Four bones: "root", "chest" kHeight above it, and from there along x "hair" and "tip", each a metre long. */
static std::vector<uint8_t> MakeSkeleton(void)
{
    using tp::mot::BonePose;
    using tp::mot::CjfHeader;

    static constexpr uint32_t kBones = 4;
    static constexpr const char* kNames[kBones] = { "root", "chest", "hair", "tip" };
    static constexpr int16_t kHierarchy[] = { -1, 0, 1, 2, 1, 2, 3, -1, -1, -1, -1, -1 }; // parents, first children, next siblings
    static constexpr CVector kPlaces[kBones] = { {}, { 0.0f, kHeight, 0.0f }, {}, { 1.0f, 0.0f, 0.0f } };

    FileBuilder File;
    CjfHeader Header = { { 'C', 'J', 'F', '\x01' }, "four", kBones, 0, 0, 0, 0, 0, 0, 0, 0 };
    File.AddZeros(sizeof(Header));
    Header.m_BoneNames = static_cast<uint32_t>(File.GetSize());

    for (uint32_t Bone = 0; Bone < kBones; ++Bone)
    {
        CjfHeader::BoneName Name = { Bone, {} };
        strcpy_s(Name.m_Name, kNames[Bone]);
        File.Add(Name);
    }

    Header.m_Lengths = static_cast<uint32_t>(File.GetSize());

    for (uint32_t Bone = 0; Bone < kBones; ++Bone)
    {
        File.Add(1.0f);
    }

    Header.m_Hierarchy = static_cast<uint32_t>(File.GetSize());
    File.Add(std::to_array(kHierarchy));
    Header.m_InverseRestMatrices = static_cast<uint32_t>(File.GetSize());
    File.AddZeros(kBones * sizeof(CMatrix)); // nothing is drawn here
    Header.m_RestPose = static_cast<uint32_t>(File.GetSize());

    for (const CVector& Place : kPlaces)
    {
        File.Add(BonePose{ {}, Place });
    }

    File.Write(0, Header);

    return File.GetBytes();
}

/** @brief The bone "hair", with nothing that would hold it. */
static tp::mot::PbsBone MakeFreeBone(bool HangsAlongAxis)
{
    tp::mot::PbsBone Bone = {};
    strcpy_s(Bone.m_Joint, "hair");
    Bone.m_Axis = 1;
    Bone.m_bHangsAlongAxis = HangsAlongAxis ? 1 : 0;
    Bone.m_Stiffness = 1.0f;
    Bone.m_Damping = 0.8f;
    Bone.m_LimitMin2 = Bone.m_LimitMin3 = -1.0f;
    Bone.m_LimitMax2 = Bone.m_LimitMax3 = 1.0f;

    return Bone;
}

static void TestPhysicsBone(void)
{
    static constexpr int32_t kHair = 2;
    static constexpr int32_t kTip = 3;
    static constexpr int32_t kStepsToRest = 600;

    const std::vector<uint8_t> SkeletonFile = MakeSkeleton();
    const tp::mot::Cjf Skeleton{ std::span<const uint8_t>(SkeletonFile) };
    CHECK(Skeleton.IsValid() && Skeleton.GetLength(kHair) == 1.0f && Skeleton.GetFirstChild(kHair) == kTip);

    const auto Prepare = [&Skeleton](tp::mot::CMotionManagerBase& Manager, const tp::mot::PbsBone& Bone, const std::vector<uint8_t>& Shapes)
    {
        Manager.SetSkeleton(&Skeleton);
        Manager.SetPhysicsBones({ &Bone, 1 }, tp::mot::ReadPbc(Shapes));

        // As an actor does it: once in the pose of the motions alone, for that is where they are hung up.
        Manager.GetPhysicsBones().FadeToMotion(0.0f);
        Manager.Update(0.0f, CMatrix());
        Manager.GetPhysicsBones().Reset(Manager);
        Manager.GetPhysicsBones().FadeToPhysics(0.0f, tp::mot::PhysicsBoneSet::kAllJoints);
        Manager.Update(kFrame, CMatrix());
    };
    const auto GetTip = [](tp::mot::CMotionManagerBase& Manager) { return GetPlace(Manager.GetMatrices()[kTip]); };

    // One rests as its joint points, the other straight down, and the bone behind it goes along.
    tp::mot::CMotionManagerBase Along;
    Prepare(Along, MakeFreeBone(true), {});
    CHECK(Along.HasPhysics() && IsNear(GetTip(Along), 1.0f, kHeight, 0.0f));

    tp::mot::CMotionManagerBase Down;
    Prepare(Down, MakeFreeBone(false), {});
    CHECK(IsNear(GetTip(Down), 0.0f, kHeight - 1.0f, 0.0f));

    // A model that starts off leaves the end behind, at the end of its string; in time it hangs still again.
    const CMatrix Moved = MakePlace(0.5f, 0.0f, 0.0f);
    Down.Update(kFrame, Moved);
    const CVector Behind = GetTip(Down);
    CHECK(Behind.m_X < 0.4f && fabsf(hypotf(Behind.m_X - 0.5f, Behind.m_Y - kHeight) - 1.0f) < 0.001f);

    for (int32_t Step = 0; Step < kStepsToRest; ++Step)
    {
        Down.Update(kFrame, Moved);
    }

    CHECK(IsNear(GetTip(Down), 0.5f, kHeight - 1.0f, 0.0f));

    // Put somewhere else on purpose it goes along as it is. Without that it would trail behind.
    Down.GetPhysicsBones().MoveAlong();
    Down.Update(kFrame, MakePlace(100.0f, 0.0f, 0.0f));
    CHECK(IsNear(GetTip(Down), 100.0f, kHeight - 1.0f, 0.0f));

    // The motion alone, at once, and back again in two steps.
    Down.GetPhysicsBones().FadeToMotion(0.0f);
    Down.Update(kFrame, Moved);
    CHECK(IsNear(GetTip(Down), 1.5f, kHeight, 0.0f));
    Down.GetPhysicsBones().Reset(Down);
    Down.GetPhysicsBones().FadeToPhysics(2.0f * kFrame, tp::mot::PhysicsBoneSet::kAllJoints);
    Down.Update(kFrame, Moved);
    CHECK(GetTip(Down).m_X > 0.6f && GetTip(Down).m_Y < kHeight - 0.1f);

    // The limits hold it at half a turn's sine of a sixth away from the axis.
    tp::mot::PbsBone Held = MakeFreeBone(false);
    Held.m_LimitMin2 = -0.5f;
    Held.m_LimitMax2 = 0.5f;
    Held.m_bHalfSphere = 1;
    tp::mot::CMotionManagerBase Limited;
    Prepare(Limited, Held, {});
    CHECK(IsNear(GetTip(Limited), sqrtf(0.75f), kHeight - 0.5f, 0.0f));

    // A capsule of a quarter of a metre from the hips to the chest, and a ball of half a metre around the chest, in which it hangs.
    tp::mot::CMotionManagerBase Pushed;
    Prepare(Pushed, MakeFreeBone(false), MakePbc("root", "chest"));

    for (int32_t Step = 0; Step < kStepsToRest; ++Step)
    {
        Pushed.Update(kFrame, CMatrix());
    }

    const CVector Out = GetTip(Pushed);
    CHECK(hypotf(Out.m_X, Out.m_Z) > 0.2f && Out.m_Y < kHeight - 0.9f);
}

/** @brief A wind that blows along x moves the end that way, and dies down. */
static void TestWind(void)
{
    static constexpr int32_t kStepsOfWind = 30;

    const std::vector<uint8_t> SkeletonFile = MakeSkeleton();
    const tp::mot::Cjf Skeleton{ std::span<const uint8_t>(SkeletonFile) };
    const tp::mot::PbsBone Bone = MakeFreeBone(false);
    tp::math::XorShift128 Random;
    tp::mot::CMotionManagerBase Manager;
    Manager.SetSkeleton(&Skeleton);
    Manager.SetPhysicsBones({ &Bone, 1 }, nullptr);
    Manager.Update(0.0f, CMatrix());
    Manager.GetPhysicsBones().Reset(Manager);

    const auto GetLean = [&Manager](void) { return Manager.GetPhysicsBones().GetBones()[0].GetTip().m_X; };

    for (int32_t Step = 0; Step < kStepsOfWind; ++Step)
    {
        Manager.GetPhysicsBones().AddWind({ 100.0f, 0.0f, 0.0f }, { 100.0f, 0.0f, 0.0f }, Random, 0.2f);
        Manager.Update(kFrame, CMatrix());
    }

    const float Lean = GetLean();
    CHECK(Lean > 0.05f);

    for (int32_t Step = 0; Step < kStepsOfWind * 20; ++Step)
    {
        Manager.Update(kFrame, CMatrix());
    }

    CHECK(fabsf(GetLean()) < Lean * 0.1f);
}

static void TestChain(void)
{
    static constexpr int32_t kTip = 3;
    static constexpr int32_t kStepsToRest = 600;

    const std::vector<uint8_t> SkeletonFile = MakeSkeleton();
    const tp::mot::Cjf Skeleton{ std::span<const uint8_t>(SkeletonFile) };
    CModelMotionManager Manager;
    Manager.SetSkeleton(&Skeleton);
    Manager.Update(0.0f, CMatrix());

    ChainRecord Record = {};
    strcpy_s(Record.m_FirstJoint, "hair");
    Record.m_JointCount = 2;
    Record.m_Spring = 1.0f;
    Record.m_Damping = 4.0f;
    Record.m_WindResponse = 1.0f;

    for (float (&Limit)[2] : Record.m_Limits)
    {
        Limit[0] = -1.0f;
        Limit[1] = 1.0f;
    }

    const std::unique_ptr<CPhysicalChainModelBase> pChain = CPhysicalChainModelBase::Create(Record, Manager);
    CHECK(pChain != nullptr);

    if (pChain == nullptr)
    {
        return;
    }

    // It hangs straight down, and the joints point along it.
    CHECK(pChain->GetLinkCount() == 2 && IsNear(pChain->GetPoint(2), 0.0f, kHeight - 2.0f, 0.0f));
    pChain->Update(kFrame);
    CHECK(IsNear(GetPlace(Manager.GetMatrices()[kTip]), 0.0f, kHeight - 1.0f, 0.0f));

    // A model that starts off leaves it behind; put somewhere else it is hung up anew.
    Manager.Update(0.0f, MakePlace(0.5f, 0.0f, 0.0f));
    pChain->Update(kFrame);
    const CVector Behind = pChain->GetPoint(2);
    CHECK(Behind.m_X < 0.3f);

    Manager.Update(0.0f, MakePlace(100.5f, 0.0f, 0.0f));
    pChain->FollowModel();
    pChain->Reset();
    CHECK(IsNear(pChain->GetPoint(2), 100.5f, kHeight - 2.0f, 0.0f));

    // A ball in its way, a little to the side.
    const CChainCollisionSphere Ball({ 100.4f, kHeight - 1.0f, 0.0f }, 0.3f);
    const CChainCollisionBase* const pBall = &Ball;

    for (int32_t Step = 0; Step < kStepsToRest; ++Step)
    {
        Manager.Update(0.0f, MakePlace(100.5f, 0.0f, 0.0f));
        pChain->SetCollisions({ &pBall, 1 });
        pChain->Update(kFrame);
    }

    const CVector& Middle = pChain->GetPoint(1);
    CHECK(hypotf(Middle.m_X - 100.4f, Middle.m_Y - (kHeight - 1.0f)) > 0.29f && Middle.m_X > 100.6f);

    // The first joint is one that the skeleton does not have, or its chain is longer than the skeleton.
    Record.m_JointCount = 3;
    CHECK(CPhysicalChainModelBase::Create(Record, Manager) == nullptr);
    strcpy_s(Record.m_FirstJoint, "tail");
    CHECK(CPhysicalChainModelBase::Create(Record, Manager) == nullptr);
}

/** @brief How far a chain still hangs behind, a tenth of a second after its model has jumped half a metre. */
static float GetLag(float FrameRate)
{
    static constexpr float kSeconds = 0.1f;
    static constexpr float kJump = 0.5f;

    const std::vector<uint8_t> SkeletonFile = MakeSkeleton();
    const tp::mot::Cjf Skeleton{ std::span<const uint8_t>(SkeletonFile) };
    CModelMotionManager Manager;
    Manager.SetSkeleton(&Skeleton);
    Manager.Update(0.0f, CMatrix());

    ChainRecord Record = {};
    strcpy_s(Record.m_FirstJoint, "hair");
    Record.m_JointCount = 2;
    Record.m_Pull = 0.1f;
    Record.m_Damping = 4.0f;

    for (float (&Limit)[2] : Record.m_Limits)
    {
        Limit[0] = -1.0f;
        Limit[1] = 1.0f;
    }

    const std::unique_ptr<CPhysicalChainModelBase> pChain = CPhysicalChainModelBase::Create(Record, Manager);

    if (pChain == nullptr)
    {
        return 0.0f;
    }

    Manager.Update(0.0f, MakePlace(kJump, 0.0f, 0.0f));

    for (int32_t Step = 0; Step < static_cast<int32_t>(kSeconds * FrameRate + 0.5f); ++Step)
    {
        pChain->Update(1.0f / FrameRate);
    }

    return kJump - pChain->GetPoint(2).m_X;
}

/** @brief Cloth hangs as far behind at 240 frames a second as at 60. */
static void TestChainAtAnyFrameRate(void)
{
    static constexpr float kTolerance = 0.02f; // metres

    const float Lag = GetLag(60.0f);
    CHECK(Lag > 0.05f);
    CHECK(fabsf(GetLag(120.0f) - Lag) < kTolerance && fabsf(GetLag(240.0f) - Lag) < kTolerance);
}

/** @brief A capsule and a box right across the way of a link. */
static void TestChainShapes(void)
{
    static constexpr CVector kFrom = { 0.0f, 0.0f, 0.0f };
    static constexpr float kLength = 2.0f;

    // Across, a metre below: the link is laid on it and bends round to its side.
    const CChainCollisionCapsule Capsule({ 5.0f, -1.0f, 0.0f }, { -5.0f, -1.0f, 0.0f }, 0.2f);
    CVector End = { 0.0f, -2.0f, 0.0f };
    CVector Normal;
    CHECK(Capsule.Test(kFrom, kLength, End, Normal));
    CHECK(fabsf(sqrtf(End.m_X * End.m_X + End.m_Y * End.m_Y + End.m_Z * End.m_Z) - kLength) < 0.01f && fabsf(End.m_Y) < 1.0f);

    End = { 0.0f, 2.0f, 0.0f };
    CHECK(!Capsule.Test(kFrom, kLength, End, Normal) && IsNear(End, 0.0f, 2.0f, 0.0f));

    // A board behind the link: its front is a metre away.
    const CChainCollisionBox Board({ 0.0f, 1.0f, 0.1f }, { 0.0f, 2.0f, -1.5f }, { 0.0f, -2.0f, -1.5f }, { 5.0f, 5.0f, 0.5f });
    End = { 0.0f, -1.0f, -1.7f };
    CHECK(Board.Test(kFrom, kLength, End, Normal) && fabsf(fabsf(Normal.m_Z) - 1.0f) < 0.01f && End.m_Z > -1.01f);

    End = { 0.0f, -1.9f, -0.5f };
    CHECK(!Board.Test(kFrom, kLength, End, Normal));
}

/** @brief The new engine's bones on a model of the older one: only the swinging joints change. */
static void TestBinder(void)
{
    static constexpr int32_t kChest = 1;
    static constexpr int32_t kTip = 3;

    const std::vector<uint8_t> SkeletonFile = MakeSkeleton();
    const tp::mot::Cjf Skeleton{ std::span<const uint8_t>(SkeletonFile) };
    tp::mot::PbsBone Bone = MakeFreeBone(false);
    CModelMotionManager Manager;
    Manager.SetSkeleton(&Skeleton);
    Manager.Update(0.0f, CMatrix());

    const std::unique_ptr<SnowBonePhysicsBinder> pBinder = SnowBonePhysicsBinder::Create(Skeleton, { &Bone, 1 }, nullptr);
    CHECK(pBinder != nullptr);

    if (pBinder != nullptr)
    {
        pBinder->Update(0.0f, CMatrix(), Manager);
        pBinder->GetBones().Reset(pBinder->GetManager());
        pBinder->Update(kFrame, CMatrix(), Manager);
        CHECK(IsNear(GetPlace(Manager.GetMatrices()[kChest]), 0.0f, kHeight, 0.0f));
        CHECK(IsNear(GetPlace(Manager.GetMatrices()[kTip]), 0.0f, kHeight - 1.0f, 0.0f));
    }

    strcpy_s(Bone.m_Joint, "tail");
    CHECK(SnowBonePhysicsBinder::Create(Skeleton, { &Bone, 1 }, nullptr) == nullptr);
}

/** @brief A chain without limits on "hair" and the joints below it. */
static ChainRecord MakeFreeChain(int32_t JointCount)
{
    ChainRecord Record = {};
    strcpy_s(Record.m_FirstJoint, "hair");
    Record.m_JointCount = JointCount;
    Record.m_Spring = 1.0f;
    Record.m_Damping = 4.0f;

    for (float (&Limit)[2] : Record.m_Limits)
    {
        Limit[0] = -1.0f;
        Limit[1] = 1.0f;
    }

    return Record;
}

/** @brief The chains of an actor of the older engine: when they swing, and when they are held still. */
static void TestActorPhysicsOld(void)
{
    static constexpr uint32_t kVersion = 102;
    static constexpr int32_t kTip = 3;

    const auto MakeModel = [](std::span<const ChainRecord> Records)
    {
        FileBuilder Chains;
        AddCtfHeader(Chains, '\0', kVersion, static_cast<uint32_t>(Records.size()));

        for (const ChainRecord& Record : Records)
        {
            Chains.Add(Record);
        }

        return MakeKpk({ {}, MakeKpk({ {}, {}, MakeKpk({ {}, Chains.GetBytes(), {} }) }) });
    };

    const std::vector<uint8_t> SkeletonFile = MakeSkeleton();
    const tp::mot::Cjf Skeleton{ std::span<const uint8_t>(SkeletonFile) };
    CModelMotionManager Manager;
    Manager.SetSkeleton(&Skeleton);
    Manager.Update(0.0f, CMatrix());

    const ChainRecord Good = MakeFreeChain(2);
    const std::vector<uint8_t> Model = MakeModel({ &Good, 1 });
    ActorPhysics Physics;
    Physics.Create({ {}, nullptr, tp::res::Kpk(Model) }, nullptr, &Manager, "four", nullptr);
    CHECK(Physics.HasBones());

    // One frame of a model that has come to X by a way of its own.
    const auto Step = [&](float X, float Way)
    {
        const CMatrix Place = MakePlace(X, 0.0f, 0.0f);
        Manager.Update(kFrame, Place);
        Physics.UpdateOld(kFrame, Place, { Way, 0.0f, 0.0f });

        return GetPlace(Manager.GetMatrices()[kTip]);
    };

    CHECK(IsNear(Step(0.0f, 0.0f), 0.0f, kHeight - 1.0f, 0.0f));
    CHECK(Step(0.5f, 0.5f).m_X < 0.3f);

    // Too fast to swing: for one frame the motion has the joints, and then they swing from where they rest.
    CHECK(IsNear(Step(3.5f, 3.0f), 4.5f, kHeight, 0.0f));
    CHECK(IsNear(Step(3.5f, 0.0f), 3.5f, kHeight - 1.0f, 0.0f));
    CHECK(Step(4.0f, 0.5f).m_X < 3.8f);

    // Without a word they hang back a long way, and a reset hangs them up again.
    CHECK(Step(104.0f, 0.0f).m_X < 103.5f);
    Physics.RequestReset(true);
    CHECK(IsNear(Step(4.0f, 0.0f), 4.0f, kHeight - 1.0f, 0.0f));

    // Switched off, the motion has it.
    Physics.SetEnabled(false);
    CHECK(IsNear(Step(4.0f, 0.0f), 5.0f, kHeight, 0.0f));

    // The mesh goes where the model stands in the end, and what swings goes with it.
    Physics.SetEnabled(true);
    Step(4.0f, 0.0f);
    Manager.MoveTo(MakePlace(4.0f, 1.0f, 0.0f));
    CHECK(IsNear(GetPlace(Manager.GetMatrices()[kTip]), 4.0f, kHeight, 0.0f));

    // Moved on purpose: for that frame the motion has the joints, and then they swing on as if nothing had been. So it is for a chain that
    // rests in the motion's pose; one that hangs down stays where it was, which is retail's doing.
    ChainRecord InPose = Good;
    InPose.m_bRestsInPose = 1;
    const std::vector<uint8_t> PoseModel = MakeModel({ &InPose, 1 });
    Manager.Update(0.0f, CMatrix());
    Physics.Create({ {}, nullptr, tp::res::Kpk(PoseModel) }, nullptr, &Manager, "four", nullptr);
    Physics.RequestReset(false);
    CHECK(IsNear(Step(0.0f, 0.0f), 1.0f, kHeight, 0.0f));

    const auto StepAside = [&](float X)
    {
        const CMatrix Place = MakePlace(X, 0.0f, 0.5f);
        Manager.Update(kFrame, Place);
        Physics.UpdateOld(kFrame, Place, {});

        return GetPlace(Manager.GetMatrices()[kTip]);
    };

    CHECK(StepAside(0.0f).m_Z < 0.4f);
    Physics.HoldStill(1);
    Physics.MoveAlong();
    CHECK(IsNear(StepAside(100.0f), 101.0f, kHeight, 0.5f));
    const CVector Moved = StepAside(100.0f);
    CHECK(Moved.m_X > 100.5f && Moved.m_Z < 0.49f);

    // One chain that cannot be made: only the last one takes the others with it.
    const ChainRecord Chains[] = { MakeFreeChain(3), Good, MakeFreeChain(3) };
    const std::vector<uint8_t> LastIsGood = MakeModel({ Chains, 2 });
    Physics.Create({ {}, nullptr, tp::res::Kpk(LastIsGood) }, nullptr, &Manager, "four", nullptr);
    CHECK(Physics.HasBones());

    const std::vector<uint8_t> LastIsBad = MakeModel(Chains);
    Physics.Create({ {}, nullptr, tp::res::Kpk(LastIsBad) }, nullptr, &Manager, "four", nullptr);
    CHECK(!Physics.HasBones());
}

/** @brief The same for a model that libtp moves. */
static void TestActorPhysicsNew(void)
{
    static constexpr int32_t kTip = 3;

    const std::vector<uint8_t> SkeletonFile = MakeSkeleton();
    const tp::mot::Cjf Skeleton{ std::span<const uint8_t>(SkeletonFile) };
    const tp::mot::PbsBone Bone = MakeFreeBone(false);
    tp::mot::CMotionManagerBase Manager;
    Manager.SetSkeleton(&Skeleton);
    Manager.Update(0.0f, CMatrix());

    ActorPhysics Physics;
    Physics.Create({ { &Bone, 1 }, nullptr, {} }, &Manager, nullptr, "four", nullptr);
    CHECK(Physics.HasBones());

    const auto Step = [&](float X)
    {
        const CMatrix Place = MakePlace(X, 0.0f, 0.0f);
        Manager.Update(0.0f, Place);
        Physics.UpdateNew(kFrame, GetPlace(Place));

        return GetPlace(Manager.GetMatrices()[kTip]);
    };

    Physics.RequestReset(true);
    CHECK(IsNear(Step(0.0f), 0.0f, kHeight - 1.0f, 0.0f, 0.01f));
    CHECK(Step(0.5f).m_X < 0.4f);

    // Asked to come to rest, it is there in the same frame.
    Physics.RequestRest();
    CHECK(IsNear(Step(0.5f), 0.5f, kHeight - 1.0f, 0.0f, 0.01f));

    const float Behind = Step(1.0f).m_X;
    CHECK(Behind < 0.95f);
    Physics.MoveAlong();
    CHECK(fabsf(Step(101.0f).m_X - Behind - 100.0f) < 0.1f);

    // With all of the motion it does not swing; without a command it does again after a while.
    const int32_t Joint = Manager.GetPhysicsBones().GetBones()[0].GetJoint();
    Physics.SetMotionShare(Joint, 1.0f, 0.0f);
    Physics.UpdateShares(kFrame);
    Step(101.0f);
    CHECK(IsNear(Step(105.0f), 106.0f, kHeight, 0.0f, 0.01f));

    Physics.EndMotionShare(Joint);
    Physics.UpdateShares(kFrame);
    CHECK(fabsf(Manager.GetPhysicsBones().GetBones()[0].GetMotionShare().m_Value - 0.9f) < 0.001f);

    for (int32_t i = 0; i < 240; ++i)
    {
        Physics.UpdateShares(kFrame);
        Step(105.0f);
    }

    CHECK(Step(105.0f).m_Y < kHeight - 0.9f);

    Physics.SetEnabled(false);
    CHECK(IsNear(Step(101.0f), 102.0f, kHeight, 0.0f));
}

/** @brief The wind of a stage's areas, and the way from one to another. */
static void TestStageWind(void)
{
    static constexpr uint32_t kAreas = 2;
    static constexpr float kAngles[kAreas][2] = { { 90.0f, 0.0f }, { 0.0f, 30.0f } };
    static constexpr float kStrengths[kAreas] = { 1.0f, 3.0f };
    static constexpr uint8_t kNumbers[kAreas][snow::WindAreaRecord::kDigitCount] = { { 0, 0 }, { 2, 1 } };
    static constexpr size_t kPointerInSettings = 4;

    FileBuilder File;
    File.Add(static_cast<int32_t>(kAreas));
    File.AddZeros(sizeof(uint32_t));
    const size_t Records = File.AddZeros(kAreas * sizeof(snow::WindAreaRecord));
    File.Link(kPointerInSettings, Records);

    for (size_t Index = 0; Index < kAreas; ++Index)
    {
        const size_t Record = Records + Index * sizeof(snow::WindAreaRecord);
        File.Write(Record + offsetof(snow::WindAreaRecord, m_NumberCount), int32_t{ 1 });
        File.Write(Record + offsetof(snow::WindAreaRecord, m_AngleY), kAngles[Index][0]);
        File.Write(Record + offsetof(snow::WindAreaRecord, m_AngleX), kAngles[Index][1]);
        File.Write(Record + offsetof(snow::WindAreaRecord, m_Strength), kStrengths[Index]);
        const size_t Digits = File.Add(kNumbers[Index][0]);
        File.Add(kNumbers[Index][1]);
        File.Link(Record + offsetof(snow::WindAreaRecord, m_Numbers), Digits);
    }

    const auto* const pSettings = reinterpret_cast<const snow::WindEnvironmentSettings*>(File.GetBytes().data());
    CHECK(pSettings->Get(File.GetBytes()).size() == kAreas);
    CHECK(pSettings->Get({ File.GetBytes().data(), File.GetSize() - 1 }).empty());

    snow::WindAreaSettingMan& Area = snow::WindAreaSettingMan::GetInstance();
    CHECK(!Area.ChangeTo(0, 0.0f)); // there is no stage yet
    Area.SetStage(pSettings->Get(File.GetBytes()));
    CHECK(Area.GetStrength() == 0.0f && !Area.ChangeTo(snow::WindAreaSettingMan::kNumberCount, 0.0f));

    CHECK(Area.ChangeTo(0, 5.0f)); // the first one comes at once
    Area.Update(kFrame);
    CHECK(Area.GetStrength() == 1.0f && IsNear(Area.GetDirection(), 1.0f, 0.0f, 0.0f));

    CHECK(Area.ChangeTo(12, 2.0f));
    Area.Update(1.0f);
    CHECK(Area.GetStrength() == 2.0f);
    Area.Update(1.0f);
    CHECK(Area.GetStrength() == 3.0f && IsNear(Area.GetDirection(), 0.0f, -0.5f, 0.866f));

    // It blows about there, now stronger, now weaker.
    StageWind& Wind = StageWind::GetInstance();
    CHECK(IsNear(Wind.GetWindAt({}), 0.0f, 0.0f, 0.0f, 1e-9f));
    Wind.Update(kFrame);
    const CVector First = Wind.GetWindAt({});
    Wind.Update(kFrame);
    const CVector Second = Wind.GetWindAt({});
    CHECK(First.m_Z > 0.0f && Second.m_Z > 0.0f && First.m_Z != Second.m_Z);

    CHECK(Area.ChangeTo(1, 0.0f)); // an area that the file does not name
    Area.Update(kFrame);
    Wind.Update(kFrame);
    CHECK(IsNear(Wind.GetWindAt({}), 0.0f, 0.0f, 0.0f, 1e-9f));
}

int main(void)
{
    TestPbs();
    TestPbc();
    TestChainTables();
    TestPhysicsBoneParam();
    TestPhysicsBone();
    TestWind();
    TestChain();
    TestChainAtAnyFrameRate();
    TestChainShapes();
    TestBinder();
    TestActorPhysicsOld();
    TestActorPhysicsNew();
    TestStageWind();

    printf("bones_tests: %d failures\n", s_Failures);

    return s_Failures;
}
