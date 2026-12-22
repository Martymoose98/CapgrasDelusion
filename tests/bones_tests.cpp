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

#include "game/CChainCollision.h"
#include "game/CModelMotionManager.h"
#include "game/CPhysicalChainModelBase.h"
#include "game/PhysicalChainTables.h"
#include "game/PhysicsBoneParam.h"
#include "game/SnowBonePhysicsBinder.h"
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

int main(void)
{
    TestPbs();
    TestPbc();
    TestChainTables();
    TestPhysicsBoneParam();
    TestPhysicsBone();
    TestWind();
    TestChain();
    TestChainShapes();
    TestBinder();

    printf("bones_tests: %d failures\n", s_Failures);

    return s_Failures;
}
