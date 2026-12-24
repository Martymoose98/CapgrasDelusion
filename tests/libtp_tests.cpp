/**
 * @brief Checks of libtp and the game's classes that need no game files. Ours. A failed check prints its line; the exit code is the
 * number of failures.
 */
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <numbers>
#include <numeric>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#define ZSTD_STATIC_LINKING_ONLY // ZSTD_estimateDStreamSize
#include <zstd.h>

#include <Windows.h>
#include <ShlObj.h>

#include "ActionFile.h"
#include "cgl/collision/CgoData.h"
#include "cgl/collision/CollisionManager.h"
#include "cgl/collision/Volumes.h"
#include "game/ActionTargets.h"
#include "game/ActorActionBody.h"
#include "game/ActorCrowd.h"
#include "game/ActorMan.h"
#include "game/ActorMovement.h"
#include "game/ActorPlayable.h"
#include "game/BgManager.h"
#include "game/CActor.h"
#include "game/CActorHumanNpc.h"
#include "game/CActorModelBase.h"
#include "game/CCamera.h"
#include "game/CGameTask.h"
#include "game/CHandleMan.h"
#include "game/CModelMotionManager.h"
#include "game/CStateSeekByPath.h"
#include "game/CTask.h"
#include "game/CTitleTask.h"
#include "game/CameraLook.h"
#include "game/CameraShakes.h"
#include "game/Chapters.h"
#include "game/CollisionWorld.h"
#include "game/EnvironmentAreas.h"
#include "game/FlagPoints.h"
#include "game/GameOverMenu.h"
#include "game/OptionMenu.h"
#include "game/OptionSettings.h"
#include "game/GameSaveDataManager.h"
#include "game/GameProgress.h"
#include "game/GroundMaterials.h"
#include "game/InfoWindow.h"
#include "game/InputManager.h"
#include "game/LerpParameter.h"
#include "game/LevelWorkID.h"
#include "game/NameInput.h"
#include "game/PlayerInput.h"
#include "game/PathSounds.h"
#include "game/SaveMenu.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptCommands.h"
#include "game/ScriptTable.h"
#include "game/StaffRoll.h"
#include "game/StageEnvironment.h"
#include "game/StageEnvironmentManager.h"
#include "game/StateActionMove.h"
#include "game/StateMessages.h"
#include "game/TextTable.h"
#include "game/TitleMenu.h"
#include "libtp/effect_lib/EmtPlayer.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SafeHandle.h"
#include "libtp/fnd/Text.h"
#include "libtp/fwk/ActionCommandExecutor.h"
#include "libtp/fwk/ActorManager.h"
#include "libtp/fwk/GameLoopTaskManager.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"
#include "libtp/gx/MaterialInstance.h"
#include "libtp/gx/MeshAsset.h"
#include "libtp/gx/MeshHead.h"
#include "libtp/gx/SceneCulling.h"
#include "libtp/gx/PassProgram.h"
#include "libtp/gx/SceneExposure.h"
#include "libtp/gx/SceneSpotLight.h"
#include "libtp/gx/TexHead.h"
#include "libtp/mot/CMotionManagerBase.h"
#include "libtp/movie/MovieReaderWin.h"
#include "libtp/res/Kpk.h"
#include "libtp/res/PieceStream.h"
#include "libtp/res/ResXonAssetParam.h"
#include "libtp/res/ResourceLoader.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/rs/LightUnits.h"
#include "libtp/rs/PassDecal.h"
#include "libtp/rs/SystemBuffers.h"
#include "libtp/tanda/Node.h"
#include "libtp/tanda/Triangles.h"
#include "libtp/xon/Bxon.h"
#include "wwise/AkVorbisDecoder.h"
#include "wwise/CAkAction.h"
#include "wwise/CAkAttenuation.h"
#include "wwise/CAkAudioLibIndex.h"
#include "wwise/CAkCompressorFX.h"
#include "wwise/CAkContainers.h"
#include "wwise/CAkDelayFX.h"
#include "wwise/CAkEvent.h"
#include "wwise/CAkFDNReverbFX.h"
#include "wwise/CAkGuitarDistortionFX.h"
#include "wwise/CAkLEngine.h"
#include "wwise/CAkListener.h"
#include "wwise/CAkMeterFX.h"
#include "wwise/CAkModulator.h"
#include "wwise/CAkMusicRenderer.h"
#include "wwise/CAkPBI.h"
#include "wwise/CAkParameterEQFX.h"
#include "wwise/CAkPeakLimiterFX.h"
#include "wwise/CAkPlayingMgr.h"
#include "wwise/CAkPath.h"
#include "wwise/CAkRTPCMgr.h"
#include "wwise/CAkRegistryMgr.h"
#include "wwise/CAkRoomVerbFX.h"
#include "wwise/CAkStateMgr.h"
#include "wwise/CAkURenderer.h"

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

static void TestHash(void)
{
    // The published FNV-1 test vectors, then a name whose hash docs/formats/pack_bxon.md gives.
    CHECK(tp::fnd::HashText("") == 0x811C9DC5);
    CHECK(tp::fnd::HashText("a") == 0x050C5D7E);
    CHECK(tp::fnd::HashText("foobar") == 0x31F0B262);
    CHECK(tp::fnd::HashText("material/master/master_rs_mlayer0") == 0x7CA4F6EB);
}

static void TestRelPtr(void)
{
    struct Sample
    {
        tp::fnd::RelPtr<char> m_Forward;
        char m_Between[4];
        tp::fnd::RelPtr<char> m_Backward;
        tp::fnd::RelPtr<char> m_Null;
    };

    static const int32_t Image[] = { 4, 0x00636261, -4, 0 };
    const Sample& View = *reinterpret_cast<const Sample*>(Image);

    CHECK(strcmp(View.m_Forward.Get(), "abc") == 0);
    CHECK(View.m_Backward.Get() == View.m_Forward.Get());
    CHECK(View.m_Null.Get() == nullptr);
}

static void TestText(void)
{
    tp::fnd::Text<4> Short("abcdef");
    CHECK(strcmp(Short.Get(), "abc") == 0);

    Short.Set(nullptr);
    CHECK(Short.IsEmpty());

    CHECK(Short.Format("%d", 123));
    CHECK(!Short.Format("%d", 1234));
    CHECK(strcmp(Short.Get(), "123") == 0);

    const tp::fnd::TextFormat<256> Path("%s%s", "data/", "info.arc");
    CHECK(strcmp(Path.Get(), "data/info.arc") == 0);
}

struct SamplePayload
{
    static constexpr uint32_t kTypeId = 0x1234;
    uint32_t m_Value;
};

struct OtherPayload
{
    static constexpr uint32_t kTypeId = 0x1235;
};

static void TestBxon(void)
{
    // Header, the type name "abc" at +20, the payload at +24.
    static uint32_t Image[] = { 0x4E4F5842, 3, 0x1234, 8, 8, 0x00636261, 77 };
    const tp::xon::BxonHeader& Header = *reinterpret_cast<const tp::xon::BxonHeader*>(Image);
    const capgras::ByteRange Bytes(Image, sizeof(Image));

    CHECK(tp::xon::IsBxon(Bytes, Image, sizeof(SamplePayload)));
    CHECK(!tp::xon::IsBxon(Bytes, Image, sizeof(SamplePayload) + 1));
    CHECK(strcmp(Header.m_TypeName.Get(), "abc") == 0);
    CHECK(Header.GetPayload<SamplePayload>() != nullptr && Header.GetPayload<SamplePayload>()->m_Value == 77);
    CHECK(Header.GetPayload<OtherPayload>() == nullptr);

    Image[1] = 2;
    CHECK(Header.GetPayload<SamplePayload>() == nullptr);
}

/**
 * @brief Loads a PACK and, if it is taken, follows everything in it. Returns the bytes of its names and data, 0 if it was refused.
 */
static size_t WalkPack(const std::vector<uint8_t>& Image)
{
    tp::res::ResourcePack Pack{ tp::fnd::HashTextPtr("test") };
    std::string Error;

    if (!Pack.Load(Image, Error))
    {
        return 0;
    }

    size_t Sum = 0;

    for (const tp::res::PackHeader::Import& Import : Pack.GetImports())
    {
        Sum += strlen(Import.m_Name.m_Text.Get());
    }

    for (const tp::res::PackHeader::File& File : Pack.GetFiles())
    {
        const tp::xon::BxonHeader* Bxon = tp::res::ResourcePack::GetBxon(File.m_Document.Get(), File.m_DocumentSize);
        Sum += strlen(File.m_Name.m_Text.Get()) + Pack.GetData(File).size() + (Bxon != nullptr ? strlen(Bxon->m_TypeName.Get()) : 0);
    }

    return Sum;
}

static void TestPack(void)
{
    // One import called "abc", one file called "abc" with a BXON and four bytes in the data part.
    static const uint32_t Words[] = {
        0x4B434150, 4,          112, 108, 4,            // PACK: the magic, the version, the sizes
        1,          20,         0,   0,   1,  16,       // +0x14: one import at +0x2C, no assets, one file at +0x38
        0,          28,         0,                      // +0x2C: the import; its name is at +0x4C
        0,          16,         28,  12,  0x80000000,   // +0x38: the file; its name is at +0x4C, its document at +0x50
        0x00636261,                                     // +0x4C: "abc"
        0x4E4F5842, 3,          1,   8,   8,  0x00636261, 77, // +0x50: BXON, the type name "abc", the payload
        0x12345678,                                     // +0x6C: the data part
    };

    std::vector<uint8_t> Image(sizeof(Words));
    memcpy(Image.data(), Words, sizeof(Words));

    CHECK(WalkPack(Image) == 13); // three texts and the data: 3 + 3 + 3 + 4

    // Damage: no single wrong byte and no cut may lead outside the image. A crash is the failure here.
    static constexpr size_t kHeaderPartSize = 108;
    static constexpr uint8_t kDamage[] = { 0x00, 0x7F, 0x80, 0xFF };

    for (size_t Index = 0; Index < Image.size(); ++Index)
    {
        for (const uint8_t Value : kDamage)
        {
            std::vector<uint8_t> Damaged = Image;
            Damaged[Index] = Value;
            WalkPack(Damaged);
        }

        const std::vector<uint8_t> Cut(Image.begin(), Image.begin() + static_cast<ptrdiff_t>(Index));
        CHECK((WalkPack(Cut) != 0) == (Index == kHeaderPartSize));
    }
}

static void TestTexHead(void)
{
    // A 4 x 4 BC7 texture of one mip: 16 bytes of pixels at +0x10 of the data part, the subresource right behind the header.
    static uint32_t Image[] = {
        4, 4, 1, 1, 16, 0x80000010, 0x01011900, 1, 4, // format byte 25, 2D
        0, 0, 16, 0, 16, 0, 4, 4, 1, 1,               // offset, row pitch, slice pitch, 4 x 4 x 1, one row of blocks
    };

    const tp::gx::tpGxTexHead& Texture = *reinterpret_cast<const tp::gx::tpGxTexHead*>(Image);
    const capgras::ByteRange Bytes(Image, sizeof(Image));

    CHECK(Texture.HasData() && Texture.GetDataOffset() == 0x10);
    CHECK(Texture.m_Dimension == tp::gx::TexDimension::Tex2D);
    CHECK(tp::rhi::GetDxgiFormat(Texture.GetFormat()) == DXGI_FORMAT_BC7_UNORM);
    CHECK(tp::rhi::GetDxgiFormat(tp::rhi::Format::Unknown) == DXGI_FORMAT_UNKNOWN);
    CHECK(Texture.IsIntact(Bytes));

    Image[4] = 15; // one byte of pixels too few
    CHECK(!Texture.IsIntact(Bytes));

    Image[6] = 0x0101FF00; // a format byte past the table
    CHECK(Texture.GetFormat() == tp::rhi::Format::Unknown);
}

static void TestMeshHead(void)
{
    // One triangle: a bone called "abc", one shape with positions only, one material slot "abc", one submesh. The pointers are 0
    // here and set below.
    static constexpr uint32_t kOne = 0x3F800000; // 1.0f
    static uint32_t Image[] = {
        0, 0, 0, kOne, kOne, 0,                    // the box: 0 to (1, 1, 0)
        36, 0x80000000, 6, 0x80000024, 0x40000000, // 36 bytes of vertices, 6 of indices behind them, the flags
        1, 0, 0, 0, 1, 0, 1, 0, 1, 0,              // counts and pointers: bones, skin, shapes, material slots, submeshes
        0, 0xFFFFFFFF, 0, 0, 0, kOne, kOne, kOne, kOne, 0, 0, 0, // the bone
        0, 0, 0, 3, 3, 2, 0, 1, 0, 0,              // the shape: 3 vertices, 3 indices of 2 bytes, 1 stream
        0, 0, 0,                                   // the material slot
        0, 0, 0, 3, 0, 0, 0, kOne, kOne, 0,        // the submesh
        0x00636261,                                // "abc"
        0, 0, 0, 12, 0, 0,                         // the stream: positions of 12 bytes
    };

    static constexpr size_t kWord = sizeof(uint32_t);
    static constexpr size_t kBone = sizeof(tp::gx::tpGxMeshHead) / kWord;
    static constexpr size_t kShape = kBone + sizeof(tp::gx::tpGxMeshHead::Bone) / kWord;
    static constexpr size_t kSlot = kShape + sizeof(tp::gx::tpGxMeshHead::Shape) / kWord;
    static constexpr size_t kSubMesh = kSlot + sizeof(tp::gx::tpGxMeshHead::MaterialSlot) / kWord;
    static constexpr size_t kName = kSubMesh + sizeof(tp::gx::tpGxMeshHead::SubMesh) / kWord;
    static constexpr size_t kStream = kName + 1;

    const auto Point = [](size_t From, size_t To) { Image[From] = static_cast<uint32_t>((To - From) * kWord); };
    Point(12, kBone);
    Point(16, kShape);
    Point(18, kSlot);
    Point(20, kSubMesh);
    Point(kBone, kName);
    Point(kShape + 8, kStream);
    Point(kSlot, kName);
    Point(kSlot + 1, kName);

    static const uint16_t kIndices[] = { 0, 1, 2, 0 }; // 36 bytes of positions stand before them
    std::vector<uint8_t> Data(36 + sizeof(kIndices), 0);
    memcpy(Data.data() + 36, kIndices, sizeof(kIndices));

    const tp::gx::tpGxMeshHead& Mesh = *reinterpret_cast<const tp::gx::tpGxMeshHead*>(Image);
    const capgras::ByteRange Bytes(Image, sizeof(Image));

    CHECK(Mesh.IsIntact(Bytes) && Mesh.FitsData(Data));
    CHECK(strcmp(Mesh.GetMaterials()[0].m_Name.Get(), "abc") == 0);
    CHECK(tp::gx::tpGxMeshHead::GetStreams(Mesh.GetShapes()[0])[0].m_Stride == 12);
    CHECK(!Mesh.FitsData({ Data.data(), 36 + 5 }));
    CHECK(!Mesh.IsIntact(capgras::ByteRange(Image, sizeof(Image) - 1)));

    Data[36] = 3; // a fourth vertex
    CHECK(!Mesh.FitsData(Data));
    Data[36] = 0;

    // Damage: with any one word wrong, the checks themselves may not leave the image. A crash is the failure here.
    for (uint32_t& Word : Image)
    {
        for (const uint32_t Value : { 0u, 4u, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu })
        {
            const uint32_t Right = Word;
            Word = Value;

            if (Mesh.IsIntact(Bytes))
            {
                Mesh.FitsData(Data);
            }

            Word = Right;
        }
    }

    CHECK(Mesh.IsIntact(Bytes) && Mesh.FitsData(Data));

    using tp::gx::MeshSemantic;
    CHECK(tp::rhi::GetDxgiFormat(tp::gx::GetStreamFormat(MeshSemantic::Position, 12)) == DXGI_FORMAT_R32G32B32_FLOAT);
    CHECK(tp::rhi::GetDxgiFormat(tp::gx::GetStreamFormat(MeshSemantic::Tangent, 4)) == DXGI_FORMAT_R8G8B8A8_SNORM);
    CHECK(tp::rhi::GetDxgiFormat(tp::gx::GetStreamFormat(MeshSemantic::TexCoord, 4)) == DXGI_FORMAT_R16G16_FLOAT);
    CHECK(tp::rhi::GetDxgiFormat(tp::gx::GetStreamFormat(MeshSemantic::BoneWeight, 8)) == DXGI_FORMAT_R32G32_FLOAT);
    CHECK(tp::gx::GetStreamFormat(MeshSemantic::Normal, 12) == tp::rhi::Format::Unknown);
}

static void TestMaterial(void)
{
    // A .xap with one material: a parameter "abc" of 0.5 and a texture register "abc" with the file "abc".
    static const uint32_t kNameHash = tp::fnd::HashText("abc");
    uint32_t Image[] = {
        0x4E4F5842, 3, 0x38FB29F0, 8, 8, 0x00636261,        // BXON; the type name at +0x14 serves as every name below
        1, 12, 0, 0,                                        // +0x18: one object, no references
        4,                                                  // +0x28: its pointer
        0x3ABE8760, kNameHash, 0, 1, 32, 1, 80, 0, 0, 0, 0, 0x0101, // +0x2C
        kNameHash, 0, 0, 1, 4,                              // +0x5C: the constant buffer
        kNameHash, 0, 0x3F000000, 0, 0, 0, 0, 0, 0,         // +0x70: its parameter
        kNameHash, 0, kNameHash, 0, 0,                      // +0x94: the texture
    };

    static constexpr size_t kText = 5;
    static constexpr size_t kMaterial = 11;
    static constexpr size_t kBuffer = 23;
    static constexpr size_t kParameter = 28;
    static constexpr size_t kTexture = 37;
    const auto Point = [&Image](size_t From, size_t To)
    { Image[From] = static_cast<uint32_t>((static_cast<int64_t>(To) - static_cast<int64_t>(From)) * 4); };
    Point(7, 10);
    Point(kMaterial + 2, kText);
    Point(kMaterial + 4, kBuffer);
    Point(kMaterial + 6, kTexture);
    Point(kBuffer + 1, kText);
    Point(kBuffer + 4, kParameter);
    Point(kParameter + 1, kText);
    Point(kTexture + 1, kText);
    Point(kTexture + 3, kText);

    tp::res::ResXonAssetParam Asset;
    Asset.SetHeader(tp::fnd::HashTextPtr("abc.xap"), { reinterpret_cast<const uint8_t*>(Image), sizeof(Image) });
    const auto* Material = Asset.FindObject<tp::gx::tpGxMaterialInstanceV2>();

    CHECK(Material != nullptr);

    if (Material != nullptr)
    {
        CHECK(Material->m_BlendMode.m_Value == tp::gx::MaterialBlend::AlphaTest && Material->m_BlendMode.m_bIsSet == 1);
        CHECK(Material->FindParameter("abc") != nullptr && Material->FindParameter("abc")[0] == 0.5f);
        CHECK(Material->FindTexture("abc") != nullptr && strcmp(Material->FindTexture("abc")->m_File.m_Text.Get(), "abc") == 0);
        CHECK(Material->FindParameter("abd") == nullptr && Material->FindTexture("abd") == nullptr);
    }

    Image[kMaterial] = 1; // another type
    CHECK(Asset.FindObject<tp::gx::tpGxMaterialInstanceV2>() == nullptr);
}

/** @brief A model with two levels and two materials: which one a slot gets. */
static void TestMeshAsset(void)
{
    static const uint32_t kFirst = tp::fnd::HashText("a");
    static const uint32_t kSecond = tp::fnd::HashText("b");
    uint32_t Image[] = {
        0x4E4F5842, 3, 0x38FB29F0, 8, 12, 0x00000061, 0x00000062, // BXON; the type name at [5] and the text behind it serve as names
        1, 12, 0, 0, 4,                                           // 7: one object, no references; 11: its pointer
        0x8DDAB24E, 0x3DCCCCCD, 2, 0, 2, 0,                       // 12: the model, not drawn below a tenth of the screen
        kFirst, 0, 0, 0, 0, 0,                                    // 18: the first level, without a slot
        kFirst, 0, 0, 0x3F000000, 1, 0,                           // 24: the second, from a half on
        kFirst, 0, kSecond, 0,                                    // 30: its slot "a" has the material "b"
        kFirst, 0, kSecond, 0,                                    // 34: the material "a", in the PACK "b"
        kSecond, 0, kFirst, 0,                                    // 38: and the other way round
    };

    static constexpr size_t kFirstText = 5;
    static constexpr size_t kModel = 12;
    static constexpr size_t kLevels = 18;
    static constexpr size_t kSlot = 30;
    static constexpr size_t kMaterials = 34;
    const auto Point = [&Image](size_t From, size_t To)
    { Image[From] = static_cast<uint32_t>((static_cast<int64_t>(To) - static_cast<int64_t>(From)) * 4); };
    Point(4, 7);
    Point(8, 11);
    Point(11, kModel);
    Point(kModel + 3, kLevels);
    Point(kModel + 5, kMaterials);
    Point(kLevels + 1, kFirstText);
    Point(kLevels + 5, kSlot);
    Point(kLevels + 7, kFirstText);
    Point(kLevels + 11, kSlot);
    Point(kSlot + 1, kFirstText);
    Point(kSlot + 3, kFirstText + 1);
    Point(kMaterials + 1, kFirstText);
    Point(kMaterials + 3, kFirstText + 1);
    Point(kMaterials + 5, kFirstText + 1);
    Point(kMaterials + 7, kFirstText);

    tp::res::ResXonAssetParam Asset;
    Asset.SetHeader(tp::fnd::HashTextPtr("a.xap"), { reinterpret_cast<const uint8_t*>(Image), sizeof(Image) });
    const auto* Model = Asset.FindObject<tp::gx::tpGxMeshAssetV2>();

    CHECK(Model != nullptr);

    if (Model != nullptr)
    {
        const auto IsIn = [Model](uint32_t Level, const char* SlotName, const char* PackName)
        {
            const tp::gx::tpGxMeshAssetV2::Material* Material = Model->FindMaterial(Level, SlotName);

            return Material != nullptr && strcmp(Material->m_PackName.m_Text.Get(), PackName) == 0;
        };

        CHECK(Model->GetLevels().size() == 2 && Model->GetLevels()[1].m_ScreenSize == 0.5f);
        CHECK(IsIn(1, "a", "a")); // through the material "b"
        CHECK(IsIn(0, "a", "b")); // this level has no slot, so it is the first material
        CHECK(IsIn(1, "c", "b") && Model->FindMaterial(2, "a") == nullptr);
    }

    Point(kSlot + 1, 1000); // a name outside the file
    CHECK(Asset.FindObject<tp::gx::tpGxMeshAssetV2>() == nullptr);
}

/** @brief The inverse of a projection, by going there and back; and the scene's constants as the shaders have them. */
static void TestProjection(void)
{
    const tp::K_MATH::CMatrix Projection = tp::K_MATH::MakeProjection(1.0f, 1.5f, 0.1f, 100.0f);
    const tp::K_MATH::CMatrix Both = tp::K_MATH::InverseProjection(Projection) * Projection;

    for (int Row = 0; Row < 4; ++Row)
    {
        for (int Column = 0; Column < 4; ++Column)
        {
            CHECK(std::abs(Both.m_Rows[Row][Column] - (Row == Column ? 1.0f : 0.0f)) < 1e-5f);
        }
    }

    // The near plane is 0 and the far one 1, for what lies along -z.
    const auto GetDepth = [&Projection](float Z) { return (Projection.m_Rows[2][2] * Z + Projection.m_Rows[2][3]) / -Z; };
    CHECK(std::abs(GetDepth(-0.1f)) < 1e-6f && std::abs(GetDepth(-100.0f) - 1.0f) < 1e-5f);
}

static void TestPassProgram(void)
{
    // A PACK with one asset, "a.b": a pass program with two switches, "a.b" of 0 or 1 and "def" of 2 or 5, and one entry, for 1 and 5.
    static const uint32_t kFirstName = tp::fnd::HashText("a.b");
    static const uint32_t kSecondName = tp::fnd::HashText("def");
    const uint32_t Key = tp::gx::AssetPassProgram::MakeKey({ 1, 5 });
    uint32_t Image[] = {
        0x4B434150, 4, 0, 0, 0, 0, 0, 1, 4, 0, 0,  // the PACK: one asset, its table behind the header
        kFirstName, 0, 0, 0, 0,                    // 11: the asset
        0x4E4F5842, 3, 0x38FB29F0, 0, 8,           // 16: BXON
        0x00622E61, 0x00666564, 1, 4, 0, 0,        // 21: the two names; 23: one object, no references
        4,                                         // 27: its pointer
        0x09C6E2AC, kFirstName, 0, 2, 0, 1, 0,     // 28: the program
        kFirstName, 0, 0, 2, 0,                    // 35: its switches
        kSecondName, 0, 2, 2, 0,                   // 40
        0, 1, 2, 5,                                // 45: their values
        Key, 7, 8,                                 // 49: its entry
    };

    static constexpr size_t kPackSizes = 2;
    static constexpr size_t kAsset = 11;
    static constexpr size_t kDocument = 16;
    static constexpr size_t kNames = 21;
    static constexpr size_t kHeader = 23;
    static constexpr size_t kObject = 27;
    static constexpr size_t kProgram = 28;
    static constexpr size_t kSwitches = 35;
    static constexpr size_t kValues = 45;
    static constexpr size_t kEntry = 49;
    const auto Point = [&Image](size_t From, size_t To)
    { Image[From] = static_cast<uint32_t>((static_cast<int64_t>(To) - static_cast<int64_t>(From)) * 4); };
    Image[kPackSizes] = sizeof(Image);
    Image[kPackSizes + 1] = sizeof(Image);
    Point(8, kAsset);
    Point(kAsset + 1, kNames);
    Image[kAsset + 2] = sizeof(Image) - kDocument * 4;
    Point(kAsset + 3, kDocument);
    Point(kDocument + 3, kNames);
    Point(kDocument + 4, kHeader);
    Point(kHeader + 1, kObject);
    Point(kObject, kProgram);
    Point(kProgram + 2, kNames);
    Point(kProgram + 4, kSwitches);
    Point(kProgram + 6, kEntry);
    Point(kSwitches + 1, kNames);
    Point(kSwitches + 4, kValues);
    Point(kSwitches + 6, kNames + 1);
    Point(kSwitches + 9, kValues + 2);

    tp::res::ResourceFactory Factory;
    Factory.Register("b", [](void) { return std::make_unique<tp::res::ResXonAssetParam>(); });
    Factory.RegisterAsset<tp::gx::AssetPassProgram>(tp::gx::tpGxPassProgram::kTypeId);
    CHECK(Factory.CreateAsset(tp::gx::tpGxPassProgram::kTypeId) != nullptr && Factory.CreateAsset(1) == nullptr);

    const auto Load = [&Factory, &Image](tp::res::ResourcePack& Pack)
    {
        const uint8_t* const Bytes = reinterpret_cast<const uint8_t*>(Image);
        std::string Error;
        CHECK(Pack.Load({ Bytes, Bytes + sizeof(Image) }, Error));
        Pack.CreateResources(Factory);
        Pack.InitResources();

        return Pack.GetAsset<tp::gx::AssetPassProgram>();
    };

    tp::res::ResourcePack Pack(tp::fnd::HashTextPtr("pass"));
    const tp::gx::AssetPassProgram* Program = Load(Pack);
    CHECK(Program != nullptr);

    if (Program != nullptr)
    {
        tp::gx::VariantValues Values = Program->GetDefaults();
        CHECK((Values == tp::gx::VariantValues{ 0, 2 }) && Program->FindEntry(Values) == nullptr);
        CHECK(Program->HasVariant("def") && !Program->HasVariant("deg"));

        // 3 is not a value of the second switch, which goes back to its default; an unknown switch changes nothing.
        Program->SetVariant(Values, "a.b", 1);
        Program->SetVariant(Values, "def", 5);
        CHECK(Program->FindEntry(Values) != nullptr && Program->FindEntry(Values)->m_PixelShader == 8);
        Program->SetVariant(Values, "deg", 5);
        Program->SetVariant(Values, "def", 3);
        CHECK((Values == tp::gx::VariantValues{ 1, 2 }));

        Values = { 7, 5 };
        Program->Correct(Values);
        CHECK((Values == tp::gx::VariantValues{ 0, 5 }));

        // Its shaders are not in the PACK.
        CHECK(!Program->GetShaders(*Program->FindEntry({ 1, 5 })).m_Vertex);
    }

    // FNV-1a over four zero bytes: the offset basis times the prime to the fourth.
    CHECK(tp::gx::AssetPassProgram::MakeKey({}) == 0x811C9DC5 && tp::gx::AssetPassProgram::MakeKey({ 0 }) == 0x4B95F515);

    Image[kProgram + 3] = 1000; // more switches than there is room for
    tp::res::ResourcePack Damaged(tp::fnd::HashTextPtr("damaged"));
    CHECK(Load(Damaged) == nullptr);
}

/**
 * @brief Writes down what the manager calls, and needs two frames to start.
 */
class RecordingTask final : public tp::fwk::GameLoopTask
{
public:
    RecordingTask(char Letter, std::string& Record) : m_Letter(Letter), m_Record(Record) {}

    bool OnInitialize(State) override { return ++m_InitializeCalls == 2; }
    bool OnFinalize(void) override
    {
        m_Record += '-';
        m_Record += m_Letter;

        return true;
    }
    void OnUpdate(const tp::fwk::FrameInfo&) override { m_Record += m_Letter; }

private:
    char m_Letter;
    std::string& m_Record;
    int32_t m_InitializeCalls = 0;
};

static void TestTaskManager(void)
{
    std::string Record;
    RecordingTask Low('l', Record);
    RecordingTask High('h', Record);
    RecordingTask Newer('n', Record);
    RecordingTask Paused('p', Record);
    RecordingTask Scene('s', Record);
    tp::fwk::GameLoopTaskManager Manager;
    const tp::fwk::FrameInfo Frame;

    Manager.Add(Low, 1, true);
    Manager.Add(High, 5, true);
    Manager.Add(Newer, 1, true);
    Manager.Add(Paused, 9, false);
    Manager.Add(Scene, 3, true, tp::fwk::GameLoopTask::Group::Game);

    Manager.SystemUpdate();
    Manager.RunOnUpdate(Frame);
    CHECK(Record.empty()); // nobody has finished starting

    Manager.SystemUpdate();
    Manager.RunOnUpdate(Frame);
    CHECK(Record == "hsnl"); // by priority, the newer of two equal ones first, the paused one not at all

    Record.clear();
    CHECK(Manager.Finalize(1000));
    CHECK(Record == "-s-l-h-n-p"); // the higher group first
}

/** @brief Makes a relative pointer reach Target. */
template <typename T>
static void SetRelPtr(tp::fnd::RelPtr<T>& Pointer, const void* Target)
{
    const int32_t Offset = static_cast<int32_t>(static_cast<const uint8_t*>(Target) - reinterpret_cast<const uint8_t*>(&Pointer));
    memcpy(static_cast<void*>(&Pointer), &Offset, sizeof(Offset));
}

static bool IsNear(float Value, float Expected)
{
    static constexpr float kTolerance = 0.0001f;

    return Value > Expected - kTolerance && Value < Expected + kTolerance;
}

template <size_t Count>
static bool AreNear(const float* Values, const float (&Expected)[Count])
{
    return std::equal(Values, Values + Count, Expected, IsNear);
}

/** @brief The constants of a camera and of the light on characters; expected is what retail's 0x1407EDD40 makes of the same. */
static void TestSceneConstants(void)
{
    tp::K_MATH::CMatrix View;
    View.SetColumn(tp::K_MATH::kTranslationColumn, { -1.0f, -2.0f, -3.0f });

    tp::rs::SystemCbScene Scene;
    Scene.SetCamera(View, tp::K_MATH::MakeProjection(1.0f, 2.0f, 0.1f, 100.0f), 0.1f, 100.0f, true);
    CHECK(AreNear(Scene.m_CameraPosition, { 1.0f, 2.0f, 3.0f }) && AreNear(Scene.m_CameraDirection, { 0.0f, 0.0f, 1.0f }));
    CHECK(AreNear(Scene.m_IrisCausticsLightDirection, { 0.0f, -0.70710677f, -0.70710677f }));
    CHECK(IsNear(Scene.m_CameraFov, 1.0f) && IsNear(Scene.m_UvToView[0], 2.0f * Scene.m_UvToView[1]));
    CHECK(memcmp(&Scene.m_PreviousView, &Scene.m_View, sizeof(Scene.m_View)) == 0);

    // One step to the side: the last frame's camera is kept.
    const tp::K_MATH::CMatrix Projection = Scene.m_Projection;
    View.m_Rows[0][tp::K_MATH::kTranslationColumn] = -5.0f;
    Scene.SetCamera(View, Projection, 0.1f, 100.0f, false);
    CHECK(IsNear(Scene.m_CameraPosition[0], 5.0f) && IsNear(Scene.m_PreviousInverseView.m_Rows[0][3], 1.0f));

    tp::rs::CharacterLight Light;
    std::copy_n(std::array{ 1.0f, 0.5f, 0.25f }.data(), 3, Light.m_RimColor);
    Light.m_RimIntensity = 2.0f;
    Light.m_RimPower = 3.0f;
    Light.m_RimAngleY = 30.0f;
    Light.m_RimAngleX = 60.0f;
    std::copy_n(std::array{ 0.5f, 1.0f, 0.0f }.data(), 3, Light.m_ReflectorColor);
    Light.m_ReflectorIntensity = 4.0f;
    Light.m_ReflectorAngleY = -45.0f;
    Light.m_ReflectorAngleX = 20.0f;
    Light.m_EyeFixedLightOffset[0] = 5.0f;
    Light.m_EyeFixedLightOffset[1] = 6.0f;
    Light.m_bEyeFixedLight = 1;

    Scene.SetCharacterLight(Light);
    CHECK(AreNear(Scene.m_EyeFixedLightOffsetDirection, { 5.0f, 6.0f, 0.0f, 1.0f }));

    const tp::rs::SystemCbRimLight Rim = tp::rs::MakeRimLightConstants(Light);
    CHECK(AreNear(Rim.m_RimLightColor, { 2.0f, 1.0f, 0.5f }) && Rim.m_RimLightPower == 3.0f);
    CHECK(AreNear(&Rim.m_RimLightDirection.m_X, { 0.5f, -0.75f, -0.43301266f }));
    CHECK(AreNear(Rim.m_ReflectorHarmonics[0], { 2.363272f, 4.726544f, 0.0f, 1.0f }));
    CHECK(AreNear(Rim.m_ReflectorHarmonics[1], { -0.9899449f, -1.9798898f, 0.0f, 1.0f }));
    CHECK(AreNear(Rim.m_ReflectorHarmonics[2], { 2.719851f, 5.439702f, 0.0f, 1.0f }));
    CHECK(AreNear(Rim.m_ReflectorHarmonics[3], { -2.8944054f, -5.7888107f, 0.0f, 1.0f }));
}

/** @brief The constants of the sun and the sky; the expected numbers are what retail's 0x1407E8710 makes of the same. */
static void TestLightConstants(void)
{
    static constexpr float kEv = 5.0f;
    static constexpr float kHalfRoot = std::numbers::sqrt2_v<float> / 2.0f; // of a quarter turn

    CHECK(IsNear(tp::rs::GetExposure(kEv), 1.0f / 38.4f));
    CHECK(IsNear(tp::rs::LuminanceToEv(1.0f), 3.0f) && IsNear(tp::rs::LuminanceToEv(0.0f), -1.0f));
    CHECK(IsNear(tp::rs::EvToLuminance(tp::rs::LuminanceToEv(20.0f)), 20.0f));

    const tp::rs::SystemCbLight Nothing = tp::rs::MakeLightConstants({}, nullptr, kEv, 1.0f);
    CHECK(Nothing.m_SunColor[0] == 1.0f && Nothing.m_SunIntensity == 0.0f && Nothing.m_SunDirection[1] == -1.0f);
    CHECK(Nothing.m_SkyDiffuseIntensity[0] == 1.0f && Nothing.m_SkyHarmonics[0].m_X == 0.0f);

    tp::rs::SunLight Sun;
    std::copy_n(std::array{ 1.0f, 0.5f, 0.25f }.data(), 3, Sun.m_Color);
    Sun.m_Intensity = 1000.0f;
    Sun.m_Direction = { 0.6f, -0.8f, 0.0f };

    tp::gx::SceneSkyLight Sky;
    Sky.m_DiffuseIntensity = 2.0f;
    Sky.m_SpecularIntensity = 3.0f;
    std::copy_n(std::array{ 1.0f, 0.5f, 0.25f }.data(), 3, Sky.m_DiffuseColor);
    std::copy_n(std::array{ 0.25f, 0.5f, 1.0f }.data(), 3, Sky.m_SpecularColor);
    Sky.m_bHasReferenceEv = true;
    Sky.m_ReferenceEv = 6.0f;
    Sky.m_Rotation = { 0.0f, kHalfRoot, 0.0f, kHalfRoot };
    Sky.m_TextureEv = 4.0f;
    Sky.m_Harmonics[8] = { 2.4f, 2.5f, 2.6f };

    // Seen first at 7, then the scene gets as bright as 8: a tenth of a second later a fifth of the way is done.
    tp::rs::SkyAdaptation Adaptation;
    CHECK(IsNear(Adaptation.Update(&Sky, 7.0f, 0.1f, false), 2.0f));
    const float Factor = Adaptation.Update(&Sky, 8.0f, 0.1f, false);
    CHECK(IsNear(Factor, std::exp2(1.2f)));

    const tp::rs::SystemCbLight Light = tp::rs::MakeLightConstants(Sun, &Sky, kEv, Factor);
    CHECK(AreNear(Light.m_SunColor, { 1.0f, 0.21763763f, 0.04736614f }) && IsNear(Light.m_SunIntensity, 26.041666f));
    CHECK(AreNear(Light.m_SunDirection, { 0.6f, -0.8f, 0.0f }));
    CHECK(AreNear(Light.m_SkyDiffuseIntensity, { 0.05208333f, 0.02604167f, 0.01302083f, 1.0f }));
    CHECK(AreNear(Light.m_SkySpecularIntensity, { 0.04487102f, 0.08974204f, 0.17948408f, 0.05208333f }));
    CHECK(AreNear(&Light.m_SkyHarmonics[8].m_X, { 2.4f, 2.5f, 2.6f, 0.0f }));
    CHECK(AreNear(Light.m_SkyTurnBack.m_Rows[0], { 0.0f, 0.0f, -1.0f, 0.0f }));
    CHECK(AreNear(Light.m_SkyTurnBack.m_Rows[2], { 1.0f, 0.0f, 0.0f, 0.0f }));

    // A cut is followed at once, and a sky that names no exposure is as bright as it is.
    CHECK(IsNear(Adaptation.Update(&Sky, 9.0f, 0.1f, true), 8.0f));
    Sky.m_bHasReferenceEv = false;
    CHECK(Adaptation.Update(&Sky, 9.0f, 0.1f, false) == 1.0f && Adaptation.Update(nullptr, 2.0f, 0.1f, false) == 1.0f);

    tp::gx::SceneLocalSkyLight Local;
    Local.m_Intensity = 2.0f;
    std::copy_n(std::array{ 1.0f, 0.5f, 0.25f }.data(), 3, Local.m_Color);
    Local.m_bCorrectsParallax = true;
    Local.m_BoxPosition = { 1.0f, 2.0f, 3.0f };
    Local.m_BoxRotation = Sky.m_Rotation;
    Local.m_BoxHalfSize = { 4.0f, 5.0f, 6.0f };

    const tp::rs::SystemCbLocalIbl Ibl = tp::rs::MakeLocalIblConstants(&Local, kEv);
    CHECK(AreNear(Ibl.m_BoxTransformInverse[0], { 0.0f, 0.0f, -1.0f, 3.0f }) &&
          AreNear(Ibl.m_BoxTransformInverse[2], { 1.0f, 0.0f, 0.0f, -1.0f }));
    CHECK(AreNear(Ibl.m_BoxHalfExtent, { 4.0f, 5.0f, 6.0f }) && AreNear(Ibl.m_Intensity, { 0.05208333f, 0.02604167f, 0.01302083f }));
    CHECK(Ibl.m_Count == 1 && Ibl.m_bParallaxCorrect == 1 && tp::rs::MakeLocalIblConstants(nullptr, kEv).m_Count == 0);

    // Whole pixels, and never more than there are.
    const auto Half = tp::rs::CbDynamicResolution::Make(1001, 501, 0.5f);
    CHECK(Half.m_DynamicSize[0] == 500.0f && Half.m_DynamicSize[1] == 250.0f && IsNear(Half.m_Downscale[0], 500.0f / 1001.0f));
    CHECK(tp::rs::CbDynamicResolution::Make(1001, 501, 2.0f).m_DynamicSize[0] == 1001.0f);
}

/** @brief The fast transform against the sum it stands for. */
static void TestVorbisTransform(void)
{
    static constexpr uint32_t kBlockSizes[] = { 64, 256, 2048 };
    static constexpr double kTolerance = 0.0001;

    for (const uint32_t BlockSize : kBlockSizes)
    {
        std::vector<float> Input(BlockSize / 2);
        std::vector<float> Output(BlockSize);
        double WorstError = 0.0;

        for (size_t Index = 0; Index < Input.size(); ++Index)
        {
            Input[Index] = static_cast<float>(Index * 7919 % 1000) / 500.0f - 1.0f;
        }

        AkVorbisMdct(BlockSize).Inverse(Input.data(), Output.data());

        for (uint32_t Sample = 0; Sample < BlockSize; Sample += 7)
        {
            double Sum = 0.0;

            for (uint32_t Index = 0; Index < BlockSize / 2; ++Index)
            {
                Sum += Input[Index] * std::cos(2.0 * std::numbers::pi / BlockSize * (Sample + 0.5 + BlockSize / 4.0) * (Index + 0.5));
            }

            WorstError = std::max(WorstError, std::abs(Sum - Output[Sample]));
        }

        CHECK(WorstError < kTolerance);
    }
}

/** @brief Three words of 1, 2 and 2 bits: 0, 10 and 11, read from the first bit on. */
static void TestVorbisCodebook(void)
{
    // 1 dimension (4 bits), 3 entries (14), not ordered (1), lengths of 1 bit (3), all used (1), lengths 1 2 2 (3), no values (1).
    static constexpr uint32_t kBook = 1u | 3u << 4 | 0u << 18 | 1u << 19 | 0u << 22 | 0b110u << 23 | 0u << 26;

    uint8_t Bytes[sizeof(kBook)];
    memcpy(Bytes, &kBook, sizeof(kBook));
    AkBitReader Setup(Bytes);
    AkVorbisCodebook Book;
    CHECK(Book.Unpack(Setup) && Setup.GetPosition() == 27);

    static constexpr uint8_t kWords[] = { 0b01101 }; // 1 0, 1 1, 0
    AkBitReader Words(kWords);
    CHECK(Book.DecodeEntry(Words) == 1);
    CHECK(Book.DecodeEntry(Words) == 2);
    CHECK(Book.DecodeEntry(Words) == 0);
}

/** @brief Two channels: the number of the frame, and 1. */
class CountingReader final : public AkSampleReader
{
public:
    CountingReader(uint64_t FrameCount, uint32_t SampleRate) noexcept
    {
        m_Format.m_ChannelCount = 2;
        m_Format.m_SampleRate = SampleRate;
        m_Format.m_FrameCount = FrameCount;
        m_Format.m_LoopEnd = FrameCount;
    }

    const AkMediaFormat& GetFormat(void) const noexcept override { return m_Format; }
    void Seek(uint64_t Frame) override { m_Position = Frame; }

    uint32_t Read(float* Output, uint32_t FrameCount) override
    {
        uint32_t Done = 0;

        for (; Done < FrameCount && m_Position < m_Format.m_FrameCount; ++Done, ++m_Position)
        {
            *Output++ = static_cast<float>(m_Position);
            *Output++ = 1.0f;
        }

        return Done;
    }

    AkMediaFormat m_Format;

private:
    uint64_t m_Position = 0;
};

class CountingMedia final : public AkMedia
{
public:
    explicit CountingMedia(uint64_t FrameCount, uint32_t SampleRate = kAkSampleRate) noexcept
        : m_FrameCount(FrameCount), m_SampleRate(SampleRate)
    {
    }

    void Finish(void) noexcept { SetReady(); }

    std::unique_ptr<AkSampleReader> Open(void) const override
    {
        auto Reader = std::make_unique<CountingReader>(m_FrameCount, m_SampleRate);
        Reader->m_Format.m_LoopStart = m_LoopStart;
        Reader->m_Format.m_LoopEnd = m_LoopEnd != 0 ? m_LoopEnd : m_FrameCount;

        return Reader;
    }

    uint64_t m_LoopStart = 0;
    uint64_t m_LoopEnd = 0;

private:
    uint64_t m_FrameCount;
    uint32_t m_SampleRate;
};

/** @brief Writes records as a bank has them, field by field. */
class SoundRecord
{
public:
    template <typename T>
    SoundRecord& Put(T Value)
    {
        const auto* Bytes = reinterpret_cast<const uint8_t*>(&Value);
        m_Bytes.insert(m_Bytes.end(), Bytes, Bytes + sizeof(T));

        return *this;
    }

    /** @brief What every node has, with nothing in it but a limit. @param Below what becomes of sounds that are too quiet */
    SoundRecord& PutNode(uint8_t LimitFlags = 0, uint16_t MaxInstances = 0, uint8_t Below = 0, uint32_t ParentId = 0)
    {
        static constexpr size_t kBeforeParent = 7;
        static constexpr size_t kBeforeLimit = 5;
        static constexpr size_t kBehindLimit = 5;
        m_Bytes.resize(m_Bytes.size() + kBeforeParent, 0);
        Put(ParentId);
        m_Bytes.resize(m_Bytes.size() + kBeforeLimit, 0);
        Put(LimitFlags).Put<uint8_t>(1).Put(MaxInstances).Put(Below);
        m_Bytes.resize(m_Bytes.size() + kBehindLimit, 0);

        return *this;
    }

    /** @brief The common part of the music's nodes. The meter is 120 beats a minute, four to a bar. */
    SoundRecord& PutMusicNode(std::initializer_list<uint32_t> Children)
    {
        Put<uint8_t>(0).PutNode().Put(static_cast<uint32_t>(Children.size()));

        for (const uint32_t Child : Children)
        {
            Put(Child);
        }

        return Put(0.0).Put(0.0).Put(120.0f).Put<uint8_t>(4).Put<uint8_t>(4).Put<uint8_t>(1).Put(0u);
    }

    /** @param Milliseconds of both fades @param Sync, Entry, JumpTo as AkMusicTransitionRule has them */
    SoundRecord& PutRule(int32_t Source, int32_t Target, int32_t Milliseconds, AkSyncType Sync, AkEntryType Entry, uint32_t JumpTo,
                         bool HasPreEntry)
    {
        static constexpr uint32_t kLinear = 4;
        Put(1u).Put(Source).Put(1u).Put(Target);
        Put(Milliseconds).Put(kLinear).Put(0).Put(Sync).Put(0u).Put<uint8_t>(1);
        Put(Milliseconds).Put(kLinear).Put(0).Put(0u).Put(JumpTo).Put<uint16_t>(JumpTo != 0 ? 1 : 0).Put(Entry);

        return Put<uint8_t>(HasPreEntry ? 1 : 0).Put<uint8_t>(0).Put<uint8_t>(0);
    }

    SoundRecord& PutPlaylistItem(uint32_t SegmentId, uint32_t ItemId, uint32_t ChildCount, int16_t LoopCount)
    {
        Put(SegmentId).Put(ItemId).Put(ChildCount).Put(0u).Put(LoopCount).Put<int16_t>(0).Put<int16_t>(0);

        return Put(50000u).Put<uint16_t>(0).Put<uint8_t>(0).Put<uint8_t>(0);
    }

    template <typename T>
    void AddTo(CAkAudioLibIndex& Index, uint32_t Id) const
    {
        AkRecordReader Record(m_Bytes);
        auto* Node = new T(Id);
        Index.m_Nodes.Add(Node);
        CHECK(Node->SetInitialValues(Record, Index));
    }

    const std::vector<uint8_t>& GetBytes(void) const noexcept { return m_Bytes; }

private:
    std::vector<uint8_t> m_Bytes;
};

/** @brief Stands in for the sound engine: writes down which files the music starts, where, and how loud they are. */
class RecordingMusicHost final : public CAkMusicHost
{
public:
    struct Clip
    {
        uint32_t m_TrackId;
        uint32_t m_SourceStart;
        uint32_t m_Frame; // on which it is heard first
        std::shared_ptr<AkMusicSound> m_Sound;
        std::optional<uint32_t> m_End;
        std::vector<float> m_Gains; // from the tick on in which it was started
    };

    uint32_t GetMusicTick(void) const override { return m_Tick; }
    uint32_t GetFadeTick(void) const override { return m_FadeTick; }
    const CAkParameterNodeBase* FindMusicNode(uint32_t Id) const override { return m_Index.m_Nodes.Find(Id); }
    uint32_t GetGroupValue(bool, uint32_t, AkGameObjectId) const override { return m_State; }
    std::shared_ptr<const AkMedia> PrepareFile(const AkBankSourceData&) override { return nullptr; }

    void PlayClip(const AkMusicClipStart& Start, const AkPlayParams&) override
    {
        m_Clips.push_back({ Start.m_Track.GetId(), Start.m_SourceStart, m_Tick * kAkFramesPerTick + Start.m_Delay, Start.m_Sound, {}, {} });
    }

    void Run(CAkMusicRenderer& Music, uint32_t EndTick)
    {
        for (; m_Tick < EndTick; ++m_Tick)
        {
            m_FadeTick = m_Tick + 1;
            Music.PerformNextFrame();

            for (Clip& Playing : m_Clips)
            {
                if (!Playing.m_End)
                {
                    const AkMusicSound& Sound = *Playing.m_Sound;
                    Playing.m_Gains.push_back(Sound.m_bFadesOut ? 0.0f : Sound.m_Gain);
                    const bool IsOver = Sound.m_bFadesOut || Sound.m_StopFrame < kAkFramesPerTick;
                    const uint32_t End = m_Tick * kAkFramesPerTick + std::min(Sound.m_StopFrame, kAkFramesPerTick);
                    Playing.m_End = IsOver ? std::optional(End) : std::nullopt;
                }
            }
        }
    }

    CAkAudioLibIndex m_Index;
    std::vector<Clip> m_Clips;
    uint32_t m_State = 1;
    uint32_t m_Tick = 0;
    uint32_t m_FadeTick = 0;
};

/** @brief An intro and a loop, then in the middle of it another piece that goes on from the same place. 48 frames are a millisecond. */
static void TestMusic(void)
{
    static constexpr uint32_t kEntryCue = 0x0298DF12;
    static constexpr uint32_t kExitCue = 0x5BBBD648;
    static constexpr uint32_t kGroup = 5;
    static constexpr int32_t kLookAhead = 10;
    enum Id : uint32_t
    {
        Intro = 11,
        Loop = 12,
        Other = 13,
        Long = 14,
        FirstTrack = 21, // of the intro; the others follow
        First = 31,
        Second = 32,
        SecondItem = 321,
        Switch = 41,
    };

    RecordingMusicHost Host;
    CAkAudioLibIndex& Index = Host.m_Index;

    // Files that begin with the segment, but the loop's is entered 100 ms in, and heard 50 ms before its entry.
    const auto AddSegment = [&Index](uint32_t SegmentId, double Entry, double Duration, double BeginTrim)
    {
        const uint32_t TrackId = SegmentId - Intro + FirstTrack;
        SoundRecord Track;
        Track.Put<uint8_t>(0).Put(1u).Put(0x00040001u).Put<uint8_t>(1).Put(SegmentId).Put(0u).Put<uint8_t>(0);
        Track.Put(1u).Put(0u).Put(SegmentId).Put(0u).Put(-BeginTrim).Put(BeginTrim).Put(0.0).Put(Duration + BeginTrim).Put(1u).Put(0u);
        Track.PutNode().Put<uint8_t>(0).Put(kLookAhead).AddTo<CAkMusicTrack>(Index, TrackId);

        SoundRecord Segment;
        Segment.PutMusicNode({ TrackId }).Put(Duration).Put(3u).Put(kEntryCue).Put(Entry).Put(0u);
        Segment.Put(77u).Put(Entry + 40.0).Put(0u).Put(kExitCue).Put(Duration).Put(0u).AddTo<CAkMusicSegment>(Index, SegmentId);
    };

    AddSegment(Intro, 0.0, 100.0, 0.0);
    AddSegment(Loop, 50.0, 250.0, 100.0);
    AddSegment(Other, 0.0, 200.0, 0.0);
    AddSegment(Long, 0.0, 5000.0, 0.0);

    SoundRecord().PutMusicNode({ Intro, Loop }).Put(1u).PutRule(-1, -1, 0, AkSyncType::ExitCue, AkEntryType::EntryCue, 0, true)
        .Put(3u).PutPlaylistItem(0, 310, 2, 1).PutPlaylistItem(Intro, 311, 0, 1).PutPlaylistItem(Loop, 312, 0, 0)
        .AddTo<CAkMusicRanSeqCntr>(Index, First);
    SoundRecord().PutMusicNode({ Other }).Put(1u).PutRule(-1, -1, 0, AkSyncType::ExitCue, AkEntryType::EntryCue, 0, false)
        .Put(2u).PutPlaylistItem(0, 320, 1, 1).PutPlaylistItem(Other, SecondItem, 0, 0).AddTo<CAkMusicRanSeqCntr>(Index, Second);

    // State 1 has the first playlist, state 2 the second one, and any other none.
    SoundRecord().PutMusicNode({ First, Second }).Put(2u)
        .PutRule(-1, -1, 0, AkSyncType::Immediate, AkEntryType::EntryCue, 0, false)
        .PutRule(Loop, Second, 64, AkSyncType::Immediate, AkEntryType::SameTime, SecondItem, false)
        .Put<uint8_t>(1).Put(1u).Put(uint32_t{ kGroup }).Put<uint8_t>(1).Put(3u * 12).Put<uint8_t>(0)
        .Put(0u).Put(1u | 2u << 16).Put(50u | 100u << 16)
        .Put(1u).Put(uint32_t{ First }).Put(50u | 100u << 16)
        .Put(2u).Put(uint32_t{ Second }).Put(50u | 100u << 16).AddTo<CAkMusicSwitchCntr>(Index, Switch);

    // Where a segment can be left: 24000 frames are a beat.
    const auto* Segment = dynamic_cast<const CAkMusicSegment*>(Index.m_Nodes.Find(Long));
    const auto Next = [Segment](int32_t Position, AkSyncType Sync, bool SkipsEntry = true, uint32_t Cue = 0)
    { return Segment->GetExitSyncPos(Position, Sync, Cue, SkipsEntry); };
    CHECK(Next(0, AkSyncType::Bar) == 96000 && Next(96000, AkSyncType::Bar) == 192000 && Next(96000, AkSyncType::Bar, false) == 96000);
    CHECK(!Next(200000, AkSyncType::Bar) && Next(1, AkSyncType::Beat) == 24000 && Next(5, AkSyncType::Immediate) == 5);
    CHECK(Next(0, AkSyncType::CustomCue) == 1920 && !Next(1920, AkSyncType::CustomCue) && Next(7, AkSyncType::ExitCue) == 240000);
    CHECK(Next(0, AkSyncType::Cue, true, 77) == 1920 && Next(1920, AkSyncType::Cue) == 1920 && Next(1921, AkSyncType::Cue) == 240000);

    CAkPlayingMgr PlayingMgr;
    PlayingMgr.AddPlayingId(1, {});
    CAkMusicRenderer Music(Host, PlayingMgr);
    AkPlayParams Params;
    Params.m_Cause.m_PlayingId = 1;
    const auto* Container = dynamic_cast<const CAkMusicSwitchCntr*>(Index.m_Nodes.Find(Switch));
    CHECK(Container != nullptr && Music.Play(*Container, Params));
    PlayingMgr.RemoveAction(1);

    // The loop's entries are 9600 frames apart, the first one at the intro's end.
    static constexpr uint32_t kChangeTick = 20;
    Host.Run(Music, kChangeTick);
    const std::vector<RecordingMusicHost::Clip>& Clips = Host.m_Clips;
    CHECK(Clips.size() == 3 && Clips[0].m_TrackId == 21 && Clips[0].m_SourceStart == 0 && Clips[0].m_Frame == 0 && Clips[0].m_End == 4800u);
    CHECK(Clips[1].m_TrackId == 22 && Clips[1].m_SourceStart == 4800 && Clips[1].m_Frame == 2400 && Clips[1].m_End == 14400u);
    CHECK(Clips[2].m_TrackId == 22 && Clips[2].m_SourceStart == 4800 && Clips[2].m_Frame == 12000 && !Clips[2].m_End);

    // The fade of 64 ms has to be over when the two meet: 3072 frames from now, 9152 behind the loop's entry.
    Music.SetGroup(true, kGroup, 2, kAkInvalidGameObject);
    Music.SetGroup(true, kGroup, 2, kAkInvalidGameObject);
    Host.Run(Music, kChangeTick + 6);
    CHECK(Clips.size() == 5 && Clips[3].m_TrackId == 23 && Clips[3].m_SourceStart == 9152 && Clips[3].m_Frame == 23552);
    CHECK(Clips[4].m_TrackId == 23 && Clips[4].m_SourceStart == 0 && Clips[4].m_Frame == 24000 && Clips[3].m_End == 24000u);

    // The old one gets quieter from tick to tick, and does not go round again; the new one gets louder. Both are told so after the fades
    // of that tick were moved on: they stay where they are for it, and are two steps further in the next one.
    CHECK(Clips[2].m_End == 24000u && Clips[2].m_Gains.size() == 13);
    CHECK(std::vector<float>(Clips[2].m_Gains.end() - 4, Clips[2].m_Gains.end()) == std::vector<float>({ 1.0f, 0.5f, 0.25f, 0.0f }));
    CHECK(Clips[3].m_Gains == std::vector<float>({ 0.0f, 0.5f }) && Clips[4].m_Gains == std::vector<float>({ 0.5f, 0.75f, 1.0f }));

    // No music for the third state, but the container goes on, until it is stopped.
    Music.SetGroup(true, kGroup, 3, kAkInvalidGameObject);
    Host.Run(Music, kChangeTick + 8);
    const size_t Count = Clips.size();
    CHECK(std::all_of(Clips.begin(), Clips.end(), [](const RecordingMusicHost::Clip& Clip) { return Clip.m_End.has_value(); }));
    Host.Run(Music, kChangeTick + 40);
    CHECK(Clips.size() == Count && Music.GetCount() == 1 && PlayingMgr.GetCount() == 1);
    Music.Execute({});
    Host.Run(Music, kChangeTick + 41);
    CHECK(Music.GetCount() == 0 && PlayingMgr.GetCount() == 0);
}

/** @brief Loops, another rate, another pitch and the filters of a playing sound. */
static void TestSoundSource(void)
{
    // Frames 0 to 9, a loop from 3 up to 7, twice: 0..6, 3..9.
    const auto Looped = std::make_shared<CountingMedia>(10);
    Looped->m_LoopStart = 3;
    Looped->m_LoopEnd = 7;
    CAkFileSource Source(Looped, 2);
    CHECK(!Source.IsReady());
    Looped->Finish();
    std::vector<float> Samples(2 * 20);
    CHECK(Source.IsReady() && Source.GetChannelCount() == 2 && Source.Read(Samples.data(), 20) == 14 && Source.IsOver());

    static constexpr float kExpected[] = { 0, 1, 2, 3, 4, 5, 6, 3, 4, 5, 6, 7, 8, 9 };
    uint32_t WrongCount = 0;

    for (size_t Frame = 0; Frame < std::size(kExpected); ++Frame)
    {
        WrongCount += Samples[Frame * 2] != kExpected[Frame] ? 1 : 0;
    }

    CHECK(WrongCount == 0);
    CHECK(std::abs(Source.GetDuration() - 14000.0f / 48000.0f) < 0.0001f && CAkFileSource(Looped, 0).GetDuration() == 0.0f);

    // At 32 kHz three frames become out of two. An octave up doubles the steps, after a ramp of 1024 frames.
    const auto Slow = std::make_shared<CountingMedia>(4000, 32000);
    Slow->Finish();
    CAkFileSource SlowSource(Slow, 1);
    CAkResampler Resampler;
    static constexpr uint32_t kBlock = 1024;
    static constexpr float kTwoThirds = 2.0f / 3.0f;
    static constexpr float kTolerance = 0.02f; // the step is a whole number of 1/65536
    Samples.resize(2 * kBlock);
    CHECK(Resampler.Process(SlowSource, Samples.data(), kBlock, 0.0f) == kBlock);
    CHECK(Samples[0] == 0.0f && std::abs(Samples[2 * 1000] - 1000 * kTwoThirds) < kTolerance && Samples[2 * 1000 + 1] == 1.0f);

    const float Next = kBlock * kTwoThirds;
    CHECK(Resampler.Process(SlowSource, Samples.data(), kBlock, 1200.0f) == kBlock && std::abs(Samples[0] - Next) < kTolerance);
    const float AfterRamp = Next + kBlock * kTwoThirds * 1.5f;
    CHECK(Resampler.Process(SlowSource, Samples.data(), kBlock, 1200.0f) == kBlock);
    CHECK(std::abs(Samples[0] - AfterRamp) < 1.0f && std::abs(Samples[2 * 500] - Samples[0] - 500 * 2 * kTwoThirds) < kTolerance);
    CHECK(Resampler.Process(SlowSource, Samples.data(), kBlock, 1200.0f) < kBlock && Resampler.IsOver(SlowSource));

    // The frequencies that the settings stand for, and what the filters leave of a steady level and of the fastest change.
    CHECK(AkGetLowPassFrequency(0.0f) == 20000.0f && std::abs(AkGetLowPassFrequency(30.0f) - 7000.0f) < 10.0f);
    CHECK(std::abs(AkGetLowPassFrequency(100.0f) - 16.797f) < 0.01f && AkGetHighPassFrequency(0.0f) == AkGetLowPassFrequency(100.0f));

    std::vector<float> Steady(kBlock, 1.0f);
    std::vector<float> Fast(kBlock);

    for (uint32_t Frame = 0; Frame < kBlock; ++Frame)
    {
        Fast[Frame] = Frame % 2 == 0 ? 1.0f : -1.0f;
    }

    CAkSrcLpHpFilter LowPass;
    LowPass.Process(Steady.data(), 1, kBlock, 50.0f, 0.0f);
    CHECK(std::abs(Steady.back() - 1.0f) < 0.001f);
    CAkSrcLpHpFilter FastLowPass;
    FastLowPass.Process(Fast.data(), 1, kBlock, 50.0f, 0.0f);
    CHECK(std::abs(Fast.back()) < 0.001f);
    CAkSrcLpHpFilter HighPass;
    HighPass.Process(Steady.data(), 1, kBlock, 0.0f, 60.0f);
    CHECK(std::abs(Steady.back()) < 0.001f);
}

/** @brief Makes everything twice as loud, and sounds on for one block with ones. */
class RecordingEffect final : public CAkEffect
{
public:
    bool SetParamsBlock(std::span<const uint8_t>) override { return true; }
    void SetParam(uint16_t, float) override {}
    void Init(uint32_t ChannelCount, uint32_t) override { m_ChannelCount = ChannelCount; }

    bool Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput) override
    {
        CHECK(Channels.size() == m_ChannelCount);

        for (float* Channel : Channels)
        {
            for (uint32_t Frame = 0; Frame < FrameCount; ++Frame)
            {
                Channel[Frame] = HasInput ? 2.0f * Channel[Frame] : 1.0f;
            }
        }

        return HasInput || m_BlocksLeft-- > 0;
    }

private:
    uint32_t m_ChannelCount = 0;
    int32_t m_BlocksLeft = 1;
};

/** @brief Speakers, and buses that mix, send and take back each other's volume. */
static void TestSoundBuses(void)
{
    static constexpr float kHalfPower = 0.70710678f;
    static constexpr float kTolerance = 0.0001f;

    const AkMixMatrix Mono = AkGetMixMatrix(AkSpeakers_Mono, AkSpeakers_Stereo, 0.0f);
    CHECK(std::abs(Mono.m_Gains[0][0] - kHalfPower) < kTolerance && Mono.m_Gains[0][0] == Mono.m_Gains[0][1]);
    const AkMixMatrix Middle = AkGetMixMatrix(AkSpeakers_Mono, AkSpeakers_7_1, 0.5f);
    CHECK(Middle.m_Gains[0][0] == 0.5f && Middle.m_Gains[0][1] == 0.5f && std::abs(Middle.m_Gains[0][2] - kHalfPower) < kTolerance);

    // Front, middle, low, sides: the low one is left out, the sides go to the front, and back as they are.
    const AkMixMatrix Down = AkGetMixMatrix(AkSpeakers_5_1, AkSpeakers_Stereo, 0.0f);
    CHECK(Down.m_Gains[0][0] == 1.0f && Down.m_Gains[2][1] > 0.7f && Down.m_Gains[3][0] == 0.0f && Down.m_Gains[4][1] == 0.0f);
    CHECK(std::abs(Down.m_Gains[4][0] - kHalfPower) < kTolerance);
    CHECK(AkGetMixMatrix(AkSpeakers_7_1, AkSpeakers_5_1, 0.0f).m_Gains[4][4] == 1.0f);

    // The master 1 with an effect; below it 2, which only has a volume, and 3, which mixes and sends to the auxiliary bus 4. 2 lowers 3.
    enum Id : uint32_t
    {
        Master = 1,
        Between = 2,
        Mixing = 3,
        Auxiliary = 4,
        Low = 5,
    };

    CAkAudioLibIndex Index;
    const auto AddBus = [&Index](uint32_t BusId, uint32_t ParentId, float VolumeDb, uint32_t SendTo, uint32_t EffectId, uint32_t DuckId)
    {
        SoundRecord Record;
        Record.Put(ParentId);

        if (ParentId == 0)
        {
            Record.Put(0u); // its output device
        }

        Record.Put<uint8_t>(2).Put<uint8_t>(5).Put<uint8_t>(19).Put(VolumeDb).Put(-20.0f).Put<uint8_t>(0);
        Record.Put<uint8_t>(SendTo != 0 ? 8 : 0);

        for (uint32_t Send = 0; SendTo != 0 && Send < 4; ++Send)
        {
            Record.Put(Send == 0 ? SendTo : 0u);
        }

        Record.Put<uint8_t>(0).Put<uint16_t>(0).Put(0u).Put<uint8_t>(0).Put(42).Put(-9.0f).Put(DuckId != 0 ? 1u : 0u);

        if (DuckId != 0)
        {
            Record.Put(DuckId).Put(-12.0f).Put(0).Put(0).Put<uint8_t>(4).Put<uint8_t>(5);
        }

        Record.Put<uint8_t>(EffectId != 0 ? 1 : 0);

        if (EffectId != 0)
        {
            Record.Put<uint8_t>(0).Put<uint8_t>(0).Put(EffectId).Put<uint8_t>(1).Put<uint8_t>(0);
        }

        const std::vector<uint8_t>& Bytes = Record.Put(0u).Put<uint8_t>(0).Put<uint8_t>(0).Put<uint16_t>(0).Put<uint16_t>(0).GetBytes();
        AkRecordReader Reader(Bytes);
        auto* Bus = new CAkBus(BusId, BusId == Auxiliary);
        Index.m_Buses.Add(Bus);
        CHECK(Bus->SetInitialValues(Reader, Index));
    };

    AddBus(Master, 0, 0.0f, 0, 9, 0);
    AddBus(Between, Master, -6.0206f, 0, 0, Mixing);
    AddBus(Mixing, Between, 0.0f, Auxiliary, 0, 0);
    AddBus(Auxiliary, Master, 0.0f, 0, 0, 0);
    AddBus(Low, Mixing, 0.0f, 0, 0, 0);
    Index.m_Buses.ForEach([&Index](CAkBus& Bus) { Bus.ResolveSends(Index); });

    const auto Find = [&Index](uint32_t BusId) { return Index.m_Buses.Find(BusId); };
    CHECK(Find(Master)->IsMixing() && !Find(Between)->IsMixing() && Find(Mixing)->IsMixing() && Find(Auxiliary)->IsMixing());
    CHECK(Find(Low)->FindMixingParent() == Find(Mixing) && Find(Mixing)->FindMixingParent() == Find(Master));

    const CAkRTPCMgr Values;
    CAkLEngine Engine([](const AkFxSlot& Slot) { return Slot.m_FxId == 9 ? std::make_unique<RecordingEffect>() : nullptr; });
    const std::vector<float> Input(kAkFramesPerTick, 1.0f);
    std::vector<float> Output(size_t{ kAkFramesPerTick } * kAkOutputChannels);

    // At half its volume through 2, a tenth of it through 4, both twice as loud through the master's effect.
    const AkMixMatrix Straight = AkGetMixMatrix(AkSpeakers_Mono, CAkLEngine::GetSpeakers(Find(Mixing)), 0.0f);
    Engine.Mix(Find(Mixing), Input.data(), Straight, Straight, 0, kAkFramesPerTick);
    Engine.Perform(Output.data(), { Values, kAkInvalidGameObject, 0 });
    CHECK(std::abs(Output[0] - kHalfPower * 1.2f) < kTolerance && Output[0] == Output[2047] && Engine.GetBusCount() == 3);

    // The effect goes on by itself, then everything is gone.
    Engine.Perform(Output.data(), { Values, kAkInvalidGameObject, 1 });
    CHECK(Output[0] == 1.0f && Engine.GetBusCount() == 1);
    Engine.Perform(Output.data(), { Values, kAkInvalidGameObject, 2 });
    CHECK(Output[0] == 0.0f && Engine.GetBusCount() == 0);

    // 12 dB would be more than the 9 that are allowed; two ticks after the end it is over.
    const auto GetVolume = [&](uint32_t Tick)
    { return Find(Mixing)->GetOutput({ Values, kAkInvalidGameObject, Tick }).m_VolumeDb + 6.0206f; };
    Find(Between)->UpdateDucking(true, 10);
    CHECK(std::abs(GetVolume(10) + 9.0f) < kTolerance);
    Find(Between)->UpdateDucking(false, 11);
    Find(Between)->UpdateDucking(false, 12);
    CHECK(std::abs(GetVolume(12) + 9.0f) < kTolerance);
    Find(Between)->UpdateDucking(false, 13);
    CHECK(std::abs(GetVolume(13)) < kTolerance);
}

/** @brief Nodes that only allow so many sounds: who has to go, and who comes back. */
static void TestSoundLimits(void)
{
    enum Flags : uint8_t
    {
        KillsNewest = 1,
        UsesVirtual = 2,
        IsGlobal = 4,
    };

    CAkAudioLibIndex Index;
    const auto AddMixer = [&Index](uint32_t MixerId, uint8_t LimitFlags, uint8_t Below)
    { SoundRecord().PutNode(LimitFlags, 2, Below).Put(0u).AddTo<CAkActorMixer>(Index, MixerId); };

    AddMixer(1, IsGlobal, 0);
    AddMixer(2, IsGlobal | KillsNewest, 0);
    AddMixer(3, IsGlobal | UsesVirtual, 2);
    AddMixer(4, 0, 0);

    CAkPlayingMgr PlayingMgr;
    CAkURenderer Renderer(PlayingMgr);
    CAkRegistryMgr Registry;
    Registry.RegisterObject(7, "one");
    Registry.RegisterObject(8, "two");
    using Admission = CAkURenderer::Admission;

    const auto Play = [&](uint32_t NodeId, AkGameObjectId ObjectId, float Priority) -> CAkPBI*
    {
        const CAkParameterNodeBase& Node = *Index.m_Nodes.Find(NodeId);
        AkPlayParams Params;
        Params.m_Cause.m_pObject = Registry.Find(ObjectId);
        const Admission Answer = Renderer.Admit(Node, Params.m_Cause.m_pObject.get(), Priority, 0);

        if (Answer == Admission::Reject)
        {
            return nullptr;
        }

        CAkPBI& Sound = Renderer.Add(std::make_unique<CAkPBI>(Node, std::make_unique<CAkFileSource>(nullptr, 1), AkSoundParams(), Params));
        Sound.SetPriority(Priority);
        Sound.SetVirtual(Answer == Admission::PlayVirtual);

        return &Sound;
    };

    // The oldest of the least important ones ends; one that is less important than all does not begin.
    const CAkPBI* First = Play(1, 7, 50.0f);
    const CAkPBI* Second = Play(1, 8, 50.0f);
    const CAkPBI* Third = Play(1, 7, 50.0f);
    CHECK(First->WasStopped() && !Second->WasStopped() && !Third->WasStopped() && Play(1, 7, 40.0f) == nullptr);

    // Of equal ones the new one does not begin; a more important one does.
    First = Play(2, 7, 50.0f);
    Second = Play(2, 7, 50.0f);
    CHECK(Play(2, 7, 50.0f) == nullptr && !First->WasStopped() && Play(2, 7, 60.0f) != nullptr && First->WasStopped());

    // Virtual ones wait until there is room.
    First = Play(3, 7, 50.0f);
    CAkPBI* Ending = Play(3, 7, 50.0f);
    Third = Play(3, 7, 50.0f);
    CHECK(First->IsVirtual() && !First->WasStopped() && !Third->IsVirtual());
    const CAkPBI* Quiet = Play(3, 7, 10.0f);
    CHECK(Quiet != nullptr && Quiet->IsVirtual());
    Renderer.UpdateVirtual();
    CHECK(First->IsVirtual());
    Ending->Stop(0, AkCurveInterpolation::Linear, 0);
    Renderer.UpdateVirtual();
    CHECK(!First->IsVirtual() && Quiet->IsVirtual());

    // Two for each object.
    First = Play(4, 7, 50.0f);
    Play(4, 7, 50.0f);
    Play(4, 8, 50.0f);
    Play(4, 8, 50.0f);
    CHECK(!First->WasStopped() && Play(4, 7, 50.0f) != nullptr && First->WasStopped());
}

/** @brief Sounds in space: which speaker a place is heard from, what the distance takes away, and what the engine tells its curves. */
static void TestSoundSpace(void)
{
    static constexpr float kTolerance = 0.0001f;
    static constexpr float kNearly = 0.03f; // what the engine's polynomials leave over in a neighbour, as a gain
    static constexpr float kAll = 100.0f;

    const auto GetPower = [](const AkMixMatrix& Matrix)
    {
        float Power = 0.0f;

        for (const auto& Row : Matrix.m_Gains)
        {
            Power = std::accumulate(std::begin(Row), std::end(Row), Power, [](float Sum, float Gain) { return Sum + Gain * Gain; });
        }

        return Power;
    };

    // In the order of the speakers' bits: left, right, middle, low, back left and right, left and right side.
    const auto Pan = [](const AkVector& Place, const AkSpaceSettings& Settings)
    { return AkGetSpaceMatrix(AkSpeakers_Mono, AkSpeakers_7_1, Place, Settings); };

    const AkMixMatrix Front = Pan({ 0.0f, 0.0f, 3.0f }, {});
    CHECK(std::abs(Front.m_Gains[0][0] - Front.m_Gains[0][1]) < kTolerance && std::abs(GetPower(Front) - 1.0f) < kTolerance);
    CHECK(Pan({ 0.0f, 0.0f, 3.0f }, { 0.0f, 0.0f, 1.0f }).m_Gains[0][2] > 1.0f - kNearly);
    CHECK(Pan({ 5.0f, 0.0f, 0.0f }, {}).m_Gains[0][7] > 1.0f - kNearly && Pan({ -5.0f, 0.0f, 0.0f }, {}).m_Gains[0][6] > 1.0f - kNearly);
    CHECK(std::abs(Pan({ 0.0f, 0.0f, -2.0f }, {}).m_Gains[0][4] - std::numbers::sqrt2_v<float> / 2.0f) < kNearly);

    // Two speakers hear what is at the side and behind it from that side alone. The height does not matter.
    const AkMixMatrix Side = AkGetSpaceMatrix(AkSpeakers_Mono, AkSpeakers_Stereo, { 2.0f, 0.0f, -1.0f }, {});
    CHECK(Side.m_Gains[0][0] < kTolerance && std::abs(Side.m_Gains[0][1] - 1.0f) < kTolerance);

    // What is spread all around is as loud everywhere, wherever it is; one channel of two stays on its side.
    for (const AkVector& Place : { AkVector{ 4.0f, 1.0f, 2.0f }, AkVector{ -1.0f, 0.0f, -7.0f } })
    {
        const AkMixMatrix Around = Pan(Place, { kAll });
        const AkMixMatrix Both = AkGetSpaceMatrix(AkSpeakers_Stereo, AkSpeakers_Stereo, { 0.0f, 0.0f, 1.0f }, { kAll });
        CHECK(std::abs(GetPower(Around) - 1.0f) < kTolerance && Around.m_Gains[0][0] > 0.2f && Around.m_Gains[0][4] > 0.2f);
        CHECK(std::abs(GetPower(Both) - 1.0f) < kTolerance && Both.m_Gains[0][0] > 0.6f && Both.m_Gains[1][1] > 0.6f);
    }

    // By hand: all the way to the right, halfway to the back.
    const AkMixMatrix Hand = AkGetBalanceMatrix(AkSpeakers_Mono, AkSpeakers_5_1, { 1.0f, 0.5f, 0.0f });
    CHECK(Hand.m_Gains[0][0] == 0.0f && std::abs(Hand.m_Gains[0][1] - Hand.m_Gains[0][5]) < kTolerance);
    CHECK(std::abs(GetPower(Hand) - 1.0f) < kTolerance);

    // A listener at (1, 0, 0) that looks along +X has +Z on its left.
    CAkListener Listener(AkTransform{ { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } });
    const AkVector Left = Listener.GetPlace({ 1.0f, 0.0f, 4.0f });
    CHECK(Left == (AkVector{ -4.0f, 0.0f, 0.0f }) && CAkListener::GetDistance(Left) == 4.0f);
    CHECK(std::abs(CAkListener::GetAzimuth(Left) + 90.0f) < 0.5f);
    CHECK(std::abs(CAkListener::GetElevation({ 0.0f, 9.0f, 0.0f }) - 90.0f) < 0.001f);

    // A way of two seconds and back.
    const std::vector<AkPathVertex> Vertices = { { { 0.0f, 0.0f, 0.0f }, 210 }, { { 10.0f, 0.0f, 0.0f }, 0 } };
    CHECK(std::abs(CAkPath(Vertices, true, 5).GetPosition(10).m_X - 5.0f) < kTolerance);
    CHECK(CAkPath(Vertices, true, 5).GetPosition(15).m_X == 10.0f && CAkPath(Vertices, true, 5).GetPosition(16).m_X == 0.0f);
    CHECK(CAkPath(Vertices, false, 5).GetPosition(90).m_X == 10.0f);

    // An attenuation: silent at 100 m, half way there at 50; the low pass has a curve of its own, the spread none.
    enum Id : uint32_t
    {
        Falling = 9,
        Emitter = 20,
        DistanceValue = 30,
    };

    static constexpr uint32_t kLinear = 4;
    SoundRecord Curves;
    Curves.Put<uint8_t>(0);

    for (const int8_t Table : std::initializer_list<int8_t>{ 0, 0, 0, 1, -1, -1, -1 })
    {
        Curves.Put(Table);
    }

    Curves.Put<uint8_t>(2).Put<uint8_t>(AkCurveScaling_Volume).Put<uint16_t>(2);
    Curves.Put(0.0f).Put(0.0f).Put(kLinear).Put(100.0f).Put(-1.0f).Put(kLinear);
    Curves.Put<uint8_t>(AkCurveScaling_None).Put<uint16_t>(2);
    Curves.Put(0.0f).Put(0.0f).Put(kLinear).Put(100.0f).Put(80.0f).Put(kLinear).Put<uint16_t>(0);

    CAkAttenuation Attenuation(Falling);
    AkRecordReader Reader(Curves.GetBytes());
    CHECK(Attenuation.SetInitialValues(Reader) && Attenuation.GetRadius() == 100.0f);
    CHECK(std::abs(Attenuation.Get(AkAttenuationCurve::Volume, 50.0f, 1.0f) - 0.5f) < kTolerance);
    CHECK(Attenuation.Get(AkAttenuationCurve::LowPass, 25.0f, 0.0f) == 20.0f && !Attenuation.Has(AkAttenuationCurve::Spread));

    // A node in space, with that attenuation, that counts less the farther it is away.
    static constexpr uint8_t kInSpace = 3;
    static constexpr uint8_t kPositionWithAttenuation = 9;
    static constexpr uint8_t kPriorityFollowsDistance = 2;
    SoundRecord Node;
    Node.Put<uint8_t>(0).Put<uint8_t>(0).Put<uint8_t>(0).Put(0u).Put(0u).Put(kPriorityFollowsDistance);
    Node.Put<uint8_t>(1).Put<uint8_t>(AkPropId_AttenuationId).Put<uint32_t>(Falling).Put<uint8_t>(0);
    Node.Put(kInSpace).Put(kPositionWithAttenuation).Put<uint8_t>(0);
    Node.Put<uint8_t>(0).Put<uint8_t>(1).Put<uint16_t>(0).Put<uint8_t>(0).Put<uint8_t>(0);
    Node.Put<uint8_t>(0).Put<uint8_t>(0).Put<uint16_t>(0).Put(0u);

    CAkAudioLibIndex Index;
    Node.AddTo<CAkActorMixer>(Index, 1);
    const CAkParameterNodeBase& Mixer = *Index.m_Nodes.Find(1);
    const AkSoundPlacing Placing = Mixer.GetPlacing();
    CHECK(Placing.m_AttenuationId == Falling && Placing.m_SpaceShare == 1.0f && Placing.m_Balance.m_Right == 0.5f);
    CHECK(Placing.m_pPositioning->m_Spatialization == AkSpatialization::Position && Placing.m_pPositioning->m_bIsAttenuated);

    CAkRegistryMgr Registry;
    Registry.RegisterObject(Emitter, "emitter");
    const std::shared_ptr<CAkRegisteredObj> Object = Registry.Find(Emitter);
    AkTransform Transform;
    Transform.m_Position = { 0.0f, 0.0f, 50.0f };
    Object->SetTransform(Transform);
    CHECK(std::abs(AkGetRadiusShare(Placing, &Attenuation, Object.get(), CAkListener()) - 0.5f) < kTolerance);

    CAkRTPCMgr Values;
    CHECK(Mixer.GetPriority({ Values, Emitter, 0 }, 0.5f) == 45.0f && Mixer.GetPriority({ Values, Emitter, 0 }, 7.0f) == 40.0f);

    Values.SetBuiltIn(DistanceValue, AkBuiltInParam::Distance);
    Values.SetPlace(Emitter, { 3.0f, 0.0f, 4.0f }, 0);
    CHECK(Values.GetValue(DistanceValue, Emitter, 0) == 5.0f && Values.GetValue(DistanceValue, Emitter + 1, 0) == 0.0f);
    Values.RemoveObject(Emitter);
    CHECK(Values.GetValue(DistanceValue, Emitter, 0) == 0.0f);

    // And heard: half as loud at half the distance, in both ears; then at the right side.
    auto Media = std::make_shared<CountingMedia>(100000);
    Media->Finish();
    AkPlayParams Params;
    Params.m_Cause.m_pObject = Object;
    CAkPBI Sound(Mixer, std::make_unique<CAkFileSource>(Media, 1), AkSoundParams(), Params);
    Sound.SetAttenuation(&Attenuation);
    CAkLEngine Engine([](const AkFxSlot&) { return nullptr; });
    std::vector<float> Output(size_t{ kAkFramesPerTick } * kAkOutputChannels);

    // The source's second channel is all ones; without a spread both channels come from the same place.
    Transform.m_Position = { 80.0f, 0.0f, 0.0f };
    Object->SetTransform(Transform);
    CHECK(Sound.Render(Engine, 1, Values, CAkListener()));
    Engine.Perform(Output.data(), { Values, kAkInvalidGameObject, 1 });
    const bool IsOnRight = std::all_of(Output.begin(), Output.end(), [&Output, Index = 0](float Sample) mutable
                                       { return Index++ % 2 != 0 || std::abs(Sample) < 0.0001f; });
    CHECK(IsOnRight && Output[1] > 0.0f);
}

/** @brief Calls one of the scripts' commands about sound with numbers. */
static int32_t CallSoundCommand(std::string_view Name, std::initializer_list<double> Numbers)
{
    const std::span<const ScriptCommand> Commands = GetSoundCommands();
    const auto Found = std::find_if(Commands.begin(), Commands.end(), [Name](const ScriptCommand& Entry) { return Entry.m_pName == Name; });

    CHECK(Found != Commands.end());

    if (Found == Commands.end())
    {
        return 0;
    }

    ScriptCall Call;

    for (const double Number : Numbers)
    {
        Call.m_Arguments.m_Values[Call.m_Arguments.m_Count++].SetNumber(Number);
    }

    Found->m_pFunction(Call);

    return Call.m_Answers.m_Count != 0 ? Call.m_Answers[0].GetInt() : 0;
}

/** @brief What scripts are told about the music, which they are told without sound as well. */
static void TestSoundCommands(void)
{
    CHECK(CallSoundCommand("_GetPlayBgm", {}) == -1);
    CallSoundCommand("_PlayBgmSetVolume", { 100026, 0.8, 0, 0, 5, 1, 5, 0, 5, 0, 5 });
    CHECK(CallSoundCommand("_GetPlayBgm", {}) == 100026);
    CallSoundCommand("_PlayBgm", { 100120, 1, 0 });
    CHECK(CallSoundCommand("_GetPlayBgm", {}) == 100120);
    CallSoundCommand("_StopBgm", { 1 });
    CHECK(CallSoundCommand("_GetPlayBgm", {}) == -1);

    CHECK(CallSoundCommand("_IsAutomataBgmMode", { 0 }) == 0);
    CallSoundCommand("_SetAutomataBgmMode", { 1 });
    CHECK(CallSoundCommand("_IsAutomataBgmMode", { 0 }) == 1);
    CallSoundCommand("_SetAutomataBgmMode", { 0 });

    // Slots and lines that are not there, and nobody who could play them.
    CallSoundCommand("_PlaySe", { 88001, 8, 1, 0 });
    CallSoundCommand("_PlaySe3D", { 88001, -1, 1, 0, 1, 2, 3 });
    CallSoundCommand("_StopSe", { 9, 0 });
    CallSoundCommand("_StartPathSound", { 1, 88097, 3 });
    CallSoundCommand("_StopPathSound", { 0, -1 });
}

/** @brief A point of a file with lines, and the numbers of its neighbours behind it. */
static void AppendPathPoint(std::vector<uint8_t>& File, uint32_t Index, tp::K_MATH::CVector Position, int32_t Number,
                            std::initializer_list<uint32_t> Neighbours)
{
    const auto Append = [&File](const auto& Value)
    {
        const auto* const pBytes = reinterpret_cast<const uint8_t*>(&Value);
        File.insert(File.end(), pBytes, pBytes + sizeof(Value));
    };

    const uint32_t Offset = static_cast<uint32_t>(File.size());
    memcpy(File.data() + 2 * sizeof(uint32_t) + Index * sizeof(uint32_t), &Offset, sizeof(Offset));

    Append(Position);
    Append(1.5f);
    Append(Number);
    Append(static_cast<uint32_t>(Neighbours.size()));

    for (const uint32_t Neighbour : Neighbours)
    {
        Append(Neighbour);
    }
}

/** @brief Lines that sounds lie along: a brook of three stretches that parts in two, and another line that has nothing to do with it. */
static void TestSoundPaths(void)
{
    static constexpr uint32_t kPointCount = 6;

    std::vector<uint8_t> File(2 * sizeof(uint32_t) + kPointCount * sizeof(uint32_t));
    memcpy(File.data(), "CPFd", 4);
    memcpy(File.data() + sizeof(uint32_t), &kPointCount, sizeof(kPointCount));
    AppendPathPoint(File, 0, { 0.0f, 0.0f, 0.0f }, 1, { 1 });
    AppendPathPoint(File, 1, { 10.0f, 0.0f, 0.0f }, 0, { 0, 2, 3 });
    AppendPathPoint(File, 2, { 10.0f, 0.0f, 10.0f }, 0, { 1 });
    AppendPathPoint(File, 3, { 20.0f, 0.0f, 0.0f }, 0, { 1 });
    AppendPathPoint(File, 4, { 0.0f, 0.0f, 1.0f }, 2, { 5 });
    AppendPathPoint(File, 5, { 10.0f, 0.0f, 1.0f }, 0, { 4 });

    const PathGraph Graph = PathGraph::Read(File);
    const tp::K_MATH::CVector Listener = { 4.0f, 3.0f, 0.0f };
    const std::vector<PathGraph::Stretch> Two = Graph.FindNearest(1, Listener, 2);
    CHECK(Two.size() == 2 && Two[0].m_Points == std::pair(0u, 1u) && Two[0].m_Distance == 3.0f && Two[0].m_Nearest.m_X == 4.0f);
    CHECK(Two.size() == 2 && Two[1].m_Nearest.m_X == 10.0f && Two[1].m_Nearest.m_Z == 0.0f);
    CHECK(Graph.FindNearest(1, Listener, 9).size() == 3 && Graph.FindNearest(2, Listener, 9).size() == 1);
    CHECK(Graph.FindNearest(3, Listener, 9).empty() && !Graph.HasLine(3) && Graph.HasLine(2));

    // Ways: along the stretch where somebody stands, also if its nearer end is behind them. None for who is there or cannot get there.
    using Way = std::vector<uint32_t>;
    const auto IsFree = [](const tp::K_MATH::CVector&, const tp::K_MATH::CVector&) { return true; };
    const auto IsOtherLine = [](const tp::K_MATH::CVector& From, const tp::K_MATH::CVector& To)
    { return From.m_Z == 1.0f || To.m_Z == 1.0f; };
    CHECK(Graph.FindWay({ 4.0f, 0.0f, 0.0f }, 3, IsFree) == Way({ 0, 1, 3 }));
    CHECK(Graph.FindWay({ 7.0f, 0.0f, 0.0f }, 3, IsFree) == Way({ 0, 1, 3 }));
    CHECK(Graph.FindWay({ 7.0f, 0.0f, 0.0f }, 0, IsFree) == Way({ 1, 0 }) && Graph.FindWay({ 7.0f, 0.0f, 0.0f }, 1, IsFree).empty());
    CHECK(Graph.FindWay({ 4.0f, 0.0f, 0.4f }, 5, IsFree).empty() && Graph.FindWay({ 4.0f, 0.0f, 0.4f }, 5, IsOtherLine) == Way({ 4, 5 }));
    CHECK(Graph.FindWay({ 4.0f, 0.0f, 0.0f }, kPointCount, IsFree).empty() && PathGraph().FindWay({}, 0, IsFree).empty());

    // A file that ends too early, a neighbour that is not there, and something else altogether.
    CHECK(PathGraph::Read(std::span<const uint8_t>(File).first(File.size() - 1)).IsEmpty());
    std::vector<uint8_t> Wrong = File;
    Wrong.back() = kPointCount;
    Wrong[Wrong.size() - sizeof(uint32_t)] = kPointCount;
    CHECK(PathGraph::Read(Wrong).IsEmpty());
    Wrong = File;
    Wrong[3] = 'b';
    CHECK(PathGraph::Read(Wrong).IsEmpty() && PathGraph::Read({}).IsEmpty());
}

/** @brief Records as a bank has them, and how objects are held. */
static void TestSoundObjects(void)
{
    // A number of two groups of seven bits: 1 * 128 + 2.
    static constexpr uint8_t kVariable[] = { 0x81, 0x02 };
    AkRecordReader Variable(kVariable);
    CHECK(Variable.ReadVariable() == 130 && Variable.IsAtEnd());

    // An event with two actions; the same one byte short.
    static constexpr uint8_t kEvent[] = { 2, 1, 0, 0, 0, 2, 0, 0, 0 };
    AkRecordReader Whole(kEvent);
    CAkEvent Event(7);
    CHECK(Event.SetInitialValues(Whole) && Event.GetActions() == std::vector<uint32_t>({ 1, 2 }));

    AkRecordReader Short(std::span<const uint8_t>(kEvent).first(sizeof(kEvent) - 1));
    CHECK(!CAkEvent(7).SetInitialValues(Short));

    // "Set state" with its group and its state, and no properties.
    static constexpr uint8_t kSetState[] = { 9, 0, 0, 0, 0, 0, 0, 5, 0, 0, 0, 6, 0, 0, 0 };
    AkRecordReader State(kSetState);
    const std::unique_ptr<CAkAction> SetState = CAkAction::Create(8, 0x1204);
    CHECK(SetState && SetState->SetInitialValues(State) && SetState->GetKind() == AkActionKind::SetState && !SetState->IsForObject());

    // "Stop" on bus 9 with a delay of 100 ms and a fade of 1 s, the curve 4, flags, and one exception.
    static constexpr uint8_t kStop[] = { 9, 0, 0, 0, 1, 2, 15, 16, 100, 0, 0, 0, 0xE8, 3, 0, 0, 0, 4, 6, 1, 7, 0, 0, 0, 0 };
    AkRecordReader StopRecord(kStop);
    const std::unique_ptr<CAkAction> Stop = CAkAction::Create(8, 0x0103);
    CHECK(Stop && Stop->SetInitialValues(StopRecord) && Stop->GetTarget() == AkNodeRef({ 9, true }) && Stop->IsForObject());
    CHECK(Stop->GetDelayFrames() == 4800 && Stop->GetTransitionTime() == 1000 && Stop->GetCurve() == AkCurveInterpolation::Linear);
    CHECK(CAkAction::Create(8, 0x1D03) == nullptr);

    // Held by its maker and by one more: gone after the second release.
    CAkIndexItem<CAkEvent> Table;
    auto* Held = new CAkEvent(3);
    Table.Add(Held);
    CHECK(Table.FindAndAddRef(3) == Held && Table.FindAndAddRef(4) == nullptr);
    Table.Release(Held);
    CHECK(Table.GetCount() == 1);
    Table.Release(Held);
    CHECK(Table.GetCount() == 0);
}

/** @brief Fades by ticks of 21 ms, and changes of a node's volume. The middles of the curves are what the game's own function gives. */
static void TestSoundFades(void)
{
    static constexpr float kMiddles[] = { 0.875f, 0.707812f, 0.625f, 0.5f, 0.5f, 0.499682f, 0.375f, 0.29289f, 0.125f };
    static constexpr float kTolerance = 0.000001f;

    for (uint8_t Curve = 0; Curve < std::size(kMiddles); ++Curve)
    {
        CHECK(std::abs(AkInterpolate(0.5f, 0.0f, 1.0f, static_cast<AkCurveInterpolation>(Curve)) - kMiddles[Curve]) < kTolerance);
    }

    CAkTransition Fade(1.0f);
    CHECK(Fade.GetValue(5) == 1.0f && !Fade.IsRunning(5));

    // 64 ms are rounded up to 4 ticks.
    Fade.Start(0.0f, 64, AkCurveInterpolation::Linear, 10);
    CHECK(Fade.GetValue(10) == 1.0f && Fade.GetValue(11) == 0.75f && Fade.GetValue(13) == 0.25f && Fade.GetValue(14) == 0.0f);

    // The same again does not make it last longer; another aim starts from where it is.
    Fade.StartOrHasten(0.0f, 1000, AkCurveInterpolation::Linear, 12);
    CHECK(Fade.GetValue(12) == 0.5f && Fade.GetValue(13) == 0.25f && Fade.GetValue(14) == 0.0f);
    Fade.StartOrHasten(1.0f, 42, AkCurveInterpolation::Linear, 13);
    CHECK(Fade.GetValue(14) == 0.625f && Fade.GetValue(15) == 1.0f);

    // Started after the fades have been moved on to tick 21: it does not move in that one, but is not late in the next.
    Fade.Start(0.0f, 84, AkCurveInterpolation::Linear, 20, 21);
    CHECK(Fade.GetValue(21) == 1.0f && Fade.GetValue(22) == 0.5f && Fade.GetValue(24) == 0.0f);
    Fade.Start(1.0f, 21, AkCurveInterpolation::Linear, 30, 31);
    CHECK(Fade.IsRunning(31) && Fade.GetValue(31) == 0.0f && !Fade.IsRunning(32) && Fade.GetValue(32) == 1.0f);

    CAkNodeModifiers Modifiers;
    Modifiers.SetAkProp(AkPropId_BusVolume, kAkInvalidGameObject, AkValueMeaning::Independent, -6.0f, 0, AkCurveInterpolation::Linear, 0);
    Modifiers.SetAkProp(AkPropId_BusVolume, 7, AkValueMeaning::Offset, -2.0f, 0, AkCurveInterpolation::Linear, 0);
    Modifiers.SetAkProp(AkPropId_BusVolume, 7, AkValueMeaning::Offset, -2.0f, 0, AkCurveInterpolation::Linear, 0);
    CHECK(Modifiers.GetOffset(AkPropId_BusVolume, 7, 0) == -10.0f && Modifiers.GetOffset(AkPropId_BusVolume, 8, 0) == -6.0f);
    Modifiers.SetAkProp(AkPropId_BusVolume, 7, AkValueMeaning::Default, 0.0f, 0, AkCurveInterpolation::Linear, 0);
    CHECK(Modifiers.GetOffset(AkPropId_BusVolume, 7, 0) == -6.0f);
    Modifiers.SetMuteRatio(kAkInvalidGameObject, 0.0f, 42, AkCurveInterpolation::Linear, 0);
    CHECK(Modifiers.GetMuteRatio(7, 0) == 1.0f && Modifiers.GetMuteRatio(7, 1) == 0.5f && Modifiers.GetMuteRatio(7, 2) == 0.0f);
}

/** @brief Values of the game with a curve over them, and states, both as parts of a node's volume. */
static void TestSoundValues(void)
{
    static constexpr float kTolerance = 0.001f;
    static constexpr uint32_t kFader = 5;

    CHECK(AkGetIdFromString("BGM_Fader") == AkGetIdFromString("bgm_fader") && AkGetIdFromString("init") == 0x50C63A23);

    // The record of a fader: one curve over value 5, from silence at 0 to unchanged at 1, linear, for the volume of a bus.
    static constexpr uint8_t kRtpcs[] = { 1, 0, 5, 0, 0, 0, 0, 2, 5, 9, 0, 0, 0, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0x80, 0xBF, 4, 0, 0, 0,
                                          0, 0, 0x80, 0x3F, 0, 0, 0, 0, 4, 0, 0, 0 };
    AkRecordReader Rtpcs(kRtpcs);
    CAkNodeModifiers Bus;
    Bus.ReadRtpcs(Rtpcs);
    CHECK(Rtpcs.IsAtEnd());

    CAkRTPCMgr Values;
    Values.SetDefault(kFader, 1.0f);
    const auto GetVolume = [&Bus, &Values](AkGameObjectId ObjectId, uint32_t Tick)
    {
        AkBusOutput Output;
        Bus.AddTo(Output, { Values, ObjectId, Tick });
        return Output.m_VolumeDb;
    };

    CHECK(GetVolume(1, 0) == 0.0f);
    Values.SetValue(kFader, kAkInvalidGameObject, AkValueMeaning::Independent, 0.5f, 0, AkCurveInterpolation::Linear, 0);
    CHECK(std::abs(GetVolume(1, 0) + 6.0206f) < kTolerance);
    Values.SetValue(kFader, 1, AkValueMeaning::Independent, 0.0f, 0, AkCurveInterpolation::Linear, 0);
    CHECK(GetVolume(1, 0) == -4096.0f && std::abs(GetVolume(2, 0) + 6.0206f) < kTolerance);
    Values.ResetValue(kFader, kAkInvalidGameObject, 42, AkCurveInterpolation::Linear, 10);
    CHECK(Values.GetValue(kFader, 2, 11) == 0.75f && Values.GetValue(kFader, 2, 12) == 1.0f);

    // Group 3 changes the volume; state 8 has the object 20 with -6 dB.
    static constexpr uint8_t kStates[] = { 1, 0, 2, 1, 1, 3, 0, 0, 0, 0, 1, 8, 0, 0, 0, 20, 0, 0, 0 };
    AkRecordReader States(kStates);
    CAkNodeModifiers Node;
    Node.ReadStateChunk(States);
    CHECK(States.IsAtEnd() && Node.GetStateGroups().size() == 1 && Node.GetStateGroups()[0].m_States[0].second == 20);

    static constexpr uint8_t kState[] = { 1, 0, 0, 0, 0, 0, 0xC0, 0xC0 };
    AkRecordReader StateRecord(kState);
    CAkState State(20);
    CHECK(State.SetInitialValues(StateRecord) && State.Get(AkParamId_Volume) == -6.0f && State.Get(AkParamId_Pitch) == 0.0f);

    CAkStateMgr Groups;
    Groups.SetDefaultTransitionTime(3, 42);
    Groups.AddTransition(3, 8, 0, 0);
    CHECK(Groups.SetState(3, 8) == 42u && !Groups.SetState(3, 8) && Groups.SetState(3, 0) == 0u && Groups.GetState(3) == 0);

    Node.SetState(3, &State, 42, 0);
    AkSoundParams Params;
    Node.AddTo(Params, { Values, 1, 1 });
    CHECK(Params.m_VolumeDb == -3.0f);
    Node.SetUsesStates(false);
    Node.AddTo(Params, { Values, 1, 2 });
    CHECK(Params.m_VolumeDb == -3.0f);

    CAkSwitchMgr Switches;
    Switches.SetSwitch(4, kAkInvalidGameObject, 1);
    Switches.SetSwitch(4, 7, 2);
    CHECK(Switches.GetSwitch(4, 7) == 2 && Switches.GetSwitch(4, 8) == 1 && Switches.GetSwitch(5, 7) == 0);
    Switches.RemoveObject(7);
    CHECK(Switches.GetSwitch(4, 7) == 1);
}

/** @brief Which child random and sequence containers choose. */
static void TestSoundContainers(void)
{
    // There and back again.
    AkSequenceInfo Sequence;
    std::vector<uint16_t> Order;
    uint32_t RoundCount = 0;

    for (uint32_t Step = 0; Step < 9; ++Step)
    {
        bool IsRoundOver = false;
        Order.push_back(Sequence.GetNext(4, true, IsRoundOver));
        RoundCount += IsRoundOver ? 1 : 0;
    }

    CHECK(Order == std::vector<uint16_t>({ 0, 1, 2, 3, 2, 1, 0, 1, 2 }) && RoundCount == 1);

    // One in a row never comes twice, and the weights hold.
    static constexpr uint32_t kDrawCount = 40000;
    const std::vector<AkPlaylistItem> Items = { { 1, 50000 }, { 2, 50000 }, { 3, 25000 }, { 4, 25000 } };
    AkRandomInfo Weighted(Items);
    AkRandomInfo Even(Items);
    AkRandomInfo Shuffled(Items);
    uint32_t WeightedCounts[4] = {};
    uint32_t EvenCounts[4] = {};
    uint32_t RepeatCount = 0;
    uint32_t WrongRoundCount = 0;
    uint16_t Last = 0xFFFF;
    uint16_t LastShuffled = 0xFFFF;
    uint32_t Seen = 0;

    for (uint32_t Draw = 0; Draw < kDrawCount; ++Draw)
    {
        for (AkRandomInfo* Random : { &Weighted, &Even, &Shuffled })
        {
            if (Random->IsRoundOver())
            {
                Random->StartRound(Random == &Shuffled);
            }
        }

        ++WeightedCounts[Weighted.Choose(false, true, 0)];
        const uint16_t Now = Even.Choose(false, false, 1);
        ++EvenCounts[Now];
        RepeatCount += Now == Last ? 1 : 0;
        Last = Now;

        const uint16_t NowShuffled = Shuffled.Choose(true, false, 1);
        RepeatCount += NowShuffled == LastShuffled ? 1 : 0;
        LastShuffled = NowShuffled;
        Seen |= 1u << NowShuffled;

        if (Draw % 4 == 3)
        {
            WrongRoundCount += Seen != 0xF ? 1 : 0;
            Seen = 0;
        }
    }

    const auto IsNear = [](uint32_t Count, double Share) { return std::abs(Count / static_cast<double>(kDrawCount) - Share) < 0.01; };
    CHECK(IsNear(WeightedCounts[0], 1.0 / 3) && IsNear(WeightedCounts[1], 1.0 / 3) && IsNear(WeightedCounts[2], 1.0 / 6));
    CHECK(IsNear(EvenCounts[0], 0.25) && IsNear(EvenCounts[3], 0.25));
    CHECK(RepeatCount == 0 && WrongRoundCount == 0);
}

/** @brief Which sound a container's run goes over into, with one run inside another one. */
static void TestSoundCrossFades(void)
{
    enum Id : uint32_t
    {
        Outer = 1,
        Inner = 2,
        FirstSound = 3,
        SecondSound = 4,
    };

    CAkAudioLibIndex Index;

    // A sequence that is gone through once, without a choice, and with a transition of 300 ms between its children.
    using Transition = CAkRanSeqCntr::Transition;
    const auto AddSequence = [&Index](uint32_t Id, uint16_t LoopCount, Transition Kind, std::initializer_list<uint32_t> Children)
    {
        static constexpr uint8_t kIsSequence = 1;
        static constexpr uint8_t kIsContinuous = 1 << 3;
        SoundRecord Record;
        Record.PutNode().Put(LoopCount).Put(0u).Put(300.0f).Put(0.0f).Put(0.0f).Put<uint16_t>(0).Put(Kind).Put<uint8_t>(0);
        Record.Put(kIsSequence).Put(kIsContinuous).Put(0u).Put(static_cast<uint16_t>(Children.size()));

        for (const uint32_t Child : Children)
        {
            Record.Put(Child).Put(50000);
        }

        Record.AddTo<CAkRanSeqCntr>(Index, Id);

        return dynamic_cast<const CAkRanSeqCntr*>(Index.m_Nodes.Find(Id));
    };

    const CAkRanSeqCntr* OuterNode = AddSequence(Outer, 0, Transition::CrossFadePower, { Inner });
    const CAkRanSeqCntr* InnerNode = AddSequence(Inner, 1, Transition::CrossFadeAmplitude, { FirstSound, SecondSound });
    const CAkRanSeqCntr* PlainNode = AddSequence(5, 1, Transition::None, { FirstSound, SecondSound });

    const auto OuterRun = std::make_shared<CAkContinuation>(*OuterNode, AkPlayParams());
    OuterRun->AddUser();
    AkPlayParams Params;
    Params.m_Continuation = OuterRun;
    Params.m_FadeTime = 500;
    const auto InnerRun = std::make_shared<CAkContinuation>(*InnerNode, Params);

    // Not while two of its sounds play; then both in their order, and only the first with the fade of the event.
    InnerRun->AddUser();
    InnerRun->AddUser();
    CHECK(!CAkContinuation::TakeCrossFade(InnerRun));
    InnerRun->RemoveUser();
    std::optional<CAkContinuation::Next> Next = CAkContinuation::TakeCrossFade(InnerRun);
    CHECK(Next && Next->m_NodeId == FirstSound && Next->m_pContainer == InnerNode && Next->m_Params.m_Continuation == InnerRun);
    CHECK(Next && Next->m_Params.m_FadeTime == 500 && Next->m_pContainer->GetTransitionTime() == 300.0f);
    Next = CAkContinuation::TakeCrossFade(InnerRun);
    CHECK(Next && Next->m_NodeId == SecondSound);

    // Behind the end of the inner run comes the outer one, with its own transition.
    Next = CAkContinuation::TakeCrossFade(InnerRun);
    CHECK(Next && Next->m_NodeId == Inner && Next->m_pContainer == OuterNode && Next->m_Params.m_Continuation == OuterRun);

    const auto PlainRun = std::make_shared<CAkContinuation>(*PlainNode, AkPlayParams());
    PlainRun->AddUser();
    CHECK(!CAkContinuation::TakeCrossFade(PlainRun) && !CAkContinuation::TakeCrossFade(nullptr));
}

/** @brief Envelopes, slow waves and time, who shares them, and a volume that follows one. */
static void TestSoundModulators(void)
{
    static constexpr float kTolerance = 0.0001f;
    static constexpr float kTickSeconds = 1024.0f / 48000.0f;
    using Kind = CAkModulator::Kind;
    using Scope = AkModulatorScope;

    // The settings that differ from their defaults, then nothing by chance and no values of the game.
    const auto Create = [](uint32_t Id, Kind Type, Scope Shared, std::initializer_list<std::pair<AkModulatorPropId, float>> Settings)
    {
        SoundRecord Record;
        Record.Put(static_cast<uint8_t>(Settings.size() + 2)).Put(AkModulatorPropId_Scope).Put(AkModulatorPropId_StopsPlayback);

        for (const auto& Setting : Settings)
        {
            Record.Put(Setting.first);
        }

        Record.Put(Shared).Put(0);

        for (const auto& Setting : Settings)
        {
            Record.Put(Setting.second);
        }

        Record.Put<uint8_t>(0).Put<uint16_t>(0);
        AkRecordReader Reader(Record.GetBytes());
        auto Modulator = std::make_unique<CAkModulator>(Id, Type);
        CHECK(Modulator->SetInitialValues(Reader));

        return Modulator;
    };

    const auto Run = [](CAkModulatorCtx& Ctx, uint32_t TickCount)
    {
        std::vector<float> Values;

        for (uint32_t Tick = 0; Tick < TickCount; ++Tick)
        {
            Ctx.Move();
            Values.push_back(Ctx.GetValue());
        }

        return Values;
    };

    const auto IsNear = [](const std::vector<float>& Values, const std::vector<float>& Expected)
    {
        return std::equal(Values.begin(), Values.end(), Expected.begin(), Expected.end(),
                          [](float Value, float Wanted) { return std::abs(Value - Wanted) < kTolerance; });
    };

    // Up in four ticks, by a quarter in the first half; down to 60 % in two.
    const auto Envelope = Create(1, Kind::Envelope, Scope::Note,
                                 { { AkModulatorPropId_EnvelopeAttack, 4 * kTickSeconds },
                                   { AkModulatorPropId_EnvelopeAttackCurve, 25.0f },
                                   { AkModulatorPropId_EnvelopeDecay, 2 * kTickSeconds },
                                   { AkModulatorPropId_EnvelopeSustain, 60.0f } });
    const std::shared_ptr<CAkModulatorCtx> Slow = CAkModulatorCtx::Create(*Envelope);
    Slow->Start(0);
    CHECK(IsNear(Run(*Slow, 7), { 0.125f, 0.25f, 0.625f, 1.0f, 0.8f, 0.6f, 0.6f }) && Slow->GetSamples().empty());

    // A short one is worked out for every frame, from the frame on which its sound starts.
    const auto Short = Create(2, Kind::Envelope, Scope::Note,
                              { { AkModulatorPropId_EnvelopeAttack, kTickSeconds / 2 },
                                { AkModulatorPropId_EnvelopeAttackCurve, 50.0f },
                                { AkModulatorPropId_EnvelopeDecay, 0.0f },
                                { AkModulatorPropId_EnvelopeSustain, 100.0f } });
    Short->SetMovesGain();
    const std::shared_ptr<CAkModulatorCtx> Quick = CAkModulatorCtx::Create(*Short);
    Quick->Start(256);
    Quick->Move();
    const std::vector<float> Samples = Quick->GetSamples();
    CHECK(Samples.size() == 1024 && Samples[255] == 0.0f && std::abs(Samples[512] - 0.5f) < kTolerance && Samples[800] == 1.0f);

    // A quarter turn per tick, 40 % deep.
    const auto Wave = Create(3, Kind::Lfo, Scope::Global,
                             { { AkModulatorPropId_LfoDepth, 40.0f },
                               { AkModulatorPropId_LfoAttack, 0.0f },
                               { AkModulatorPropId_LfoFrequency, 48000.0f / 4096.0f } });
    const std::shared_ptr<CAkModulatorCtx> Turning = CAkModulatorCtx::Create(*Wave);
    Turning->Start(0);
    CHECK(IsNear(Run(*Turning, 5), { 0.4f, 0.2f, 0.0f, 0.2f, 0.4f }));

    // Seconds since the start, up to two and a half ticks.
    const auto Time = Create(4, Kind::Time, Scope::Voice, { { AkModulatorPropId_TimeDuration, 2.5f * kTickSeconds } });
    const std::shared_ptr<CAkModulatorCtx> Clock = CAkModulatorCtx::Create(*Time);
    Clock->Start(0);
    CHECK(IsNear(Run(*Clock, 4), { 0.0f, kTickSeconds, 2 * kTickSeconds, 2.5f * kTickSeconds }));

    // The sounds of one event share an envelope, and a new event has its own. What only follows another sound sets nothing off.
    CAkModulatorMgr Manager;
    std::shared_ptr<CAkModulatorCtx> First = Manager.Start(*Envelope, { 7, 1, 1, true, 0 });
    CHECK(Manager.Start(*Envelope, { 7, 1, 2, false, 0 }) == First && Manager.Start(*Envelope, { 7, 2, 3, true, 0 }) != First);
    CHECK(!Manager.Start(*Envelope, { 7, 3, 4, false, 0 }));
    CHECK(Manager.Start(*Time, { 7, 1, 1, true, 0 }) != Manager.Start(*Time, { 7, 1, 2, true, 0 }));
    const std::shared_ptr<CAkModulatorCtx> Common = Manager.Start(*Wave, { 7, 1, 1, true, 0 });
    CHECK(Manager.Start(*Wave, { 8, 2, 5, true, 0 }) == Common && Manager.GetCount() == 5);

    // It moves while a sound wants it to, and the one for everything always does. What nobody holds is let go of.
    First->Want();
    Manager.Move();
    Manager.Move();
    CHECK(std::abs(First->GetValue() - 0.125f) < kTolerance && std::abs(Common->GetValue() - 0.2f) < kTolerance && Manager.GetCount() == 2);

    // Volume from silence at 0 to unchanged at 1: the samples follow in a line from the last value to this one.
    AkRtpcSubscription Curve = {};
    Curve.m_RtpcId = 1;
    Curve.m_Type = AkRtpcSubscription::kModulator;
    Curve.m_Scaling = 2;
    Curve.m_Points = { { 0.0f, -1.0f, 4 }, { 1.0f, 0.0f, 4 } };
    AkSoundModulation Modulation;
    Modulation.Add(1, First);
    Modulation.AddGain(First, Curve);
    Modulation.Want();
    Manager.Move();
    std::vector<float> Block(2 * 512, 1.0f);
    Modulation.ApplyGains(Block.data(), 2, 512, 512);
    CHECK(std::abs(Block[0] - 0.1875f) < kTolerance && Block[1] == Block[0] && std::abs(Block[2 * 511] - 0.25f) < 0.001f);
    CHECK(std::abs(Modulation.GetPeakGain() - 0.25f) < kTolerance && Modulation.GetValue(1) == First->GetValue());
    CHECK(Modulation.GetValue(9) == 0.0f);
}

/** @brief An event is over when neither an action nor a sound of it is left, and that is told once. */
static void TestPlayingIds(void)
{
    uint32_t EndedCount = 0;
    CAkPlayingMgr::Entry Values;
    Values.m_EventId = 3;
    Values.m_Flags = AkCallback_EndOfEvent;
    Values.m_pCookie = &EndedCount;
    Values.m_pCallback = [](AkCallbackType, const AkEventCallbackInfo& Info)
    { *static_cast<uint32_t*>(Info.m_pCookie) += Info.m_EventId == 3 && Info.m_PlayingId == 9 ? 1 : 100; };

    CAkPlayingMgr Manager;
    Manager.AddPlayingId(9, Values);
    Manager.AddAction(9);
    Manager.AddSound(9);
    Manager.RemoveAction(9);
    Manager.RemoveAction(9);
    CHECK(EndedCount == 0 && Manager.Find(9).has_value());
    Manager.RemoveSound(9);
    CHECK(EndedCount == 1 && Manager.GetCount() == 0);
    Manager.RemoveSound(9);
    CHECK(EndedCount == 1);
}

static void TestTandaTracks(void)
{
    using tp::tanda::Interpolation;

    // Held for a second, then a line, then a curve that starts and ends flat, then nothing more.
    struct
    {
        tp::tanda::Table<tp::tanda::ScalarKey> m_Track;
        tp::tanda::ScalarKey m_Keys[4] = {
            { 1.0f, 10.0f, 10.0f, 10.0f, Interpolation::Hold, {} },
            { 2.0f, 20.0f, 20.0f, 20.0f, Interpolation::Linear, {} },
            { 3.0f, 0.0f, 0.0f, 0.0f, Interpolation::Bezier, {} },
            { 4.0f, 8.0f, 8.0f, 8.0f, Interpolation::Hold, {} },
        };
    } Image;

    Image.m_Track.m_Count = 4;
    SetRelPtr(Image.m_Track.m_First, Image.m_Keys);

    CHECK(tp::tanda::Evaluate(Image.m_Track, 0.0f) == 10.0f); // before the first key
    CHECK(tp::tanda::Evaluate(Image.m_Track, 1.9f) == 10.0f);
    CHECK(IsNear(tp::tanda::Evaluate(Image.m_Track, 2.25f), 15.0f));
    CHECK(tp::tanda::Evaluate(Image.m_Track, 9.0f) == 8.0f); // after the last

    // Controls on the ends make a straight line, as in retail; others bend it.
    CHECK(IsNear(tp::tanda::Evaluate(Image.m_Track, 3.25f), 2.0f));
    Image.m_Keys[2].m_ControlOut = 4.0f;
    CHECK(IsNear(tp::tanda::Evaluate(Image.m_Track, 3.5f), 0.375f * 4.0f + 0.375f * 8.0f + 0.125f * 8.0f));

    Image.m_Track.m_Count = 0;
    CHECK(tp::tanda::Evaluate(Image.m_Track, 1.0f) == 0.0f);
}

/** @brief A composition like the title's: "open" leads to "show", which repeats, and "close" to a marker that does not exist. */
static void TestTandaMarkers(void)
{
    static constexpr char kNames[4][8] = { "open", "show", "close", "gone" };

    struct
    {
        tp::tanda::Composition m_Scene;
        tp::tanda::Marker m_Markers[3];
        char m_Names[4][8];
    } Image = {};

    memcpy(Image.m_Names, kNames, sizeof(kNames));

    static constexpr float kTimes[] = { 0.0f, 2.0f, 2.5f };
    static constexpr size_t kFollowers[] = { 1, 1, 3 };

    for (size_t Index = 0; Index < std::size(kTimes); ++Index)
    {
        tp::tanda::Marker& Moment = Image.m_Markers[Index];
        Moment.m_Name.m_Hash = tp::fnd::HashText(kNames[Index]);
        Moment.m_NextName.m_Hash = tp::fnd::HashText(kNames[kFollowers[Index]]);
        Moment.m_Time = kTimes[Index];
        SetRelPtr(Moment.m_Name.m_Text, Image.m_Names[Index]);
        SetRelPtr(Moment.m_NextName.m_Text, Image.m_Names[kFollowers[Index]]);
    }

    Image.m_Scene.m_End = 3.0f;
    Image.m_Scene.m_Markers.m_Count = static_cast<uint32_t>(std::size(kTimes));
    SetRelPtr(Image.m_Scene.m_Markers.m_First, Image.m_Markers);

    const tp::tanda::ResTanda Document;
    const tp::res::ResourcePack Pack(tp::fnd::HashTextPtr("test"));
    tp::tanda::CompositionNode Node(nullptr, nullptr, Image.m_Scene, Document, Pack);

    Node.Update(3.5f); // no marker: from the end back to the start
    CHECK(Node.GetTime() == 0.0f && !Node.IsAtMarker("open"));

    CHECK(Node.PlayMarker("open") && !Node.PlayMarker("nothing"));
    Node.Update(1.0f);
    CHECK(Node.PlayMarker("open") && Node.GetTime() == 1.0f); // asked for again, it goes on
    CHECK(Node.PlayMarker("open", true) && Node.GetTime() == 0.0f);

    Node.Update(2.25f);
    CHECK(Node.IsAtMarker("show") && Node.GetTime() == 2.0f);
    Node.Update(0.25f);
    CHECK(Node.GetTime() == 2.25f);
    Node.Update(0.25f);
    CHECK(Node.IsAtMarker("show") && Node.GetTime() == 2.0f); // it repeats

    CHECK(Node.PlayMarker("close"));
    Node.Update(1.0f);
    CHECK(Node.IsAtMarker("close") && Node.GetTime() == 3.0f); // nothing follows: it stays at the end
}

struct HandledObject
{
    static constexpr uint32_t kCapacity = 3;
    using Handle = tp::fnd::SafeHandle<HandledObject, kCapacity>;

    Handle::Node m_Node{ *this };
};

static void TestSafeHandle(void)
{
    static_assert(tp::fwk::Actor::Handle::kIndexBits == 13 && tp::fwk::Actor::Handle::kNoSerial == 0x7FFFF); // read in 0x14003F1E0

    CHECK(HandledObject::Handle().Get() == nullptr);

    auto First = std::make_unique<HandledObject>();
    auto Second = std::make_unique<HandledObject>();
    const HandledObject::Handle Stale = First->m_Node.GetHandle();
    CHECK(Stale.Get() == First.get());

    First.reset();
    CHECK(Stale.Get() == nullptr);

    // Two more fill the table, the second of them in the place of the first object. The old handle does not find it.
    HandledObject Third;
    auto Fourth = std::make_unique<HandledObject>();
    CHECK(Stale.Get() == nullptr);
    CHECK(Fourth->m_Node.GetHandle().Get() == Fourth.get() && Third.m_Node.GetHandle().Get() == &Third);

    {
        const HandledObject TooMany;
        CHECK(TooMany.m_Node.GetHandle().Get() == nullptr);
    }

    // The one without a place took nobody else's with it.
    CHECK(Second->m_Node.GetHandle().Get() == Second.get());
    CHECK(Fourth->m_Node.GetHandle().Get() == Fourth.get());
}

static void TestCHandleMan(void)
{
    CHandleMan<int, 3> Handles;
    int Objects[4] = {};

    CHandle<int> First = Handles.Allocate(Objects[0]);
    const CHandle<int> Copy = First;
    CHECK(First.m_Index == 2 && First.m_Serial == 2); // the last place and the first number, as 0x1400B1550 leaves them
    CHECK(Handles.Find(First) == &Objects[0]);
    CHECK(Handles.Find({}) == nullptr);

    Handles.Release(First);
    CHECK(Handles.Find(First) == nullptr && Handles.Find(Copy) == nullptr);

    const CHandle<int> Second = Handles.Allocate(Objects[1]);
    CHECK(Second.m_Index == Copy.m_Index && Second.m_Serial != Copy.m_Serial); // the place that was freed last
    CHECK(Handles.Find(Copy) == nullptr && Handles.Find(Second) == &Objects[1]);

    CHandle<int> Stale = Copy;
    Handles.Release(Stale); // takes nothing from the new owner
    CHECK(Handles.Find(Second) == &Objects[1]);

    Handles.Allocate(Objects[2]);
    Handles.Allocate(Objects[3]);
    CHECK(Handles.Allocate(Objects[0]) == CHandle<int>()); // full
}

/** @brief Writes its letter and one for each call into a record. */
class RecordingComponent final : public tp::fwk::ActorComponent
{
public:
    RecordingComponent(char Letter, std::string& Record, int32_t FramesToCreate = 0)
        : m_Letter(Letter), m_Record(Record), m_FramesToCreate(FramesToCreate)
    {
    }

    bool IsCreated(void) override { return m_FramesToCreate == 0; }
    void Create(void) override { --m_FramesToCreate; }
    void OnActiveChanged(bool IsActive) override { Write(IsActive ? '+' : '-'); }
    void OnPreUpdate(const tp::fwk::ActorFrame&) override { Write('1'); }
    void OnUpdate(const tp::fwk::ActorFrame& Frame) override
    {
        Write('2');
        m_LastDelta = Frame.m_ActorDeltaSeconds;
    }
    void OnPreUpdatePosition(const tp::fwk::ActorFrame&) override { Write('3'); }
    void OnUpdatePosition(const tp::fwk::ActorFrame&) override { Write('4'); }
    void OnPostUpdatePosition(const tp::fwk::ActorFrame&) override { Write('5'); }

    float m_LastDelta = 0.0f;

private:
    void Write(char What)
    {
        m_Record += m_Letter;
        m_Record += What;
    }

    char m_Letter;
    std::string& m_Record;
    int32_t m_FramesToCreate;
};

static void TestActorManager(void)
{
    static constexpr const char* kGroups[] = { "first", "second" };
    std::string Record;
    tp::fwk::ActorManager Manager;
    Manager.Initialize(kGroups);

    const auto Add = [&Manager, &Record](char Letter, uint8_t Group, int32_t FramesToCreate, tp::fwk::Actor* Parent)
    {
        tp::fwk::ActorSeed Seed;
        Seed.m_Group = Group;

        auto Made = std::make_unique<tp::fwk::Actor>(Seed);
        Made->AddComponent(std::make_unique<RecordingComponent>(Letter, Record, FramesToCreate));
        Made->SetParent(Parent);

        return Manager.Add(std::move(Made));
    };

    // The later group first, to see that the order is the groups' and not the actors'.
    const tp::fwk::Actor::Handle Late = Add('b', 1, 0, nullptr);
    const tp::fwk::Actor::Handle Slow = Add('a', 0, 1, nullptr);
    const tp::fwk::Actor::Handle Child = Add('c', 0, 0, Slow.Get());

    Manager.CreateUpdate();
    CHECK(Record == "b+"); // a needs a frame more, and c waits for a

    Record.clear();
    Manager.CreateUpdate();
    CHECK(Record == "a+c+");

    tp::fwk::FrameInfo Frame;
    Frame.m_DeltaSeconds = 0.5f;
    Late.Get()->SetTimeScale(0.5f);
    auto Watched = std::make_unique<RecordingComponent>('w', Record);
    const RecordingComponent& Watch = *Watched;
    Late.Get()->AddComponent(std::move(Watched));

    Record.clear();
    Manager.PreUpdate(Frame);
    Manager.Update(Frame);
    Manager.PreUpdatePosition(Frame);
    CHECK(Record == "a1c1b1w1a2c2b2w2a3c3b3w3"); // one phase over everybody, then the next
    CHECK(Watch.m_LastDelta == 0.25f);

    Record.clear();
    Manager.RequestActive(*Child.Get(), false);
    Manager.Update(Frame);
    CHECK(Record == "a2c2b2w2"); // asked, but not changed before the next CreateUpdate
    Record.clear();
    Manager.CreateUpdate();
    Manager.Update(Frame);
    CHECK(Record == "c-a2b2w2");

    Manager.RequestDestroy(*Slow.Get());
    Manager.CreateUpdate();
    CHECK(Slow.Get() != nullptr && Slow.Get()->GetState() == tp::fwk::Actor::State::Destroyed); // there until the frame ends
    Manager.DestroyUpdate();
    CHECK(Slow.Get() == nullptr && Manager.GetActorCount() == 2);

    CHECK(Manager.Create("AreaActor", {}).Get() == nullptr); // a class nobody registered
    Manager.Finalize();
    CHECK(Late.Get() == nullptr && Manager.GetActorCount() == 0);
}

/** @brief Writes down what the task list calls: u update, l late update, d draw, + start, - end. */
class RecordingCTask final : public CTask
{
public:
    RecordingCTask(char Letter, std::string& Record) : m_Letter(Letter), m_Record(Record) {}

    void OnStart(int32_t Argument) override { Write('+', Argument); }
    void OnEnd(int32_t Argument) override { Write('-', Argument); }
    void Update(float) override { Write('u', 0); }
    void LateUpdate(float) override { Write('l', 0); }
    void Draw(void) override { Write('d', 0); }

private:
    void Write(char What, int32_t Argument)
    {
        m_Record += What;
        m_Record += m_Letter;

        if (Argument != 0)
        {
            m_Record += std::to_string(Argument);
        }
    }

    char m_Letter;
    std::string& m_Record;
};

static void TestCTaskManager(void)
{
    std::string Record;
    RecordingCTask Late('z', Record);
    RecordingCTask First('a', Record);
    RecordingCTask Second('b', Record);
    CTaskManager Manager;

    CHECK(Manager.Register(Late, 1, true, 5, 0)); // updated last, drawn first
    CHECK(Manager.Register(First, 2, true, 3));
    CHECK(Manager.Register(Second, 3, false, 3));
    CHECK(!Manager.Register(Second, 3, false, 3));
    CHECK(Record == "+z+a");

    Record.clear();
    Manager.RequestChange(Second, true, 7, false);
    CHECK(Record.empty() && !Second.IsActive()); // not before the next frame
    Manager.ApplyRequests();
    Manager.Update(0.0f);
    Manager.LateUpdate(0.0f);
    Manager.Draw();
    CHECK(Record == "+b7uaubuzlalblzdzdadb"); // the lower priority first, the older of two equal ones first

    Record.clear();
    Manager.RequestChange(First, false, 4, false);
    Manager.Update(0.0f);
    CHECK(Record == "ubuz"); // whoever was asked to end is not updated any more

    Record.clear();
    Manager.RequestChange(First, true, 5, false); // does the waiting end first
    CHECK(Record == "-a4");
    Manager.ApplyRequests();
    CHECK(Record == "-a4+a5");

    Record.clear();
    Manager.RequestChange(First, true, 6, true); // runs already
    Manager.RequestChange(First, false, 8, true);
    CHECK(Record == "-a8");
}

static void TestPartGroups(void)
{
    const auto IsSwitched = [](const char* Name, bool Shows, bool IsShown, bool CastsShadow)
    {
        PartVisibility Part;
        ApplyPartGroup(Name, 1, Shows, Part);

        return Part.m_bShown == IsShown && Part.m_bCastsShadow == CastsShadow;
    };

    CHECK(IsSwitched("base_pg001", false, false, false));
    CHECK(IsSwitched("base_pg001", true, true, true));
    CHECK(IsSwitched("base_pg001s", false, false, true));
    CHECK(IsSwitched("base_pg001_shadow", true, false, true));
    CHECK(IsSwitched("base_pg002", false, true, true)); // another group
    CHECK(IsSwitched("base", false, true, true));

    // The lamps' maps only have what nobody has touched.
    PartVisibility Switched;
    ApplyPartGroup("base_pg001", 1, true, Switched);
    CHECK(Switched.IsIn(tp::gx::SceneView::kCamera) && Switched.IsIn(tp::gx::SceneView::kFirstCascade + 3));
    CHECK(!Switched.IsIn(tp::gx::SceneView::kSpotLamp) && PartVisibility().IsIn(tp::gx::SceneView::kSpotLamp));

    // A part that stands in for others in the shadow maps, a mesh that casts none, and a group that is switched.
    const auto Is = [](const PartVisibility& Part, bool IsShown, bool CastsShadow)
    { return Part.m_bShown == IsShown && Part.m_bCastsShadow == CastsShadow; };

    BgManager::StaticMesh Mesh;
    CHECK(Is(Mesh.GetPart("base"), true, false) && Is(Mesh.GetPart("shadow"), false, false));
    Mesh.m_bCastsShadow = true;
    CHECK(Is(Mesh.GetPart("base"), true, true) && Is(Mesh.GetPart("shadow"), false, true));
    Mesh.m_Switches = { { 1, false } };
    CHECK(Is(Mesh.GetPart("base_pg001s"), false, true) && Is(Mesh.GetPart("base_pg001"), false, false));
    CHECK(Is(BgManager::InstancedMesh::GetPart("shadow"), true, true) && Is(BgManager::InstancedMesh::GetPart("a_shadow"), false, true));
}

static bool IsWithin(float Value, float Expected, float Tolerance = 0.0001f)
{
    return fabsf(Value - Expected) < Tolerance;
}

/** @brief Boxes that are turned, and what a camera and a shadow map see of them. The numbers are worked out by hand. */
static void TestFrustum(void)
{
    using tp::K_MATH::OrientedBox;
    constexpr float kHalfPi = std::numbers::pi_v<float> / 2.0f;

    // A box of 2 x 4 x 6 that is twice as large in the world and lies on its side: what was long in y is long in x.
    const tp::K_MATH::BoundingBox Local = { { 0.0f, 0.0f, 0.0f }, { 2.0f, 4.0f, 6.0f } };
    const tp::K_MATH::CQuaternion OnItsSide = tp::K_MATH::MakeRotation({ 0.0f, 0.0f, kHalfPi });
    const OrientedBox Box = tp::K_MATH::MakeOrientedBox(Local, tp::K_MATH::MakeTransform({ 10.0f, 0.0f, 0.0f }, OnItsSide, 2.0f));
    CHECK(IsWithin(Box.m_Center.m_X, 6.0f) && IsWithin(Box.m_Center.m_Y, 2.0f) && IsWithin(Box.m_Center.m_Z, 6.0f));
    CHECK(IsWithin(Box.m_HalfSize.m_X, 2.0f) && IsWithin(Box.m_HalfSize.m_Y, 4.0f) && IsWithin(Box.m_HalfSize.m_Z, 6.0f));
    CHECK(Box.Contains({ 9.5f, 3.5f, 11.5f }) && !Box.Contains({ 6.0f, 4.5f, 6.0f }));
    CHECK(Box.GetDistance({ 6.0f, 2.0f, 6.0f }) == 0.0f && IsWithin(Box.GetDistance({ 13.0f, 8.0f, 6.0f }), 5.0f));

    const OrientedBox Small = { {}, { 6.0f, 2.0f, 6.0f }, { 3.0f, 1.0f, 1.0f } };
    const OrientedBox Upright = { {}, { 6.0f, 2.0f, 6.0f }, { 1.0f, 3.0f, 1.0f } };
    CHECK(Box.Encloses(Small) && !Box.Encloses(Upright));

    // It sees 45 degrees to each side, from 1 to 100 metres.
    const tp::K_MATH::Frustum Seen = tp::K_MATH::MakeFrustum(tp::K_MATH::MakeProjection(kHalfPi, 1.0f, 1.0f, 100.0f));
    const auto Sees = [&Seen](const tp::K_MATH::CVector& Center, float HalfSize)
    { return Seen.HasBox({ {}, Center, { HalfSize, HalfSize, HalfSize } }); };
    CHECK(Sees({ 0.0f, 0.0f, -50.0f }, 1.0f) && !Sees({ 0.0f, 0.0f, 50.0f }, 1.0f));
    CHECK(Sees({ 0.0f, 0.0f, -100.5f }, 1.0f) && !Sees({ 0.0f, 0.0f, -101.5f }, 1.0f));
    CHECK(Sees({ 11.5f, 0.0f, -10.0f }, 1.0f) && !Sees({ 12.5f, 0.0f, -10.0f }, 1.0f));
    CHECK(Seen.HasSphere({ 11.4f, 0.0f, -10.0f }, 1.0f) && !Seen.HasSphere({ 11.5f, 0.0f, -10.0f }, 1.0f));

    // A map of 20 x 20 metres and 10 deep, looked at from a camera 5 metres to the right.
    tp::K_MATH::CMatrix ToMap;
    ToMap.m_Rows[0][0] = ToMap.m_Rows[1][1] = ToMap.m_Rows[2][2] = 0.1f;
    tp::K_MATH::CMatrix View;
    View.SetColumn(tp::K_MATH::kTranslationColumn, { -5.0f, 0.0f, 0.0f });
    const tp::K_MATH::Frustum InView = tp::K_MATH::ToView(View, tp::K_MATH::MakeParallelFrustum(ToMap));
    CHECK(InView.HasSphere({ 4.5f, 0.0f, 5.0f }, 0.0f) && !InView.HasSphere({ 5.5f, 0.0f, 5.0f }, 0.0f));
    CHECK(InView.HasSphere({ -14.5f, 0.0f, 5.0f }, 0.0f) && !InView.HasSphere({ 0.0f, 0.0f, 10.5f }, 0.0f));
}

/** @brief Which level of detail a box gets, and when it is too small for the camera and for its shadow. */
static void TestSceneCulling(void)
{
    constexpr float kHalfPi = std::numbers::pi_v<float> / 2.0f;
    const tp::K_MATH::CMatrix Projection = tp::K_MATH::MakeProjection(kHalfPi, 1.0f, 0.1f, 1000.0f);
    tp::gx::CullView View = tp::gx::MakeCameraCullView(tp::K_MATH::CMatrix(), Projection, tp::gx::LodOption());

    // A sphere of 10 metres is as large as "0.5" where pi * 100 / (2 * 0.25) is the square of the distance: at 25.07 metres.
    CHECK(IsWithin(View.GetDistance(10.0f, 0.5f), 25.0663f, 0.001f) && IsWithin(View.GetDistance(10.0f, 0.1f), 125.331f, 0.01f));

    const auto At = [](float Depth) { return tp::K_MATH::OrientedBox{ {}, { 0.0f, 0.0f, -Depth }, { 10.0f, 0.0f, 0.0f } }; };
    static constexpr float kLevels[] = { 0.0f, 0.5f, 0.1f };
    CHECK(View.SelectLevel(At(25.0f), kLevels) == 0 && View.SelectLevel(At(25.1f), kLevels) == 1);
    CHECK(View.SelectLevel(At(125.0f), kLevels) == 1 && View.SelectLevel(At(126.0f), kLevels) == 2);
    CHECK(View.CanSee(At(125.0f), 0.1f) && !View.CanSee(At(126.0f), 0.1f) && View.CanSee(At(126.0f), 0.0f));

    // Half the detail: the same sizes are reached twice as far away.
    View.m_Lod.m_Scale = 0.5f;
    CHECK(IsWithin(View.GetDistance(10.0f, 0.5f), 50.1326f, 0.001f));
    View.m_Lod.m_bEnabled = false;
    CHECK(View.SelectLevel(At(900.0f), kLevels) == 0);

    // The map sees what is behind the camera, but it knows how far away that is.
    tp::K_MATH::CMatrix ToMap;
    ToMap.m_Rows[0][0] = ToMap.m_Rows[1][1] = ToMap.m_Rows[2][2] = 0.001f;
    const tp::gx::CullView Map = tp::gx::MakeCascadeCullView(View, ToMap, 2);
    CHECK(Map.m_Index == 3 && !View.CanSee(At(-20.0f), 0.0f) && Map.CanSee(At(-20.0f), 0.1f) && !Map.CanSee(At(-300.0f), 0.1f));
}

static void TestTitleCamera(void)
{
    static constexpr float kAspect = 16.0f / 9.0f;
    TitleCamera Camera;
    CameraManager Cameras;
    Cameras.Add(Camera);
    Cameras.SetActive(Camera);
    Cameras.Update(0.0f);

    // The numbers of docs/title_scene.md, which a separate program worked out.
    const CameraState& State = Cameras.GetState();
    CHECK(IsWithin(State.m_Eye.m_X, -0.734527f) && IsWithin(State.m_Eye.m_Y, 5.082444f) && IsWithin(State.m_Eye.m_Z, -21.897434f));
    CHECK(IsWithin(State.m_Forward.m_X, 0.073054f) && IsWithin(State.m_Forward.m_Y, -0.155889f));
    CHECK(IsWithin(State.m_Forward.m_Z, 0.985069f));

    // A light of the title at (-2.77, 0.814, -3.147): right of the middle, below it.
    const tp::K_MATH::CMatrix Clip = State.GetProjection(kAspect) * State.m_View;
    const float Point[4] = { -2.770150f, 0.813600f, -3.147240f, 1.0f };
    float Out[4] = {};

    for (int Row = 0; Row < 4; ++Row)
    {
        for (int Column = 0; Column < 4; ++Column)
        {
            Out[Row] += Clip.m_Rows[Row][Column] * Point[Column];
        }
    }

    CHECK(IsWithin(Out[0] / Out[3], 0.57f, 0.01f) && IsWithin(Out[1] / Out[3], -0.40f, 0.01f) && IsWithin(Out[3], 18.99f, 0.01f));
    CHECK(Out[2] / Out[3] > 0.99f && Out[2] / Out[3] < 1.0f); // near the far end of the depth range, as 0.05 to 2500 makes it
}

/** @brief Whether two matrices turn alike. */
static bool IsSameRotation(const tp::K_MATH::CMatrix& Left, const tp::K_MATH::CMatrix& Right)
{
    static constexpr float kTolerance = 0.00001f;

    for (int Row = 0; Row < 3; ++Row)
    {
        for (int Column = 0; Column < 3; ++Column)
        {
            if (std::fabs(Left.m_Rows[Row][Column] - Right.m_Rows[Row][Column]) > kTolerance)
            {
                return false;
            }
        }
    }

    return true;
}

static void TestRotations(void)
{
    using namespace tp::K_MATH;

    // Three angles as a quaternion turn as the three matrices do, one after the other.
    const CVector Angles = { 0.4f, -1.1f, 2.3f };
    const CQuaternion Turn = MakeRotation(Angles);
    const CMatrix Expected = MakeRotationZ(Angles.m_Z) * MakeRotationY(Angles.m_Y) * MakeRotationX(Angles.m_X);
    CHECK(IsSameRotation(MakeTransform({}, Turn, 1.0f), Expected));

    // Half of the way to an angle is half the angle, also when the second rotation is written with the other sign.
    const CQuaternion Right = MakeRotation({ 0.0f, 0.0f, 1.0f });
    const CQuaternion Negated = { -Right.m_X, -Right.m_Y, -Right.m_Z, -Right.m_W };
    CHECK(IsSameRotation(MakeTransform({}, Slerp({}, Right, 0.5f), 1.0f), MakeRotationZ(0.5f)));
    CHECK(IsSameRotation(MakeTransform({}, Slerp({}, Negated, 0.5f), 1.0f), MakeRotationZ(0.5f)));
    CHECK(IsSameRotation(MakeTransform({}, Slerp(Turn, Turn, 0.5f), 1.0f), Expected));
}

/** @brief An EMT file of two frames: it moves by 2 along x in the first, and its node is hidden in the second. */
static std::vector<uint32_t> MakeEmt(void)
{
    static constexpr uint32_t kCurveCount = 10;
    static constexpr uint32_t kCurveWords = 6;
    static constexpr uint32_t kLength = 5; // the places of the parts, in words
    static constexpr uint32_t kNodes = 7;
    static constexpr uint32_t kTable = 11;
    static constexpr uint32_t kCurves = kTable + kCurveCount;
    static constexpr uint32_t kSamples = kCurves + kCurveCount * kCurveWords;

    static constexpr uint32_t kNames = kSamples + 6;

    std::vector<uint32_t> File(kNames + 5);
    const auto SetFloat = [&File](uint32_t Word, float Value) { memcpy(&File[Word], &Value, sizeof(Value)); };
    const auto Point = [&File](uint32_t Word, uint32_t Target) { File[Word] = (Target - Word) * sizeof(uint32_t); };

    memcpy(File.data(), "EVMT", 4);
    Point(2, kLength);
    File[3] = kCurveCount;
    Point(4, kNodes);
    File[kLength] = 2;
    File[kNodes] = 1;
    Point(kNodes + 1, kNames);
    Point(kNodes + 2, kTable);

    Point(kNames, kNames + 2); // the one name begins 1 letter into the text
    Point(kNames + 1, kNames + 3);
    File[kNames + 2] = 1;
    memcpy(&File[kNames + 3], "-node", 6);

    for (uint32_t Index = 0; Index < kCurveCount; ++Index)
    {
        const uint32_t Curve = kCurves + Index * kCurveWords;
        Point(kTable + Index, Curve);
        File[Curve] = tp::effect_lib::EmtHeader::Curve::Constant;
        SetFloat(Curve + 1, Index < 3 ? 1.0f : 0.0f); // the scale is 1, everything else 0
    }

    const uint32_t PositionX = kCurves + 6 * kCurveWords;
    File[PositionX] = tp::effect_lib::EmtHeader::Curve::SampleFloat;
    Point(PositionX + 1, kSamples);
    File[kSamples] = 3;
    SetFloat(kSamples + 2, 2.0f);
    SetFloat(kSamples + 3, 2.0f);

    const uint32_t Visibility = kCurves + 9 * kCurveWords;
    File[Visibility] = tp::effect_lib::EmtHeader::Curve::SampleByte;
    Point(Visibility + 1, kSamples + 4);
    File[kSamples + 4] = 3;
    File[kSamples + 5] = 0x000001; // shown, hidden, hidden

    return File;
}

static void TestEmtPlayer(void)
{
    using tp::effect_lib::CEmtPlayer;
    using tp::effect_lib::EmtHeader;

    const std::vector<uint32_t> File = MakeEmt();
    const auto* Header = reinterpret_cast<const EmtHeader*>(File.data());
    const size_t Size = File.size() * sizeof(uint32_t);
    const CEmtPlayer Player(capgras::ByteRange(File.data(), Size), Header);
    tp::K_MATH::CMatrix Matrix;

    CHECK(Player.GetLength() == 2.0f);
    CHECK(Player.GetMatrix(0.0f, Matrix) && Matrix.m_Rows[0][3] == 0.0f && Matrix.m_Rows[1][1] == 1.0f);
    CHECK(Player.GetMatrix(0.25f, Matrix) && Matrix.m_Rows[0][3] == 0.5f);
    CHECK(!Player.GetMatrix(1.0f, Matrix));

    const capgras::ByteRange Whole(File.data(), Size);
    CHECK(CEmtPlayer::GetNodeCount(Whole, Header) == 1 && strcmp(CEmtPlayer::GetNodeName(Whole, Header, 0), "node") == 0);
    CHECK(*CEmtPlayer::GetNodeName(Whole, Header, 1) == '\0' && CEmtPlayer(Whole, Header, 1).GetLength() == 0.0f);
    CHECK(*CEmtPlayer::GetNodeName(capgras::ByteRange(File.data(), Size - sizeof(uint32_t)), Header, 0) == '\0');

    // A file that ends too early has no animation, wherever it ends; only the names stand behind the rest.
    static constexpr size_t kNameBytes = 5 * sizeof(uint32_t);
    bool IsRefused = !CEmtPlayer().GetMatrix(0.0f, Matrix);

    for (size_t Shorter = 0; Shorter + kNameBytes <= Size - sizeof(uint32_t); Shorter += sizeof(uint32_t))
    {
        IsRefused = IsRefused && CEmtPlayer(capgras::ByteRange(File.data(), Shorter), Header).GetLength() == 0.0f;
    }

    CHECK(IsRefused);
}

/** @brief Samples for some frames only, and one without a passage to the next. */
static void TestEmtKeys(void)
{
    using tp::effect_lib::CEmtPlayer;
    using tp::effect_lib::EmtHeader;
    using Curve = EmtHeader::Curve;

    static constexpr uint32_t kPositionY = 21 + 7 * 6; // the curve's place in MakeEmt's file, in words

    std::vector<uint32_t> File = MakeEmt();
    const uint32_t Samples = static_cast<uint32_t>(File.size());
    const uint32_t Keys = Samples + 2;
    const uint32_t Jumps = Keys + 2;
    const auto Point = [&File](uint32_t Word, uint32_t Target) { File[Word] = (Target - Word) * sizeof(uint32_t); };

    File.resize(Jumps + 2);
    File[Samples] = 2;
    File[Samples + 1] = 100 | 200 << 16; // two samples of two bytes
    File[Keys] = 2;
    File[Keys + 1] = 0 | 1 << 16;
    File[Jumps] = 1;
    File[Jumps + 1] = 0;
    Point(kPositionY + 1, Samples);
    Point(kPositionY + 2, Keys);
    Point(kPositionY + 3, Jumps);

    const auto GetHeight = [&File](uint32_t Flags, float Frame)
    {
        File[kPositionY] = Flags;
        tp::K_MATH::CMatrix Matrix;
        const capgras::ByteRange Bytes(File.data(), File.size() * sizeof(uint32_t));
        const CEmtPlayer Player(Bytes, reinterpret_cast<const EmtHeader*>(File.data()));

        return Player.GetMatrix(Frame, Matrix) ? Matrix.m_Rows[1][3] : -1.0f;
    };

    static constexpr uint32_t kSparseShort = 0x10;
    CHECK(GetHeight(Curve::SampleShort, 0.25f) == 125.0f);
    CHECK(GetHeight(Curve::SampleShort | kSparseShort, 0.25f) == 125.0f);
    CHECK(GetHeight(Curve::SampleShort | kSparseShort | Curve::JumpsByte, 0.25f) == 100.0f);

    // As bytes the keys are 0 and 0: the last of them counts.
    CHECK(GetHeight(Curve::SampleShort | Curve::SparseByte, 0.25f) == 200.0f);
}

static void TestLevel(void)
{
    // One layer, one group, one point light: the tables of docs/title_scene.md behind a BXON header.
    static uint32_t Image[] = {
        0x4E4F5842, 3, LevelData::kTypeId, 8, 12, 0x0000004C, 0, // header, the type name "L", payload at [7]
        1, 4,                                                    // one layer, right behind
        12, 1, 4,                                                // layer 12, one group, right behind
        6, 1, 4,                                                 // group 6, one record
        4,                                                       // the record, right behind
        10, 0x0C000001, 0, 0, 0, 0, 0, 0, 0, 0x3F800000,         // a point light at the origin with range 1
        0, 0, 0, 0, 0x40000000, 0,                               // black, intensity 2
    };

    const auto Read = [](size_t Size)
    {
        auto Level = std::make_unique<ResLevel>();
        Level->SetHeader(tp::fnd::HashTextPtr("test.blvl"), { reinterpret_cast<const uint8_t*>(Image), Size });
        Level->Init();

        return Level;
    };

    const std::unique_ptr<ResLevel> Whole = Read(sizeof(Image));
    const LevelData* Level = Whole->GetLevel();
    CHECK(Level != nullptr);

    if (Level != nullptr)
    {
        const LevelRecord* Record = Level->m_Layers.Get()->m_Groups.Get()->m_Records.Get()->Get();
        CHECK(Level->m_Layers.Get()->m_Id == xp::LevelWorkID::Lighting && Level->m_Layers.Get()->m_Groups.Get()->m_Id == 6);
        CHECK(Record->m_Type == LevelRecordType::PointLight);
        CHECK(static_cast<const LevelPointLight*>(Record)->m_Intensity == 2.0f);
    }

    CHECK(Read(sizeof(Image) - 4)->GetLevel() == nullptr); // the record is cut off
}

static void TestZstdVersion(void)
{
    // Retail's copy of zstd has this size built in: 2 * 80132 bytes for a window of 0 (read at 0x14090AB60).
    CHECK(ZSTD_versionNumber() == 10308);
    CHECK(ZSTD_estimateDStreamSize(0) == 160264);
}

/**
 * @brief Plays the title's markers without pictures. The seconds are those of the game's .tanda files, a marker's time to the next one.
 */
class FakeTitleView final : public TitleMenuView
{
public:
    void PlayMarker(TitleNode Node, TitleMarker Marker, bool IsForced) override
    {
        const auto Found = m_Markers.find(Node);

        if (IsForced || Found == m_Markers.end() || Found->second.m_Marker != Marker)
        {
            m_Markers[Node] = { Marker, 0.0f, true };
        }

        if (Marker == TitleMarker::In)
        {
            m_Order += Node == TitleNode::Warning2 ? 'w' : Node == TitleNode::SquareEnix ? 's' : Node == TitleNode::Toylogic ? 't' : 'b';
        }
    }

    bool IsAtMarker(TitleNode Node, TitleMarker Marker) const override
    {
        const auto Found = m_Markers.find(Node);

        return Found != m_Markers.end() && Found->second.m_bIsAtMarker && Found->second.m_Marker == Marker;
    }

    void SetLayerVisible(TitleNode Node, const char* Layer, bool IsVisible) override
    {
        const std::string Name = std::to_string(static_cast<uint32_t>(Node)) + ":" + Layer;

        if (IsVisible)
        {
            m_Visible.insert(Name);
        }
        else
        {
            m_Visible.erase(Name);
        }
    }

    int32_t FindButtonAt(float, float Y) const override { return static_cast<int32_t>(Y); }
    void PlaySe(TitleSound Sound) override { m_Sounds.push_back(Sound); }
    void OpenDialog(TitleDialog Dialog) override { m_Dialogs.push_back(Dialog); }
    DialogAnswer GetDialogAnswer(TitleDialog) override { return m_Answer; }
    void OpenMessage(TitleMessage Message) override { m_Messages.push_back(Message); }
    bool IsMessageOpen(void) const override { return m_bIsMessageOpen; }
    void StartMovie(const char* Name) override { m_Movies.push_back(Name); }

    void Advance(float DeltaSeconds)
    {
        for (auto& [Node, State] : m_Markers)
        {
            State.m_Seconds += DeltaSeconds;
            const bool IsList = Node == TitleNode::MenuList;

            switch (State.m_Marker)
            {
            case TitleMarker::Open:
                GoOn(State, IsList ? 0.833f : 2.0f, TitleMarker::Show);
                break;
            case TitleMarker::Close:
                GoOn(State, IsList ? 0.833f : 0.984f, TitleMarker::Hide);
                break;
            case TitleMarker::In:
                GoOn(State, 0.634f, TitleMarker::Show);
                break;
            case TitleMarker::Out:
                GoOn(State, 0.367f, TitleMarker::Hide);
                break;
            case TitleMarker::Enter:
                State.m_bIsAtMarker = State.m_Seconds < 0.667f; // goes on to one the title does not know
                break;
            default:
                break;
            }
        }
    }

    std::string m_Order;
    std::set<std::string> m_Visible;
    std::vector<TitleSound> m_Sounds;
    std::vector<TitleDialog> m_Dialogs;
    std::vector<TitleMessage> m_Messages;
    std::vector<std::string> m_Movies;
    bool m_bIsMessageOpen = false;
    DialogAnswer m_Answer = DialogAnswer::Pending;

private:
    struct NodeState
    {
        TitleMarker m_Marker = TitleMarker::Hide;
        float m_Seconds = 0.0f;
        bool m_bIsAtMarker = false;
    };

    static void GoOn(NodeState& State, float Seconds, TitleMarker Next)
    {
        if (State.m_Seconds >= Seconds)
        {
            State.m_Marker = Next;
            State.m_Seconds = 0.0f;
        }
    }

    std::map<TitleNode, NodeState> m_Markers;
};

/** @brief A title and its view, stepped together. The frame time is chosen so that no wait ends exactly on a frame. */
struct TitleBench
{
    using Title = TitleMenuRootSequence;

    static constexpr float kFrame = 0.016f;

    explicit TitleBench(TextLanguage Language, const TitleSaveInfo& Saves = {}) : m_Title(m_View, Language, Saves) {}

    void Step(const MenuInput& Input = {})
    {
        m_Title.Update(Input, kFrame);
        m_View.Advance(kFrame);
    }

    /** @return the seconds it took. */
    float RunUntil(Title::State State, float MostSeconds = 60.0f)
    {
        float Seconds = 0.0f;

        while ((m_Title.GetState() != State || m_Title.IsInTransition()) && Seconds < MostSeconds)
        {
            Step();
            Seconds += kFrame;
        }

        return Seconds;
    }

    /** @brief Lets every transition end, and those that begin when it has ended. */
    void Settle(void)
    {
        static constexpr int32_t kQuietFrames = 3;

        for (int32_t Quiet = 0; Quiet < kQuietFrames; ++Quiet)
        {
            Step();

            if (m_Title.IsInTransition())
            {
                Quiet = -1;
            }
        }
    }

    void Press(uint8_t MenuInput::*Button)
    {
        MenuInput Input;
        Input.m_bIsActive = true;
        Input.*Button = BUTTON_PRESSED | BUTTON_HELD;
        Step(Input);
        Settle();
    }

    void PressAny(void)
    {
        MenuInput Input;
        Input.m_bHasAnyButton = true;
        Step(Input);
    }

    void GoToMainMenu(void)
    {
        m_Title.Start(Title::StartMode::PressAnyButton);
        Settle();
        PressAny();
        RunUntil(Title::State::MainMenu);
        Settle();
        m_View.m_Sounds.clear();
    }

    FakeTitleView m_View;
    Title m_Title;
};

/** @brief Remembers what the question for a name shows, and answers as the test says. */
class FakeNameView final : public NameInputView
{
public:
    void ShowName(const std::string& Name, int32_t Letters, int32_t MostLetters) override
    {
        m_Name = Name;
        m_Letters = Letters;
        m_MostLetters = MostLetters;
    }

    std::string GetText(NameText Number) const override
    {
        return std::to_string(static_cast<int32_t>(Number)) + " " + NameInputRootSequence::kNameTag + "?";
    }

    bool HasLetters(const std::string& Name) const override { return Name.find('#') == std::string::npos; }

    void OpenWindow(const std::string& Text, bool HasChoices) override
    {
        m_Window = Text;
        m_bHasChoices = HasChoices;
        m_Answer = Answer::Pending;
        m_bHasField = false;
    }

    void ShowField(void) override { m_bHasField = true; }

    Answer GetAnswer(void) const override { return m_Answer; }
    void Close(void) override { m_bIsClosed = true; }
    bool IsGone(void) const override { return m_bIsClosed; }

    /** @brief Whether this text was the last window. */
    bool HasShown(NameText Number, const std::string& Name, bool HasChoices) const
    {
        return m_Window == std::to_string(static_cast<int32_t>(Number)) + " " + Name + "?" && m_bHasChoices == HasChoices;
    }

    std::string m_Name;
    std::string m_Window;
    int32_t m_Letters = -1;
    int32_t m_MostLetters = -1;
    bool m_bHasChoices = false;
    bool m_bHasField = true;
    bool m_bIsClosed = false;
    Answer m_Answer = Answer::Pending;
};

struct NameBench
{
    static constexpr float kFrame = 0.06f; // two of them are more than the field needs to be quiet

    explicit NameBench(TextLanguage Language, const char* pForbidden = "") : m_Sequence(m_View, Language, pForbidden) { m_Sequence.Start(); }

    void Press(uint8_t MenuInput::*Button)
    {
        MenuInput Input;
        Input.m_bIsActive = true;
        Input.*Button = BUTTON_PRESSED | BUTTON_HELD;
        m_Sequence.Update({}, kFrame);
        m_Sequence.Update(Input, kFrame);
    }

    /** @brief Writes, decides, and closes what came of it. */
    void Try(std::u16string_view Letters, NameInputView::Answer Answer = NameInputView::Answer::No)
    {
        m_Sequence.Type(Letters);
        Press(&MenuInput::m_KeyDecide);
        m_View.m_Answer = Answer;
        m_Sequence.Update({}, kFrame);
    }

    FakeNameView m_View;
    NameInputRootSequence m_Sequence;
};

static void TestNameInput(void)
{
    using Answer = NameInputView::Answer;

    NameBench English(TextLanguage::English, "Kaine");
    CHECK(English.m_View.m_Name.empty() && English.m_View.m_Letters == 0 && English.m_View.m_MostLetters == 10);

    // The button that has brought the question here does not decide at once.
    MenuInput Decide;
    Decide.m_bIsActive = true;
    Decide.m_KeyDecide = BUTTON_PRESSED;
    English.m_Sequence.Update(Decide, NameBench::kFrame);
    CHECK(English.m_View.m_Window.empty());

    English.Try(u"");
    CHECK(English.m_View.HasShown(NameText::Empty, NameInputRootSequence::kNameTag, false));

    English.Try(u"Kaine");
    CHECK(English.m_View.HasShown(NameText::CannotBeUsed, NameInputRootSequence::kNameTag, false));

    English.Try(u"\b\b\b\b\b\b\bAbcdefghij");
    CHECK(English.m_View.HasShown(NameText::IsRight, "Abcdefghij", true) && English.m_View.m_Letters == 10);

    // "No" leaves what was written; one letter more is too many, and the field takes twenty.
    English.Try(u"k");
    CHECK(English.m_View.HasShown(NameText::TooLong, NameInputRootSequence::kNameTag, false) && English.m_View.m_Name == "Abcdefghijk");
    English.m_Sequence.Type(u"0123456789\r\n\x1B");
    CHECK(English.m_View.m_Name == "Abcdefghijk012345678" && English.m_View.m_Letters == 20);

    // A letter that UTF-16 writes as two is one, and goes at once.
    NameBench Japanese(TextLanguage::Japanese);
    CHECK(Japanese.m_View.m_MostLetters == 6);
    Japanese.m_Sequence.Type(u"\U00020BB7\u91CE");
    CHECK(Japanese.m_View.m_Letters == 2 && Japanese.m_View.m_Name == "\xF0\xA0\xAE\xB7\xE9\x87\x8E");
    Japanese.m_Sequence.Type(u"\b\b");
    CHECK(Japanese.m_View.m_Letters == 0 && Japanese.m_View.m_Name.empty());
    Japanese.Try(u"1234567");
    CHECK(Japanese.m_View.HasShown(NameText::TooLong, NameInputRootSequence::kNameTag, false));

    // A letter that the font lacks only changes the question. While it is open nothing is written.
    NameBench Other(TextLanguage::French);
    Other.m_Sequence.Type(u"A#");
    Other.Press(&MenuInput::m_KeyDecide);
    CHECK(Other.m_View.HasShown(NameText::IsRightButLacksLetters, "A#", true));
    Other.m_Sequence.Type(u"B");
    CHECK(Other.m_View.m_Name == "A#" && !Other.m_Sequence.IsDone());
    Other.m_View.m_Answer = Answer::Yes;
    Other.m_Sequence.Update({}, NameBench::kFrame);
    CHECK(Other.m_Sequence.IsDone() && !Other.m_Sequence.IsCancelled() && Other.m_Sequence.GetName() == "A#");

    // Back to the title only after a question.
    NameBench Leaving(TextLanguage::German);
    Leaving.Press(&MenuInput::m_KeyCancel);
    CHECK(Leaving.m_View.HasShown(NameText::Leave, NameInputRootSequence::kNameTag, true) && !Leaving.m_View.m_bHasField);
    Leaving.m_View.m_Answer = Answer::No;
    Leaving.m_Sequence.Update({}, NameBench::kFrame);
    CHECK(!Leaving.m_Sequence.IsDone() && Leaving.m_View.m_bHasField);
    Leaving.Press(&MenuInput::m_KeyCancel);
    Leaving.m_View.m_Answer = Answer::Yes;
    Leaving.m_Sequence.Update({}, NameBench::kFrame);
    CHECK(Leaving.m_Sequence.IsDone() && Leaving.m_Sequence.IsCancelled());

    // Where a script judges it, whatever is there counts at once: nothing is asked, and no name is forbidden.
    NameBench Judged(TextLanguage::English, "Somebody");
    Judged.m_Sequence.SetAnswerJudged(true);
    Judged.m_Sequence.Type(u"Somebody");
    Judged.Press(&MenuInput::m_KeyDecide);
    CHECK(Judged.m_Sequence.IsDone() && !Judged.m_Sequence.IsCancelled() && Judged.m_Sequence.GetName() == "Somebody");

    NameBench Forgotten(TextLanguage::English);
    Forgotten.m_Sequence.SetAnswerJudged(true);
    Forgotten.Press(&MenuInput::m_KeyCancel);
    CHECK(Forgotten.m_Sequence.IsDone() && Forgotten.m_Sequence.IsCancelled() && Forgotten.m_View.m_Window.empty());
}

static void TestTitleLogos(void)
{
    using Title = TitleMenuRootSequence;

    TitleBench English(TextLanguage::English);
    English.m_Title.Start(Title::StartMode::Logos);
    const float Seconds = English.RunUntil(Title::State::PressAnyButton);

    // Two logos of 0.634 + 5 + 0.367 seconds, 1 second, and the title's 2 seconds of opening.
    CHECK(English.m_View.m_Order == "sbt");
    CHECK(Seconds > 15.0f && Seconds < 15.3f);

    TitleBench Japanese(TextLanguage::Japanese);
    Japanese.m_Title.Start(Title::StartMode::Logos);
    Japanese.RunUntil(Title::State::PressAnyButton);
    CHECK(Japanese.m_View.m_Order == "wbst");
    CHECK(Japanese.m_View.m_Visible.count("0:rubi_01jp") == 1 && Japanese.m_View.m_Visible.count("0:mark_r") == 1);
    CHECK(Japanese.m_View.m_Visible.count("0:mark_tm") == 0);

    // A button during each logo leaves only the transitions and the last second.
    TitleBench Skipped(TextLanguage::English);
    Skipped.m_Title.Start(Title::StartMode::Logos);
    float SkippedSeconds = 0.0f;

    while (Skipped.m_Title.GetState() == Title::State::Logos && SkippedSeconds < 60.0f)
    {
        Skipped.PressAny();
        Skipped.Step();
        SkippedSeconds += 2 * TitleBench::kFrame;
    }

    CHECK(SkippedSeconds > 3.0f && SkippedSeconds < 3.3f);
}

static void TestTitleFlow(void)
{
    using Title = TitleMenuRootSequence;

    TitleBench Bench(TextLanguage::English);
    const Title& Menu = Bench.m_Title;
    Bench.GoToMainMenu();
    CHECK(Menu.GetState() == Title::State::MainMenu && Menu.GetSelection() == 0);
    CHECK(Menu.GetButtonText(0) == TitleText::NewGame && Menu.GetButtonText(4) == TitleText::Quit);
    CHECK(Menu.IsButtonEnabled(1)); // Load Game without a save

    // One picture in each of the three layers of each button, and nothing for the other texts and languages.
    CHECK(Bench.m_View.m_Visible.count("2:off_txtimg/off_newgame_02en") == 1);
    CHECK(Bench.m_View.m_Visible.count("12:enter_txtimg/on_quit_02en") == 1);
    CHECK(Bench.m_View.m_Visible.count("5:enter_txtimg/on_setting_02en") == 1);
    CHECK(Bench.m_View.m_Visible.size() == 3 * 4 + 1); // and mark_tm; the chapters have no picture

    Bench.Press(&MenuInput::m_PadUp);
    CHECK(Menu.GetSelection() == 4 && Bench.m_View.IsAtMarker(TitleNode::Button5, TitleMarker::Select));
    CHECK(Bench.m_View.IsAtMarker(TitleNode::Button1, TitleMarker::Normal));
    Bench.Press(&MenuInput::m_KeyDown);
    CHECK(Menu.GetSelection() == 0);
    CHECK((Bench.m_View.m_Sounds == std::vector<TitleSound>{ TitleSound::Cursor, TitleSound::Cursor }));

    Bench.Press(&MenuInput::m_KeyDecide);
    CHECK(Menu.GetState() == Title::State::Difficulty && Menu.GetSelection() == 1);
    CHECK(Menu.GetButtonText(1) == TitleText::Normal && !Menu.IsButtonEnabled(3) && !Menu.IsButtonEnabled(4));

    Bench.Press(&MenuInput::m_PadUp);
    Bench.Press(&MenuInput::m_PadUp);
    CHECK(Menu.GetSelection() == 2); // over the empty button

    Bench.Press(&MenuInput::m_PadCancel);
    CHECK(Menu.GetState() == Title::State::MainMenu && Menu.GetSelection() == 0);
    Bench.Press(&MenuInput::m_KeyDecide);
    Bench.Press(&MenuInput::m_StickDown);
    Bench.Press(&MenuInput::m_PadDecide);
    CHECK(Menu.IsDone() && Menu.GetResult() == Title::Result::NewGame && Menu.GetDifficulty() == Title::Difficulty::Hard);
    CHECK(Bench.m_View.IsAtMarker(TitleNode::Title, TitleMarker::Hide));
}

static void TestTitleWindows(void)
{
    using Title = TitleMenuRootSequence;

    TitleSaveInfo Saves;
    Saves.m_bHasSave = true;
    TitleBench Bench(TextLanguage::French, Saves);
    Bench.GoToMainMenu();
    CHECK(Bench.m_Title.GetSelection() == 1); // Load Game

    // The window of "quit": nothing else counts while it is open.
    Bench.Press(&MenuInput::m_PadDown);
    Bench.Press(&MenuInput::m_PadDown);
    Bench.Press(&MenuInput::m_PadDown);
    Bench.Press(&MenuInput::m_PadDecide);
    CHECK((Bench.m_View.m_Dialogs == std::vector<TitleDialog>{ TitleDialog::Quit }));
    Bench.Press(&MenuInput::m_PadDown);
    CHECK(Bench.m_Title.GetSelection() == 4);

    Bench.m_View.m_Answer = DialogAnswer::No;
    Bench.Settle();
    CHECK(!Bench.m_Title.IsQuitRequested() && Bench.m_Title.GetState() == Title::State::MainMenu);
    Bench.m_View.m_Answer = DialogAnswer::Yes;
    Bench.Press(&MenuInput::m_PadDecide);
    CHECK(Bench.m_Title.IsQuitRequested());

    // Cancel, then nothing for 30 seconds: a movie, and the title comes back.
    Bench.Press(&MenuInput::m_KeyCancel);
    CHECK(Bench.m_Title.GetState() == Title::State::PressAnyButton && !Bench.m_Title.IsButtonEnabled(0));
    const float Seconds = Bench.RunUntil(Title::State::Movie);
    CHECK(Seconds > 29.0f && Seconds < 31.1f);
    Bench.RunUntil(Title::State::PressAnyButton);
    CHECK((Bench.m_View.m_Movies == std::vector<std::string>{ "MOVIE_ATRACT_REPLICANT" }));
    CHECK(Bench.m_View.IsAtMarker(TitleNode::Title, TitleMarker::Show));
}

/** @brief A film that is not there, and a file with something else in it: nobody waits for ever. */
static void TestMovieReader(void)
{
    const std::filesystem::path Wrong = std::filesystem::temp_directory_path() / "capgras_no_movie.arc";
    std::ofstream(Wrong, std::ios::binary) << "MARC and no more";

    for (const std::filesystem::path& Path : { std::filesystem::path("no_such_folder/no_movie.arc"), Wrong })
    {
        tp::movie::MovieReaderWin Reader;
        CHECK(!Reader.IsOpen() && !Reader.IsReady());
        Reader.Open(Path);

        while (!Reader.IsReady())
        {
            Sleep(1);
        }

        CHECK(Reader.HasFailed() && Reader.IsAtEnd() && Reader.Take(1.0) == nullptr);
        Reader.Close();
        CHECK(!Reader.IsOpen() && !Reader.HasFailed());
    }

    std::filesystem::remove(Wrong);
}

static void TestTitleChapters(void)
{
    using Title = TitleMenuRootSequence;
    using Page = ChapterMenu::Page;

    TitleBench Bench(TextLanguage::English);
    const ChapterMenu& Chosen = Bench.m_Title.GetChapters();
    const std::span<const Chapter> All = Chapters::GetAll();
    const auto FirstTask = std::ranges::find(All, StoryTask_Mountain, &Chapter::m_Task) - All.begin();
    const auto FirstOfSecond = std::ranges::find(All, true, &Chapter::m_bIsSecondHalf) - All.begin();

    // In and out again.
    Bench.GoToMainMenu();
    Bench.Press(&MenuInput::m_PadDown);
    Bench.Press(&MenuInput::m_PadDown);
    CHECK(Bench.m_Title.GetButtonText(Bench.m_Title.GetSelection()) == TitleText::Chapters);
    Bench.Press(&MenuInput::m_PadDecide);
    CHECK(Bench.m_Title.GetState() == Title::State::Chapters && Chosen.GetPage() == Page::Chapters && Chosen.GetSelection() == 0);
    Bench.Press(&MenuInput::m_PadCancel);
    CHECK(Bench.m_Title.GetState() == Title::State::MainMenu && Bench.m_Title.GetSelection() == 2);
    Bench.Press(&MenuInput::m_PadDecide);

    // The two columns: each goes round in itself.
    Bench.Press(&MenuInput::m_KeyUp);
    CHECK(Chosen.GetSelection() == FirstOfSecond - 1);
    Bench.Press(&MenuInput::m_KeyRight);
    CHECK(Chosen.GetSelection() == 2 * FirstOfSecond - 1);
    Bench.Press(&MenuInput::m_KeyLeft);
    Bench.Press(&MenuInput::m_KeyDown);
    CHECK(Chosen.GetSelection() == 0);
    Bench.Press(&MenuInput::m_KeyRight);
    CHECK(Chosen.GetSelection() == FirstOfSecond && Chosen.GetChapter().m_bIsSecondHalf);
    Bench.Press(&MenuInput::m_KeyUp);
    CHECK(Chosen.GetSelection() == static_cast<int32_t>(All.size()) - 1);
    Bench.Press(&MenuInput::m_KeyDown);

    while (Chosen.GetSelection() < FirstTask)
    {
        Bench.Press(&MenuInput::m_KeyDown);
    }

    // The tasks before it: the forest is there or not, and the cliff brings the forest with it.
    Bench.Press(&MenuInput::m_KeyDecide);
    CHECK(Chosen.GetPage() == Page::Tasks && Chosen.GetDone() == StoryTask_None && !Bench.m_Title.IsDone());
    CHECK(Chosen.GetTaskRow(Chosen.GetSelection()).m_Task == StoryTask_None); // the row to begin

    const auto GoTo = [&Bench, &Chosen](StoryTask Task)
    {
        for (int32_t Row = 0; Row < ChapterMenu::kTaskRowCount && Chosen.GetTaskRow(Chosen.GetSelection()).m_Task != Task; ++Row)
        {
            Bench.Press(&MenuInput::m_PadDown);
        }

        return Chosen.GetTaskRow(Chosen.GetSelection());
    };

    CHECK(GoTo(StoryTask_Cliff).m_bCanChange);
    Bench.Press(&MenuInput::m_PadDecide);
    CHECK(Chosen.GetDone() == (StoryTask_Forest | StoryTask_Cliff) && GoTo(StoryTask_Forest).m_bIsDone);
    Bench.Press(&MenuInput::m_PadDecide);
    CHECK(Chosen.GetDone() == StoryTask_None);
    CHECK(!GoTo(StoryTask_Desert).m_bCanChange); // it needs the chapter itself
    Bench.Press(&MenuInput::m_PadDecide);
    CHECK(Chosen.GetDone() == StoryTask_None);

    // One page back, and in again to begin.
    Bench.Press(&MenuInput::m_PadCancel);
    CHECK(Chosen.GetPage() == Page::Chapters && Chosen.GetSelection() == FirstTask);
    Bench.Press(&MenuInput::m_PadDecide);
    Bench.Press(&MenuInput::m_PadDecide);
    CHECK(Bench.m_Title.IsDone() && Bench.m_Title.GetResult() == Title::Result::Chapter && Chosen.GetChapter().m_Task == StoryTask_Mountain);
    CHECK(Bench.m_View.IsAtMarker(TitleNode::Title, TitleMarker::Hide));

    // The mouse: a row under it is chosen, and a click there decides.
    TitleBench Mouse(TextLanguage::English);
    Mouse.GoToMainMenu();
    Mouse.Press(&MenuInput::m_PadDown);
    Mouse.Press(&MenuInput::m_PadDown);
    Mouse.Press(&MenuInput::m_PadDecide);

    static constexpr int32_t kUnderMouse = 3;
    const ChapterMenu::Box Place = ChapterMenu::GetChapterBox(kUnderMouse);
    MenuInput Click;
    Click.m_bIsActive = true;
    Click.m_bHasMouseMoved = true;
    Click.m_MouseX = (Place.m_Left + Place.m_Right) / 2.0f / 1920.0f;
    Click.m_MouseY = (Place.m_Top + Place.m_Bottom) / 2.0f / 1080.0f;
    Mouse.Step(Click);
    CHECK(Mouse.m_Title.GetChapters().GetSelection() == kUnderMouse && !Mouse.m_Title.IsInTransition());
    Click.m_MouseLeft = BUTTON_PRESSED;
    Mouse.Step(Click);
    Mouse.Settle();
    CHECK(Mouse.m_Title.IsDone() && Mouse.m_Title.GetResult() == Title::Result::Chapter);
}

/** @brief Which tasks can be done before which, found once more in another way: by playing all orders. */
static void PlayTasks(StoryTasks Done, std::set<StoryTasks>& Seen)
{
    if (!Seen.insert(Done).second)
    {
        return;
    }

    for (int32_t Bit = 0; Bit < kStoryTaskCount; ++Bit)
    {
        const auto Next = static_cast<StoryTask>(1u << Bit);

        if (Chapters::CanBegin(Done, Next))
        {
            PlayTasks(Done | Next, Seen);
        }
    }
}

static void TestChapterTasks(void)
{
    CHECK(Chapters::CanBegin(StoryTask_None, StoryTask_Mountain) && Chapters::CanBegin(StoryTask_None, StoryTask_Forest));
    CHECK(!Chapters::CanBegin(StoryTask_None, StoryTask_Cliff) && !Chapters::CanBegin(StoryTask_None, StoryTask_Harbour));

    // The list has one line for the cliff and the harbour: after the forest it is the cliff.
    CHECK(Chapters::CanBegin(StoryTask_Mountain, StoryTask_Harbour));
    CHECK(!Chapters::CanBegin(StoryTask_Mountain | StoryTask_Forest, StoryTask_Harbour));
    CHECK(Chapters::CanBegin(StoryTask_Mountain | StoryTask_Forest | StoryTask_Cliff, StoryTask_Harbour));

    // The mountain is there again after another task; the desert comes at once after the harbour.
    CHECK(!Chapters::CanBegin(StoryTask_Mountain, StoryTask_MountainAgain));
    CHECK(Chapters::CanBegin(StoryTask_Mountain | StoryTask_Forest, StoryTask_MountainAgain));
    CHECK(!Chapters::CanBegin(StoryTask_Mountain | StoryTask_Harbour, StoryTask_Forest));
    CHECK(Chapters::CanBegin(StoryTask_Mountain | StoryTask_Harbour, StoryTask_Desert));

    std::set<StoryTasks> Seen;
    PlayTasks(StoryTask_None, Seen);
    CHECK(Seen.contains(StoryTask_All) && Seen.size() < StoryTask_All / 2);

    for (StoryTasks Done = 0; Done <= StoryTask_All; ++Done)
    {
        CHECK(Chapters::IsPossible(Done) == Seen.contains(Done));
    }

    CHECK(!Chapters::IsPossible(StoryTask_All + 1));

    // Whatever is changed on the page, the chapter can still begin, and only the one answer asked for leads the others.
    for (const Chapter& Next : Chapters::GetAll())
    {
        const StoryTasks Fewest = Chapters::GetFewest(Next);
        CHECK(Chapters::Fits(Next, Fewest));

        for (const StoryTasks Done : Seen)
        {
            if (!Chapters::Fits(Next, Done))
            {
                continue;
            }

            for (int32_t Bit = 0; Bit < kStoryTaskCount; ++Bit)
            {
                const auto Task = static_cast<StoryTask>(1u << Bit);
                const std::optional<StoryTasks> Changed = Chapters::Change(Next, Done, Task);
                CHECK(!Changed || (Chapters::Fits(Next, *Changed) && (*Changed & Task) != (Done & Task)));
                CHECK(!Changed || (*Changed & Done) == ((Done & Task) != 0 ? *Changed : Done));
            }
        }
    }
}

static void TestChapterBegins(void)
{
    using Set = GameProgress::Set;

    static constexpr int32_t kHelpFlagCount = 153; // those before the story's own

    GameProgress& Progress = GameProgress::GetInstance();
    const GameSaveData& Data = Progress.GetData();
    Progress.StartNewGame();
    strcpy_s(Progress.GetData().m_PlayerName, "Anna");
    int32_t Experience = -1;

    for (const Chapter& Next : Chapters::GetAll())
    {
        const StoryTasks Fewest = Chapters::GetFewest(Next);
        Chapters::Begin(Next, Fewest, Progress);
        CHECK(std::string(Data.m_Phase) == Next.m_pMap && Data.m_Entrance == Next.m_Entrance && std::string(Data.m_PlayerName) == "Anna");
        CHECK(Progress.IsFlagOn(Set::Game, kHelpFlagCount));
        CHECK(Progress.IsFlagOn(Set::Game, Next.m_LastFlag) && !Progress.IsFlagOn(Set::Game, Next.m_LastFlag + 1));
        CHECK(Data.m_WeaponLevels[0] == 0 && Data.m_WeaponLevels[13] == -1);

        // Nobody is weaker later on, as long as the tasks do not begin.
        if (Next.m_Task == StoryTask_None)
        {
            CHECK(Data.m_Experience[0] >= Experience);
            Experience = Data.m_Experience[0];
        }
    }

    // At the end all is done, and there are five keys, no two of them the same.
    CHECK(Progress.IsFlagOn(Set::Game, 745) && Progress.IsFlagOn(Set::Game, 782) && Progress.IsFlagOn(Set::Game, 807));
    CHECK(Progress.IsFlagOn(Set::Game, 828) && !Progress.IsFlagOn(Set::Game, 1286));
    CHECK((std::set<int8_t>(std::begin(Data.m_Fragments), std::end(Data.m_Fragments)) == std::set<int8_t>{ 0, 1, 2, 3, 4 }));

    // A task that begins: chosen, and not over; what is done before it is.
    const auto Cliff = std::ranges::find(Chapters::GetAll(), StoryTask_Cliff, &Chapter::m_Task);
    Chapters::Begin(*Cliff, StoryTask_Forest, Progress);
    CHECK(Progress.IsFlagOn(Set::Game, 1290) && Progress.IsFlagOn(Set::Game, 797) && !Progress.IsFlagOn(Set::Game, 798));
    CHECK(Progress.IsFlagOn(Set::Game, 828) && !Progress.IsFlagOn(Set::Game, 1291) && !Progress.IsFlagOn(Set::Game, 738));
    CHECK(Data.m_Fragments[0] == 0 && Data.m_Fragments[1] == 1 && Data.m_Fragments[3] == -1 && Data.m_bHasWhiteBook == 1);
    CHECK(Progress.HasMagic(10) && Progress.HasMagic(3) && Data.m_MagicSlots[0] == 6 && Data.m_MagicSlots[1] == 3);

    Progress.StartNewGame();
}

/** @brief Notes what an information window asks for, one letter each. */
class FakeInfoWindowView final : public InfoWindowView
{
public:
    void OpenWindow(const InfoWindowText&) override { m_Order += 'O'; }
    void ShowText(const InfoWindowText&) override { m_Order += 'T'; }
    void SetMarked(int32_t Choice, bool IsMarked) override { m_Order += static_cast<char>((IsMarked ? '0' : 'a') + Choice); }
    void HideChoices(void) override { m_Order += 'H'; }
    void ShowWaitIcon(void) override { m_Order += 'W'; }
    void CloseWindow(void) override { m_Order += 'C'; }
    void HideWindow(void) override { m_Order += 'X'; }
    int32_t FindChoiceAt(float X, float) const override { return static_cast<int32_t>(X); }
    void PlaySe(InfoWindowSound Sound) override { m_Sounds.push_back(Sound); }

    std::string m_Order;
    std::vector<InfoWindowSound> m_Sounds;
};

/** @brief A window and its view, stepped together. */
struct InfoWindowBench
{
    static constexpr float kFrame = 0.016f;

    /** @brief Opens a window, of itself with two choices, and waits for them. */
    explicit InfoWindowBench(const char* Text = "Sure?\n\n<ALT=-1>Aye</ALT>\n<@ALT=-1>Nay</ALT>\n<CANCEL=1>")
    {
        static constexpr int32_t kFramesToChoices = 19; // one to open, one for the text, 16 of 16 ms for 0.25 seconds, one for the mark

        m_Window.Open(ParseInfoWindowText("", Text));

        for (int32_t Frame = 0; Frame < kFramesToChoices; ++Frame)
        {
            m_Window.Update({}, kFrame);
        }
    }

    void Press(uint8_t MenuInput::*Button)
    {
        MenuInput Input;
        Input.m_bIsActive = true;
        Input.*Button = BUTTON_PRESSED | BUTTON_HELD;
        m_Window.Update(Input, kFrame);
    }

    FakeInfoWindowView m_View;
    InfoWindow m_Window{ m_View };
};

static void TestInfoWindowText(void)
{
    const InfoWindowText Text = ParseInfoWindowText("Head", "One <or> two?\nSure?\n\n<ALT=-1>Aye</ALT>\n<@ALT=-1>Nay</ALT>\n<CANCEL=1>");
    CHECK(Text.m_Title == "Head");
    CHECK(Text.m_Text == "One <or> two?\nSure?\n\n");
    CHECK((Text.m_Choices == std::vector<std::string>{ "Aye", "Nay" }));
    CHECK(Text.m_LineCount == 4); // the choices count as one line

    const InfoWindowText Plain = ParseInfoWindowText("", "One\nTwo\n");
    CHECK(Plain.m_Choices.empty() && Plain.m_LineCount == 2);
    CHECK(ParseInfoWindowText("", "").m_LineCount == 0);
    CHECK((ParseInfoWindowText("", "<ALT=-1>Aye").m_Choices == std::vector<std::string>{ "Aye" })); // cut off

    // The files: rows that end in both characters, tabs between the columns, and some rows without a number.
    std::string_view Table = "head\tx\r\n12\ta\tb\r\n\r\n7\t\tc\nd";
    TextRow Row;
    CHECK(TakeTextRow(Table, Row) && Row.m_Number == 12 && TakeTextColumn(Row.m_Columns) == "a" && TakeTextColumn(Row.m_Columns) == "b");
    CHECK(TakeTextRow(Table, Row) && Row.m_Number == 7 && TakeTextColumn(Row.m_Columns).empty());
    CHECK(TakeTextColumn(Row.m_Columns) == "c\nd" && !TakeTextRow(Table, Row));
}

/** @brief A window without choices can name the one behind it, and the script goes on only at the end of the last one. */
static void TestInfoWindowRows(void)
{
    InfoWindowTexts Texts;
    CHECK(Texts.Read("100\t101\t1\t0\tA\t\t\t\t\t\t\t0\tHead\tFirst\r\n101\t\t1\t0\tB\t\t<CB=Begin>\t<CB=End>\t\t\t\t0\t\tSecond\r\n"));

    const std::optional<InfoWindowText> First = Texts.Find(100);
    const std::optional<InfoWindowText> Second = Texts.Find(101);
    CHECK(First && First->m_Next == 101 && First->m_Title == "Head" && First->m_Text == "First" && First->m_StartCalls.empty());
    CHECK(Second && Second->m_Next == InfoWindowChoice::kEnds && Second->m_StartCalls == "<CB=Begin>" && Second->m_EndCalls == "<CB=End>");
    CHECK(!Texts.Find(102));
}

static void TestInfoWindow(void)
{
    using Sound = InfoWindowSound;

    // The first choice is marked, whatever the text asks for. Down and up do nothing, left goes round the end.
    InfoWindowBench Bench;
    CHECK(Bench.m_View.m_Order == "OT0");
    CHECK((Bench.m_View.m_Sounds == std::vector<Sound>{ Sound::Open, Sound::Cursor }));
    Bench.Press(&MenuInput::m_PadDown);
    CHECK(Bench.m_View.m_Order == "OT0");
    Bench.Press(&MenuInput::m_KeyLeft);
    Bench.Press(&MenuInput::m_PadLeft);
    CHECK(Bench.m_View.m_Order == "OT01a0b");
    CHECK(Bench.m_Window.GetChoice() == InfoWindow::kNoChoice);

    // Cancel only goes to the second choice; the window stays.
    Bench.Press(&MenuInput::m_KeyCancel);
    CHECK(Bench.m_View.m_Order == "OT01a0b1a" && Bench.m_Window.GetChoice() == InfoWindow::kNoChoice);
    Bench.Press(&MenuInput::m_KeyCancel);
    CHECK(Bench.m_View.m_Order == "OT01a0b1a");
    Bench.m_View.m_Sounds.clear();
    Bench.Press(&MenuInput::m_KeyDecide);
    CHECK(Bench.m_Window.GetChoice() == 1 && Bench.m_Window.IsOpen());
    CHECK((Bench.m_View.m_Sounds == std::vector<Sound>{ Sound::Decide, Sound::Close }));
    Bench.m_Window.Update({}, InfoWindowBench::kFrame);
    CHECK(Bench.m_View.m_Order == "OT01a0b1aHCX" && !Bench.m_Window.IsOpen() && Bench.m_Window.GetChoice() == 1);

    // The mouse chooses what it is over when it moves; a click decides only there. Start decides too.
    InfoWindowBench Second;
    MenuInput Mouse;
    Mouse.m_bIsActive = true;
    Mouse.m_bHasMouseMoved = true;
    Mouse.m_MouseLeft = BUTTON_PRESSED;
    Mouse.m_MouseX = -1.0f;
    Second.m_Window.Update(Mouse, InfoWindowBench::kFrame);
    CHECK(Second.m_Window.GetChoice() == InfoWindow::kNoChoice);
    Mouse.m_MouseX = 1.0f;
    Second.m_Window.Update(Mouse, InfoWindowBench::kFrame);
    CHECK(Second.m_Window.GetChoice() == 1);

    InfoWindowBench Third;
    Third.Press(&MenuInput::m_PadStart);
    CHECK(Third.m_Window.GetChoice() == 0);

    // A direction that is kept stops at the end.
    InfoWindowBench Fourth;
    Fourth.Press(&MenuInput::m_StickRight);
    MenuInput Held;
    Held.m_bIsActive = true;
    Held.m_StickRight = BUTTON_HELD;
    static constexpr int32_t kLongFrames = 60;

    for (int32_t Frame = 0; Frame < kLongFrames; ++Frame)
    {
        Fourth.m_Window.Update(Held, InfoWindowBench::kFrame);
    }

    CHECK(Fourth.m_View.m_Order == "OT01a");

    // Without choices any of the menu's buttons closes it, and there is no answer.
    InfoWindowBench Message("Told.");
    CHECK(Message.m_View.m_Order == "OTW");
    Message.Press(&MenuInput::m_PadDown);
    CHECK(Message.m_View.m_Order == "OTW");
    Message.Press(&MenuInput::m_PadCancel);
    Message.m_Window.Update({}, InfoWindowBench::kFrame);
    CHECK(Message.m_View.m_Order == "OTWCX" && Message.m_Window.GetChoice() == InfoWindow::kNoChoice);
}

/**
 * @brief One thread reads, three unpack: every file comes out whole and in its order, although all of them together are many times what may
 * wait in between, and whoever stops waits for nobody.
 */
static void TestPieceStreams(void)
{
    using tp::res::PieceBudget;
    using tp::res::PieceStream;

    static constexpr size_t kFiles = 60;
    static constexpr size_t kPieces = 5; // of the largest size: 150 MB in all
    static constexpr size_t kThreads = 3;

    PieceBudget Budget;
    std::array<std::vector<uint8_t>, kFiles> Orders;
    std::array<size_t, kFiles> Sizes = {};

    {
        tp::res::JobThreads Unpackers;
        CHECK(Unpackers.Start("Test", kThreads));

        for (size_t File = 0; File < kFiles; ++File)
        {
            const auto Stream = std::make_shared<PieceStream>(Budget);

            Unpackers.Push(
                [Stream, &Order = Orders[File], &Size = Sizes[File]](void)
                {
                    for (PieceStream::Piece Next = Stream->Take(); !Next.empty(); Next = Stream->Take())
                    {
                        Order.push_back(Next.front());
                        Size += Next.size();
                    }
                });

            // Each file has another number of pieces, some have none; the last piece is a small one.
            const size_t Count = File % (kPieces + 1);

            for (size_t Piece = 0; Piece < Count; ++Piece)
            {
                const size_t Size = Piece + 1 < Count ? PieceBudget::kLargestPiece : File + 1;
                Stream->Put(PieceStream::Piece(Size, static_cast<uint8_t>(Piece)));
            }

            Stream->End();
        }
    } // finishes the jobs

    bool AreWhole = true;

    for (size_t File = 0; File < kFiles; ++File)
    {
        const size_t Count = File % (kPieces + 1);
        const size_t Wanted = Count > 0 ? (Count - 1) * PieceBudget::kLargestPiece + File + 1 : 0;
        AreWhole &= Orders[File].size() == Count && std::is_sorted(Orders[File].begin(), Orders[File].end()) && Sizes[File] == Wanted;
    }

    CHECK(AreWhole);
    Budget.Take(PieceBudget::kBytes); // all of it is free again, or this would wait for ever
    Budget.GiveBack(PieceBudget::kBytes);
}

/** @brief The page camera against the matrices as the game makes them: 0x140473A30 with 0x140471C70 (read). */
static void TestPageCamera(void)
{
    using tp::K_MATH::CVector;
    using PageCamera = tp::fwk::tanda::RenderProcessDefault::PageCamera;

    static constexpr float kPitch = -0.17453292f;
    static constexpr float kTargetX = 1200.0f;
    static constexpr float kTargetY = 536.0f;
    static constexpr float kPoints[][2] = { { 0.0f, 0.0f }, { 1200.0f, 536.0f }, { 1920.0f, 1080.0f }, { 700.0f, 900.0f } };

    const PageCamera Camera = { { kTargetX, kTargetY }, kPitch };
    const auto Dot = [](const CVector& A, const CVector& B) { return A.m_X * B.m_X + A.m_Y * B.m_Y + A.m_Z * B.m_Z; };

    // From the eye: its own axes, of which the last looks away from the target; what is above has a smaller y.
    const CVector Target = { kTargetX, kTargetY, 0.0f };
    const CVector Eye = { Target.m_X, Target.m_Y + sinf(kPitch) * -1000.0f, cosf(kPitch) * -1000.0f };
    const CVector Back = (Eye - Target) * (1.0f / sqrtf(Dot(Eye - Target, Eye - Target)));
    const CVector Right = CVector{ -Back.m_Z, 0.0f, 0.0f } * (1.0f / fabsf(Back.m_Z)); // (0, -1, 0) x Back
    const CVector Up = { 0.0f, -Right.m_X * Back.m_Z * -1.0f, -Right.m_X * Back.m_Y };  // Back x Right
    const float View = 1.0f / tanf(0.5f);

    for (const float(&Point)[2] : kPoints)
    {
        const CVector Way = CVector{ Point[0], Point[1], 0.0f } - Eye;
        const float Depth = -Dot(Back, Way);
        const float X = Dot(Right, Way) * View * 0.5625f / Depth;
        const float Y = Dot(Up, Way) * View / Depth;
        const tp::tanda::Vector2 Seen = Camera.Project({ Point[0], Point[1] });

        CHECK(fabsf(Seen.m_X - (960.0f + 960.0f * X)) < 0.01f && fabsf(Seen.m_Y - (540.0f - 540.0f * Y)) < 0.01f);
    }

    // The target is in the middle, and what is lower is nearer, so it is wider.
    const tp::tanda::Vector2 Middle = Camera.Project({ kTargetX, kTargetY });
    CHECK(fabsf(Middle.m_X - 960.0f) < 0.01f && fabsf(Middle.m_Y - 540.0f) < 0.01f);
    CHECK(Camera.Project({ 1300.0f, 900.0f }).m_X > Camera.Project({ 1300.0f, 200.0f }).m_X);
}

/** @brief A save file made here: the fields the title reads, save files in the places of SlotBits, and the checksums. */
static std::vector<uint8_t> MakeSaveFile(uint32_t Endings, uint8_t SlotBits)
{
    static constexpr size_t kFileSize = 295424;
    static constexpr size_t kSlotsStart = 33120;
    static constexpr size_t kSlotSize = 37472;
    static constexpr size_t kSlotSummedSize = 3104;
    static constexpr size_t kSlotChecksumStart = 37456;
    static constexpr uint32_t kSlotVersion = 200;

    std::vector<uint8_t> File(kFileSize);
    auto& System = *reinterpret_cast<SystemSaveData*>(File.data());
    System.m_Version = SystemSaveData::kVersion;
    System.m_Endings = Endings;
    System.m_SlotBits = SlotBits;
    System.m_LastSaveLanguage = 3;
    System.m_TextLanguage = 4;
    System.m_DecidesWithA = 1;
    System.m_HasTitleMusic = 1;
    File[323] = 23; // the key for walking forward

    const auto Sum = [](const uint8_t* Data, size_t Size)
    {
        uint32_t Result = 0;

        for (size_t Index = 0; Index < Size; ++Index)
        {
            Result += Data[Index];
        }

        return Result;
    };

    System.m_Checksum = Sum(File.data(), offsetof(SystemSaveData, m_Checksum));

    for (int32_t Slot = 0; Slot < GameSaveDataManager::kSlotCount; ++Slot)
    {
        uint8_t* Data = File.data() + kSlotsStart + static_cast<size_t>(Slot) * kSlotSize;

        if (((SlotBits >> Slot) & 1) != 0)
        {
            memset(Data, Slot + 1, kSlotSize);
            memcpy(Data, &kSlotVersion, sizeof(kSlotVersion));
            const uint32_t Checksum = Sum(Data, kSlotSummedSize);
            memcpy(Data + kSlotChecksumStart, &Checksum, sizeof(Checksum));
        }
    }

    return File;
}

static void TestSaveData(void)
{
    using Result = GameSaveDataManager::LoadResult;

    const std::filesystem::path Path = std::filesystem::temp_directory_path() / "libtp_tests_save.bin";
    GameSaveDataManager Saves;

    const auto Load = [&Saves, &Path](const std::vector<uint8_t>& File)
    {
        std::ofstream(Path, std::ios::binary).write(reinterpret_cast<const char*>(File.data()), static_cast<std::streamsize>(File.size()));
        return Saves.Load(Path);
    };

    // The first and the third file, the third damaged.
    std::vector<uint8_t> File = MakeSaveFile(1, 0x05);
    File[33120 + 2 * 37472 + 100] ^= 1;
    CHECK(Load(File) == Result::Loaded);
    CHECK(Saves.HasSlot(0) && !Saves.HasSlot(1) && Saves.HasSlot(2) && !Saves.HasSlot(7) && !Saves.HasSlot(-1));
    CHECK(Saves.IsSlotValid(0) && !Saves.IsSlotValid(1) && !Saves.IsSlotValid(2));
    TitleSaveInfo Info = Saves.GetTitleInfo();
    CHECK(Info.m_bHasSave && !Info.m_bIsNewGameLocked && !Info.m_bShowsScene && Info.m_bHasMusic);
    CHECK(Info.m_Endings == 1 && Info.m_LastSaveLanguage == 3 && Saves.GetSystemData()->m_TextLanguage == 4);
    CHECK(Saves.GetSystemData()->m_WalkKeys[0] == static_cast<uint8_t>(tp::hid::KeyCode::W));

    // The way to ending E: a file of the second three, and the game's own seventh, which alone is no save for the menu.
    CHECK(Load(MakeSaveFile(8, 0x48)) == Result::Loaded);
    Info = Saves.GetTitleInfo();
    CHECK(Info.m_bHasSave && Info.m_bIsNewGameLocked && Info.m_bShowsScene);
    CHECK(Load(MakeSaveFile(0, 0x40)) == Result::Loaded && !Saves.GetTitleInfo().m_bHasSave);

    // One wrong byte, another version, another size, no file: nothing is loaded.
    File = MakeSaveFile(0x20, 1);
    File[200] ^= 1;
    CHECK(Load(File) == Result::Damaged && Saves.GetSystemData() == nullptr && !Saves.GetTitleInfo().m_bHasSave);
    File = MakeSaveFile(0x20, 1);
    File[0] -= 1;
    File[8] += 1;
    CHECK(Load(File) == Result::Damaged);
    File.pop_back();
    CHECK(Load(File) == Result::Damaged);
    std::filesystem::remove(Path);
    CHECK(Saves.Load(Path) == Result::NoFile && Saves.Load({}) == Result::NoFile && Saves.GetSystemData() == nullptr);
}

/** @brief Nobody loses a save file: not by changed options, not by a file that cannot be read, and not by one of another player. */
static void TestSavesAreKept(void)
{
    using Result = GameSaveDataManager::WriteResult;
    using Load = GameSaveDataManager::LoadResult;

    static constexpr uint32_t kLanguage = 3;
    static constexpr GameSaveDate kDate = { 2010, 4, 22, 13, 5, 9, 4 };
    static constexpr std::streamoff kFirstFile = 0x8160;
    static constexpr std::streamoff kSizeOfFile = 0x9260;

    const std::filesystem::path Folder = std::filesystem::temp_directory_path() / "libtp_tests_kept";
    const std::filesystem::path Path = Folder / "GAMEDATA";
    const std::filesystem::path Kept = Folder / GameSaveDataManager::kKeptFolder;
    std::filesystem::remove_all(Folder);

    const auto ReadAll = [](const std::filesystem::path& From)
    {
        std::ifstream Stream(From, std::ios::binary);

        return std::vector<char>{ std::istreambuf_iterator<char>(Stream), std::istreambuf_iterator<char>() };
    };

    const auto GetKept = [&Kept](void)
    {
        std::vector<std::filesystem::path> Found;

        for (std::error_code Error; const std::filesystem::directory_entry& Entry : std::filesystem::directory_iterator(Kept, Error))
        {
            Found.push_back(Entry.path());
        }

        return Found;
    };

    const auto Spoil = [&Path](std::streamoff Place)
    {
        std::fstream File(Path, std::ios::in | std::ios::out | std::ios::binary);
        File.seekg(Place);
        const char Byte = static_cast<char>(File.get());
        File.seekp(Place);
        File.put(static_cast<char>(Byte + 1));
    };

    const auto Block = std::make_unique<GameSaveData>();
    Block->Reset();
    strcpy_s(Block->m_PlayerName, "Somebody");

    // Two saves, and in the next session an option and nothing else. Each manager is the program started anew.
    {
        GameSaveDataManager Saves;
        Saves.SetFolder(Folder);
        Block->m_Money = 100;
        Saves.StoreSlot(0, *Block, 0, kLanguage, kDate);
        Block->m_Money = 200;
        Saves.StoreSlot(2, *Block, 0, kLanguage, kDate);
        CHECK(Saves.Write() == Result::Written);
    }

    for (const uint8_t Volume : { uint8_t{ 3 }, uint8_t{ 7 } })
    {
        GameSaveDataManager Options;
        Options.SetFolder(Folder);
        CHECK(Options.Load(Path) == Load::Loaded);
        Options.ChangeSettings(kLanguage).m_MusicVolume = Volume;
        CHECK(Options.Write() == Result::Written);

        GameSaveDataManager Next;
        CHECK(Next.Load(Path) == Load::Loaded && Next.IsSlotValid(0) && Next.IsSlotValid(2) && !Next.HasSlot(1));

        if (Next.GetSystemData() != nullptr && Next.HasSlot(0) && Next.HasSlot(2))
        {
            CHECK(Next.GetSystemData()->m_MusicVolume == Volume);
            CHECK(Next.GetSlot(0)->m_Money == 100 && Next.GetSlot(2)->m_Money == 200);
        }
    }

    CHECK(GetKept().empty()); // what this program has read or written itself needs no copy

    // An old sum of the settings, which this program has written once: the file is taken, for both saves are whole.
    Spoil(offsetof(SystemSaveData, m_MusicVolume));
    {
        GameSaveDataManager Old;
        CHECK(Old.Load(Path) == Load::Damaged); // from anywhere else it is refused, as in retail
        Old.SetFolder(Folder);
        CHECK(Old.Load(Path) == Load::Loaded && Old.IsSlotValid(0) && Old.IsSlotValid(2));
        CHECK(Old.GetSystemData() != nullptr && Old.GetSystemData()->m_MusicVolume == 8);
    }

    // The same with one of the two damaged: refused. It is copied as it is, and the next saves leave the copy alone.
    Spoil(kFirstFile + 2 * kSizeOfFile + static_cast<std::streamoff>(offsetof(GameSaveData, m_Money)));
    const std::vector<char> Broken = ReadAll(Path);
    {
        GameSaveDataManager After;
        After.SetFolder(Folder);
        CHECK(After.Load(Path) == Load::Damaged && After.GetSystemData() == nullptr);

        for (int32_t Times = 0; Times < 3; ++Times)
        {
            Block->m_Money = 300 + Times;
            After.StoreSlot(0, *Block, 0, kLanguage, kDate);
            CHECK(After.Write() == Result::Written);
            CHECK(GetKept().size() == 1 && ReadAll(GetKept().front()) == Broken);
        }
    }

    // A damaged save in a file whose settings are whole counts for itself alone, as in retail.
    Spoil(kFirstFile + static_cast<std::streamoff>(offsetof(GameSaveData, m_Money)));
    {
        GameSaveDataManager Partly;
        CHECK(Partly.Load(Path) == Load::Loaded && Partly.HasSlot(0) && !Partly.IsSlotValid(0));
    }

    // Nothing to vouch for it: an old sum and no save at all.
    std::filesystem::remove_all(Folder);
    {
        GameSaveDataManager Empty;
        Empty.SetFolder(Folder);
        Empty.ChangeSettings(kLanguage).m_MusicVolume = 5;
        CHECK(Empty.Write() == Result::Written && Empty.Load(Path) == Load::Loaded);
        Spoil(offsetof(SystemSaveData, m_MusicVolume));
        CHECK(Empty.Load(Path) == Load::Damaged);
    }

    // A session that has not looked at the file in the folder, two of them in the same second at worst: each leaves a copy of its own.
    for (size_t Sessions = 1; Sessions <= 3; ++Sessions)
    {
        const std::vector<char> Before = ReadAll(Path);
        GameSaveDataManager Other;
        Other.SetFolder(Folder);
        Block->m_Money = static_cast<int32_t>(Sessions);
        Other.StoreSlot(0, *Block, 0, kLanguage, kDate);
        CHECK(Other.Write() == Result::Written && Other.Write() == Result::Written && GetKept().size() == Sessions);
        CHECK(std::ranges::any_of(GetKept(), [&](const std::filesystem::path& One) { return ReadAll(One) == Before; }));
    }

    // Where no copy can be made, nothing is written: here a file has the name of the folder.
    std::filesystem::remove_all(Kept);
    std::ofstream(Kept) << "x";
    const std::vector<char> Before = ReadAll(Path);
    GameSaveDataManager Blocked;
    Blocked.SetFolder(Folder);
    Blocked.StoreSlot(1, *Block, 0, kLanguage, kDate);
    CHECK(Blocked.Write() == Result::Failed && ReadAll(Path) == Before);

    std::filesystem::remove_all(Folder);
}

/** @brief What the scripts do with the save files after the credits, and the copy of all of them that is made before. */
static void TestFilesAfterCredits(void)
{
    static constexpr uint32_t kLanguage = 3;
    static constexpr int32_t kSeventh = GameSaveDataManager::kSlotCount - 1;
    static constexpr GameSaveDate kDate = { 2010, 4, 22, 13, 5, 9, 4 };

    const auto Block = std::make_unique<GameSaveData>();
    Block->Reset();
    strcpy_s(Block->m_PlayerName, "Somebody");

    GameSaveDataManager Saves;

    for (int32_t Slot = 0; Slot < 3; ++Slot)
    {
        Block->m_Money = Slot + 100;
        Saves.StoreSlot(Slot, *Block, 0, kLanguage, kDate);
    }

    SystemSaveData& System = Saves.ChangeSettings(kLanguage);
    System.m_Difficulty = 2;
    System.m_Clothes[2] = Clothes_Kabuki;
    System.m_MusicVolume = 7;
    Saves.SetLastSlot(1);
    Block->m_Money = 999; // the game goes on after the last save
    CHECK(Saves.CopyToSeventh(*Block, kLanguage));

    for (int32_t Slot = 0; Slot < kSeventh; ++Slot)
    {
        CHECK(!Saves.HasSlot(Slot) && Saves.GetSlot(Slot) == nullptr);
    }

    CHECK(Saves.IsSlotValid(kSeventh) && Saves.GetSlot(kSeventh)->m_Money == 101);
    CHECK(System.m_Difficulty == 1 && System.m_Clothes[2] == Clothes_Usual && System.m_MusicVolume == 7);
    CHECK(strcmp(System.m_ForbiddenName, "Somebody") == 0);

    Saves.StoreSlot(0, *Block, 0, kLanguage, kDate);
    Saves.StoreSlot(3, *Block, 0, kLanguage, kDate);
    CHECK(Saves.KeepFirstThree());
    CHECK(Saves.HasSlot(0) && !Saves.HasSlot(3) && !Saves.HasSlot(kSeventh));

    // Never saved: then it is the game as it stands.
    GameSaveDataManager Never;
    CHECK(Never.CopyToSeventh(*Block, kLanguage));
    CHECK(Never.IsSlotValid(kSeventh) && Never.GetSlot(kSeventh)->m_Money == 999);

    // With a folder all of it is copied first, before either change, and no later save touches a copy.
    const std::filesystem::path Folder = std::filesystem::temp_directory_path() / "libtp_tests_credits";
    const std::filesystem::path Kept = Folder / GameSaveDataManager::kKeptFolder;
    std::filesystem::remove_all(Folder);

    const auto CountCopies = [&Kept](int32_t Slot, int32_t Money)
    {
        int32_t Count = 0;

        for (std::error_code Error; const std::filesystem::directory_entry& Entry : std::filesystem::directory_iterator(Kept, Error))
        {
            GameSaveDataManager Copy;
            const bool IsLoaded = Copy.Load(Entry.path()) == GameSaveDataManager::LoadResult::Loaded;
            Count += IsLoaded && Copy.IsSlotValid(Slot) && Copy.GetSlot(Slot)->m_Money == Money ? 1 : 0;
        }

        return Count;
    };

    GameSaveDataManager Own;
    Own.SetFolder(Folder);

    for (int32_t Slot = 0; Slot < 3; ++Slot)
    {
        Block->m_Money = Slot + 100;
        Own.StoreSlot(Slot, *Block, 0, kLanguage, kDate);
    }

    CHECK(Own.Write() == GameSaveDataManager::WriteResult::Written && !std::filesystem::exists(Kept));
    CHECK(Own.CopyToSeventh(*Block, kLanguage) && !Own.HasSlot(0));

    for (int32_t Times = 0; Times < 3; ++Times)
    {
        CHECK(Own.Write() == GameSaveDataManager::WriteResult::Written);
        CHECK(CountCopies(0, 100) == 1 && CountCopies(1, 101) == 1 && CountCopies(2, 102) == 1);
    }

    Block->m_Money = 500;
    Own.StoreSlot(3, *Block, 0, kLanguage, kDate);
    CHECK(Own.KeepFirstThree() && !Own.HasSlot(3) && CountCopies(3, 500) == 1 && CountCopies(0, 100) == 1);

    // Without the copy nothing is changed: here a file has the name of the folder.
    std::filesystem::remove_all(Kept);
    std::ofstream(Kept) << "x";
    Own.StoreSlot(1, *Block, 0, kLanguage, kDate);
    Own.StoreSlot(4, *Block, 0, kLanguage, kDate);
    CHECK(!Own.CopyToSeventh(*Block, kLanguage) && Own.HasSlot(1) && !Own.KeepFirstThree() && Own.HasSlot(4));
    std::filesystem::remove_all(Folder);
}

/** @brief The credits: what a row says, who is left out, and where each row is, from the first to the moment the last has gone. */
static void TestStaffRoll(void)
{
    static constexpr float kHeight = 48.0f;
    static constexpr size_t kPlaces = 30;
    static constexpr float kNear = 0.05f;

    /** @brief The two files as they are in memory: all pointers count from where they stand. */
    struct File
    {
        StaffRollEnumArrayParam m_All = {};
        StaffRollEnumArrayParam::Row m_Rows[4] = {};
        ExclusionStaffListParam m_Out = {};
        int32_t m_OutRows[2] = { 3, 0 };
        char m_Texts[4][8] = { "Name", "First", "Second", "" };
    };

    const auto pFile = std::make_unique<File>();
    const auto Point = [](auto& Pointer, const void* pTo)
    {
        const auto Way = static_cast<int32_t>(static_cast<const uint8_t*>(pTo) - reinterpret_cast<const uint8_t*>(&Pointer));
        memcpy(&Pointer, &Way, sizeof(Way));
    };

    pFile->m_All.m_Count = 4;
    Point(pFile->m_All.m_Rows, pFile->m_Rows);

    for (StaffRollEnumArrayParam::Row& Row : pFile->m_Rows)
    {
        const auto Index = &Row - pFile->m_Rows;
        Point(Row.m_Text, pFile->m_Texts[0]);
        Point(Row.m_First, pFile->m_Texts[Index == 1 || Index == 3 ? 1 : 3]);
        Point(Row.m_Second, pFile->m_Texts[Index == 2 || Index == 3 ? 2 : 3]);
    }

    pFile->m_Out.m_Lists[1].m_Count = 2;
    Point(pFile->m_Out.m_Lists[1].m_Rows, pFile->m_OutRows);

    const std::vector<std::string> All = { "Name", "Name (First)", "Name (Second)", "Name (First, Second)" };
    CHECK(StaffRoll::MakeRows(pFile->m_All, pFile->m_Out, StaffRoll::List::EndingA) == All);
    CHECK((StaffRoll::MakeRows(pFile->m_All, pFile->m_Out, StaffRoll::List::EndingB) == std::vector<std::string>{ All[1], All[2] }));

    // A hundred rows in a hundred seconds, at two rates: every row passes each height once, in order, and has its place alone.
    for (const int32_t FramesPerSecond : { 60, 240 })
    {
        static constexpr size_t kRows = 100;
        static constexpr float kSeconds = 100.0f;
        static constexpr float kSpeed = (kRows * kHeight + StaffRoll::kPictureHeight) / kSeconds;

        StaffRoll Roll;
        Roll.Begin(std::vector<std::string>(kRows, "Name"), kHeight, kPlaces, kSeconds);
        const float FrameSeconds = 1.0f / static_cast<float>(FramesPerSecond);
        int32_t Frames = 0;
        std::vector<bool> WasSeen(kRows);

        for (; !Roll.IsOver() && Frames < FramesPerSecond * 200; ++Frames)
        {
            Roll.Update(FrameSeconds);

            for (size_t Place = 0; Place < kPlaces; ++Place)
            {
                if (const std::optional<StaffRoll::Shown> Now = Roll.GetShown(Place))
                {
                    const float Wanted = StaffRoll::kPictureHeight + (static_cast<float>(Now->m_Row) + 0.5f) * kHeight -
                                         kSpeed * static_cast<float>(Frames) * FrameSeconds;
                    CHECK(Now->m_Row % kPlaces == Place && std::fabs(Now->m_Y - Wanted) < kNear);
                    WasSeen[Now->m_Row] = WasSeen[Now->m_Row] || (Now->m_Y > 0.0f && Now->m_Y < StaffRoll::kPictureHeight);
                }
            }
        }

        // The last row is a whole one above the picture then.
        const float Over = static_cast<float>(Frames) * FrameSeconds;
        CHECK(std::ranges::all_of(WasSeen, [](bool Seen) { return Seen; }));
        CHECK(std::fabs(Over - (kSeconds + 0.5f * kHeight / kSpeed)) < 0.1f);
    }

    StaffRoll Slow;
    Slow.Begin({ "Name" }, kHeight, kPlaces, 1000.0f);
    Slow.Update(0.0f);
    Slow.Update(StaffRoll::kLongestInStory - 1.0f);
    CHECK(!Slow.IsOver() && !Slow.GetShown(1));
    Slow.Update(1.0f);
    CHECK(Slow.IsOver());
}

/** @brief Whatever is stored comes back, from the file as well, and nothing is written where the game has its own. */
static void TestSaveFolder(void)
{
    using Result = GameSaveDataManager::WriteResult;

    static constexpr int32_t kSlot = 1;
    static constexpr int32_t kSavePoint = 13001;
    static constexpr uint32_t kLanguage = 3;
    static constexpr GameSaveDate kDate = { 2010, 4, 22, 13, 5, 9, 4 };

    const std::filesystem::path Folder = std::filesystem::temp_directory_path() / "libtp_tests_saves" / "new";
    std::filesystem::remove_all(Folder.parent_path());

    const auto Block = std::make_unique<GameSaveData>();
    Block->Reset();
    strcpy_s(Block->m_PlayerName, "Somebody");
    strcpy_s(Block->m_Phase, "A_MAP_01");
    Block->m_Money = 1234;
    Block->m_KaineLevel = 7;

    GameSaveDataManager Saves;
    CHECK(Saves.GetSystemData() == nullptr && Saves.GetFilePath().empty() && Saves.Write() == Result::NoFolder);
    Saves.ChangeSettings(kLanguage).m_Difficulty = 2;
    Saves.StoreSlot(kSlot, *Block, kSavePoint, kLanguage, kDate);
    CHECK(Saves.HasSlot(kSlot) && Saves.IsSlotValid(kSlot) && !Saves.HasSlot(0) && Saves.GetSlot(0) == nullptr);
    CHECK(Block->m_Entrance == kSavePoint && Saves.Write() == Result::NoFolder);

    // The folder is made, and the file before the last stays as it was.
    Saves.SetFolder(Folder);
    CHECK(Saves.Write() == Result::Written && std::filesystem::file_size(Saves.GetFilePath()) == 295424);
    CHECK(!std::filesystem::exists(Folder / "GAMEDATA.old"));
    Block->m_Money = 5;
    Saves.StoreSlot(kSlot, *Block, kSavePoint, kLanguage, kDate);
    CHECK(Saves.Write() == Result::Written && !std::filesystem::exists(Folder / "GAMEDATA.new"));

    const auto Loaded = std::make_unique<GameSaveData>();
    const auto LoadMoney = [&Loaded](const std::filesystem::path& File)
    {
        GameSaveDataManager Other;
        const bool IsLoaded = Other.Load(File) == GameSaveDataManager::LoadResult::Loaded && Other.IsSlotValid(kSlot);

        return IsLoaded && Other.LoadSlot(kSlot, *Loaded) ? Loaded->m_Money : -1;
    };

    CHECK(LoadMoney(Folder / "GAMEDATA.old") == 1234 && LoadMoney(Folder / "GAMEDATA") == 5);
    Block->m_Checksum = Loaded->m_Checksum; // the file has it, the game's own block does not
    CHECK(memcmp(Block.get(), Loaded.get(), sizeof(GameSaveData)) == 0);

    // The options change the settings alone, and write them: the file has to stay whole, with all save files in it.
    Saves.ChangeSettings(kLanguage).m_MusicVolume = 3;
    CHECK(Saves.Write() == Result::Written && LoadMoney(Folder / "GAMEDATA") == 5);

    GameSaveDataManager Other;
    CHECK(Other.Load(Folder / "GAMEDATA") == GameSaveDataManager::LoadResult::Loaded);
    CHECK(Other.GetSystemData()->m_Difficulty == 2 && Other.GetSystemData()->m_LastSaveLanguage == kLanguage);
    CHECK(Other.GetTitleInfo().m_bHasSave && !Other.GetTitleInfo().m_bIsNewGameLocked && !Other.LoadSlot(0, *Loaded));

    // An old save file has no additions: they are a new game's.
    static constexpr uint32_t kOldVersion = 132;
    const_cast<GameSaveData*>(Other.GetSlot(kSlot))->m_Version = kOldVersion;
    CHECK(Other.LoadSlot(kSlot, *Loaded) && Loaded->m_Money == 5 && Loaded->m_KaineLevel == 0);

    // The game's folders, by where they lie, by their name, and by what is in them. The real ones are only asked about: this test must not
    // write there either if the answer should be wrong one day. Writing is tried in folders that only look like them.
    PWSTR Documents = nullptr;
    CHECK(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, &Documents)));
    const std::filesystem::path Games = std::filesystem::path(Documents) / "My Games";
    CoTaskMemFree(Documents);

    const std::filesystem::path Installed = Folder / "installed";
    std::filesystem::create_directories(Installed / "data");
    std::ofstream(Installed / "data" / "info.arc") << "x";

    CHECK(GameSaveDataManager::IsGamesFolder(Games) && GameSaveDataManager::IsGamesFolder(Games / "Another"));
    CHECK(GameSaveDataManager::IsGamesFolder(Games / "NieR Replicant ver.1.22474487139" / "Steam" / "1"));

    const std::filesystem::path Refused[] = { Folder / ".." / "NieR Replicant ver.1.22474487139" / "saves",
                                              Folder / "nier.replicant.copy",
                                              Installed,
                                              Installed / "saves" };

    for (const std::filesystem::path& Path : Refused)
    {
        const bool WasThere = std::filesystem::exists(Path);
        Saves.SetFolder(Path);
        CHECK(GameSaveDataManager::IsGamesFolder(Path) && Saves.Write() == Result::GamesFolder);
        CHECK(std::filesystem::exists(Path) == WasThere && !std::filesystem::exists(Path / "GAMEDATA"));
    }

    CHECK(!GameSaveDataManager::IsGamesFolder(Folder) && !GameSaveDataManager::IsGamesFolder(GameSaveDataManager::GetDefaultFolder()));
    std::filesystem::remove_all(Folder.parent_path());
}

/** @brief The menu of the save files without its pictures: what it asks for, and three files whose dates can be set. */
class FakeSaveView final : public SaveMenuView
{
public:
    static constexpr size_t kSlotCount = 6;

    const GameSaveData* GetFile(int32_t Slot) const override { return m_Files[static_cast<size_t>(Slot)].get(); }
    bool IsFileValid(int32_t Slot) const override { return Slot != m_DamagedSlot; }

    bool Save(int32_t Slot) override
    {
        m_Log += "S" + std::to_string(Slot);

        if (m_bCanSave)
        {
            AddFile(Slot, 2020);
        }

        return m_bCanSave;
    }

    void Load(int32_t Slot) override { m_Log += "L" + std::to_string(Slot); }
    void ShowRow(int32_t, const GameSaveData*) override { ++m_ShownRows; }

    void SetRowLook(int32_t Row, bool IsChosen, bool IsUsable) override
    {
        m_Chosen = IsChosen ? Row : m_Chosen;
        m_Usable[static_cast<size_t>(Row)] = IsUsable;
    }

    int32_t FindRowAt(float, float Y) const override { return static_cast<int32_t>(Y); }

    void OpenMessage(SystemMessage Message) override
    {
        m_Messages.push_back(Message);
        m_bIsMessageOpen = GetSystemMessageText(Message).m_bIsAnswered;
    }

    bool IsMessageOpen(void) const override { return m_bIsMessageOpen; }
    bool HasSaidYes(void) const override { return m_bSaysYes; }
    void PlaySe(SaveMenuSound Sound) override { m_Sounds.push_back(Sound); }
    void Close(void) override { m_bIsClosed = true; }
    bool IsGone(void) const override { return m_bIsClosed; }

    void AddFile(int32_t Slot, int16_t Year)
    {
        auto File = std::make_unique<GameSaveData>();
        File->Reset();
        File->m_Date = { Year, 1, 1, 0, 0, 0, 0 };
        m_Files[static_cast<size_t>(Slot)] = std::move(File);
    }

    std::array<std::unique_ptr<GameSaveData>, kSlotCount> m_Files;
    std::array<bool, SaveloadMenuRootSequence::kRowCount> m_Usable = {};
    std::vector<SystemMessage> m_Messages;
    std::vector<SaveMenuSound> m_Sounds;
    std::string m_Log;
    int32_t m_DamagedSlot = -1;
    int32_t m_Chosen = -1;
    int32_t m_ShownRows = 0;
    bool m_bCanSave = true;
    bool m_bIsMessageOpen = false;
    bool m_bSaysYes = true;
    bool m_bIsClosed = false;
};

struct SaveMenuBench
{
    static constexpr float kFrame = 1.0f / 60.0f;

    SaveMenuBench(SaveloadMenuRootSequence::Mode Purpose, int32_t FirstSlot) : m_Menu(m_View, Purpose, { FirstSlot, FirstSlot != 0 }) {}

    void Step(const MenuInput& Input = {}) { m_Menu.Update(Input, kFrame); }

    void Press(uint8_t MenuInput::*Button)
    {
        MenuInput Input;
        Input.m_bIsActive = true;
        Input.*Button = BUTTON_PRESSED | BUTTON_HELD;
        Step(Input);
        Step();
    }

    /** @brief The player answers the message, and whatever follows by itself does. */
    void Answer(bool SaysYes)
    {
        static constexpr int32_t kSecond = 60;

        m_View.m_bSaysYes = SaysYes;
        m_View.m_bIsMessageOpen = false;

        for (int32_t Frame = 0; Frame < kSecond && !m_View.m_bIsMessageOpen; ++Frame)
        {
            Step();
        }
    }

    FakeSaveView m_View;
    SaveloadMenuRootSequence m_Menu;
};

static void TestSaveMenu(void)
{
    using Menu = SaveloadMenuRootSequence;
    using Message = SystemMessage;
    using Messages = std::vector<SystemMessage>;

    // Saving begins at the newest file. Yes replaces it, after three quarters of a second, and the menu stays.
    SaveMenuBench Saving(Menu::Mode::Save, 0);
    Saving.m_View.AddFile(0, 2011);
    Saving.m_View.AddFile(2, 2012);
    Saving.m_Menu.Start();
    CHECK(Saving.m_Menu.GetSelection() == 2 && Saving.m_View.m_ShownRows == 3 && Saving.m_View.m_Messages.empty());
    Saving.Press(&MenuInput::m_PadDown); // it does not go round
    CHECK(Saving.m_Menu.GetSelection() == 2);
    Saving.Press(&MenuInput::m_PadDecide);
    CHECK((Saving.m_View.m_Messages == Messages{ Message::Overwrite }) && !Saving.m_Menu.IsChoosing());
    Saving.m_View.m_bIsMessageOpen = false;
    Saving.Step();
    Saving.Step();
    static constexpr int32_t kFramesBefore = 44; // of 0.75 seconds

    for (int32_t Frame = 0; Frame < kFramesBefore; ++Frame)
    {
        Saving.Step();
    }

    CHECK(Saving.m_View.m_Log.empty() && Saving.m_View.m_Messages.back() == Message::Saving);
    Saving.Answer(true);
    CHECK(Saving.m_View.m_Log == "S2" && Saving.m_View.m_Messages.back() == Message::Done && Saving.m_Menu.GetSlot() == 2);
    CHECK(Saving.m_View.m_ShownRows == 4);

    // An empty place asks something else. No leaves everything as it was, and so does a file that cannot be written.
    Saving.m_View.m_bIsMessageOpen = false;
    Saving.Press(&MenuInput::m_PadUp);
    Saving.Press(&MenuInput::m_PadDecide);
    CHECK(Saving.m_View.m_Messages.back() == Message::MakeNewFile);
    Saving.Answer(false);
    CHECK(Saving.m_View.m_Log == "S2" && Saving.m_Menu.IsChoosing());
    Saving.m_View.m_bCanSave = false;
    Saving.Press(&MenuInput::m_KeyDecide);
    Saving.Answer(true);
    CHECK(Saving.m_View.m_Log == "S2S1" && Saving.m_View.m_Messages.back() == Message::SaveFailed && Saving.m_Menu.GetSlot() == 2);
    Saving.m_View.m_bIsMessageOpen = false;
    Saving.Press(&MenuInput::m_PadCancel);
    CHECK(Saving.m_Menu.IsDone() && Saving.m_View.m_Sounds.back() == SaveMenuSound::Close);

    // Loading steps over what is not there, and a damaged file is not loaded.
    SaveMenuBench Loading(Menu::Mode::Load, 0);
    Loading.m_View.AddFile(0, 2012);
    Loading.m_View.AddFile(2, 2011);
    Loading.m_View.m_DamagedSlot = 2;
    Loading.m_Menu.Start();
    CHECK(Loading.m_Menu.GetSelection() == 0 && Loading.m_View.m_Usable[0] && !Loading.m_View.m_Usable[1]);
    Loading.Press(&MenuInput::m_StickDown);
    CHECK(Loading.m_Menu.GetSelection() == 2 && Loading.m_View.m_Chosen == 2);
    Loading.Press(&MenuInput::m_PadDecide);
    Loading.Answer(true);
    CHECK((Loading.m_View.m_Messages == Messages{ Message::LoadThis, Message::Loading, Message::CannotBeLoaded }));
    Loading.m_View.m_bIsMessageOpen = false;

    MenuInput Mouse;
    Mouse.m_bIsActive = true;
    Mouse.m_bHasMouseMoved = true;
    Mouse.m_MouseY = 1.0f; // the empty one
    Loading.Step(Mouse);
    CHECK(Loading.m_Menu.GetSelection() == 2);
    Mouse.m_MouseY = 0.0f;
    Mouse.m_MouseLeft = BUTTON_PRESSED;
    Loading.Step(Mouse);
    CHECK(Loading.m_View.m_Messages.back() == Message::LoadThis);
    Loading.Answer(true);
    CHECK(Loading.m_View.m_Log == "L0" && !Loading.m_Menu.IsDone());
    Loading.Answer(true);
    CHECK(Loading.m_Menu.IsDone() && Loading.m_Menu.GetSlot() == 0);

    // The other three files, and leaving without one.
    SaveMenuBench Other(Menu::Mode::Load, 3);
    Other.m_View.AddFile(4, 2015);
    Other.m_Menu.Start();
    CHECK((Other.m_View.m_Messages == Messages{ Message::HasOtherFiles }) && Other.m_Menu.GetSelection() == 1);
    Other.m_View.m_bIsMessageOpen = false;
    Other.Press(&MenuInput::m_KeyCancel);
    CHECK(Other.m_Menu.IsDone() && Other.m_Menu.GetSlot() == Menu::kNoSlot);

    // What the rows say.
    static constexpr GameSaveDate kDate = { 2021, 4, 23, 7, 8, 9, 5 };
    CHECK(MakeDateText(kDate, TextLanguage::English) == "04/23/2021 07:08:09");
    CHECK(MakeDateText(kDate, TextLanguage::German) == "23/04/2021 07:08:09");
    CHECK(MakeDateText(kDate, TextLanguage::Korean) == "2021/04/23 07:08:09");
    CHECK(MakePlayTimeText(3661.9) == "01:01:01" && MakePlayTimeText(1.0e9) == "99:59:59" && MakePlayTimeText(-1.0) == "00:00:00");
}

/** @brief The menu after the player's death without its pictures. */
class FakeGameOverView final : public GameOverView
{
public:
    void SetChosen(int32_t Button, bool IsChosen) override { m_Chosen = IsChosen ? Button : m_Chosen; }
    void PlayEnter(int32_t Button) override { m_Entered = Button; }
    int32_t FindButtonAt(float, float Y) const override { return static_cast<int32_t>(Y); }
    void OpenQuestion(void) override { m_bIsQuestionOpen = true; }
    bool IsQuestionOpen(void) const override { return m_bIsQuestionOpen; }
    bool HasSaidYes(void) const override { return m_bSaysYes; }
    void PlaySe(GameOverSound Sound) override { m_Sounds.push_back(Sound); }
    void Close(void) override { m_bIsClosed = true; }
    bool IsGone(void) const override { return m_bIsClosed && m_bCanGo; }

    std::vector<GameOverSound> m_Sounds;
    int32_t m_Chosen = -1;
    int32_t m_Entered = -1;
    bool m_bIsQuestionOpen = false;
    bool m_bSaysYes = false;
    bool m_bIsClosed = false;
    bool m_bCanGo = true;
};

/** @brief The settings in their places: every step of every row, and what a new player has. */
static void TestOptionSettings(void)
{
    auto New = std::make_unique<SystemSaveData>();
    New->Reset(static_cast<uint32_t>(TextLanguage::English));

    // Without other clothes there is nothing to choose; two kinds are enough for the third row, which has one that nobody else has.
    const OptionField& Dress = *FindOptionField(1502600);
    CHECK(!CanChangeOption(*New, Dress, false, false));
    New->m_HasClothes[Clothes_OtherAndroid] = 1;
    CHECK(CanChangeOption(*New, Dress, false, false) && !CanChangeOption(*New, *FindOptionField(1502400), false, false));
    ChangeOption(*New, Dress, false);
    CHECK(New->m_Clothes[2] == Clothes_OtherAndroid);
    ChangeOption(*New, Dress, false);
    CHECK(New->m_Clothes[2] == Clothes_Usual);
    std::ranges::fill(New->m_HasClothes, uint8_t{ 1 });

    // Each row is in one place only, and a value that comes round is the one from before.
    std::set<uint32_t> Places;
    std::set<int32_t> Names;

    for (const OptionField& Field : GetOptionFields())
    {
        CHECK(Places.insert(Field.m_Place).second && Names.insert(Field.m_NameText).second);
        CHECK(FindOptionField(Field.m_NameText) == &Field);
        CHECK(Field.m_Form == OptionForm::Bar || Field.m_Values.empty() || FindOptionValue(*New, Field) >= 0);

        auto Changed = std::make_unique<SystemSaveData>(*New);
        const size_t Steps = Field.m_Form == OptionForm::Bar ? 1 : std::max<size_t>(Field.m_Values.size(), 2);

        for (size_t Step = 0; Step < Steps; ++Step)
        {
            ChangeOption(*Changed, Field, true);
            CHECK((GetOption(*Changed, Field) == GetOption(*New, Field)) == (Step + 1 == Steps && Field.m_Form != OptionForm::Bar));
        }

        CHECK(Field.m_Form != OptionForm::Bar || GetOption(*Changed, Field) == GetOption(*New, Field) - 1);
        ChangeOption(*Changed, Field, true);
        CHECK(IsOptionPageChanged(Field.m_Page, *Changed, *New));
        CopyOptionPage(Field.m_Page, *New, *Changed);
        CHECK(!IsOptionPageChanged(Field.m_Page, *Changed, *New) && memcmp(Changed.get(), New.get(), sizeof(*New)) == 0);
    }

    // A new player has the middle graphics, and going to the right makes them better.
    const OptionField& Preset = *FindOptionField(OptionText_Preset);
    auto Graphics = std::make_unique<SystemSaveData>(*New);
    CHECK(Graphics->m_GraphicsPreset == 2 && Graphics->m_TextureFilter == 2 && Graphics->m_Detail == 1);
    ChangeOption(*Graphics, Preset, false);
    CHECK(Graphics->m_GraphicsPreset == 1 && Graphics->m_TextureFilter == 1 && Graphics->m_Detail == 2);
    ChangeOption(*Graphics, *FindOptionField(30064100), true);
    CHECK(Graphics->m_GraphicsPreset == 0 && Graphics->m_HasAmbientOcclusion == 0);
    ChangeOption(*Graphics, Preset, true);
    CHECK(Graphics->m_GraphicsPreset == 3 && Graphics->m_ShadowQuality == 2 && Graphics->m_HasAntiAliasing == 0);

    // What cannot be changed: the languages from the home, the parts of a HUD that is off, a full bar.
    const OptionField& Voice = *FindOptionField(OptionText_Voice);
    CHECK(CanChangeOption(*New, Voice, true, false) && !CanChangeOption(*New, Voice, true, true));
    auto Hidden = std::make_unique<SystemSaveData>(*New);
    Hidden->m_HidesHud = 1;
    CHECK(CanChangeOption(*New, *FindOptionField(30056700), true, true));
    CHECK(!CanChangeOption(*Hidden, *FindOptionField(30056700), true, true));
    const OptionField& Music = *FindOptionField(30070100);
    CHECK(CanChangeOption(*New, Music, true, true) && !CanChangeOption(*New, Music, false, true));

    // Automatic fighting is for the easiest game, and goes with it.
    auto Easy = std::make_unique<SystemSaveData>(*New);
    CHECK(!CanChangeOption(*New, *FindOptionField(OptionText_AutoBattle), false, true));
    Easy->m_Difficulty = 0;
    CHECK(CanChangeOption(*Easy, *FindOptionField(OptionText_AutoBattle), false, true));
    Easy->m_HasAutoBattle = 1;
    CopyOptionPage(OptionPage::Difficulty, *New, *Easy);
    CHECK(Easy->m_Difficulty == 1 && Easy->m_HasAutoBattle == 0);
}

/** @brief The options' menu without its pictures, with a list for every page made of the settings that belong to it. */
class FakeOptionView final : public OptionView
{
public:
    using Item = OptionSettingItemListParam::Item;
    using Kind = OptionSettingItemListParam::Kind;

    FakeOptionView(void)
    {
        m_Settings->Reset(static_cast<uint32_t>(TextLanguage::English));
        FillButtons(*m_Settings);
    }

    std::span<const Item> GetList(const char* FileName) const override
    {
        List& Made = m_Lists[FileName];

        if (Made.m_Items == nullptr)
        {
            Made.m_Items = std::make_unique<Item[]>(kMostRows);
            Fill(Made, FileName);
        }

        return { Made.m_Items.get(), Made.m_Count };
    }

    void ShowPage(const Page& Shown) override
    {
        m_Shown = Shown;
        m_Rows.assign(Shown.m_Rows.begin(), Shown.m_Rows.end());
    }

    int32_t FindRowAt(float, float) const override { return -1; }
    OptionArrow FindArrowAt(float, float) const override { return OptionArrow::None; }

    void OpenButtonWindow(uint32_t Number, int32_t, uint8_t, uint8_t) override { m_Window = Number; }
    void ShowLicences(void) override {}
    void PlayGreeting(void) override {}

    bool ShowCredits(int32_t Ending) override
    {
        m_Credits = Ending;
        return true;
    }

    void ShowDialog(std::span<const OptionDialogRow> Rows, int32_t, int32_t Chosen) override
    {
        m_Dialog.assign(Rows.begin(), Rows.end());
        m_DialogChosen = Chosen;
    }

    int32_t FindDialogRowAt(float, float) const override { return -1; }
    void ShowBrightness(std::optional<int32_t> Value) override { m_BrightnessPage = Value; }
    void PreviewBrightness(int32_t Value) override { m_SeenBrightness = Value; }
    void ShowPad(const OptionPadPage* pPage) override { m_Pad = pPage != nullptr ? std::optional(*pPage) : std::nullopt; }
    PadPlace FindPadPlaceAt(float, float) const override { return {}; }
    void ShowKeyQuestion(std::optional<uint8_t> Key) override { m_AskedKey = Key; }
    std::optional<uint8_t> FindPressedKey(void) const override { return m_PressedKey; }
    std::vector<OptionWindowSize> GetWindowSizes(void) const override { return { { 1280, 720 }, { 1600, 900 }, { 1920, 1080 } }; }

    std::array<uint8_t, InputBindings::kActions> GetPadLayout(int32_t Layout) const override
    {
        // The usual one, and for one hand without most of them.
        std::array<uint8_t, InputBindings::kActions> Buttons = { 5, 7, 4, 6, 10, 11, 12, 13, 8, 9, 0, 2, 3, 1, 15 };

        if (Layout != 0)
        {
            Buttons.fill(InputBindings::kNothing);
            Buttons[static_cast<size_t>(InputAction::Menu)] = 8;
        }

        return Buttons;
    }

    void FillButtons(SystemSaveData& Settings) const override
    {
        std::ranges::copy(GetPadLayout(0), std::begin(Settings.m_ActionButtons));

        for (size_t Row = 0; Row < kOptionKeyCount; ++Row)
        {
            // One after the other, but for the usual one for Kaine.
            const auto Key = static_cast<uint8_t>(Row + 1);
            *FindOptionKey(Settings, Row) = Key == InputBindings::ReadSwitchKey(0) ? tp::hid::kLastKeyCode : Key;
        }
    }
    void OpenWindow(uint32_t Number) override { m_Window = Number; }
    bool IsWindowOpen(void) const override { return m_Window != 0; }
    bool HasSaidYes(void) const override { return m_bSaysYes; }
    void PlaySe(OptionSound) override {}
    void Close(void) override {}
    bool IsGone(void) const override { return true; }
    const SystemSaveData& GetSettings(void) const override { return *m_Settings; }
    void PreviewVolumes(const SystemSaveData& Settings) override { m_HeardMusic = Settings.m_MusicVolume; }

    void Store(const SystemSaveData& Settings) override
    {
        *m_Settings = Settings;
        ++m_Stored;
    }

    /** @brief The player answers what is asked. */
    uint32_t Answer(bool IsYes)
    {
        m_bSaysYes = IsYes;

        return std::exchange(m_Window, 0);
    }

    std::unique_ptr<SystemSaveData> m_Settings = std::make_unique<SystemSaveData>();
    Page m_Shown;
    std::vector<OptionRow> m_Rows;
    uint32_t m_Window = 0;
    bool m_bSaysYes = false;
    int32_t m_HeardMusic = -1;
    int32_t m_Stored = 0;
    std::vector<OptionDialogRow> m_Dialog;
    int32_t m_DialogChosen = -1;
    std::optional<int32_t> m_BrightnessPage;
    int32_t m_SeenBrightness = -1;
    std::optional<OptionPadPage> m_Pad;
    std::optional<uint8_t> m_AskedKey;
    std::optional<uint8_t> m_PressedKey;
    std::optional<int32_t> m_Credits;

private:
    static constexpr size_t kMostRows = 32;

    struct List
    {
        std::unique_ptr<Item[]> m_Items; // they cannot be copied
        size_t m_Count = 0;
    };

    static void Fill(List& Made, const std::string& FileName)
    {
        const auto Add = [&Made](int32_t Name, Kind What)
        {
            Item& New = Made.m_Items[Made.m_Count++];
            New.m_NameText = Name;
            New.m_Kind = What;
        };

        if (FileName == GetFirstOptionListName({}))
        {
            Add(6720000, Kind::Button);
            Add(6720400, Kind::Button);
            Add(-1, Kind::Space);
            Add(6731000, Kind::Button);
            return;
        }

        if (FileName == "ui_option_key_config_action_list.bxon")
        {
            for (size_t Row = 0; Row < kOptionKeyCount; ++Row)
            {
                Add(static_cast<int32_t>(Row) + 1, Kind::Button);
            }

            Add(-1, Kind::Space);
            Add(OptionText_Apply, Kind::Button);
            Add(OptionText_Defaults, Kind::Button);
            return;
        }

        for (int32_t Page = 0; Page < static_cast<int32_t>(OptionPage::Count); ++Page)
        {
            if (FileName != GetOptionListName(static_cast<OptionPage>(Page), {}))
            {
                continue;
            }

            const bool IsControls = Page == static_cast<int32_t>(OptionPage::Controls);

            if (Page == static_cast<int32_t>(OptionPage::Settings) || Page == static_cast<int32_t>(OptionPage::Others) || IsControls)
            {
                for (int32_t Row = 0; Row < (IsControls ? 9 : 8); ++Row)
                {
                    Add(Row + 1, Kind::Button);
                }

                return;
            }

            if (Page == static_cast<int32_t>(OptionPage::Difficulty))
            {
                for (const int32_t Name : { 6760000, 6760100, 6760200, 6731000 })
                {
                    Add(Name, Kind::Button);
                }

                return;
            }

            for (const OptionField& Field : GetOptionFields())
            {
                // The game's lists do not have our own row.
                if (static_cast<int32_t>(Field.m_Page) == Page && Field.m_NameText != OptionText_FriendlyFire)
                {
                    if (Field.m_NameText == OptionText_Brightness)
                    {
                        Add(OptionText_Brightness, Kind::Button);
                        Add(OptionText_Resolution, Kind::Button);
                        continue;
                    }

                    Add(Field.m_NameText, Field.m_Form == OptionForm::Bar ? Kind::Bar : Kind::Value);
                }
            }

            Add(-1, Kind::Space);
            Add(OptionText_Apply, Kind::Button);
            Add(OptionText_Defaults, Kind::Button);
        }
    }

    mutable std::map<std::string, List> m_Lists;
};

/** @brief The pages that lie over the list of the options: brightness, the window's size, the pad's buttons, and the list of the keys. */
static void TestOptionOverlays(void)
{
    using Menu = OptionMenuRootSequence;
    using tp::hid::KeyCode;

    static constexpr float kFrame = 1.0f / 60.0f;
    static constexpr uint32_t kSaveChanges = 2263;
    static constexpr uint32_t kIsTaken = 2297;
    static constexpr uint32_t kHasGaps = 2291;
    static constexpr uint32_t kTwice = 2281;
    static constexpr uint32_t kRefused = 2296;
    static constexpr uint32_t kSaveLayout = 2300;
    static constexpr uint32_t kGoOn = 2299;
    static constexpr int32_t kScreenRow = 3;
    static constexpr int32_t kControlsRow = 6;
    static constexpr uint8_t kNothing = InputBindings::kNothing;

    const auto Press = [](Menu& Pressed, uint8_t MenuInput::*Button, int32_t Times = 1)
    {
        for (int32_t Time = 0; Time < Times; ++Time)
        {
            MenuInput Input;
            Input.m_bIsActive = true;
            Input.*Button = BUTTON_PRESSED | BUTTON_HELD;
            Pressed.Update(Input, kFrame);
            Pressed.Update({}, kFrame);
        }
    };

    FakeOptionView View;
    Menu Home(View, true, {});
    const SystemSaveData& Saved = *View.m_Settings;
    Home.Start();

    // Brightness: seen at once, but only kept when the player decides.
    Press(Home, &MenuInput::m_KeyDown, kScreenRow);
    Press(Home, &MenuInput::m_KeyDecide, 2);
    CHECK(View.m_BrightnessPage == 5);
    Press(Home, &MenuInput::m_KeyRight, 2);
    CHECK(View.m_BrightnessPage == 7 && View.m_SeenBrightness == 7);
    Press(Home, &MenuInput::m_KeyCancel);
    CHECK(!View.m_BrightnessPage && View.m_SeenBrightness == 5 && View.m_Shown.m_Which == OptionPage::Screen);
    Press(Home, &MenuInput::m_KeyDecide);
    Press(Home, &MenuInput::m_KeyLeft, 7);
    CHECK(View.m_SeenBrightness == 0);
    Press(Home, &MenuInput::m_KeyDecide);

    // The size of the window, with a mark at the one that it has.
    Press(Home, &MenuInput::m_KeyDown);
    Press(Home, &MenuInput::m_KeyDecide);
    CHECK(View.m_Dialog.size() == 3 && View.m_DialogChosen == 2 && View.m_Dialog[2].m_bIsMarked);
    Press(Home, &MenuInput::m_KeyUp);
    Press(Home, &MenuInput::m_KeyDecide);
    CHECK(View.m_Dialog.empty() && View.m_Rows[1].m_Size == OptionWindowSize({ 1600, 900 }));
    CHECK(View.m_Stored == 0);
    Press(Home, &MenuInput::m_KeyCancel);
    CHECK(View.Answer(true) == kSaveChanges);
    Home.Update({}, kFrame);
    Home.Update({}, kFrame);
    CHECK(View.m_Stored == 1 && Saved.m_WindowWidth == 1600 && Saved.m_WindowHeight == 900 && Saved.m_Brightness == 0);

    // The ways to hold a pad go round; the third for the right hand is the last. With it comes the other stick.
    Press(Home, &MenuInput::m_KeyDown, kControlsRow - kScreenRow);
    Press(Home, &MenuInput::m_KeyDecide, 2);
    CHECK(View.m_Pad && View.m_Pad->m_Layout == 0 && View.m_Pad->m_Columns[0][0].m_Text == 30076800);
    Press(Home, &MenuInput::m_KeyLeft);
    CHECK(View.m_Pad->m_Layout == 6 && View.m_Pad->m_Columns[0][0].m_Text == -1);
    CHECK(!View.m_Pad->m_Columns[0][5].m_bIsShown && View.m_Pad->m_Columns[2][0].m_bIsShown);
    Press(Home, &MenuInput::m_KeyCancel);
    CHECK(View.Answer(true) == kSaveLayout);
    Home.Update({}, kFrame);
    CHECK(!View.m_Pad && View.m_Stored == 2 && Saved.m_PadLayout == 6 && Saved.m_ExchangesSticks == 1);

    // Who holds it with one hand cannot choose the buttons.
    Press(Home, &MenuInput::m_KeyUp, 2);
    CHECK(View.m_Shown.m_Chosen == 7 && !View.m_Rows[7].m_bIsUsable);
    Press(Home, &MenuInput::m_KeyDecide);
    CHECK(!View.m_Pad);
    View.m_Settings->m_PadLayout = 0;

    // The player's own: jumping goes to the button of the map, which is asked about, and then something has none.
    FakeOptionView Own;
    Menu Buttons(Own, true, {});
    Buttons.Start();
    Press(Buttons, &MenuInput::m_KeyDown, kControlsRow);
    Press(Buttons, &MenuInput::m_KeyDecide);
    Press(Buttons, &MenuInput::m_KeyDown, 7);
    Press(Buttons, &MenuInput::m_KeyDecide);
    CHECK(Own.m_Pad && Own.m_Pad->m_Layout == 7 && Own.m_Pad->m_Column == 0 && Own.m_Pad->m_Row == 0);
    CHECK(!Own.m_Pad->m_Columns[0][5].m_bIsShown && Own.m_Pad->m_Columns[1][2].m_bIsShown);
    Press(Buttons, &MenuInput::m_KeyRight);
    Press(Buttons, &MenuInput::m_KeyDecide);
    CHECK(Own.m_Dialog.size() == 12 && Own.m_Dialog[2].m_NameText == 30077500);
    Press(Buttons, &MenuInput::m_KeyDown, 2);
    Press(Buttons, &MenuInput::m_KeyDecide);
    CHECK(Own.Answer(true) == kIsTaken);
    Buttons.Update({}, kFrame);
    CHECK(Own.m_Dialog.empty() && Own.m_Pad->m_Columns[1][0].m_Text == 30077500 && Own.m_Pad->m_Columns[2][4].m_Text == -1);
    Press(Buttons, &MenuInput::m_KeyCancel);
    CHECK(Own.Answer(false) == kHasGaps);
    Buttons.Update({}, kFrame);
    CHECK(Own.Answer(true) == kGoOn);
    Buttons.Update({}, kFrame);
    CHECK(Own.m_Pad && Own.m_Stored == 0);
    Press(Buttons, &MenuInput::m_KeyDown, 2);
    Press(Buttons, &MenuInput::m_KeyDecide);
    CHECK(Own.Answer(true) == kHasGaps);
    Buttons.Update({}, kFrame);
    CHECK(!Own.m_Pad && Own.m_Stored == 1 && Own.m_Settings->m_PadLayout == 7);
    CHECK(Own.m_Settings->m_ActionButtons[0] == 9 && Own.m_Settings->m_ActionButtons[9] == kNothing);

    // A key: Escape leaves it as it is, some keys cannot be had, and one that is there twice cannot be saved.
    Press(Buttons, &MenuInput::m_KeyDown);
    Press(Buttons, &MenuInput::m_KeyDecide);
    CHECK(Own.m_Shown.m_bIsKeys && Own.m_Rows[0].m_Sign == 245u);
    Press(Buttons, &MenuInput::m_KeyDecide);
    CHECK(Own.m_AskedKey == uint8_t{ 1 });
    Own.m_PressedKey = static_cast<uint8_t>(KeyCode::Kanji);
    Buttons.Update({}, kFrame);
    CHECK(Own.Answer(true) == kRefused && Own.m_AskedKey);
    Own.m_PressedKey = static_cast<uint8_t>(KeyCode::Escape);
    Buttons.Update({}, kFrame);
    CHECK(!Own.m_AskedKey && Own.m_Rows[0].m_Sign == 245u);
    Own.m_PressedKey.reset();
    Press(Buttons, &MenuInput::m_KeyDecide);
    Own.m_PressedKey = uint8_t{ 2 };
    Buttons.Update({}, kFrame);
    Own.m_PressedKey.reset();
    CHECK(Own.m_Rows[0].m_Sign == 246u && Own.m_Rows[0].m_bIsNoticed && Own.m_Rows[1].m_bIsNoticed && !Own.m_Rows[2].m_bIsNoticed);
    Press(Buttons, &MenuInput::m_KeyCancel);
    CHECK(Own.Answer(true) == kSaveChanges);
    Buttons.Update({}, kFrame);
    CHECK(Own.Answer(true) == kTwice);
    Buttons.Update({}, kFrame);
    CHECK(Own.m_Shown.m_bIsKeys && Own.m_Stored == 1);
    Press(Buttons, &MenuInput::m_KeyDown);
    Press(Buttons, &MenuInput::m_KeyDecide);
    Own.m_PressedKey = uint8_t{ 1 };
    Buttons.Update({}, kFrame);
    Own.m_PressedKey.reset();
    Press(Buttons, &MenuInput::m_KeyCancel);
    Own.Answer(true);
    Buttons.Update({}, kFrame);
    Buttons.Update({}, kFrame);
    CHECK(Own.m_Stored == 2 && Own.m_Settings->m_WalkKeys[0] == 2 && Own.m_Settings->m_WalkKeys[1] == 1);
    CHECK(!Own.m_Shown.m_bIsKeys && Own.m_Shown.m_Chosen == 8);

    // Ours, for Kaine: the last row of the keys, which counts like the others.
    static constexpr int32_t kSwitchRow = static_cast<int32_t>(kSwitchKeyRow);
    const uint8_t UsualKey = InputBindings::ReadSwitchKey(0);
    Press(Buttons, &MenuInput::m_KeyDecide);
    CHECK(Own.m_Shown.m_bIsKeys && Own.m_Rows.size() == kOptionKeyRows + 3 && Own.m_Rows[kSwitchKeyRow].m_NameText == OptionText_PlayKaine);
    CHECK(Own.m_Rows[kSwitchKeyRow].m_Sign == 244u + UsualKey && !Own.m_Rows[kSwitchKeyRow].m_bIsNoticed);
    CHECK(Own.m_Rows[kOptionKeyRows].m_Kind == OptionSettingItemListParam::Kind::Space);
    Press(Buttons, &MenuInput::m_KeyDown, kSwitchRow);
    Press(Buttons, &MenuInput::m_KeyDecide);
    CHECK(Own.m_AskedKey == UsualKey);
    Own.m_PressedKey = uint8_t{ 3 };
    Buttons.Update({}, kFrame);
    CHECK(Own.m_Rows[kSwitchKeyRow].m_Sign == 247u && Own.m_Rows[kSwitchKeyRow].m_bIsNoticed && Own.m_Rows[2].m_bIsNoticed);
    Own.m_PressedKey.reset();

    // As long as the key is down it does not move the cursor, too.
    static constexpr int32_t kLongHeld = 60;
    MenuInput StillDown;
    StillDown.m_bIsActive = true;
    StillDown.m_KeyForward = BUTTON_HELD;

    for (int32_t Frame = 0; Frame < kLongHeld; ++Frame)
    {
        Buttons.Update(StillDown, kFrame);
    }

    Buttons.Update({}, kFrame);
    CHECK(Own.m_Shown.m_Chosen == kSwitchRow);
    Press(Buttons, &MenuInput::m_KeyDecide);
    Own.m_PressedKey = uint8_t{ 90 };
    Buttons.Update({}, kFrame);
    Own.m_PressedKey.reset();
    CHECK(!Own.m_Rows[kSwitchKeyRow].m_bIsNoticed);
    Press(Buttons, &MenuInput::m_KeyCancel);
    Own.Answer(true);
    Buttons.Update({}, kFrame);
    Buttons.Update({}, kFrame);
    CHECK(Own.m_Stored == 3 && Own.m_Settings->m_SwitchKey == 90 && !HasOptionKeyTwice(*Own.m_Settings));

    // The defaults of the page bring the usual one back, which is a 0 in the file.
    Press(Buttons, &MenuInput::m_KeyDecide);
    Press(Buttons, &MenuInput::m_KeyUp);
    Press(Buttons, &MenuInput::m_KeyDecide);
    Own.Answer(true);
    Buttons.Update({}, kFrame);
    CHECK(Own.m_Rows[kSwitchKeyRow].m_Sign == 244u + UsualKey);
    Press(Buttons, &MenuInput::m_KeyCancel);
    Own.Answer(true);
    Buttons.Update({}, kFrame);
    Buttons.Update({}, kFrame);
    CHECK(Own.m_Settings->m_SwitchKey == 0);

    // The usual key counts, too, when an action of the game's gets it.
    SystemSaveData Clash = *Own.m_Settings;
    PutOptionKey(Clash, 0, UsualKey);
    CHECK(HasOptionKeyTwice(Clash) && GetOptionKey(Clash, 0) == UsualKey && GetOptionKey(Clash, kOptionKeyRows) == kNothing);

    // The pad: the left stick has it unless a layout uses that. The game's own way to hold a pad is never refused for it.
    FakeOptionView Pad;
    Menu Stick(Pad, true, {});
    static constexpr int32_t kStickRow = 4;
    static constexpr uint8_t kLeftStick = 14;
    Stick.Start();
    Press(Stick, &MenuInput::m_KeyDown, kControlsRow);
    Press(Stick, &MenuInput::m_KeyDecide, 2);
    CHECK(Pad.m_Pad->m_Columns[0][kStickRow].m_Button == kLeftStick && Pad.m_Pad->m_Columns[0][kStickRow].m_Text == OptionText_PlayKaine);
    Press(Stick, &MenuInput::m_KeyCancel);
    Press(Stick, &MenuInput::m_KeyDown, 7);
    Press(Stick, &MenuInput::m_KeyDecide);
    CHECK(Pad.m_Pad->m_Layout == 7 && Pad.m_Pad->m_Columns[0][kStickRow].m_Text == OptionText_PlayKaine);

    // The first button gets it: the stick has nothing then, and the action that the button had has none.
    Press(Stick, &MenuInput::m_KeyDecide);
    CHECK(Pad.m_Dialog.back().m_NameText == OptionText_PlayKaine && Pad.m_Dialog.back().m_bIsGrey);
    Press(Stick, &MenuInput::m_KeyUp);
    Press(Stick, &MenuInput::m_KeyDecide);
    CHECK(Pad.Answer(true) == kIsTaken);
    Stick.Update({}, kFrame);
    CHECK(Pad.m_Pad->m_Columns[0][0].m_Text == OptionText_PlayKaine && Pad.m_Pad->m_Columns[0][kStickRow].m_Text == -1);

    // Saved, it is there by its number, and going back to the defaults makes it a 0 again.
    Press(Stick, &MenuInput::m_KeyCancel);
    CHECK(Pad.Answer(true) == kHasGaps);
    Stick.Update({}, kFrame);
    CHECK(Pad.m_Stored == 1 && InputBindings::ReadSwitchButton(Pad.m_Settings->m_SwitchButton) == 0);
    Press(Stick, &MenuInput::m_KeyDecide);
    Press(Stick, &MenuInput::m_KeyRight, 2);
    Press(Stick, &MenuInput::m_KeyDecide);
    Pad.Answer(true);
    Stick.Update({}, kFrame);
    CHECK(Pad.m_Pad->m_Columns[0][kStickRow].m_Text == OptionText_PlayKaine);
    Press(Stick, &MenuInput::m_KeyCancel);
    CHECK(Pad.Answer(true) == kSaveChanges);
    Stick.Update({}, kFrame);
    CHECK(Pad.m_Stored == 2 && Pad.m_Settings->m_SwitchButton == 0);

    // On another keyboard the keys lie elsewhere, and come back.
    static constexpr uint32_t kAzerty = 1;
    static constexpr uint32_t kQwertz = 2;
    CHECK(MoveKeyToKeyboard(static_cast<uint8_t>(KeyCode::W), 0, kAzerty) == static_cast<uint8_t>(tp::hid::GetLetterKey('z')));
    CHECK(MoveKeyToKeyboard(static_cast<uint8_t>(KeyCode::A), 0, kAzerty) == static_cast<uint8_t>(KeyCode::Q));

    for (uint32_t Key = 1; Key <= tp::hid::kLastKeyCode; ++Key)
    {
        const auto Usual = static_cast<uint8_t>(Key);
        const uint8_t German = MoveKeyToKeyboard(Usual, 0, kQwertz);
        const bool IsOnBoth = Key != static_cast<uint32_t>(KeyCode::Oem8) && Key != static_cast<uint32_t>(KeyCode::Oem5) &&
                              Key != static_cast<uint32_t>(KeyCode::Unknown0xFF);
        CHECK(!IsOnBoth || MoveKeyToKeyboard(German, kQwertz, 0) == Usual);
        CHECK(!IsOnBoth || MoveKeyToKeyboard(MoveKeyToKeyboard(Usual, 0, kAzerty), kAzerty, 0) == Usual);
    }
}

static void TestOptionMenu(void)
{
    using Menu = OptionMenuRootSequence;

    static constexpr float kFrame = 1.0f / 60.0f;
    static constexpr uint32_t kSaveChanges = 2263;
    static constexpr uint32_t kDefaults = 2262;
    static constexpr uint32_t kOtherLanguage = 2716;
    static constexpr uint32_t kAutoBattle = 2270;
    static constexpr uint32_t kToTitle = 2260;

    const auto Press = [](Menu& Pressed, uint8_t MenuInput::*Button, int32_t Times = 1)
    {
        for (int32_t Time = 0; Time < Times; ++Time)
        {
            MenuInput Input;
            Input.m_bIsActive = true;
            Input.*Button = BUTTON_PRESSED | BUTTON_HELD;
            Pressed.Update(Input, kFrame);
            Pressed.Update({}, kFrame);
        }
    };

    // From the title over the settings to the sound: one hears a bar move, and leaving asks.
    FakeOptionView View;
    Menu Title(View, false, {});
    Title.Start();
    CHECK(View.m_Shown.m_bIsFirst && Title.IsListening());
    CHECK(View.m_Rows[1].m_Value == 6760100 && View.m_Rows[1].m_bIsUsable); // the first list says how difficult the game is
    Press(Title, &MenuInput::m_KeyDecide);
    CHECK(!View.m_Shown.m_bIsFirst && View.m_Shown.m_Which == OptionPage::Settings);
    Press(Title, &MenuInput::m_KeyDown, 4);
    Press(Title, &MenuInput::m_KeyDecide);
    CHECK(View.m_Shown.m_Which == OptionPage::Sound && View.m_Rows[0].m_Value == 10 && !View.m_Rows[0].m_bCanGoRight);
    Press(Title, &MenuInput::m_KeyLeft, 3);
    CHECK(View.m_HeardMusic == 7 && View.m_Settings->m_MusicVolume == 10 && View.m_Rows[0].m_Value == 7);

    // No: as before, and back at the row that led here.
    Press(Title, &MenuInput::m_KeyCancel);
    CHECK(View.m_Window == kSaveChanges);
    View.Answer(false);
    Title.Update({}, kFrame);
    CHECK(View.m_HeardMusic == 10 && View.m_Stored == 0 && View.m_Shown.m_Which == OptionPage::Settings && View.m_Shown.m_Chosen == 4);

    // Yes: saved, and back.
    Press(Title, &MenuInput::m_KeyDecide);
    Press(Title, &MenuInput::m_KeyLeft);
    Press(Title, &MenuInput::m_KeyCancel);
    CHECK(View.Answer(true) == kSaveChanges);
    Title.Update({}, kFrame);
    Title.Update({}, kFrame);
    CHECK(View.m_Stored == 1 && View.m_Settings->m_MusicVolume == 9 && View.m_Shown.m_Which == OptionPage::Settings);

    // "Default" fills the page anew, over the empty line; it counts only with "apply".
    Press(Title, &MenuInput::m_KeyDecide);
    Press(Title, &MenuInput::m_KeyUp);
    Press(Title, &MenuInput::m_KeyDecide);
    CHECK(View.Answer(true) == kDefaults);
    Title.Update({}, kFrame);
    CHECK(View.m_Rows[0].m_Value == 10 && View.m_Settings->m_MusicVolume == 9);
    Press(Title, &MenuInput::m_KeyUp);
    Press(Title, &MenuInput::m_KeyDecide);
    CHECK(View.m_Stored == 2 && View.m_Settings->m_MusicVolume == 10 && View.m_Shown.m_Which == OptionPage::Sound);

    // Nothing is changed now, so nobody asks. Another language of the texts is asked about once more.
    Press(Title, &MenuInput::m_KeyCancel);
    CHECK(View.m_Window == 0 && View.m_Shown.m_Which == OptionPage::Settings);
    Press(Title, &MenuInput::m_KeyUp, 4);
    Press(Title, &MenuInput::m_KeyDecide);
    Press(Title, &MenuInput::m_KeyDown);
    Press(Title, &MenuInput::m_KeyRight);
    Press(Title, &MenuInput::m_KeyCancel);
    CHECK(View.Answer(true) == kSaveChanges);
    Title.Update({}, kFrame);
    CHECK(View.m_Stored == 2 && View.Answer(true) == kOtherLanguage);
    Title.Update({}, kFrame);
    CHECK(View.m_Stored == 3 && View.m_Settings->m_TextLanguage == static_cast<uint32_t>(TextLanguage::French));

    // The easiest game asks whether it shall fight by itself.
    Title.Update({}, kFrame);
    Press(Title, &MenuInput::m_KeyCancel);
    CHECK(View.m_Shown.m_bIsFirst);
    Press(Title, &MenuInput::m_KeyDown);
    Press(Title, &MenuInput::m_KeyDecide);
    CHECK(View.m_Shown.m_Which == OptionPage::Difficulty && View.m_Shown.m_Chosen == 1 && View.m_Rows[1].m_bIsMarked);
    Press(Title, &MenuInput::m_KeyUp);
    Press(Title, &MenuInput::m_KeyDecide);
    CHECK(View.m_Rows[0].m_bIsMarked && View.m_Settings->m_Difficulty == 1);
    Press(Title, &MenuInput::m_KeyCancel);
    CHECK(View.Answer(true) == kSaveChanges);
    Title.Update({}, kFrame);
    CHECK(View.m_Settings->m_Difficulty == 0);
    Title.Update({}, kFrame);
    CHECK(View.Answer(true) == kAutoBattle);
    Title.Update({}, kFrame);
    CHECK(View.m_Shown.m_Which == OptionPage::AutoBattle && View.m_Settings->m_HasAutoBattle == 0);
    Press(Title, &MenuInput::m_KeyCancel);
    View.Answer(true);
    Title.Update({}, kFrame);
    Title.Update({}, kFrame);
    CHECK(View.m_Settings->m_HasAutoBattle == 1 && View.m_Shown.m_bIsFirst);
    Press(Title, &MenuInput::m_KeyCancel);
    Title.Update({}, kFrame);
    CHECK(Title.IsDone() && Title.GetResult() == Menu::Result::None);

    // From the title there is nothing to load and no way to the title: these rows are grey, and nothing comes of them.
    Menu Again(View, false, {});
    Again.Start();
    Press(Again, &MenuInput::m_KeyDecide);
    Press(Again, &MenuInput::m_KeyUp);
    Press(Again, &MenuInput::m_KeyDecide);
    CHECK(View.m_Shown.m_Which == OptionPage::Others && View.m_Rows[0].m_bIsUsable);
    CHECK(!View.m_Rows[1].m_bIsUsable && !View.m_Rows[2].m_bIsUsable && View.m_Rows[3].m_bIsUsable);
    Press(Again, &MenuInput::m_KeyDown);
    Press(Again, &MenuInput::m_KeyDecide);
    CHECK(View.m_Window == 0 && !Again.IsDone());

    // Our own row is the last of the settings of the game, over the empty line, "apply" and "default". It is off, and counts with "apply".
    FakeOptionView OwnView;
    Menu Own(OwnView, true, {});
    Own.Start();
    Press(Own, &MenuInput::m_KeyDown);
    Press(Own, &MenuInput::m_KeyDecide);
    CHECK(OwnView.m_Shown.m_Which == OptionPage::Game && OwnView.m_Rows.size() > 4);
    const size_t OwnRow = OwnView.m_Rows.size() - 4;
    CHECK(OwnView.m_Rows[OwnRow].m_NameText == OptionText_FriendlyFire && OwnView.m_Rows[OwnRow].m_Value == 6750100);
    Press(Own, &MenuInput::m_KeyUp, 3);
    Press(Own, &MenuInput::m_KeyRight);
    CHECK(OwnView.m_Rows[OwnRow].m_Value == 6750000 && OwnView.m_Settings->m_StrikesAll == 0);
    Press(Own, &MenuInput::m_KeyDown);
    Press(Own, &MenuInput::m_KeyDecide);
    CHECK(OwnView.m_Stored == 1 && OwnView.m_Settings->m_StrikesAll == OptionValue_StrikesAll);

    // The home begins with the settings and leads to the title.
    FakeOptionView HomeView;
    Menu Home(HomeView, true, {});
    Home.Start();
    CHECK(!HomeView.m_Shown.m_bIsFirst);
    Press(Home, &MenuInput::m_KeyUp);
    Press(Home, &MenuInput::m_KeyDecide);
    CHECK(HomeView.m_Shown.m_Which == OptionPage::Others);
    CHECK(HomeView.m_Rows[1].m_bIsUsable && HomeView.m_Rows[2].m_bIsUsable);
    Press(Home, &MenuInput::m_KeyDown, 2);
    Press(Home, &MenuInput::m_KeyDecide);
    CHECK(HomeView.Answer(true) == kToTitle);
    Home.Update({}, kFrame);
    Home.Update({}, kFrame);
    CHECK(Home.IsDone() && Home.GetResult() == Menu::Result::Title);
}

static void TestGameOver(void)
{
    using Menu = GameOverRootSequence;

    static constexpr float kFrame = 1.0f / 60.0f;
    static constexpr int32_t kHalfSecond = 30;

    const auto Press = [](Menu& Pressed, uint8_t MenuInput::*Button)
    {
        MenuInput Input;
        Input.m_bIsActive = true;
        Input.*Button = BUTTON_PRESSED | BUTTON_HELD;
        Pressed.Update(Input, kFrame);
        Pressed.Update({}, kFrame);
    };

    const auto Wait = [](Menu& Waiting, int32_t Frames)
    {
        for (int32_t Frame = 0; Frame < Frames; ++Frame)
        {
            Waiting.Update({}, kFrame);
        }
    };

    // Going on is chosen at first. Cancelling does nothing, and the answer comes when the picture is gone.
    FakeGameOverView FirstView;
    FirstView.m_bCanGo = false;
    Menu First(FirstView);
    CHECK(First.GetResult() == Menu::Result::None && !First.IsChoosing());
    First.Start();
    CHECK(FirstView.m_Chosen == 0 && First.IsChoosing());
    Press(First, &MenuInput::m_PadCancel);
    CHECK(First.IsChoosing());
    Press(First, &MenuInput::m_PadDecide);
    CHECK(FirstView.m_Entered == 0 && !FirstView.m_bIsQuestionOpen && !FirstView.m_bIsClosed);
    Wait(First, kHalfSecond);
    CHECK(FirstView.m_bIsClosed && First.GetResult() == Menu::Result::None);
    FirstView.m_bCanGo = true;
    Wait(First, 1);
    CHECK(First.GetResult() == Menu::Result::Again);

    // Leaving is asked about. No leads back to the buttons.
    FakeGameOverView SecondView;
    Menu Second(SecondView);
    Second.Start();
    Press(Second, &MenuInput::m_KeyDown); // the buttons stand side by side
    CHECK(SecondView.m_Chosen == 0 && SecondView.m_Sounds.empty());
    Press(Second, &MenuInput::m_KeyRight);
    CHECK(SecondView.m_Chosen == 1 && (SecondView.m_Sounds == std::vector<GameOverSound>{ GameOverSound::Cursor }));
    Press(Second, &MenuInput::m_KeyDecide);
    CHECK(SecondView.m_bIsQuestionOpen && SecondView.m_Entered == -1);
    SecondView.m_bIsQuestionOpen = false;
    Wait(Second, 1);
    CHECK(Second.IsChoosing());
    Press(Second, &MenuInput::m_KeyDecide);
    SecondView.m_bSaysYes = true;
    SecondView.m_bIsQuestionOpen = false;
    Wait(Second, kHalfSecond + 3);
    CHECK(SecondView.m_Entered == 1 && Second.GetResult() == Menu::Result::Title);

    // The mouse chooses and takes the button that is under it.
    FakeGameOverView ThirdView;
    Menu Third(ThirdView);
    Third.Start();
    MenuInput Mouse;
    Mouse.m_bIsActive = true;
    Mouse.m_bHasMouseMoved = true;
    Mouse.m_MouseY = 1.0f;
    Mouse.m_MouseLeft = BUTTON_PRESSED;
    Third.Update(Mouse, kFrame);
    CHECK(ThirdView.m_Chosen == 1 && ThirdView.m_bIsQuestionOpen);
}

/** @brief A mail box can be used on its map once the script says so, by whoever stands before it and looks at it. */
static void TestFlagPoints(void)
{
    static constexpr float kFrame = 1.0f / 60.0f;

    FlagPoint Box = {};
    Box.m_Number = 13001;
    Box.m_NameText = 7;
    strcpy_s(Box.m_Map, "a_map_01");
    Box.m_Place[0] = 10.0f;
    Box.m_PlayerPlace[0] = 10.0f;
    Box.m_PlayerPlace[2] = -1.0f;
    Box.m_AngleDegrees = 90.0f;
    FlagPoint Elsewhere = Box;
    Elsewhere.m_Number = 13002;
    strcpy_s(Elsewhere.m_Map, "a_map_02");
    FlagPoint Boat = Box;
    Boat.m_Number = 1;
    Boat.m_Kind = 1;
    const FlagPoint Points[] = { Box, Elsewhere, Boat };

    FlagPoints Boxes;
    ActionTargets& Targets = ActionTargets::GetInstance();
    Targets.Clear();
    Boxes.SetPoints(Points);
    Boxes.BeginMap("A_MAP_01");

    // The box looks to the right, so the player stands there and looks to the left. The turn is 90 degrees about the vertical axis.
    const std::optional<tp::K_MATH::CMatrix> Start = Boxes.FindPlayerPlace(13001);
    CHECK(Start && fabsf(Start->GetColumn(2).m_X - 1.0f) < 1.0e-5f && Start->GetColumn(3).m_X == 10.0f && Start->GetColumn(3).m_Z == -1.0f);
    CHECK(!Boxes.FindPlayerPlace(1) && !Boxes.FindPlayerPlace(13009) && Boxes.Find(1) != nullptr);

    tp::K_MATH::CMatrix Player = tp::K_MATH::MakeRotationY(std::numbers::pi_v<float> / 2.0f);
    Player.SetColumn(tp::K_MATH::kTranslationColumn, { 9.0f, 0.0f, 0.0f });
    const auto FindAt = [&](const tp::K_MATH::CMatrix& Place)
    {
        Targets.Update(&Place, 0.0f, false);
        return Boxes.FindUsable();
    };

    CHECK(!FindAt(Player));
    Boxes.SetActive(13002, true);
    CHECK(!FindAt(Player));
    Boxes.SetActive(13001, true);
    CHECK(FindAt(Player) == 13001 && Targets.GetTargets().size() == 1);
    Boxes.SetActive(13001, true); // twice is once
    CHECK(Targets.GetTargets().size() == 1 && Targets.GetTargets()[0].m_Id == 43000);

    tp::K_MATH::CMatrix Away = tp::K_MATH::MakeRotationY(-std::numbers::pi_v<float> / 2.0f);
    Away.SetColumn(tp::K_MATH::kTranslationColumn, { 9.0f, 0.0f, 0.0f });
    CHECK(!FindAt(Away));
    Away = Player;
    Away.SetColumn(tp::K_MATH::kTranslationColumn, { 8.0f, 0.0f, 0.0f });
    CHECK(!FindAt(Away));

    // After it was used it rests for 1.2 seconds.
    Boxes.Rest();
    CHECK(!FindAt(Player));
    static constexpr int32_t kRestFrames = 73;

    for (int32_t Frame = 0; Frame < kRestFrames; ++Frame)
    {
        Boxes.Update(kFrame);
    }

    CHECK(FindAt(Player) == 13001);
    Boxes.SetActive(13001, false);
    CHECK(!FindAt(Player) && Targets.GetTargets().empty());
    Boxes.SetActive(13001, true);
    Boxes.EndMap();
    CHECK(!FindAt(Player) && Targets.GetTargets().empty());

    // For the signs on the maps it does not matter what the scripts say, nor which part of the story it is.
    CHECK(!Boxes.HasPlaceHere(FlagPoint::kSavePoint));

    for (const char* const pMap : { "A_MAP_01", "b_map_01", "a_map_21" })
    {
        Boxes.BeginMap(pMap);
        CHECK(Boxes.HasPlaceHere(FlagPoint::kSavePoint) && Boxes.HasPlaceHere(Boat.m_Kind) && !Boxes.HasPlaceHere(FlagPoint::kPort));
    }

    for (const char* const pMap : { "a_map_03", "a_mop_01", "a_map_001", "" })
    {
        Boxes.BeginMap(pMap);
        CHECK(!Boxes.HasPlaceHere(FlagPoint::kSavePoint));
    }
}

/** @brief On the way to ending E there is no new game, and a message says so. */
static void TestTitleLocked(void)
{
    using Title = TitleMenuRootSequence;

    TitleSaveInfo Saves;
    Saves.m_bHasSave = true;
    Saves.m_bIsNewGameLocked = true;
    TitleBench Bench(TextLanguage::English, Saves);
    Bench.GoToMainMenu();
    Bench.Press(&MenuInput::m_PadUp);
    Bench.Press(&MenuInput::m_PadDecide);
    CHECK((Bench.m_View.m_Messages == std::vector<TitleMessage>{ TitleMessage::NewGameLocked }));
    CHECK(Bench.m_Title.GetState() == Title::State::MainMenu);

    Bench.m_View.m_bIsMessageOpen = true;
    Bench.Press(&MenuInput::m_PadDown);
    CHECK(Bench.m_Title.GetSelection() == 0);
    Bench.m_View.m_bIsMessageOpen = false;
    Bench.Press(&MenuInput::m_PadDown);
    CHECK(Bench.m_Title.GetSelection() == 1);
}

static void TestTitleRepeat(void)
{
    TitleBench Bench(TextLanguage::English);
    Bench.GoToMainMenu();

    MenuInput Input;
    Input.m_bIsActive = true;
    Input.m_PadDown = BUTTON_PRESSED | BUTTON_HELD;
    Bench.Step(Input);
    Input.m_PadDown = BUTTON_HELD;

    // 13 frames of 16 ms pass 0.2 seconds, then 6 frames pass 0.09.
    static constexpr int32_t kFirstFrames = 13;
    static constexpr int32_t kNextFrames = 6;

    for (int32_t Frame = 0; Frame < kFirstFrames - 1; ++Frame)
    {
        Bench.Step(Input);
    }

    CHECK(Bench.m_View.m_Sounds.size() == 1);

    for (int32_t Frame = 0; Frame < 1 + 3 * kNextFrames; ++Frame)
    {
        Bench.Step(Input);
    }

    CHECK(Bench.m_View.m_Sounds.size() == 5);

    // The mouse only counts when it moves, and nothing counts in a window that is not active.
    MenuInput Mouse;
    Mouse.m_bIsActive = true;
    Mouse.m_MouseY = 2.0f;
    Bench.Step(Mouse);
    CHECK(Bench.m_Title.GetSelection() == 0);
    Mouse.m_bHasMouseMoved = true;
    Bench.Step(Mouse);
    CHECK(Bench.m_Title.GetSelection() == 2);
    Mouse.m_bIsActive = false;
    Mouse.m_MouseY = 0.0f;
    Bench.Step(Mouse);
    CHECK(Bench.m_Title.GetSelection() == 2);
}

static void TestInput(void)
{
    using tp::hid::KeyCode;

    // Every number is given once, but for the many virtual keys the engine does not know.
    std::set<KeyCode> Codes;
    int32_t Known = 0;

    for (uint32_t VirtualKey = 0; VirtualKey < tp::hid::kKeyCount; ++VirtualKey)
    {
        const KeyCode Code = tp::hid::GetKeyCode(VirtualKey);
        Known += Code != KeyCode::None ? 1 : 0;
        Codes.insert(Code);
    }

    CHECK(Known == static_cast<int32_t>(tp::hid::kLastKeyCode));
    CHECK(Codes.size() == tp::hid::kLastKeyCode + 1);
    CHECK(tp::hid::GetKeyCode('W') == KeyCode::W && tp::hid::GetKeyCode(VK_RETURN) == KeyCode::Enter);

    InputManager Manager;
    tp::hid::Keyboard::KeySet Keys;
    tp::hid::MouseRawState Mouse;
    std::array<tp::hid::PadRawState, tp::hid::kPadCount> Pads;
    const MenuInput& Input = Manager.GetMenuInput();

    // A key held while the window becomes active is not pressed.
    Keys.set(static_cast<size_t>(KeyCode::Enter));
    Manager.Update(Keys, Mouse, Pads, false);
    Manager.Update(Keys, Mouse, Pads, true);
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Input.m_bIsActive && Input.m_KeyDecide == BUTTON_HELD && !Input.IsDecidePressed() && !Input.m_bHasAnyButton);

    Keys.reset();
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Input.m_KeyDecide == BUTTON_RELEASED);
    Keys.set(static_cast<size_t>(KeyCode::Escape));
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Input.IsCancelPressed() && Input.m_bHasAnyButton && !Input.m_bHasAnyPadButton);

    // The second pad takes over with its first button. Its stick points up more than right.
    static constexpr int32_t kFarOut = 30000;
    static constexpr int32_t kInDeadZone = 7000;
    Pads[1].m_bIsConnected = true;
    Pads[1].m_Buttons = tp::hid::PAD_A;
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Input.IsDecidePressed() && Input.m_bHasAnyPadButton);

    Pads[1].m_Buttons = 0;
    Pads[1].m_LeftStickY = kInDeadZone;
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Input.m_StickUp == 0);
    Pads[1].m_LeftStickX = kFarOut - 1;
    Pads[1].m_LeftStickY = kFarOut;
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Input.m_StickUp == (BUTTON_PRESSED | BUTTON_HELD) && Input.m_StickDown == 0 && !Input.m_bHasAnyButton);

    // The settings of the save: B decides, and other keys for walking.
    InputBindings Bindings;
    Bindings.SetKey(InputKey::Left, KeyCode::Home);
    Manager.SetDecidesWithA(false);
    Manager.SetBindings(Bindings);
    Keys.reset();
    Keys.set(static_cast<size_t>(KeyCode::Home));
    Keys.set(static_cast<size_t>(KeyCode::D));
    Pads[1].m_Buttons = tp::hid::PAD_B | tp::hid::PAD_START | tp::hid::PAD_RIGHT;
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Input.IsDecidePressed() && !Input.IsCancelPressed() && Input.IsStartPressed());
    CHECK(Input.m_PadRight == (BUTTON_PRESSED | BUTTON_HELD) && Input.m_PadLeft == 0);
    CHECK((Input.m_KeyWalkLeft & BUTTON_PRESSED) != 0 && (Input.m_KeyWalkRight & BUTTON_PRESSED) != 0 && Input.m_KeyLeft == 0);

    // The player's own buttons: here magic 1 lies on the pad's cross and on no key, and nothing opens the home menu.
    std::array<uint8_t, InputBindings::kActions> PadButtons;
    std::array<uint8_t, InputBindings::kActions> ActionKeys;
    std::array<uint8_t, InputBindings::kKeys> OtherKeys;
    PadButtons.fill(InputBindings::kNothing);
    ActionKeys.fill(InputBindings::kNothing);
    OtherKeys.fill(InputBindings::kNothing);
    PadButtons[static_cast<size_t>(InputAction::Magic1)] = 3; // to the right
    ActionKeys[static_cast<size_t>(InputAction::Jump)] = static_cast<uint8_t>(KeyCode::D);
    Pads[1].m_Buttons = 0;
    Keys.reset();
    Manager.Update(Keys, Mouse, Pads, true);
    Manager.SetBindings(InputBindings(PadButtons, ActionKeys, OtherKeys));
    Pads[1].m_Buttons = tp::hid::PAD_START | tp::hid::PAD_RIGHT;
    Keys.set(static_cast<size_t>(KeyCode::D));
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Input.m_Magic[0] == (BUTTON_PRESSED | BUTTON_HELD) && Input.m_Magic[1] == 0 && Input.m_Menu == 0);
    CHECK(Manager.GetPlayerInput().m_bJumpPressed && Input.m_KeyWalkRight == 0);
    Manager.SetBindings(InputBindings());

    // Ours, and in two bytes that are 0 in every file of the game: changing over to who goes along.
    static constexpr uint8_t kG = static_cast<uint8_t>(tp::hid::KeyCode::A) + ('G' - 'A');
    InputBindings Switching;
    CHECK(static_cast<uint8_t>(Switching.GetSwitchKey()) == kG && Switching.GetSwitchButton() == tp::hid::PAD_LEFT_THUMB);
    Switching.SetSwitch(InputBindings::StoreSwitchButton(0), InputBindings::StoreSwitchKey(kG + 1));
    CHECK(static_cast<uint8_t>(Switching.GetSwitchKey()) == kG + 1 && Switching.GetSwitchButton() == tp::hid::PAD_UP);
    Switching.SetSwitch(InputBindings::StoreSwitchButton(InputBindings::kNothing), InputBindings::StoreSwitchKey(InputBindings::kNothing));
    CHECK(Switching.GetSwitchKey() == tp::hid::KeyCode::None && Switching.GetSwitchButton() == 0);

    for (uint8_t Button = 0; Button < 16; ++Button)
    {
        CHECK(InputBindings::ReadSwitchButton(InputBindings::StoreSwitchButton(Button)) == Button);
    }

    // An action of the game's that has the same key keeps it.
    Switching.SetKey(InputKey::LastTarget, static_cast<tp::hid::KeyCode>(kG));
    Switching.SetSwitch(0, 0);
    CHECK(Switching.GetSwitchKey() == tp::hid::KeyCode::None && Switching.GetSwitchButton() == tp::hid::PAD_LEFT_THUMB);
    Manager.SetDecidesWithA(true);

    // Nothing counts without the window.
    Pads[1].m_Buttons = tp::hid::PAD_B;
    Manager.Update(Keys, Mouse, Pads, false);
    CHECK(!Input.m_bIsActive && !Input.IsCancelPressed() && !Input.m_bHasAnyButton);
}

/** @brief When the pointer belongs to the game: 0x1403D3F20 and 0x1403D3410. */
static void TestHeldPointer(void)
{
    using tp::hid::KeyCode;

    static constexpr int32_t kWay = 25;

    InputManager Manager;
    tp::hid::Keyboard::KeySet Keys;
    tp::hid::MouseRawState Mouse;
    std::array<tp::hid::PadRawState, tp::hid::kPadCount> Pads;

    // Not without a mouse, and not while nothing is played.
    Manager.Update(Keys, Mouse, Pads, true);
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(!Manager.ChooseHoldsPointer(true));

    Mouse.m_bIsValid = true;
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Manager.ChooseHoldsPointer(true) && !Manager.ChooseHoldsPointer(false));

    // A mouse that is only moved keeps its pointer, until a key is used. As long as it is free it does not turn the camera.
    Mouse.m_MovedX = kWay;
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(!Manager.ChooseHoldsPointer(true) && Manager.GetPlayerInput().m_LookMouse.m_X == 0.0f);

    Mouse.m_MovedX = 0;
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(!Manager.ChooseHoldsPointer(true));

    Keys.set(static_cast<size_t>(KeyCode::W));
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Manager.ChooseHoldsPointer(true));

    // The pad frees it, a button of the mouse takes it again, and another window has it for itself.
    Keys.reset();
    Pads[0].m_bIsConnected = true;
    Pads[0].m_Buttons = tp::hid::PAD_A;
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(!Manager.ChooseHoldsPointer(true));

    Pads[0].m_Buttons = 0;
    Mouse.m_Held = tp::hid::MOUSE_LEFT;
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Manager.ChooseHoldsPointer(true));

    Manager.Update(Keys, Mouse, Pads, false);
    CHECK(!Manager.ChooseHoldsPointer(true));
}

/** @brief Locking on: the right stick, the End key and the middle button of the mouse, each by itself and none of them a blow. */
static void TestLockOnButtons(void)
{
    static constexpr uint32_t kLockOn = 1u << static_cast<uint32_t>(FightButton::LockOn);

    InputManager Manager;
    tp::hid::Keyboard::KeySet Keys;
    tp::hid::MouseRawState Mouse;
    std::array<tp::hid::PadRawState, tp::hid::kPadCount> Pads;

    const auto GetHeld = [&](void)
    {
        Manager.Update(Keys, Mouse, Pads, true);

        return static_cast<uint32_t>(Manager.GetPlayerInput().m_FightHeld);
    };

    Mouse.m_bIsValid = true;
    Pads[0].m_bIsConnected = true;
    GetHeld();
    CHECK(GetHeld() == 0);

    Mouse.m_Held = tp::hid::MOUSE_MIDDLE;
    CHECK(GetHeld() == kLockOn);

    Mouse.m_Held = 0;
    CHECK(GetHeld() == 0);

    Keys.set(static_cast<size_t>(tp::hid::KeyCode::End));
    CHECK(GetHeld() == kLockOn);

    Keys.reset();
    Pads[0].m_Buttons = tp::hid::PAD_RIGHT_THUMB;
    CHECK(GetHeld() == kLockOn);
}

/** @brief A font document with a wide, a narrow and an empty glyph, for a size of 10, as a PACK would hold it. */
static std::vector<uint8_t> MakeFontDocument(void)
{
    using namespace tp::tanda;

    struct Document
    {
        int32_t m_Header[5];
        int32_t m_Param[11];
        FontGlyph m_Glyphs[3];
        int32_t m_Texture[3];
        char m_Name[4];
    };

    static constexpr FontGlyph kGlyphs[] = {
        { ' ', 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 5.0f, 0, 0, 0, 0, 0, 0 },
        { 'A', 0.0f, 0.0f, 0.5f, 0.5f, 1.0f, -8.0f, 10.0f, 8, 8, 0, 2, 0, 0 },
        { 0xA9, 0.5f, 0.0f, 1.0f, 0.5f, -1.0f, -8.0f, 20.0f, 18, 8, 0, 3, 1, 0 },
    };

    // The pointers count from where they are themselves.
    const auto Distance = [](size_t From, size_t To) { return static_cast<int32_t>(To) - static_cast<int32_t>(From); };
    const float Metrics[] = { 8.0f, -2.0f, 20.0f, 6.0f, 4.0f };

    Document Font = {};
    memcpy(&Font.m_Header[0], tp::xon::kBxonMagic, sizeof(tp::xon::kBxonMagic));
    Font.m_Header[1] = static_cast<int32_t>(tp::xon::kBxonVersion);
    Font.m_Header[2] = static_cast<int32_t>(tpTandaFontSdfParam::kTypeId);
    Font.m_Header[3] = Distance(12, offsetof(Document, m_Name));
    Font.m_Header[4] = Distance(16, offsetof(Document, m_Param));

    const size_t Param = offsetof(Document, m_Param);
    memcpy(&Font.m_Param[1], Metrics, sizeof(Metrics));
    Font.m_Param[6] = 10;
    Font.m_Param[7] = static_cast<int32_t>(std::size(kGlyphs));
    Font.m_Param[8] = Distance(Param + 32, offsetof(Document, m_Glyphs));
    Font.m_Param[9] = 1;
    Font.m_Param[10] = Distance(Param + 40, offsetof(Document, m_Texture));
    memcpy(Font.m_Glyphs, kGlyphs, sizeof(kGlyphs));
    Font.m_Texture[1] = Distance(offsetof(Document, m_Texture) + 4, offsetof(Document, m_Name));
    memcpy(Font.m_Name, "tex", sizeof(Font.m_Name));

    const uint8_t* Bytes = reinterpret_cast<const uint8_t*>(&Font);

    return std::vector<uint8_t>(Bytes, Bytes + sizeof(Font));
}

static void TestFont(void)
{
    using namespace tp::tanda;

    std::string_view Text = "A\xC2\xA9\xE3\x81\x82\xF0\x9F\x8E\xAE\xC2";
    CHECK(TakeCharacter(Text) == 'A');
    CHECK(TakeCharacter(Text) == 0xA9);
    CHECK(TakeCharacter(Text) == 0x3042);
    CHECK(TakeCharacter(Text) == 0x1F3AE);
    CHECK(TakeCharacter(Text) == 0xFFFD && Text.empty()); // cut off in the middle

    const std::vector<uint8_t> Document = MakeFontDocument();
    ResFontSdf Font;
    Font.SetHeader(tp::fnd::HashTextPtr("font.bfnt"), Document);
    Font.Init();
    CHECK(Font.FindGlyph('A') != nullptr && Font.FindGlyph('B') == nullptr && Font.FindGlyph(0xFFFFFFFF) == nullptr);

    // Twice the font's size: "A (c)" is 2 * (10 + 5 + 20) wide, less what the first letter would be away from the edge.
    TextSource Style = {};
    Style.m_Size = 20;
    Style.m_ScaleX = 1.0f;
    Style.m_ScaleY = 1.0f;
    Style.m_BoxX = -100.0f;
    Style.m_BoxY = 7.0f;
    Style.m_BoxWidth = 200.0f;
    Style.m_BoxHeight = 50.0f;
    Style.m_bHasBox = true;

    std::vector<Letter> Letters = LayOutText("A B\xC2\xA9", Style, Font);
    CHECK(Letters.size() == 2); // the space has no picture, the font no B
    CHECK(Letters[0].m_Left == -100.0f && Letters[0].m_Right == -84.0f);
    CHECK(Letters[0].m_Top == 7.0f + 2 * (6.0f - 8.0f) && Letters[0].m_Bottom == Letters[0].m_Top + 16.0f);
    CHECK(Letters[1].m_Left == -100.0f + 2 * (-1.0f + 15.0f - 1.0f));

    Style.m_AlignX = TextAlignX::Center;
    Letters = LayOutText("A \xC2\xA9", Style, Font);
    CHECK(Letters[0].m_Left == -34.0f);

    Style.m_AlignX = TextAlignX::Right;
    Style.m_AlignY = TextAlignY::Bottom;
    Style.m_LineHeight = 25;
    Letters = LayOutText("A\r\nA", Style, Font);
    CHECK(Letters.size() == 2 && Letters[0].m_Left == 82.0f && Letters[1].m_Left == 82.0f);
    CHECK(Letters[0].m_Top == 7.0f && Letters[1].m_Top == 32.0f);
}

/** @brief The soft letters below a text: a shadow and a glow whose edges can be worked out by hand, for an outline of one pixel. */
static void TestSoftLetters(void)
{
    using namespace tp::tanda;

    struct Document
    {
        Layer m_Layer = {};
        TextSource m_Source = {}; // has to follow the layer
        tp::fnd::RelPtr<uint32_t> m_Effects[2] = {};
        DropShadow m_Shadow = {};
        OuterGlow m_Glow = {};
        ModeKey m_Mode = {};
        ColorKey m_Color = {};
        ScalarKey m_Strength = {};
        ScalarKey m_Nothing = {};
        ScalarKey m_Half = {};
        ScalarKey m_Size = {};
        ScalarKey m_Distance = {};
        ScalarKey m_Angle = {};
    } Data;

    const auto SetTable = [](auto& Track, const auto& First, uint32_t Count = 1)
    {
        Track.m_Count = Count;
        SetRelPtr(Track.m_First, &First);
    };

    Data.m_Layer.m_Type = LayerType::Text;
    Data.m_Source.m_Size = 20;
    Data.m_Source.m_OutlineWidth = 1;
    Data.m_Shadow.m_Type = EffectType::DropShadow;
    Data.m_Glow.m_Type = EffectType::OuterGlow;
    Data.m_Color.m_Value[1] = 0.5f;
    Data.m_Strength.m_Value = 0.75f;
    Data.m_Half.m_Value = 0.5f;
    Data.m_Size.m_Value = 1.0f;
    Data.m_Distance.m_Value = 2.0f;
    Data.m_Angle.m_Value = 120.0f;
    SetTable(Data.m_Layer.m_Effects, Data.m_Effects[0], 2);
    SetRelPtr(Data.m_Effects[0], &Data.m_Glow);
    SetRelPtr(Data.m_Effects[1], &Data.m_Shadow);

    const auto SetBoth = [&Data, &SetTable](auto& Effect, const ScalarKey& Spread)
    {
        SetTable(Effect.m_BlendMode, Data.m_Mode);
        SetTable(Effect.m_Color, Data.m_Color);
        SetTable(Effect.m_Strength, Data.m_Strength);
        SetTable(Effect.m_Spread, Spread);
        SetTable(Effect.m_Size, Data.m_Size);
    };

    SetBoth(Data.m_Shadow, Data.m_Nothing);
    SetBoth(Data.m_Glow, Data.m_Half);
    SetTable(Data.m_Shadow.m_Distance, Data.m_Distance);
    SetTable(Data.m_Shadow.m_Angle, Data.m_Angle);

    const std::vector<uint8_t> FontDocument = MakeFontDocument();
    ResFontSdf Font;
    Font.SetHeader(tp::fnd::HashTextPtr("font.bfnt"), FontDocument);
    Font.Init();

    const tp::res::ResourcePack Pack(tp::fnd::HashTextPtr("fonts"));
    TextNode Node(&Data.m_Layer, nullptr);
    Node.SetText("A", Font, Pack);

    // The distances reach over 4 pixels, of which the outline and the edge take 2.
    static constexpr float kNear = 1.0e-5f;
    const std::optional<TextNode::SoftLetters> Shadow = Node.GetShadow();
    CHECK(Shadow && Shadow->m_Strength == 0.75f && Shadow->m_Color[1] == 0.5f);
    CHECK(Shadow && std::abs(Shadow->m_Outside - 0.25f) < kNear && std::abs(Shadow->m_Inside - 0.7f) < kNear);

    // The light comes from the left above, so it falls to the right and down.
    CHECK(Shadow && std::abs(Shadow->m_Offset.m_X - 1.0f) < kNear && std::abs(Shadow->m_Offset.m_Y - std::sqrt(3.0f)) < kNear);

    const std::optional<TextNode::SoftLetters> Glow = Node.GetGlow();
    CHECK(Glow && std::abs(Glow->m_Outside - 0.25f) < kNear && std::abs(Glow->m_Inside - 0.359375f) < kNear && Glow->m_Offset.m_X == 0.0f);

    Node.SetColor(std::nullopt, std::array{ 1.0f, 0.0f, 0.0f });
    CHECK(Node.GetShadow()->m_Color[0] == 1.0f && Node.GetGlow()->m_Color[0] == 0.0f);
}

/** @brief The bytes of a value behind those that are there, as a bank has settings. */
template <typename T>
static void Append(std::vector<uint8_t>& Bytes, T Value)
{
    const auto* First = reinterpret_cast<const uint8_t*>(&Value);
    Bytes.insert(Bytes.end(), First, First + sizeof(T));
}

/** @brief What an effect makes of a click in every channel, one channel behind the other, until it says that it is over. */
struct EffectResponse
{
    static constexpr uint32_t kBlockLength = 1024;
    static constexpr uint32_t kChannelCount = 2;

    std::vector<float> m_Channels[kChannelCount];
    bool m_bEnded = false;

    void Run(CAkEffect& Effect, uint32_t BlockCount)
    {
        for (uint32_t Block = 0; Block < BlockCount && !m_bEnded; ++Block)
        {
            float* Channels[kChannelCount];

            for (uint32_t Channel = 0; Channel < kChannelCount; ++Channel)
            {
                m_Channels[Channel].resize(size_t{ Block + 1 } * kBlockLength);
                Channels[Channel] = m_Channels[Channel].data() + size_t{ Block } * kBlockLength;
                Channels[Channel][0] = Block == 0 ? 1.0f : 0.0f;
            }

            m_bEnded = !Effect.Execute(Channels, kBlockLength, Block == 0);
        }
    }

    /** @brief In decibels, of all channels, from a time on for a tenth of a second. */
    double GetLevel(double Seconds) const
    {
        const auto First = static_cast<size_t>(Seconds * kAkSampleRate);
        double Energy = 0.0;

        for (const std::vector<float>& Channel : m_Channels)
        {
            for (size_t Frame = First; Frame < std::min<size_t>(First + kAkSampleRate / 10, Channel.size()); ++Frame)
            {
                Energy += double{ Channel[Frame] } * Channel[Frame];
            }
        }

        return 10.0 * std::log10(Energy);
    }

    size_t GetFirstSound(size_t From) const
    {
        size_t Frame = From;

        while (Frame < m_Channels[0].size() && m_Channels[0][Frame] == 0.0f)
        {
            ++Frame;
        }

        return Frame;
    }
};

static std::vector<uint8_t> MakeMatrixReverb(float DecayTime, float HighFrequencyRatio, float DryDb, float WetDb, float PreDelay)
{
    std::vector<uint8_t> Bytes;
    Append(Bytes, DecayTime);
    Append(Bytes, HighFrequencyRatio);
    Append(Bytes, CAkFDNReverbFX::kLineCount);
    Append(Bytes, DryDb);
    Append(Bytes, WetDb);
    Append(Bytes, PreDelay);
    Append(Bytes, uint8_t{ 1 });
    Append(Bytes, uint32_t{ 0 });

    return Bytes;
}

/** @brief RoomVerb's 186 bytes, with ordinary values for all that the tests do not ask for. */
static std::vector<uint8_t> MakeRoomVerb(float DecayTime, float ReflectionsDb, float ReverbDb, float ReverbDelay, float RoomSize,
                                         uint32_t Pattern)
{
    static constexpr float kSilentDb = -96.0f;
    static constexpr float kFullWidth = 180.0f;
    static constexpr float kFullDiffusion = 100.0f;
    static constexpr uint32_t kUnitCount = 8;
    static constexpr std::array kToneFilters = { 0.0f, 100.0f, 1.0f, 0.0f, 1000.0f, 1.0f, 0.0f, 10000.0f, 1.0f };
    static constexpr std::array<uint32_t, 6> kToneChoices = { 0, 0, 0, 1, 0, 2 };
    static constexpr std::array kTunings = { 8.0f, 50.0f, 2.0f, 0.1f, 0.8f, 66.0f, 15.0f, 5.0f, 40.0f, 100.0f, 50.0f };

    std::vector<uint8_t> Bytes;
    Append(Bytes, DecayTime);
    Append(Bytes, 1.0f); // the high frequencies last as long as the low ones
    Append(Bytes, kFullDiffusion);
    Append(Bytes, kFullWidth);
    Append(Bytes, kToneFilters);

    for (const float Level : { 0.0f, 0.0f, 0.0f, 0.0f, kSilentDb, ReflectionsDb, ReverbDb })
    {
        Append(Bytes, Level);
    }

    Append(Bytes, uint8_t{ 1 });
    Append(Bytes, Pattern);
    Append(Bytes, ReverbDelay);
    Append(Bytes, RoomSize);

    for (const float Value : { 0.0f, 50.0f, 50.0f }) // between front and rear, density, shape
    {
        Append(Bytes, Value);
    }

    Append(Bytes, kUnitCount);
    Append(Bytes, uint8_t{ 0 });
    Append(Bytes, kToneChoices);
    Append(Bytes, 0.0f);
    Append(Bytes, 0.0f);
    Append(Bytes, kTunings);

    return Bytes;
}

/** @brief The first echoes of a room made for this, and the reverb behind them. */
static void TestRoomVerb(void)
{
    static constexpr float kSilentDb = -96.0f;
    static constexpr float kDecayTime = 1.0f;
    static constexpr uint32_t kBlockCount = 100;
    static constexpr uint32_t kNoPattern = 1;
    static constexpr float kTolerance = 0.001f;
    const auto IsClose = [](float Value, float Expected) { return std::abs(Value - Expected) < kTolerance; };

    // 10 ms are 480 frames. Echoes lie on every fourth frame, and the last one of all a step before its place, as in retail.
    static constexpr uint32_t kGrid = 4;
    AkERPatternMgr Patterns;
    CHECK(!Patterns.Load("no_such_program.exe") && Patterns.GetCount() == 0 && Patterns.Find(0) == nullptr);
    Patterns.Add({ { { 10.0f, 0.5f }, { 20.0f, -0.25f } }, { { 10.0f, 0.5f }, { 30.0f, 0.125f } } });

    CAkRoomVerbFX Echoes(Patterns);
    CHECK(!Echoes.SetParamsBlock({}));
    CHECK(Echoes.SetParamsBlock(MakeRoomVerb(kDecayTime, 0.0f, kSilentDb, 0.0f, 0.0f, 0)));
    Echoes.Init(EffectResponse::kChannelCount, kAkSampleRate);
    EffectResponse Response;
    Response.Run(Echoes, 3);

    // The same click in two channels is a click of twice the root of one half in the one that the room hears.
    const float Click = std::numbers::sqrt2_v<float>;
    const std::vector<float>& Left = Response.m_Channels[0];
    const std::vector<float>& Right = Response.m_Channels[1];
    CHECK(IsClose(Left[480], 0.5f * Click) && IsClose(Left[960], -0.25f * Click));
    CHECK(IsClose(Right[480], 0.5f * Click) && IsClose(Right[1440 - kGrid], 0.125f * Click));
    CHECK(std::count_if(Left.begin(), Left.end(), [](float Sample) { return std::abs(Sample) > kTolerance; }) == 2);
    CHECK(std::count_if(Right.begin(), Right.end(), [](float Sample) { return std::abs(Sample) > kTolerance; }) == 2);

    // A room of size 100 is twice as large.
    CAkRoomVerbFX Large(Patterns);
    CHECK(Large.SetParamsBlock(MakeRoomVerb(kDecayTime, 0.0f, kSilentDb, 0.0f, 100.0f, 0)));
    Large.Init(EffectResponse::kChannelCount, kAkSampleRate);
    EffectResponse LargeResponse;
    LargeResponse.Run(Large, 3);
    CHECK(IsClose(LargeResponse.m_Channels[0][960], 0.5f * Click));
    CHECK(IsClose(LargeResponse.m_Channels[1][2880 - kGrid], 0.125f * Click));

    // The reverb alone: silent for its delay, 30 dB less after half the decay time, over after the delay and the decay time.
    static constexpr float kReverbDelay = 100.0f;
    static constexpr uint32_t kDelayFrames = 4800;
    CAkRoomVerbFX Reverb(Patterns);
    CHECK(Reverb.SetParamsBlock(MakeRoomVerb(kDecayTime, kSilentDb, 0.0f, kReverbDelay, 0.0f, kNoPattern)));
    Reverb.Init(EffectResponse::kChannelCount, kAkSampleRate);
    EffectResponse ReverbResponse;
    ReverbResponse.Run(Reverb, kBlockCount);
    CHECK(ReverbResponse.GetFirstSound(1) >= kDelayFrames);
    CHECK(std::abs(ReverbResponse.GetLevel(0.4) - ReverbResponse.GetLevel(0.4 + kDecayTime / 2) - 30.0) < 1.5);

    const uint32_t TailFrames = kDelayFrames + static_cast<uint32_t>(kDecayTime * kAkSampleRate);
    CHECK(ReverbResponse.m_bEnded);
    CHECK(ReverbResponse.m_Channels[0].size() / EffectResponse::kBlockLength == 1 + TailFrames / EffectResponse::kBlockLength + 1);
}

/** @brief Both reverbs with every number of channels that a bus can have: something comes out of each, and nothing without bounds. */
static void TestReverbChannels(void)
{
    static constexpr uint32_t kMaxChannelCount = 8;
    static constexpr uint32_t kBlockLength = 1024;
    static constexpr uint32_t kBlockCount = 20;

    AkERPatternMgr Patterns;
    Patterns.Add({ { { 10.0f, 0.5f } }, { { 12.0f, 0.5f } } });

    for (uint32_t ChannelCount = 1; ChannelCount <= kMaxChannelCount; ++ChannelCount)
    {
        std::unique_ptr<CAkEffect> Effects[] = { std::make_unique<CAkFDNReverbFX>(), std::make_unique<CAkRoomVerbFX>(Patterns) };
        CHECK(Effects[0]->SetParamsBlock(MakeMatrixReverb(1.0f, 2.0f, -96.0f, -6.0f, 0.01f)));
        CHECK(Effects[1]->SetParamsBlock(MakeRoomVerb(1.0f, -6.0f, -6.0f, 10.0f, 0.0f, 0)));

        for (const std::unique_ptr<CAkEffect>& Effect : Effects)
        {
            Effect->Init(ChannelCount, kAkSampleRate);
            std::vector<float> Loudest(ChannelCount);

            for (uint32_t Block = 0; Block < kBlockCount; ++Block)
            {
                std::vector<float> Samples(size_t{ ChannelCount } * kBlockLength);
                std::vector<float*> Channels;

                for (uint32_t Channel = 0; Channel < ChannelCount; ++Channel)
                {
                    Channels.push_back(Samples.data() + size_t{ Channel } * kBlockLength);
                    Channels[Channel][0] = Block == 0 ? 1.0f : 0.0f;
                }

                CHECK(Effect->Execute(Channels, kBlockLength, true));

                for (size_t Index = 0; Index < Samples.size(); ++Index)
                {
                    float& Peak = Loudest[Index / kBlockLength];
                    Peak = std::isfinite(Samples[Index]) ? std::max(Peak, std::abs(Samples[Index])) : INFINITY;
                }
            }

            // The Matrix Reverb adds the channels up as they are, so the same click in all of them counts that often.
            const auto Bound = static_cast<float>(ChannelCount);
            CHECK(std::all_of(Loudest.begin(), Loudest.end(), [Bound](float Peak) { return Peak > 0.001f && Peak < Bound; }));
        }
    }
}

/** @brief What reverbs must do whatever their inside: begin when they should, die away in the time that was asked for, and end. */
static void TestReverbs(void)
{
    static constexpr float kDecayTime = 1.0f;
    static constexpr float kPreDelay = 0.1f;
    static constexpr float kSilentDb = -96.0f;
    static constexpr uint32_t kBlockCount = 100;

    CAkFDNReverbFX Matrix;
    CHECK(!Matrix.SetParamsBlock({}));
    CHECK(Matrix.SetParamsBlock(MakeMatrixReverb(kDecayTime, 1.0f, kSilentDb, -6.0f, kPreDelay)));
    Matrix.Init(EffectResponse::kChannelCount, kAkSampleRate);
    EffectResponse Response;
    Response.Run(Matrix, kBlockCount);

    // The lines' lengths have no common divisor, and the first echo comes out of the shortest one, behind the delay of the whole.
    uint32_t DivisibleCount = 0;

    for (const uint32_t Length : Matrix.GetLineLengths())
    {
        for (uint32_t Divisor = 2; Divisor * Divisor <= Length; ++Divisor)
        {
            DivisibleCount += Length % Divisor == 0 ? 1 : 0;
        }
    }

    CHECK(DivisibleCount == 0 && std::is_sorted(Matrix.GetLineLengths().begin(), Matrix.GetLineLengths().end()));
    CHECK(Response.GetFirstSound(1) == static_cast<size_t>(kPreDelay * kAkSampleRate) + Matrix.GetLineLengths()[0]);

    // 60 dB in the decay time are 30 dB in half of it. The end comes that time after the input's, to the block.
    CHECK(std::abs(Response.GetLevel(0.2) - Response.GetLevel(0.2 + kDecayTime / 2) - 30.0) < 1.5);
    CHECK(Response.m_bEnded && Response.m_Channels[0].size() / EffectResponse::kBlockLength == 1 + kAkSampleRate / 1024 + 1);

    // A ratio of the decay times above 1 takes the high frequencies away sooner, so less is left later.
    CAkFDNReverbFX Dull;
    CHECK(Dull.SetParamsBlock(MakeMatrixReverb(kDecayTime, 4.0f, kSilentDb, -6.0f, kPreDelay)));
    Dull.Init(EffectResponse::kChannelCount, kAkSampleRate);
    EffectResponse DullResponse;
    DullResponse.Run(Dull, kBlockCount);
    CHECK(DullResponse.GetLevel(0.2) - DullResponse.GetLevel(0.7) > 33.0);

    // Without the reverb's own sound the input comes through at its level.
    CAkFDNReverbFX Dry;
    CHECK(Dry.SetParamsBlock(MakeMatrixReverb(kDecayTime, 1.0f, -20.0f, kSilentDb, kPreDelay)));
    Dry.Init(EffectResponse::kChannelCount, kAkSampleRate);
    EffectResponse DryResponse;
    DryResponse.Run(Dry, 1);
    CHECK(std::abs(DryResponse.m_Channels[1][0] - 0.1f) < 0.0001f);
}

/** @brief The settings of an effect as a bank has them: the values one after the other. */
template <typename... T>
static std::vector<uint8_t> MakeEffectSettings(T... Values)
{
    std::vector<uint8_t> Bytes;

    const auto Append = [&Bytes](const auto& Value)
    {
        const auto* const First = reinterpret_cast<const uint8_t*>(&Value);
        Bytes.insert(Bytes.end(), First, First + sizeof(Value));
    };

    (Append(Values), ...);

    return Bytes;
}

/** @brief Two channels of a sine through an effect, or of silence behind its end; what comes out of the first is kept. */
class EffectRun
{
public:
    static constexpr uint32_t kRate = 48000;
    static constexpr uint32_t kBlock = 1024;

    EffectRun(CAkEffect& Effect, const std::vector<uint8_t>& Settings) : m_Effect(Effect)
    {
        CHECK(Effect.SetParamsBlock(Settings) && !Effect.SetParamsBlock({ Settings.data(), Settings.size() - 1 }));
        CHECK(Effect.SetParamsBlock(Settings));
        Effect.Init(2, kRate);
    }

    /** @brief The left side, by its frame; the right one is silent. Returns what the effect said last. */
    template <typename Function>
    bool Play(uint32_t BlockCount, bool HasInput, Function GetSample)
    {
        bool GoesOn = false;

        for (uint32_t Block = 0; Block < BlockCount; ++Block)
        {
            std::vector<float> Left(kBlock);
            std::vector<float> Right(kBlock);

            for (float& Sample : Left)
            {
                Sample = HasInput ? GetSample(m_Frame) : 0.0f;
                ++m_Frame;
            }

            float* const Channels[] = { Left.data(), Right.data() };
            GoesOn = m_Effect.Execute(Channels, kBlock, HasInput);
            m_Output.insert(m_Output.end(), Left.begin(), Left.end());
        }

        return GoesOn;
    }

    bool PlaySine(uint32_t BlockCount, float Frequency, float Amplitude)
    {
        const double Step = 2.0 * std::numbers::pi * Frequency / kRate;

        return Play(BlockCount, true, [=](uint32_t Frame) { return Amplitude * static_cast<float>(std::sin(Step * Frame)); });
    }

    bool PlaySilence(uint32_t BlockCount)
    {
        return Play(BlockCount, false, [](uint32_t) { return 0.0f; });
    }

    /** @brief How loud the last blocks are at their peak, in decibels. */
    float GetPeakDb(uint32_t BlockCount) const
    {
        float Peak = 0.0f;

        for (size_t Frame = m_Output.size() - size_t{ BlockCount } * kBlock; Frame < m_Output.size(); ++Frame)
        {
            Peak = std::max(Peak, std::abs(m_Output[Frame]));
        }

        return 20.0f * std::log10(Peak);
    }

    std::vector<float> m_Output;

private:
    CAkEffect& m_Effect;
    uint32_t m_Frame = 0;
};

/** @brief What each of the smaller effects has to do by its settings, whatever it does it with. */
static void TestSoundEffects(void)
{
    static constexpr uint8_t kOff = 0;
    static constexpr uint8_t kOn = 1;
    static constexpr float kToleranceDb = 0.05f;

    // The equaliser's filters, alone. Low pass and high pass are 3 dB down at their frequency, a shelf is half up.
    struct Response
    {
        uint32_t m_Filter;
        float m_GainDb;
        float m_AtHertz;
        float m_ExpectedDb;
    };

    static constexpr Response kResponses[] = {
        { 0, 0.0f, 1000.0f, -3.01f }, { 0, 0.0f, 50.0f, 0.0f },   { 1, 0.0f, 1000.0f, -3.01f },   { 1, 0.0f, 9990.0f, 0.0f },
        { 2, 0.0f, 1000.0f, 0.0f },   { 4, 6.0f, 1000.0f, 3.0f }, { 4, 6.0f, 20.0f, 6.0f },       { 5, 6.0f, 1000.0f, 3.0f },
        { 5, 6.0f, 19990.0f, 6.0f },  { 6, 6.0f, 1000.0f, 6.0f }, { 6, -12.0f, 1000.0f, -12.0f }, { 6, 6.0f, 19990.0f, 0.0f },
    };

    for (const Response& Wanted : kResponses)
    {
        const std::vector<uint8_t> Settings =
            MakeEffectSettings(Wanted.m_Filter, Wanted.m_GainDb, 1000.0f, 1.0f, kOn, 0u, 0.0f, 100.0f, 1.0f, kOff, 0u, 0.0f, 100.0f, 1.0f,
                               kOff, -6.0f, kOn);
        CAkParameterEQFX Equaliser;
        EffectRun Run(Equaliser, Settings);
        CHECK(Run.PlaySine(20, Wanted.m_AtHertz, 0.5f));
        CHECK(IsWithin(Run.GetPeakDb(10) + 6.02f + 6.0f, Wanted.m_ExpectedDb, kToleranceDb));
        CHECK(!Run.PlaySilence(1));
    }

    // An echo after 100 ms, half as loud every time, mixed half and half. It ends when ten of them are 60 dB down.
    CAkDelayFX Delay;
    EffectRun Echo(Delay, MakeEffectSettings(0.1f, 50.0f, 50.0f, 0.0f, kOn, kOn));
    CHECK(Echo.Play(1, true, [](uint32_t Frame) { return Frame == 10 ? 1.0f : 0.0f; }));
    CHECK(Echo.PlaySilence(46) && !Echo.PlaySilence(1));
    CHECK(Echo.m_Output[10] == 0.5f && Echo.m_Output[4810] == 0.5f && Echo.m_Output[9610] == 0.25f && Echo.m_Output[14410] == 0.125f);
    CHECK(std::count(Echo.m_Output.begin(), Echo.m_Output.begin() + 14411, 0.0f) == 14411 - 4);

    // A sine has its power 3 dB below its peak: 17 dB above the threshold, of which a ratio of four leaves a quarter.
    CAkCompressorFX Compressor;
    EffectRun Compressed(Compressor, MakeEffectSettings(-20.0f, 4.0f, 0.01f, 0.1f, 6.0f, kOn, kOff));
    CHECK(Compressed.PlaySine(50, 1000.0f, 1.0f));
    CHECK(IsWithin(Compressed.GetPeakDb(5), -16.99f * 0.75f + 6.0f, 0.2f));
    CHECK(Compressed.PlaySine(50, 1000.0f, 0.05f));
    CHECK(IsWithin(Compressed.GetPeakDb(5), -26.02f + 6.0f, kToleranceDb) && !Compressed.PlaySilence(1));

    // Nothing gets past the limiter, not even the first peak of a sudden sound; it is late by the look-ahead for that.
    CAkPeakLimiterFX Limiter;
    EffectRun Limited(Limiter, MakeEffectSettings(-12.0f, 1000.0f, 0.01f, 0.1f, 0.0f, kOn, kOn));
    CHECK(Limited.PlaySine(3, 1000.0f, 0.1f) && Limited.PlaySine(20, 1000.0f, 1.0f));
    CHECK(Limited.m_Output[480] == 0.0f && IsWithin(Limited.m_Output[492], 0.1f, 0.001f));
    CHECK(Limited.GetPeakDb(23) < -11.7f && IsWithin(Limited.GetPeakDb(5), -12.0f, kToleranceDb));
    CHECK(!Limited.PlaySilence(1));

    // The meter: half of full scale, held for half a second and then 10 dB down in every second, to the lowest value.
    float Value = 0.0f;
    uint32_t ValueId = 0;
    static constexpr uint32_t kMeterId = 1234;
    static constexpr uint32_t kBlocksPerHalfSecond = 24;
    static constexpr float kBlockDb = 10.0f * EffectRun::kBlock / EffectRun::kRate;

    {
        CAkMeterFX Meter(
            [&](uint32_t ParamId, float NewValue)
            {
                ValueId = ParamId;
                Value = NewValue;
            });
        EffectRun Measured(Meter, MakeEffectSettings(0.0f, 1.0f, -48.0f, 0.0f, 0.5f, kOff, kOff, kOff, kMeterId));
        CHECK(Value == -48.0f && ValueId == kMeterId);
        CHECK(Measured.PlaySine(5, 1000.0f, 0.5f) && IsWithin(Value, -6.02f, kToleranceDb));
        CHECK(Measured.PlaySilence(kBlocksPerHalfSecond - 1) && Value > -6.02f - 2.0f * kBlockDb);
        const float Held = Value;
        CHECK(Measured.PlaySilence(100) && IsWithin(Held - Value, 100.0f * kBlockDb, 2.5f * kBlockDb));
        CHECK(!Measured.PlaySilence(120) && Value == -48.0f);
        Meter.SetParam(CAkMeterFX::Param_Mode, 1.0f);
        CHECK(Measured.PlaySine(30, 1000.0f, 0.5f) && IsWithin(Value, -9.03f, kToleranceDb));
    }

    CHECK(IsWithin(Value, -48.0f, kToleranceDb));

    // The distortion: without filters and all of it the plain sound, it is that sound but for what lies below 40 Hz; the fuzz stays within
    // its bounds, makes a quiet sound loud and leaves nothing at 0 Hz, though its curve is lopsided.
    const auto MakeDistortion = [](float WetDryMix)
    {
        std::vector<uint8_t> Settings;

        for (uint32_t Band = 0; Band < 6; ++Band)
        {
            const std::vector<uint8_t> Bytes = MakeEffectSettings(0u, 0.0f, 1000.0f, 1.0f, kOff);
            Settings.insert(Settings.end(), Bytes.begin(), Bytes.end());
        }

        const std::vector<uint8_t> Bytes = MakeEffectSettings(3u, 50.0f, 50.0f, 0.0f, 0.0f, WetDryMix);
        Settings.insert(Settings.end(), Bytes.begin(), Bytes.end());

        return Settings;
    };

    CAkGuitarDistortionFX Clean;
    EffectRun Unchanged(Clean, MakeDistortion(0.0f));
    CHECK(Unchanged.PlaySine(20, 1000.0f, 0.5f) && IsWithin(Unchanged.GetPeakDb(5), -6.02f, kToleranceDb));

    CAkGuitarDistortionFX Fuzz;
    EffectRun Distorted(Fuzz, MakeDistortion(100.0f));
    CHECK(Distorted.PlaySine(75, 1000.0f, 0.1f) && !Distorted.PlaySilence(1));
    const auto LastSecond = Distorted.m_Output.end() - EffectRun::kBlock - EffectRun::kRate;
    const double Sum = std::accumulate(LastSecond, LastSecond + EffectRun::kRate, 0.0);
    CHECK(std::abs(Sum / EffectRun::kRate) < 0.0005 && Distorted.GetPeakDb(30) < 0.0f && Distorted.GetPeakDb(30) > -20.0f);
}

/** @brief A package of three parts, the second empty: "one" with the bytes 1 2 3, and "THREE" with 4 5. */
static std::vector<uint8_t> MakeKpk(bool IsWide, bool SwapsSizes)
{
    constexpr uint32_t kParts = 3;
    constexpr uint32_t kNameLength = 8;
    constexpr uint32_t kNarrowOffsets = 12;
    constexpr uint32_t kWideOffsets = 16;

    const uint32_t OffsetSize = IsWide ? sizeof(uint64_t) : sizeof(uint32_t);
    const uint32_t OffsetsStart = IsWide ? kWideOffsets : kNarrowOffsets;
    const uint32_t SizesStart = OffsetsStart + kParts * OffsetSize;
    const uint32_t NamesStart = SizesStart + kParts * sizeof(uint32_t);
    const uint32_t PartsStart = NamesStart + sizeof(uint32_t) + kParts * kNameLength;

    std::vector<uint8_t> File(PartsStart + 6);
    const auto Put = [&File](uint32_t Offset, uint32_t Value) { memcpy(File.data() + Offset, &Value, sizeof(Value)); };
    const auto PutSize = [&](uint32_t Part, uint32_t Size)
    { Put(SizesStart + Part * sizeof(uint32_t), SwapsSizes ? _byteswap_ulong(Size) : Size); };

    memcpy(File.data(), IsWide ? "KP2y" : "KPKy", 4);
    Put(4, kParts);
    Put(OffsetsStart, PartsStart);
    Put(OffsetsStart + 2 * OffsetSize, PartsStart + 4);
    PutSize(0, 3);
    PutSize(2, 2);
    Put(NamesStart, kNameLength);
    memcpy(File.data() + NamesStart + sizeof(uint32_t), "one", 4);
    memcpy(File.data() + NamesStart + sizeof(uint32_t) + 2 * kNameLength, "THREE", 6);

    const uint8_t Parts[] = { 1, 2, 3, 0, 4, 5 };
    std::copy(std::begin(Parts), std::end(Parts), File.begin() + PartsStart);

    return File;
}

static void TestKpk(void)
{
    using tp::res::Kpk;

    for (const bool IsWide : { false, true })
    {
        for (const bool SwapsSizes : { false, true })
        {
            const std::vector<uint8_t> File = MakeKpk(IsWide, SwapsSizes);
            const Kpk Package(File);

            CHECK(Package.IsValid() && Package.GetCount() == 3 && Package.GetKind() == 'y');
            CHECK(Package.GetBytes(0).size() == 3 && Package.GetBytes(0)[2] == 3);
            CHECK(Package.GetPart(1) == nullptr && Package.GetBytes(1).empty());
            CHECK(Package.GetSize(2) == 2 && Package.GetPart(2)[1] == 5);
            CHECK(Package.GetPart(-1) == nullptr && Package.GetPart(3) == nullptr);
            CHECK(Package.Find("ONE") == 0 && Package.Find("three") == 2 && Package.Find("two") == Kpk::kNotFound);
        }
    }

    // One byte short, the last part is cut off; without its tables it is no package, and neither is another file.
    std::vector<uint8_t> File = MakeKpk(false, false);
    CHECK(!Kpk({ File.data(), File.size() - 1 }).IsValid());
    CHECK(!Kpk({ File.data(), 20 }).IsValid() && !Kpk().IsValid());
    File[1] = 'Q';
    CHECK(!Kpk::IsKpk(File) && Kpk(File).GetCount() == 0);
}

static void TestLevelRecords(void)
{
    // The names by which scripts call the layers.
    CHECK(xp::FindLevelWorkID("Efect1") == xp::LevelWorkID::Efect1 && xp::FindLevelWorkID("Sound2") == xp::LevelWorkID::Sound2);
    CHECK(xp::FindLevelWorkID("Effect") == xp::LevelWorkID::Max && xp::GetName(xp::LevelWorkID::Max) == nullptr);
    CHECK(strcmp(xp::GetName(xp::LevelWorkID::ObjDisable), "ObjDisable") == 0);

    BgManager Background;
    CHECK(Background.AddProhibitedLayer(xp::LevelWorkID::Event) && !Background.AddProhibitedLayer(xp::LevelWorkID::Event));
    CHECK(Background.IsProhibitedLayer(xp::LevelWorkID::Event) && !Background.IsProhibitedLayer(xp::LevelWorkID::Enemy));
    Background.ClearProhibitedLayers();
    CHECK(!Background.IsProhibitedLayer(xp::LevelWorkID::Event));

    // A mesh that goes away between 3 and 1 metres from the camera, whose middle is a metre above its place.
    BgManager::StaticMesh Mesh;
    Mesh.m_CameraFade = { 1.0f, 3.0f, 1.0f, 5.0f };
    CHECK(Mesh.GetCameraFade({ 0.0f, 1.0f, 0.0f }) == 1.0f);
    Mesh.m_bCameraFade = true;
    CHECK(Mesh.GetCameraFade({ 0.0f, 1.0f, 0.5f }) == 0.0f && Mesh.GetCameraFade({ 2.0f, 1.0f, 0.0f }) == 0.5f);
    CHECK(Mesh.GetCameraFade({ 0.0f, 1.0f, 4.0f }) == 1.0f && Mesh.GetCameraFade({ 0.0f, 6.5f, 0.0f }) == 1.0f);
}

static void TestEnvironmentAreas(void)
{
    constexpr float kHalfPi = std::numbers::pi_v<float> / 2.0f;

    // Long in x, and turned so that it is long in z.
    EnvironmentAreas Areas;
    Areas.Add({ { 10.0f, 0.0f, 0.0f }, {}, { 100.0f, 100.0f, 100.0f }, EnvironmentAreas::kMapPattern, 1.0f });
    Areas.Add({ { 10.0f, 0.0f, 0.0f }, { 0.0f, kHalfPi, 0.0f }, { 4.0f, 1.0f, 1.0f }, 2, 1.0f });
    Areas.Add({ { 10.0f, 0.0f, 0.0f }, {}, { 2.0f, 2.0f, 2.0f }, 3, 1.0f });

    const auto GetPattern = [&Areas](const tp::K_MATH::CVector& Point)
    {
        const EnvironmentArea* Area = Areas.Find(Point);
        return Area != nullptr ? Area->m_Pattern : EnvironmentAreas::kMapPattern;
    };

    CHECK(GetPattern({ 10.0f, 0.0f, 3.5f }) == 2 && GetPattern({ 10.0f, 0.0f, 0.5f }) == 2);
    CHECK(GetPattern({ 11.5f, 0.0f, 0.0f }) == 3 && GetPattern({ 13.5f, 0.0f, 0.0f }) == EnvironmentAreas::kMapPattern);

    // Somebody who goes about: in, out as slowly as in, and an area that a script has taken away until the next change.
    const tp::K_MATH::CVector Inside = { 11.5f, 0.0f, 0.0f };
    const tp::K_MATH::CVector Outside = { 13.5f, 0.0f, 0.0f };
    CHECK(!Areas.Follow(Outside));
    const auto In = Areas.Follow(Inside);
    CHECK(In && In->m_Pattern == 3 && !Areas.Follow(Inside));
    const auto Out = Areas.Follow(Outside);
    CHECK(Out && Out->m_Pattern == EnvironmentAreas::kMapPattern && Out->m_Seconds == In->m_Seconds);
    Areas.Ignore(3);
    CHECK(!Areas.Follow(Inside) && !Areas.Follow(Outside));
    Areas.IgnoreNone();
    CHECK(Areas.Follow(Inside).has_value());

    // About y first, then x: the long side ends up in y. The other way round it would lie in z.
    Areas.Clear();
    Areas.Add({ {}, { kHalfPi, kHalfPi, 0.0f }, { 4.0f, 1.0f, 1.0f }, 1, 1.0f });
    CHECK(GetPattern({ 0.0f, 3.5f, 0.0f }) == 1 && GetPattern({ 0.0f, 0.0f, 3.5f }) == EnvironmentAreas::kMapPattern);
}

/** @brief A skeleton of three bones in a row, one metre apart along x: "root", "arm" and "hand", with "hand" stored before "arm". */
static std::vector<uint8_t> MakeSkeleton(void)
{
    using tp::mot::BonePose;
    using tp::mot::CjfHeader;

    static constexpr uint32_t kBones = 3;
    static constexpr const char* kNames[kBones] = { "root", "hand", "arm" };
    static constexpr int16_t kHierarchy[] = { -1, 2, 0, 2, -1, 1, -1, -1, -1 }; // parents, first children, next siblings
    static constexpr float kPlaces[kBones] = { 0.0f, 2.0f, 1.0f };
    static constexpr size_t kMatrixFloats = 16;

    std::vector<uint8_t> File(sizeof(CjfHeader));
    CjfHeader Header = {};
    memcpy(Header.m_Magic, "CJF\x01", sizeof(Header.m_Magic));
    memcpy(Header.m_Name, "three", 6);
    Header.m_BoneCount = kBones;

    const auto Place = [&File](uint32_t& Offset) { Offset = static_cast<uint32_t>(File.size()); };

    Place(Header.m_BoneNames);

    for (uint32_t Bone = 0; Bone < kBones; ++Bone)
    {
        CjfHeader::BoneName Name = { Bone, {} };
        memcpy(Name.m_Name, kNames[Bone], strlen(kNames[Bone]));
        Append(File, Name);
    }

    Place(Header.m_Lengths);
    File.resize(File.size() + kBones * sizeof(float));
    Place(Header.m_Hierarchy);

    for (const int16_t Number : kHierarchy)
    {
        Append(File, Number);
    }

    File.resize((File.size() + 3) & ~size_t{ 3 });
    Place(Header.m_InverseRestMatrices);

    for (uint32_t Bone = 0; Bone < kBones; ++Bone)
    {
        for (size_t Index = 0; Index < kMatrixFloats; ++Index)
        {
            const float Diagonal = Index % 5 == 0 ? 1.0f : 0.0f;
            Append(File, Index == 12 ? -kPlaces[Bone] : Diagonal); // the translation is in the last row
        }
    }

    Place(Header.m_RestPose);

    for (uint32_t Bone = 0; Bone < kBones; ++Bone)
    {
        BonePose Pose;
        Pose.m_Position.m_X = Bone == 0 ? 0.0f : 1.0f;
        Append(File, Pose);
    }

    memcpy(File.data(), &Header, sizeof(Header));

    return File;
}

/**
 * @brief A motion of nine frames for that skeleton. "root" goes 8 metres along x, "arm" turns a quarter about z until frame 4 and stays so,
 * and grows to twice its size if asked for. "hand" has no track, so that "arm" has another number here than in the skeleton.
 */
static std::vector<uint8_t> MakeMotion(bool WithScale)
{
    using tp::mot::CmfHeader;

    static constexpr uint32_t kTracks = 2; // "root", "arm"
    static constexpr int16_t kOne = 32767;
    static constexpr int16_t kHalfOfRoot2 = 23170; // the sine and cosine of an eighth of a turn

    std::vector<uint8_t> File(sizeof(CmfHeader) + sizeof(uint32_t));
    CmfHeader Header = {};
    memcpy(Header.m_Magic, "CMF", sizeof(Header.m_Magic));
    Header.m_Version = CmfHeader::kFirstVersionWithNames;
    Header.m_FrameCount = 9;
    Header.m_BoneCount = kTracks;
    memcpy(Header.m_Name, "walk", 5);
    memset(Header.m_MovedBones, 0xFF, sizeof(Header.m_MovedBones));

    const auto Put = [&File](const auto& Values)
    {
        for (const auto& Value : Values)
        {
            Append(File, Value);
        }
    };
    const auto Words = [&Put](std::initializer_list<uint32_t> Values) { Put(Values); };
    const auto Shorts = [&Put](std::initializer_list<int16_t> Values) { Put(Values); };
    const auto Floats = [&Put](std::initializer_list<float> Values) { Put(Values); };

    // Each table: the places of its tracks counted from itself, then for each track the count, the frames, a filler, the values.
    Header.m_Rotations = static_cast<uint32_t>(File.size());
    Words({ 0, 8 });
    Shorts({ 3, 0, 4, 8 });
    Shorts({ 0, 0, 0, kOne, 0, 0, kHalfOfRoot2, kHalfOfRoot2, 0, 0, kHalfOfRoot2, kHalfOfRoot2 });

    Header.m_Positions = static_cast<uint32_t>(File.size());
    Words({ 8, 40 });
    Shorts({ 2, 0, 8, 0 });
    Floats({ 0.0f, 0.0f, 0.0f, 8.0f, 0.0f, 0.0f });
    Shorts({ 1, 0 });
    Floats({ 1.0f, 0.0f, 0.0f });

    if (WithScale)
    {
        Header.m_Scales = static_cast<uint32_t>(File.size());
        Words({ 0, 8 });
        Shorts({ 2, 0, 8, 0 });
        Floats({ 1.0f, 1.0f, 1.0f, 2.0f, 2.0f, 2.0f });
    }

    const uint32_t Names = static_cast<uint32_t>(File.size());
    File.resize(File.size() + size_t{ kTracks } * CmfHeader::kBoneNameSize);
    memcpy(File.data() + Names, "root", 5);
    memcpy(File.data() + Names + CmfHeader::kBoneNameSize, "arm", 4);
    memcpy(File.data() + sizeof(CmfHeader), &Names, sizeof(Names));
    memcpy(File.data(), &Header, sizeof(Header));

    return File;
}

static std::vector<uint8_t> MakeMotionPackage(std::initializer_list<std::vector<uint8_t>> Motions)
{
    const uint32_t Count = static_cast<uint32_t>(Motions.size());
    uint32_t Next = static_cast<uint32_t>(sizeof(tp::res::KpkHeader)) + Count * 2 * static_cast<uint32_t>(sizeof(uint32_t));
    std::vector<uint8_t> File;

    Append(File, std::array<char, 4>{ 'K', 'P', 'K', '\x7F' });
    Append(File, Count);
    Append(File, uint32_t{ 0 });

    for (const std::vector<uint8_t>& Motion : Motions)
    {
        Append(File, Next);
        Next += static_cast<uint32_t>(Motion.size());
    }

    for (const std::vector<uint8_t>& Motion : Motions)
    {
        Append(File, static_cast<uint32_t>(Motion.size()));
    }

    for (const std::vector<uint8_t>& Motion : Motions)
    {
        File.insert(File.end(), Motion.begin(), Motion.end());
    }

    return File;
}

static bool IsAt(const tp::K_MATH::CMatrix& Matrix, float X, float Y, float Z)
{
    const tp::K_MATH::CVector Place = Matrix.GetColumn(tp::K_MATH::kTranslationColumn);

    return IsWithin(Place.m_X, X) && IsWithin(Place.m_Y, Y) && IsWithin(Place.m_Z, Z);
}

static void TestMotionFiles(void)
{
    using tp::mot::Cjf;
    using tp::mot::Cmf;
    using tp::mot::Engine;

    const std::vector<uint8_t> SkeletonFile = MakeSkeleton();
    const Cjf Skeleton{ std::span<const uint8_t>(SkeletonFile) };

    CHECK(Skeleton.GetBoneCount() == 3 && Skeleton.FindBone("HAND") == 1 && Skeleton.FindBone("foot") == Cjf::kNoBone);
    CHECK(Skeleton.GetBranch(2) == std::vector<int32_t>({ 2, 1 }));
    CHECK(Skeleton.GetOrder().size() == 3 && Skeleton.GetOrder()[1] == 2 && Skeleton.GetOrder()[2] == 1);
    CHECK(IsAt(Skeleton.GetInverseRestMatrix(1), -2.0f, 0.0f, 0.0f));

    // The arm hangs from the hand and the hand from the arm.
    std::vector<uint8_t> Circle = SkeletonFile;
    const uint32_t Hierarchy = reinterpret_cast<const tp::mot::CjfHeader*>(Circle.data())->m_Hierarchy;
    reinterpret_cast<int16_t*>(Circle.data() + Hierarchy)[2] = 1;
    CHECK(!Cjf(Circle).IsValid());

    const std::vector<uint8_t> MotionFile = MakeMotion(true);
    const Cmf Motion{ std::span<const uint8_t>(MotionFile) };
    tp::K_MATH::CQuaternion Rotation;
    tp::K_MATH::CVector Vector;

    CHECK(Motion.IsValid() && Motion.HasScales() && !Motion.Loops() && Motion.GetFrameCount() == 9);
    CHECK(Motion.FindTrack(0, "root") == 0 && Motion.FindTrack(2, "arm") == 1 && Motion.FindTrack(1, "hand") == Cmf::kNoTrack);
    CHECK(Motion.GetPosition(0, 2.0f, Vector) && IsWithin(Vector.m_X, 2.0f));
    CHECK(Motion.GetPosition(1, 5.0f, Vector) && Vector.m_X == 1.0f);
    CHECK(Motion.GetScale(1, 4.0f, Vector) && IsWithin(Vector.m_Y, 1.5f));
    CHECK(!Motion.GetRotation(0, 0.0f, Engine::Libtp, Rotation) && !Motion.GetScale(Cmf::kNoTrack, 0.0f, Vector));

    // Half of an eighth turn on the straight line, which by symmetry is the right one.
    CHECK(Motion.GetRotation(1, 2.0f, Engine::Libtp, Rotation) && IsWithin(Rotation.m_Z, sinf(std::numbers::pi_v<float> / 8.0f)));

    // Files that end too early are refused, wherever they end.
    bool IsRefused = true;

    for (size_t Size = 0; Size < SkeletonFile.size(); ++Size)
    {
        IsRefused = IsRefused && !Cjf(std::span(SkeletonFile).first(Size)).IsValid();
    }

    for (size_t Size = 0; Size < MotionFile.size(); ++Size)
    {
        IsRefused = IsRefused && !Cmf(std::span(MotionFile).first(Size)).IsValid();
    }

    CHECK(IsRefused);
}

static void TestMotionManagers(void)
{
    using tp::mot::MotionChannel;
    using tp::mot::MotionOrder;

    static constexpr float kFrame = 1.0f / 60.0f;

    const std::vector<uint8_t> SkeletonFile = MakeSkeleton();
    const std::vector<uint8_t> Package = MakeMotionPackage({ MakeMotion(false), MakeMotion(true) });
    const tp::mot::Cjf Skeleton{ std::span<const uint8_t>(SkeletonFile) };
    const tp::K_MATH::CMatrix Origin;

    const auto Prepare = [&](auto& Manager)
    {
        Manager.AddChannel(3, MotionChannel::Mode::Replace);
        Manager.AddChannel(3, MotionChannel::Mode::Difference);
        Manager.SetSkeleton(&Skeleton);
        CHECK(Manager.AddMotions(tp::res::Kpk(Package)) && Manager.GetMotions().GetCount() == 2 && Manager.GetMotions().Find("WALK") == 0);
    };

    MotionOrder Order;
    Order.m_bLoops = true;
    Order.m_Frame = 4.0f;

    // Without a motion the model rests; a motion moves the hand with the arm, but not the root, whose way is the model's.
    tp::mot::CMotionManagerBase Manager;
    Prepare(Manager);
    Manager.Update(kFrame, Origin);
    CHECK(IsAt(Manager.GetMatrices()[1], 2.0f, 0.0f, 0.0f) && IsAt(Manager.GetSkinMatrices()[1], 0.0f, 0.0f, 0.0f));
    CHECK(Manager.Play(0, Order) && !Manager.Play(5, Order));
    Manager.Update(kFrame, Origin);
    CHECK(IsAt(Manager.GetMatrices()[0], 0.0f, 0.0f, 0.0f) && IsAt(Manager.GetMatrices()[1], 1.0f, 1.0f, 0.0f));
    CHECK(IsAt(Manager.GetRootStep(0), 1.0f, 0.0f, 0.0f));

    // Round the loop, whose length is 8: from 7.5 over the end to 1.5 are two frames, and so two metres.
    Manager.Update(2.5f * kFrame, Origin);
    Manager.Update(2.0f * kFrame, Origin);
    CHECK(Manager.GetChannel(0)->HasEnded() && IsWithin(Manager.GetChannel(0)->GetCurrent()->GetFrame(), 1.5f));
    CHECK(IsAt(Manager.GetRootStep(0), 2.0f, 0.0f, 0.0f));

    // A difference on top of a quarter turn makes it half a turn, at half its weight three quarters of that way.
    Order.m_Frame = 4.0f;
    Order.m_Speed = 0.0f;
    Manager.Play(0, Order);
    Manager.Play(1, Order);
    Manager.Update(kFrame, Origin);
    CHECK(IsWithin(Manager.GetMatrices()[1].m_Rows[0][0], -1.0f));
    Manager.GetChannel(1)->SetWeight(0.5f, 0.0f);
    Manager.Update(kFrame, Origin);
    CHECK(IsWithin(Manager.GetMatrices()[1].m_Rows[0][0], -sqrtf(0.5f)));

    // Half way from the arm at rest to the quarter turn, on a passage of ten frames.
    Order.m_Frame = 0.0f;
    Manager.SetSkeleton(&Skeleton);
    Manager.AddMotions(tp::res::Kpk(Package));
    Manager.Play(0, Order);
    Order.m_Frame = 4.0f;
    Order.m_BlendTime = 10.0f * kFrame;
    Manager.Play(0, Order);
    Manager.Update(5.0f * kFrame, Origin);
    CHECK(IsWithin(Manager.GetMatrices()[2].m_Rows[0][0], sqrtf(0.5f)));

    // An arm of twice the size takes the hand twice as far. In the older engine the hand grows, too.
    Order = { 1, 0.0f, false, MotionOrder::Start::Anew, 0.0f, 8.0f };
    CModelMotionManager Older;
    Prepare(Older);
    Older.SetWithScale(true);
    Older.Play(0, Order);
    Older.Update(kFrame, Origin);
    Manager.Play(0, Order);
    Manager.Update(kFrame, Origin);
    CHECK(IsAt(Manager.GetMatrices()[1], 1.0f, 2.0f, 0.0f) && IsAt(Older.GetMatrices()[1], 1.0f, 2.0f, 0.0f));
    CHECK(IsWithin(Manager.GetMatrices()[1].m_Rows[1][0], 1.0f) && IsWithin(Older.GetMatrices()[1].m_Rows[1][0], 2.0f));
    CHECK(IsWithin(Manager.GetMatrices()[2].m_Rows[1][0], 2.0f));
}

/** @brief A scene of the story brings motions along and takes them away again: whoever plays one of them stops, and nothing else does. */
static void TestMotionsThatGo(void)
{
    using tp::mot::MotionChannel;

    static constexpr int32_t kOwnMotions = 2;

    const std::vector<uint8_t> SkeletonFile = MakeSkeleton();
    const std::vector<uint8_t> Package = MakeMotionPackage({ MakeMotion(false), MakeMotion(true) });
    const tp::mot::Cjf Skeleton{ std::span<const uint8_t>(SkeletonFile) };

    tp::mot::CMotionManagerBase Manager;
    Manager.AddChannel(3, MotionChannel::Mode::Replace);
    Manager.SetSkeleton(&Skeleton);
    CHECK(Manager.AddMotions(tp::res::Kpk(Package)) && Manager.AddMotions(tp::res::Kpk(Package)));
    CHECK(Manager.GetMotions().GetPackageCount() == 2 && Manager.GetMotions().GetCount() == 2 * kOwnMotions);

    // The last motion is one of the scene's, while one of its own still fades out.
    MotionChannel& Channel = *Manager.GetChannel(0);
    CHECK(Manager.Play(0, { .m_Motion = 0, .m_bLoops = true }) && Manager.Play(0, { .m_Motion = kOwnMotions, .m_BlendTime = 1.0f }));

    Manager.KeepFirstMotions(1);
    CHECK(Manager.GetMotions().GetCount() == kOwnMotions && !Manager.GetMotions().Get(kOwnMotions).IsValid());
    CHECK(Channel.StopFrom(kOwnMotions) && Channel.GetCurrent() == nullptr);

    CHECK(Manager.Play(0, { .m_Motion = 1 }) && !Channel.StopFrom(kOwnMotions));
    CHECK(Channel.GetCurrent() != nullptr && Channel.GetCurrent()->GetMotion() == 1);

    // As many as there are, or more, change nothing.
    Manager.KeepFirstMotions(5);
    CHECK(Manager.GetMotions().GetPackageCount() == 1);
}

/** @brief A step without time, as a model gets one after its actor has moved, must not end a motion that has only just begun to come in. */
static void TestFadeWithoutTime(void)
{
    static constexpr float kFrame = 1.0f / 60.0f;

    const std::vector<uint8_t> SkeletonFile = MakeSkeleton();
    const std::vector<uint8_t> Package = MakeMotionPackage({ MakeMotion(false), MakeMotion(true) });
    const tp::mot::Cjf Skeleton{ std::span<const uint8_t>(SkeletonFile) };
    const tp::K_MATH::CMatrix Origin;

    tp::mot::MotionOrder Order;
    Order.m_bLoops = true;

    CModelMotionManager Manager;
    Manager.AddChannel(3, tp::mot::MotionChannel::Mode::Replace);
    Manager.SetSkeleton(&Skeleton);
    Manager.AddMotions(tp::res::Kpk(Package));
    Manager.Play(0, Order);
    Manager.Update(kFrame, Origin);

    Order.m_Motion = 1;
    Order.m_BlendTime = 2.0f * kFrame;
    Manager.Play(0, Order);
    Manager.Update(0.0f, Origin);
    Manager.Update(kFrame, Origin);
    Manager.Update(2.0f * kFrame, Origin);
    CHECK(Manager.GetChannel(0)->GetCurrent() != nullptr && Manager.GetChannel(0)->GetCurrent()->GetWeight() == 1.0f);
}

/** @brief The way the light of the sun goes, from the two angles of a stage's record. */
static void TestSunDirection(void)
{
    const auto IsNear = [](const tp::K_MATH::CVector& Value, float X, float Y, float Z)
    { return std::abs(Value.m_X - X) + std::abs(Value.m_Y - Y) + std::abs(Value.m_Z - Z) < 1e-6f; };

    StageSun Sun = {};
    CHECK(IsNear(GetSunDirection(Sun), 0.0f, -1.0f, 0.0f)); // noon

    Sun.m_Zenith = 90.0f;
    CHECK(IsNear(GetSunDirection(Sun), 1.0f, 0.0f, 0.0f)); // on the horizon

    Sun.m_Azimuth = 90.0f;
    CHECK(IsNear(GetSunDirection(Sun), 0.0f, 0.0f, 1.0f));
}

/** @brief A lamp with a shadow map: points that are placed by hand on its axis and on the edge of its light, for many directions. */
static void TestSpotLight(void)
{
    using tp::K_MATH::CVector;
    static constexpr float kRange = 20.0f;
    static constexpr float kNear = 0.1f;
    static constexpr float kTolerance = 0.001f;
    static constexpr uint32_t kDirectionCount = 500;

    const auto Project = [](const tp::K_MATH::CMatrix& Matrix, const CVector& Point)
    {
        const CVector Clip = Transform(Matrix, Point);
        const float* Row = Matrix.m_Rows[3];
        const float W = Row[0] * Point.m_X + Row[1] * Point.m_Y + Row[2] * Point.m_Z + Row[3];

        return CVector{ Clip.m_X / W, Clip.m_Y / W, Clip.m_Z / W };
    };

    const auto IsAt = [](const CVector& Value, const CVector& Expected)
    {
        const CVector Way = Value - Expected;

        return std::abs(Way.m_X) + std::abs(Way.m_Y) + std::abs(Way.m_Z) < kTolerance;
    };

    std::mt19937 Random(29);
    std::uniform_real_distribution<float> Side(-1.0f, 1.0f);
    std::vector<CVector> Directions = { { 0.0f, -1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f },  { 0.0f, 0.0f, 1.0f },
                                        { 0.0f, 0.0f, -1.0f }, { 1.0f, 0.0f, 0.0f } };

    while (Directions.size() < kDirectionCount)
    {
        const CVector Way = { Side(Random), Side(Random), Side(Random) };
        const float Length = std::sqrt(Way.m_X * Way.m_X + Way.m_Y * Way.m_Y + Way.m_Z * Way.m_Z);

        if (Length > 0.1f)
        {
            Directions.push_back(Way * (1.0f / Length));
        }
    }

    bool AxisFits = true;
    bool EdgeFits = true;
    bool ConeFits = true;
    bool ReachFits = true;
    uint32_t LeftOut = 0;

    for (const CVector& Direction : Directions)
    {
        tp::gx::SpotLightDescription Lamp;
        Lamp.m_Position = { 3.0f, -2.0f, 7.0f };
        Lamp.m_Direction = Direction;
        Lamp.m_Range = kRange;
        Lamp.m_OuterAngle = 1.2f;
        Lamp.m_InnerAngle = 0.8f;

        // Any direction at a right angle to the axis.
        const CVector Other = std::abs(Direction.m_X) < 0.5f ? CVector{ 1.0f, 0.0f, 0.0f } : CVector{ 0.0f, 1.0f, 0.0f };
        const float Share = Other.m_X * Direction.m_X + Other.m_Y * Direction.m_Y;
        CVector Across = Other - Direction * Share;
        Across = Across * (1.0f / std::sqrt(Across.m_X * Across.m_X + Across.m_Y * Across.m_Y + Across.m_Z * Across.m_Z));

        const tp::K_MATH::CMatrix Matrix = tp::gx::SceneSpotLight::MakeShadowMatrix(Lamp);
        AxisFits = AxisFits && IsAt(Project(Matrix, Lamp.m_Position + Direction * kNear), { 0.0f, 0.0f, 1.0f });
        AxisFits = AxisFits && IsAt(Project(Matrix, Lamp.m_Position + Direction * kRange), { 0.0f, 0.0f, 0.0f });

        const CVector Edge = Direction * std::cos(0.6f) + Across * std::sin(0.6f);
        const CVector OnMap = Project(Matrix, Lamp.m_Position + Edge * 5.0f);
        EdgeFits = EdgeFits && std::abs(std::hypot(OnMap.m_X, OnMap.m_Y) - 1.0f) < kTolerance;

        // The end of the cone lies one range down the axis, and it is not mirrored.
        const tp::gx::CbLightPosition Position = tp::gx::SceneSpotLight::MakePositionConstants(Lamp);
        tp::K_MATH::CMatrix Place;
        memcpy(Place.m_Rows, Position.m_LocalToWorld, sizeof(Position.m_LocalToWorld));
        ConeFits = ConeFits && IsAt(Transform(Place, { 0.0f, -kRange, 0.0f }), Lamp.m_Position + Direction * kRange);
        ConeFits = ConeFits && IsAt(Transform(Place, {}), Lamp.m_Position);

        // A box that holds a point of the light can be reached by it.
        tp::gx::SceneSpotLight Light;
        Light.SetDescription(Lamp);
        const float Turn = Side(Random) * 0.6f;
        const CVector Lit = Lamp.m_Position + (Direction * std::cos(Turn) + Across * std::sin(Turn)) * (kRange * std::abs(Side(Random)));
        tp::K_MATH::BoundingBox Box;
        Box.Add(Lit);
        Box.Add(Lit + CVector{ Side(Random), Side(Random), Side(Random) });
        ReachFits = ReachFits && Light.CanReach(Box);

        tp::K_MATH::BoundingBox Behind;
        Behind.Add(Lamp.m_Position - Direction * kRange);
        Behind.Add(Lamp.m_Position - Direction * kRange + CVector{ 1.0f, 1.0f, 1.0f });
        LeftOut += Light.CanReach(Behind) ? 0 : 1;
    }

    CHECK(AxisFits);
    CHECK(EdgeFits);
    CHECK(ConeFits);
    CHECK(ReachFits);
    CHECK(LeftOut == Directions.size());

    tp::gx::SpotLightDescription Lamp;
    Lamp.m_OuterAngle = 1.2f;
    Lamp.m_InnerAngle = 0.8f;
    const tp::gx::CbSpotLight Cone = tp::gx::SceneSpotLight::MakeConeConstants(Lamp);
    CHECK(IsNear(Cone.m_CosineOuter, 0.825336f) && IsNear(Cone.m_TangentOuter, 0.684137f));
    CHECK(IsNear((std::cos(0.4f) - Cone.m_CosineOuter) * Cone.m_InverseCosineRange, 1.0f)); // full light within the inner angle
}

/** @brief Which surroundings a map gets, what its areas change in them, and the way from one to another. */
static void TestStageEnvironment(void)
{
    CHECK(FindStageOfMap("title") == StageId::Title && FindStageOfMap("TITLE") == StageId::Title);
    CHECK(FindStageOfMap("not_a_map") == StageId::None);

    StageEnvironmentRecord Stage = {};
    Stage.m_Sun = { { 1.0f, 0.5f, 2.0f, 1.0f }, 1000.0f, 10.0f, 20.0f };
    Stage.m_NearClip = 0.5f;
    Stage.m_ManualEv = 12.0f;
    Stage.m_Exposure.m_LeastEv = 1.0f;
    Stage.m_Exposure.m_bIsAutomatic = 1;
    Stage.m_Shadows.m_LastCascade = 2;
    Stage.m_Shadows.m_FadeEnd = 100.0f;
    Stage.m_Shadows.m_NormalOffsetScale = 1.0f;
    Stage.m_BouncedLight = { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, { 2.0f, 0.5f, 0.0f, 1.0f }, 800.0f, 10.0f, 1 };

    // For the numbers 3 and 12: another sun, a fixed exposure, and only the distances of the shadows.
    struct
    {
        StageAreaRecord m_Area = {};
        uint8_t m_Numbers[4] = { 3, 0, 2, 1 };
    } Image;

    StageAreaRecord& Area = Image.m_Area;
    SetRelPtr(Area.m_Numbers, Image.m_Numbers);
    Area.m_NumberCount = 2;
    Area.m_Sun = { { 0.0f, 0.5f, 1.0f, 1.0f }, 3000.0f, 30.0f, 20.0f };
    Area.m_bHasSun = 1;
    Area.m_bHasExposure = 1;
    Area.m_Exposure.m_LeastEv = 5.0f;
    Area.m_bHasShadowFade = 1;
    Area.m_Shadows.m_FadeEnd = 50.0f;
    Area.m_NearClip = 9.0f; // not switched on
    Area.m_BouncedLight = { 5.0f, 2.0f, 3.0f, 4.0f, 5.0f, { 0.0f, 0.5f, 0.0f, 1.0f }, 0.0f, 10.0f, 0 };
    Area.m_bHasBouncedLight = 1;

    const char SkyName[] = "bg/skylight/some_sky"; // near the record, since its pointer has 32 bits
    SetRelPtr(Stage.m_SkyLight.m_PackName.m_Text, SkyName);
    Stage.m_SkyLight.m_SpecularIntensity = 8000.0f;
    Stage.m_SkyLight.m_ReferenceEv = 15.0f;
    Stage.m_SkyLight.m_bHasReferenceEv = 1;
    Area.m_SkyLight.m_SpecularIntensity = 4000.0f;
    Area.m_bHasSky = 1;

    Stage.m_Sky.m_MultipliedColor[2] = 0.5f;
    Stage.m_Sky.m_MultipliedBrightness = 2000.0f;
    Area.m_Sky.m_AddedColor[1] = 0.25f;
    Area.m_Sky.m_AddedBrightness = 400.0f;
    Area.m_bHasSkyPicture = 1;

    // Retail gives the contrast the length of the middle, and leaves the length at 0.4.
    tp::gx::DisplayMapSetting Maps[2];
    Maps[1].m_Kind = tp::gx::DisplayMapKind::GranTurismo;
    Maps[1].m_MidLength = 0.75f;
    Area.m_DisplayMapIndex = 1;
    Area.m_bHasDisplayMap = 1;
    Area.m_Gradient.m_Offset = 2.0f;
    Area.m_Gradient.m_bEnabled = 1;
    Area.m_bHasGradient = 1;

    // Fogs: another distance and colour. A brighter bloom, and the second record of the occlusion.
    tp::gx::BloomSetting Blooms[2];
    Blooms[1].m_Intensity = 3.0f;
    tp::gx::SsaoSetting Occlusions[2];
    Occlusions[1].m_Radius = 5.032f;
    Area.m_BloomIndex = 1;
    Area.m_bHasBloom = 1;
    Area.m_SsaoIndex = 1;
    Area.m_bHasSsao = 1;
    Stage.m_Fogs.m_Fog.m_EndDistance = 100.0f;
    Stage.m_Fogs.m_Fog.m_ClipDistance = -1.0f;
    Area.m_Fogs.m_Fog = { 10.0f, 500.0f, -1.0f, 0.5f, { 1.0f, 0.5f, 0.0f, 1.0f }, 0, tp::gx::FogMode::ExponentialSquared, {} };
    Area.m_bHasFog = 1;
    Area.m_Fogs.m_SkyTextureFog.m_bEnabled = 1; // not switched on

    StageEnvironmentManager Manager;
    Manager.SetStage(Stage, { &Area, 1 }, { Maps, Blooms, Occlusions });
    CHECK(Manager.HasStage() && !Manager.HasNumber() && !Manager.ChangeTo(StageEnvironmentManager::kNumberCount, 0.0f));

    const StageSettings& Settings = Manager.GetSettings();
    CHECK(Manager.ChangeTo(0, 2.0f)); // there is nothing to come from
    Manager.Update(1.0f);
    CHECK(Settings.m_Sun.m_Intensity == 1000.0f && Settings.m_Sun.m_Color[2] == 1.0f && Settings.m_ManualEv == 12.0f);

    CHECK(Settings.m_SkyLight.m_bHasReferenceEv && Settings.m_SkyLight.m_ReferenceEv == 15.0f);
    CHECK(strcmp(Settings.m_SkyLight.m_PackName, SkyName) == 0 && Settings.m_SecondSkyLight.m_PackName == nullptr);

    const tp::gi::GiSettings Surfaces = MakeGiSettings(Settings);
    CHECK(Surfaces.m_Strength == 1.0f && Surfaces.m_SunScale == 2.0f && Surfaces.m_SpotLightScale == 3.0f);
    CHECK(Surfaces.m_PointLightScale == 4.0f && Surfaces.m_RectangleLightScale == 5.0f && Surfaces.m_bSky);
    CHECK(Surfaces.m_SkyColor[0] == 1.0f && Surfaces.m_SkyColor[1] == 0.5f && Surfaces.m_SkyIntensity == 800.0f);

    const tp::rs::SunLight Sun = MakeSunLight(Settings);
    CHECK(Sun.m_Intensity == 1000.0f && Sun.m_Shadows.m_CascadeCount == 3 && Sun.m_Shadows.m_FadeEnd == 100.0f);

    CHECK(Manager.ChangeTo(12, 2.0f) && Manager.IsAt(12));
    Manager.Update(0.5f);
    CHECK(Settings.m_Sun.m_Intensity == 1500.0f && Settings.m_Sun.m_Zenith == 15.0f && Settings.m_Sun.m_Color[0] == 0.75f);
    CHECK(Settings.m_Shadows.m_FadeEnd == 87.5f && Settings.m_Shadows.m_NormalOffsetScale == 1.0f && Settings.m_NearClip == 0.5f);

    CHECK(Settings.m_DisplayMap.m_Kind == tp::gx::DisplayMapKind::GranTurismo && Settings.m_DisplayMap.m_MidLength == 0.4f);
    CHECK(Settings.m_DisplayMap.m_Contrast == 0.4f + (0.75f - 0.4f) * 0.25f);
    CHECK(Settings.m_Gradient.m_bEnabled == 1 && Settings.m_Gradient.m_Offset == 0.5f && Settings.m_Gradient.m_Direction[0] == 1.0f);

    CHECK(Settings.m_Sky.m_MultipliedColor[2] == 750.0f && Settings.m_Sky.m_AddedColor[1] == 25.0f);
    CHECK(MakeGiSettings(Settings).m_Strength == 2.0f && MakeGiSettings(Settings).m_SkyIntensity == 600.0f);
    CHECK(MakeGiSettings(Settings).m_SkyColor[0] == 0.75f && !MakeGiSettings(Settings).m_bSky);
    CHECK(Settings.m_Bloom.m_Intensity == 1.5f && std::abs(Settings.m_Ssao.m_Radius - 2.032f) < 1e-5f);

    // The fog changes its kind at once, its numbers bit by bit. It is there whether its switch is on or not.
    const tp::gx::SceneFogs Fogs = MakeSceneFogs(Settings.m_Fogs);
    CHECK(Fogs.m_Fog.m_bIsVisible && Fogs.m_Fog.m_Mode == tp::gx::FogMode::ExponentialSquared && !Fogs.m_SkyTextureFog.m_bIsVisible);
    CHECK(Fogs.m_Fog.m_StartDistance == 2.5f && Fogs.m_Fog.m_EndDistance == 200.0f && Fogs.m_Fog.m_Density == 0.125f);
    CHECK(Fogs.m_Fog.m_Color[0] == 63.0f / 255.0f && Fogs.m_Fog.m_ClipDistance == -1.0f);
    CHECK(Settings.m_SkyLight.m_SpecularIntensity == 7000.0f && !Settings.m_SkyLight.m_bHasReferenceEv);

    // The switch at once, and with it the limits, which a fixed exposure does not have.
    CHECK(!MakeExposureSettings(Settings).m_bIsAutomatic && Settings.m_Exposure.m_LeastEv == 5.0f);

    // Back again before it is there: from where it is.
    CHECK(Manager.ChangeTo(0, 1.0f));
    Manager.Update(0.5f);
    CHECK(Settings.m_Sun.m_Intensity == 1250.0f && MakeExposureSettings(Settings).m_bIsAutomatic);
    Manager.Update(5.0f);
    CHECK(Settings.m_Sun.m_Intensity == 1000.0f && Settings.m_Shadows.m_FadeEnd == 100.0f);

    CHECK(Manager.ChangeTo(3, 0.0f) && Settings.m_Sun.m_Intensity == 3000.0f);
}

/** @brief The box and the place of a room's picture, for a record that is turned by a quarter about y. */
static void TestLocalSkyLight(void)
{
    const float Half = std::numbers::sqrt2_v<float> / 2.0f;
    const auto IsNear = [](const tp::K_MATH::CVector& Value, float X, float Y, float Z)
    { return std::abs(Value.m_X - X) + std::abs(Value.m_Y - Y) + std::abs(Value.m_Z - Z) < 1e-5f; };

    LevelLocalSkyLight Record = {};
    Record.m_Position = { 10.0f, 0.0f, 0.0f };
    Record.m_Rotation = { 0.0f, Half, 0.0f, Half };
    Record.m_Intensity = 256.0f;
    Record.m_bCorrectsParallax = 1;
    Record.m_CaptureOffset = { 0.0f, 2.0f, 0.0f };
    Record.m_Box = { { 1.0f, 0.0f, 0.0f }, { 0.0f, Half, 0.0f, Half }, { 4.0f, 3.0f, 2.0f } };

    // x becomes -z, so the box lies there. Turned twice, it is the half turn.
    const tp::gx::SceneLocalSkyLight Light = MakeLocalSkyLight(Record);
    CHECK(Light.m_Intensity == 256.0f && Light.m_bCorrectsParallax);
    CHECK(IsNear(Light.m_BoxPosition, 10.0f, 0.0f, -1.0f) && IsNear(Light.m_CaptureOffset, 0.0f, 2.0f, 1.0f));
    CHECK(IsNear(Rotate(Light.m_BoxRotation, { 1.0f, 0.0f, 0.0f }), -1.0f, 0.0f, 0.0f) && Light.m_BoxHalfSize.m_X == 4.0f);
}

/** @brief A fixed exposure, one that follows the pictures, its limits, and one that has no pictures yet. */
static void TestSceneExposure(void)
{
    const auto IsNear = [](float Value, float Wanted) { return std::abs(Value - Wanted) < 1e-5f; };

    tp::gx::ExposureSettings Settings = { true, 4.0f, 10.0f, 1.0f, std::numbers::ln2_v<float>, 13.0f };
    tp::gx::SceneExposure Exposure;
    Exposure.SetSettings(Settings);
    Exposure.Update(std::nullopt, 1.0f);
    CHECK(Exposure.GetEv() == 7.0f && !Exposure.GetMeasuredEv());

    // It starts at what is measured. Then it goes half of the way in a second, to one less because of the compensation.
    Exposure.Reset();
    Exposure.Update(8.0f, 0.0f);
    CHECK(IsNear(Exposure.GetEv(), 8.0f) && Exposure.GetMeasuredEv() == 8.0f);
    Exposure.Update(8.0f, 1.0f);
    CHECK(IsNear(Exposure.GetEv(), 7.5f));

    // The mean of three pictures, so a flash counts for a third.
    Exposure.Update(11.0f, 0.0f);
    CHECK(IsNear(*Exposure.GetMeasuredEv(), 9.0f) && IsNear(Exposure.GetEv(), 7.5f));

    for (int Frame = 0; Frame < 3; ++Frame)
    {
        Exposure.Update(18.0f, 100.0f);
    }

    CHECK(Exposure.GetEv() == 10.0f);

    // Under a fixed one, two of the three are its own.
    Settings.m_bIsAutomatic = false;
    Exposure.SetSettings(Settings);
    Exposure.Update(10.0f, 1.0f);
    CHECK(Exposure.GetEv() == 13.0f && IsNear(*Exposure.GetMeasuredEv(), 12.0f));
}

/** @brief A floor as the maps have them: the lower byte, the number for scripts, is 0 on all of them (measured in 14 maps). */
static constexpr uint16_t kStone = 0x0300;

/** @brief A CGOL file with one mesh: a flat square of Size metres round 0, its front up, of one material. */
static std::vector<uint8_t> MakeCollisionFile(float Size, uint16_t Surface, uint16_t PartGroup)
{
    using namespace cgl::collision;

    static constexpr uint32_t kCorners = 4;
    static constexpr uint32_t kMeshOffset = sizeof(CgoHeader) + sizeof(uint32_t);
    const float Half = Size / 2.0f;
    const tp::K_MATH::CVector Corners[kCorners] = {
        { -Half, 0.0f, -Half }, { -Half, 0.0f, Half }, { Half, 0.0f, Half }, { Half, 0.0f, -Half }
    };
    const CgoTriangle Triangles[] = { { { 0, 1, 2 }, Surface },
                                      { { 0, 2, 3 }, Surface },
                                      { { 0, 1, 1 }, Surface } }; // the last has no area
    const char Name[CgoHeader::kNameSize] = "square";

    CgoHeader Header = {};
    memcpy(Header.m_Magic, CgoHeader::kMagic, sizeof(Header.m_Magic));
    Header.m_HeaderSize = sizeof(CgoHeader);
    Header.m_MeshCount = 1;
    Header.m_MeshesOffset = sizeof(CgoHeader);
    Header.m_NameCount = 1;
    Header.m_NamesOffset = kMeshOffset + sizeof(CgoMesh) + sizeof(Corners) + sizeof(Triangles);

    CgoMesh Record = {};
    Record.m_VerticesOffset = kMeshOffset + sizeof(CgoMesh);
    Record.m_TrianglesOffset = Record.m_VerticesOffset + sizeof(Corners);
    Record.m_VertexCount = kCorners;
    Record.m_TriangleCount = static_cast<uint16_t>(std::size(Triangles));
    Record.m_Bone = CgoMesh::kNone;
    Record.m_PartGroup = PartGroup;

    std::vector<uint8_t> File;
    const auto Append = [&File](const void* pBytes, size_t Count)
    { File.insert(File.end(), static_cast<const uint8_t*>(pBytes), static_cast<const uint8_t*>(pBytes) + Count); };

    Append(&Header, sizeof(Header));
    Append(&kMeshOffset, sizeof(kMeshOffset));
    Append(&Record, sizeof(Record));
    Append(Corners, sizeof(Corners));
    Append(Triangles, sizeof(Triangles));
    Append(Name, sizeof(Name));

    return File;
}

static void TestCollisionFile(void)
{
    using cgl::collision::CgoData;
    using cgl::collision::CgoMesh;

    std::vector<uint8_t> File = MakeCollisionFile(2.0f, 0x0301, CgoMesh::kNone);
    const CgoData Data(File);
    CHECK(Data.IsValid() && Data.GetMeshCount() == 1 && Data.GetUsedSize() == File.size());

    const cgl::collision::MeshView Mesh = Data.GetMesh(0);
    CHECK(strcmp(Mesh.m_pName, "square") == 0 && Mesh.m_Triangles.size() == 3 && Mesh.m_VertexCount == 4);
    CHECK(Mesh.GetPosition(2).m_X == 1.0f && Mesh.GetPosition(2).m_Z == 1.0f && Data.GetMesh(1).m_Triangles.empty());

    // One byte short the name is cut off; a corner that is not there would be read from somewhere else.
    CHECK(!CgoData({ File.data(), File.size() - 1 }).IsValid() && !CgoData().IsValid());
    const size_t FirstCorner = File.size() - cgl::collision::CgoHeader::kNameSize - 3 * sizeof(cgl::collision::CgoTriangle);
    File[FirstCorner] = 4;
    CHECK(!CgoData(File).IsValid());
}

static bool IsNear(const tp::K_MATH::CVector& Left, const tp::K_MATH::CVector& Right)
{
    static constexpr float kTolerance = 0.0001f;

    return fabsf(Left.m_X - Right.m_X) < kTolerance && fabsf(Left.m_Y - Right.m_Y) < kTolerance && fabsf(Left.m_Z - Right.m_Z) < kTolerance;
}

/** @brief An effect at an actor: along the actor's axes, on the floor if it is to be there, and turned with it. */
static void TestEffectPlace(void)
{
    static constexpr float kQuarter = std::numbers::pi_v<float> / 2.0f;

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Square = World.Load(MakeCollisionFile(20.0f, 0x0301, cgl::collision::CgoMesh::kNone));
    PlacedCollision Floor;
    World.PlaceMovable(Square, CollisionGroup::Floor, {}, Floor);

    // It stands half a metre over the floor and looks along x.
    CActorModelBase Actor;
    tp::K_MATH::CMatrix Place = tp::K_MATH::MakeRotationY(kQuarter);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, { 1.0f, 0.5f, 2.0f });
    Actor.SetMatrix(Place);

    alignas(4) uint8_t Bytes[sizeof(snow::EffectPlace)] = {};
    auto& Wanted = *reinterpret_cast<snow::EffectPlace*>(Bytes);
    Wanted.m_Offset[2] = 3.0f;
    Wanted.m_Angles[1] = 90.0f;
    tp::K_MATH::CMatrix Found = Actor.GetEffects().FindPlace(Wanted);
    CHECK(IsNear(Found.GetColumn(tp::K_MATH::kTranslationColumn), { 4.0f, 0.5f, 2.0f }));
    CHECK(IsNear(Found.GetColumn(tp::K_MATH::kForwardColumn), { 0.0f, 0.0f, -1.0f }));

    Wanted.m_bOnFloor = 1;
    Wanted.m_FloorAbove = 1.0f;
    Wanted.m_FloorDepth = 2.0f;
    Found = Actor.GetEffects().FindPlace(Wanted);
    CHECK(IsNear(Found.GetColumn(tp::K_MATH::kTranslationColumn), { 4.0f, 0.0f, 2.0f }));

    // The floor is half a metre under it, but only a quarter is looked at.
    Wanted.m_FloorDepth = 1.25f;
    Found = Actor.GetEffects().FindPlace(Wanted);
    CHECK(IsNear(Found.GetColumn(tp::K_MATH::kTranslationColumn), { 4.0f, 0.5f, 2.0f }));

    World.Remove(Floor);
    World.Unload(Square);

    CHECK(snow::GroundMaterials::ToMaterial(-1) == snow::GroundMaterial::Stone);
    CHECK(snow::GroundMaterials::ToMaterial(99) == snow::GroundMaterial::Pipe);
}

/** @brief The constants of a decal: those of its shape are what the game's own function makes of the same numbers. */
static void TestDecalConstants(void)
{
    static constexpr float kExpected[2][10] = {
        { 0.309017f, 0.0f, 3.236068f, 0.05f, 0.025f, 0.05f, 40.0f, 0.25f, 0.8f, -1.0f },
        { 0.9238795f, 0.5555702f, 2.7151091f, 0.1f, 0.025f, 0.0625f, 26.666666f, 0.0f, 0.2f, 0.65f },
    };

    tp::gx::SceneDecal Decals[2];
    Decals[0].m_Size = { 1.3f, 0.1f, 0.7f };
    Decals[0].m_AngleStart = 0.8f;
    Decals[0].m_AngleEnd = 1.0f;
    Decals[0].m_HeightStart = 0.5f;
    Decals[0].m_HeightEnd = 1.0f;
    Decals[0].m_Dissolved = 0.25f;
    Decals[1].m_Size = { 1.3f, 0.2f, 0.7f };
    Decals[1].m_AngleStart = 0.25f;
    Decals[1].m_AngleEnd = 0.5f;
    Decals[1].m_HeightStart = 0.25f;
    Decals[1].m_HeightEnd = 0.5f;
    Decals[1].m_Thickness = 0.2f;
    Decals[1].m_CylinderRate = 0.65f;

    for (size_t Index = 0; Index < std::size(Decals); ++Index)
    {
        Decals[Index].m_Place = tp::K_MATH::MakeRotationZ(0.7f);
        const tp::rs::CbDecal Shape = tp::rs::PassDecal::MakeShape(Decals[Index]);
        const float Found[] = { Shape.m_AngleFadeOutStartCosTheta,    Shape.m_AngleFadeOutEndCosTheta,
                                Shape.m_AngleFadeOutReciprocalCosDifference, Shape.m_BoxHeight,
                                Shape.m_HeightFadeOutStartBoxHeight,  Shape.m_HeightFadeOutEndBoxHeight,
                                Shape.m_HeightFadeOutReciprocalRange, Shape.m_AlphaTestThreshold,
                                Shape.m_Thickness,                    Shape.m_CylinderProjectionAngleRate };

        for (size_t Number = 0; Number < std::size(Found); ++Number)
        {
            CHECK(fabsf(Found[Number] - kExpected[Index][Number]) < 0.00001f * (1.0f + fabsf(kExpected[Index][Number])));
        }
    }

    // A corner of the box goes to its place in the world, and back.
    Decals[0].m_Place = tp::K_MATH::MakeRotationY(0.4f);
    Decals[0].m_Place.SetColumn(tp::K_MATH::kTranslationColumn, { 5.0f, -2.0f, 9.0f });
    const tp::rs::CbDecalMatrix Matrix = tp::rs::PassDecal::MakeMatrix(Decals[0]);
    const float Corner[4] = { 1.0f, -1.0f, 1.0f, 1.0f };
    float World[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

    for (size_t Row = 0; Row < 3; ++Row)
    {
        World[Row] = std::inner_product(std::begin(Corner), std::end(Corner), Matrix.m_World[Row], 0.0f);
    }

    for (size_t Row = 0; Row < 3; ++Row)
    {
        CHECK(fabsf(std::inner_product(std::begin(World), std::end(World), Matrix.m_InvWorld[Row], 0.0f) - Corner[Row]) < 0.0001f);
        CHECK(Matrix.m_WorldRotOnly[Row][3] == 0.0f);
    }

    CHECK(World[1] == -2.1f);
}

static void TestCollisionWorld(void)
{
    static constexpr uint32_t kFloor = ToMask(CollisionGroup::Floor);
    static constexpr uint32_t kBox = ToMask(CollisionGroup::Box);
    static constexpr uint32_t kPartGroup = 5;
    const tp::K_MATH::CVector Up = { 0.0f, 1.0f, 0.0f };
    CollisionWorld World;
    CollisionMeshes Floor = World.Load(MakeCollisionFile(20.0f, 0x0301, cgl::collision::CgoMesh::kNone));
    World.PlaceFixed(Floor, CollisionGroup::Floor, { 3, 7 }, nullptr);

    // From above, and only from above; the triangle without an area is gone.
    const CollisionHit Below = World.CheckFloor({ 4.0f, 0.5f, -3.0f }, 1.0f, 3.0f);
    CHECK(Below.m_bHit && IsNear(Below.m_Point, { 4.0f, 0.0f, -3.0f }) && IsNear(Below.m_Normal, Up));
    CHECK(Below.m_Material == 3 && Below.m_Number == 1 && Below.m_Group == 0 && Below.m_Owner.m_Index == 3 && Below.m_Owner.m_Serial == 7);
    CHECK(World.GetManager().GetMesh(Floor.m_Entries[0].m_Mesh)->m_Triangles.size() == 2);
    CHECK(!World.CheckLine({ 4.0f, -1.0f, -3.0f }, { 4.0f, 1.0f, -3.0f }, kFloor).m_bHit);
    CHECK(!World.CheckFloor({ 4.0f, 0.5f, -3.0f }, 1.0f, 1.4f).m_bHit && !World.CheckFloor({ 14.0f, 0.5f, 0.0f }, 1.0f, 3.0f).m_bHit);
    CHECK(!World.CheckLine({ 4.0f, 1.0f, 0.0f }, { 4.0f, -1.0f, 0.0f }, ToMask(CollisionGroup::Wall)).m_bHit);
    CHECK(!World.CheckLine({ 4.0f, 1.0f, 0.0f }, { 4.0f, 1.0f, 0.0f }, kFloor).m_bHit);

    // Over the edge a sphere touches it sideways: from (13, 4) to the edge at 10 it is 5 metres.
    const CollisionHit Edge = World.CheckSphere({ 13.0f, 4.0f, 0.0f }, 5.5f, kFloor);
    CHECK(Edge.m_bHit && IsNear(Edge.m_Point, { 10.0f, 0.0f, 0.0f }) && IsNear(Edge.m_Normal, { 0.6f, 0.8f, 0.0f }));
    CHECK(!World.CheckSphere({ 13.0f, 4.0f, 0.0f }, 4.5f, kFloor).m_bHit);

    const CollisionHit Swept = World.CheckCapsule({ -30.0f, 2.0f, 1.0f }, { 0.0f, 0.5f, 1.0f }, 0.75f, kFloor);
    CHECK(Swept.m_bHit && IsNear(Swept.m_Point, { 0.0f, 0.0f, 1.0f }) && IsNear(Swept.m_Normal, Up));

    // A thing that is moved: five metres up and stood on its edge, so that its front looks along -x. Its point goes with it.
    CollisionMeshes Door = World.Load(MakeCollisionFile(2.0f, 0xFFFF, kPartGroup));
    PlacedCollision Placed;
    World.PlaceMovable(Door, CollisionGroup::Box, {}, Placed);
    World.Move(Placed,
               { { { 0.0f, -1.0f, 0.0f, 1.0f }, { 1.0f, 0.0f, 0.0f, 5.0f }, { 0.0f, 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 1.0f } } });

    const CollisionHit Front = World.CheckLine({ -5.0f, 5.5f, 0.5f }, { 5.0f, 5.5f, 0.5f }, kFloor | kBox);
    CHECK(Front.m_bHit && Front.m_Group == static_cast<int32_t>(CollisionGroup::Box) && IsNear(Front.m_Point, { 1.0f, 5.5f, 0.5f }));
    CHECK(IsNear(Front.m_Normal, { -1.0f, 0.0f, 0.0f }) && IsNear(World.GetPointNow(Front), Front.m_Point));

    World.Move(Placed,
               { { { 1.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 9.0f }, { 0.0f, 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 1.0f } } });
    CHECK(IsNear(World.GetPointNow(Front), { 0.5f, 9.0f, 0.5f }));
    CHECK(World.CheckRay({ 0.5f, 12.0f, 0.5f }, { 0.0f, -1.0f, 0.0f }, 20.0f, kFloor | kBox).m_Instance == Front.m_Instance);

    World.SetPartGroupEnabled(Placed, kPartGroup + 1, false);
    CHECK(World.CheckRay({ 0.5f, 12.0f, 0.5f }, { 0.0f, -1.0f, 0.0f }, 20.0f, kBox).m_bHit);
    World.SetPartGroupEnabled(Placed, kPartGroup, false);
    CHECK(!World.CheckRay({ 0.5f, 12.0f, 0.5f }, { 0.0f, -1.0f, 0.0f }, 20.0f, kBox).m_bHit);
    World.SetEnabled(Placed, true);
    CHECK(World.CheckRay({ 0.5f, 12.0f, 0.5f }, { 0.0f, -1.0f, 0.0f }, 20.0f, kBox).m_bHit);

    World.Remove(Placed);
    CHECK(!World.CheckRay({ 0.5f, 12.0f, 0.5f }, { 0.0f, -1.0f, 0.0f }, 20.0f, kBox).m_bHit);
    World.RemoveAll();
    CHECK(!World.CheckFloor({ 4.0f, 0.5f, -3.0f }, 1.0f, 3.0f).m_bHit);
}

/** @brief The grid must not lose anything: what a world with many things finds is the nearest of what each of them alone gives. */
static void TestCollisionGrid(void)
{
    using namespace cgl::collision;

    static constexpr int kThings = 300;
    static constexpr int kQuestions = 400;
    static constexpr float kWide = 900.0f;
    uint32_t State = 1;
    const auto Random = [&State](float Low, float High)
    {
        State = State * 1664525u + 1013904223u; // a common pair for a generator of this kind

        return Low + (High - Low) * static_cast<float>(State >> 8) / static_cast<float>(1u << 24);
    };

    struct Thing
    {
        ShapeSet m_Set;
        CollisionManager m_Alone;
    };

    CollisionManager All;
    std::vector<std::unique_ptr<Thing>> Things;

    for (int Index = 0; Index < kThings; ++Index)
    {
        auto New = std::make_unique<Thing>();
        const float Size = powf(2.0f, Random(-2.0f, 10.0f)); // from centimetres to more than the largest cells
        const Sphere Ball = { { Random(-kWide, kWide), Random(-20.0f, 20.0f), Random(-kWide, kWide) }, Size * 0.25f };
        New->m_Set.AddSphere(Ball, static_cast<uint16_t>(Index));
        All.Place(All.AddShapes(New->m_Set), 1);
        New->m_Alone.Place(New->m_Alone.AddShapes(New->m_Set), 1);
        Things.push_back(std::move(New));
    }

    int Hits = 0;
    int Wrong = 0;

    for (int Index = 0; Index < kQuestions; ++Index)
    {
        const CVector From = { Random(-kWide, kWide), Random(-30.0f, 300.0f), Random(-kWide, kWide) };
        const Segment Ray = MakeSegment(From, From + CVector{ Random(-400.0f, 400.0f), Random(-200.0f, 0.0f), Random(-400.0f, 400.0f) });
        const Sphere Ball = { From, Random(0.1f, 60.0f) };
        float NearestCut = FLT_MAX;
        float NearestTouch = FLT_MAX;

        for (const std::unique_ptr<Thing>& Other : Things)
        {
            NearestCut = std::min(NearestCut, Other->m_Alone.Cast(Ray, 0).m_Distance);
            NearestTouch = std::min(NearestTouch, Other->m_Alone.Touch(Ball, 0).m_Distance);
        }

        Hits += NearestCut < FLT_MAX ? 1 : 0;
        Wrong += All.Cast(Ray, 0).m_Distance != NearestCut ? 1 : 0;
        Wrong += All.Touch(Ball, 0).m_Distance != NearestTouch ? 1 : 0;
    }

    CHECK(Wrong == 0 && Hits > kQuestions / 10 && Hits < kQuestions);
}

static void TestCollisionVolumes(void)
{
    using namespace cgl::collision;

    // A flat ring and one point over it: the smallest sphere goes through the ring's two farthest points only if the third is inside.
    const CVector Points[] = {
        { 3.0f, 0.0f, 0.0f }, { -3.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 3.0f }, { 0.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 1.0f }
    };
    const Sphere Smallest = MakeSmallestSphere(Points);
    CHECK(IsNear(Smallest.m_Center, {}) && fabsf(Smallest.m_Radius - 3.0f) < 0.0001f);
    CHECK(MakeQuickSphere(Points).m_Radius > Smallest.m_Radius);

    const AxisBox Box = MakeAxisBox(Points);
    CHECK(IsNear(Box.m_Min, { -3.0f, 0.0f, 0.0f }) && IsNear(Box.m_Max, { 3.0f, 1.0f, 3.0f }));

    // Whatever way the turned box lies, every point is in it.
    const TurnedBox Turned = MakeTurnedBox(Points);

    for (const CVector& Point : Points)
    {
        const CVector Inside = Absolute(Turn(Invert(Turned.m_Rotation), Point - Turned.m_Center));
        CHECK(Inside.m_X <= Turned.m_HalfSize.m_X + 0.001f && Inside.m_Y <= Turned.m_HalfSize.m_Y + 0.001f &&
              Inside.m_Z <= Turned.m_HalfSize.m_Z + 0.001f);
    }
}

/** @brief Handles may outlive the loader: the last of them then takes the pack along. */
static void TestAbandonedPack(void)
{
    struct WatchedPack final : public tp::res::ResourcePack
    {
        explicit WatchedPack(int32_t& Count) noexcept : ResourcePack(tp::fnd::HashTextPtr("watched")), m_Count(Count) { ++m_Count; }
        ~WatchedPack(void) override { --m_Count; }

        int32_t& m_Count;
    };

    int32_t Count = 0;
    auto Pack = std::make_unique<WatchedPack>(Count);
    tp::fnd::SharedHandle<tp::res::ResourcePack> First(Pack.get());
    tp::fnd::SharedHandle<tp::res::ResourcePack> Second = First;

    tp::res::ResourcePack::Abandon(std::move(Pack));
    First.Reset();
    CHECK(Count == 1);

    Second.Reset();
    CHECK(Count == 0);

    tp::res::ResourcePack::Abandon(std::make_unique<WatchedPack>(Count));
    CHECK(Count == 0);
}

/** @brief Without archives every PACK is a file of its own in the developer's folder; without that folder either there is no game. */
static void TestLooseFiles(void)
{
    static const uint32_t kEmptyPack[] = { 0x4B434150, 4, 44, 44, 0, 0, 0, 0, 0, 0, 0 };
    static constexpr int32_t kMaxUpdates = 2000; // a millisecond each

    const std::filesystem::path Folder = std::filesystem::temp_directory_path() / "libtp_tests_loose";
    std::filesystem::create_directories(Folder / "snow");
    std::ofstream(Folder / "snow" / "there", std::ios::binary).write(reinterpret_cast<const char*>(kEmptyPack), sizeof(kEmptyPack));

    const std::string Loose = Folder.string() + "/";
    const std::string Nowhere = Loose + "nowhere/";
    const tp::res::ResourceFactory Factory;
    std::string Error;

    {
        tp::res::ResourceLoader Loader;
        CHECK(!Loader.Initialize(Factory, Nowhere.c_str(), Nowhere.c_str(), Error) && !Error.empty());
    }

    tp::res::ResourceLoader Loader;
    CHECK(Loader.Initialize(Factory, Nowhere.c_str(), Loose.c_str(), Error));

    const tp::fnd::SharedHandle<tp::res::ResourcePack> There = Loader.Load(tp::fnd::HashTextPtr("snow/there"));
    const tp::fnd::SharedHandle<tp::res::ResourcePack> Missing = Loader.Load(tp::fnd::HashTextPtr("snow/missing"));

    for (int32_t Update = 0; Update < kMaxUpdates && (There->IsLoading() || Missing->IsLoading()); ++Update)
    {
        Loader.Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    CHECK(There->IsReady());
    CHECK(!Missing->IsReady());

    Loader.Finalize();
    std::filesystem::remove_all(Folder);
}

/** @brief A table with one sheet "point" of two rows: number 7 looks along x, number 9 has no angle. */
static std::vector<uint8_t> MakePointTable(void)
{
    static constexpr uint32_t kColumns = 6;
    static constexpr char kFirstName[] = "door";
    using Kind = ScriptCell::Kind;

    const auto Number = [](uint32_t Value) { return ScriptCell{ Kind::Number, Value }; };
    const auto Float = [](float Value) { return ScriptCell{ Kind::Float, std::bit_cast<uint32_t>(Value) }; };
    const uint32_t CellsOffset = sizeof(ScriptTableHeader) + sizeof(ScriptSheet);
    const uint32_t TextOffset = CellsOffset + 2 * kColumns * sizeof(ScriptCell);
    const ScriptCell Cells[2 * kColumns] = {
        { Kind::Text, TextOffset }, Number(7), Float(1.0f), Float(2.0f), Float(3.0f), Float(90.0f), //
        { Kind::Empty, 0 },         Number(9), Float(4.0f), Float(5.0f), Float(6.0f), { Kind::Empty, 0 },
    };

    ScriptTableHeader Header = {};
    memcpy(Header.m_Magic, ScriptTableHeader::kMagic, sizeof(Header.m_Magic));
    Header.m_SheetCount = 1;
    Header.m_SheetsOffset = sizeof(ScriptTableHeader);

    ScriptSheet Sheet = {};
    memcpy(Sheet.m_Name, "point", sizeof("point"));
    Sheet.m_RowCount = 2;
    Sheet.m_ColumnCount = kColumns;
    Sheet.m_CellsOffset = CellsOffset;

    std::vector<uint8_t> File;
    const auto Append = [&File](const void* pBytes, size_t Count)
    { File.insert(File.end(), static_cast<const uint8_t*>(pBytes), static_cast<const uint8_t*>(pBytes) + Count); };

    Append(&Header, sizeof(Header));
    Append(&Sheet, sizeof(Sheet));
    Append(Cells, sizeof(Cells));
    Append(kFirstName, sizeof(kFirstName));

    return File;
}

static void TestScriptTable(void)
{
    const std::vector<uint8_t> File = MakePointTable();
    const ScriptTable Table(File);
    CHECK(Table.IsValid() && Table.FindSheet("point") == 0 && Table.FindSheet("poin") == ScriptTable::kNotFound);
    CHECK(Table.GetRowCount(0) == 2 && Table.GetText(0, 0, 0) == "door" && Table.GetText(0, 1, 0).empty());
    CHECK(Table.GetInt(0, 1, 1) == 9 && Table.GetFloat(0, 1, 4) == 6.0f && Table.GetInt(0, 2, 1) == 0 && Table.GetInt(0, 0, 6) == 0);

    tp::K_MATH::CMatrix Point;
    CHECK(Table.FindPoint(7, Point) && IsNear(Point.GetColumn(tp::K_MATH::kTranslationColumn), { 1.0f, 2.0f, 3.0f }));
    CHECK(IsNear(Point.GetColumn(2), { 1.0f, 0.0f, 0.0f }) && !Table.FindPoint(8, Point));

    // A text without an end, and cells that are cut off.
    CHECK(Table.GetAreas().empty() && !ScriptTable({ File.data(), File.size() - 1 }).IsValid());
    CHECK(!ScriptTable({ File.data(), sizeof(ScriptTableHeader) + sizeof(ScriptSheet) + 8 }).IsValid() && !ScriptTable().IsValid());

    // More places than the file has room for.
    std::vector<uint8_t> Damaged = File;
    reinterpret_cast<ScriptTableHeader*>(Damaged.data())->m_AreaCount = 100;
    CHECK(!ScriptTable(Damaged).IsValid());
}

/** @brief Counts what is asked of it, goes one metre a frame, and wants to be removed in its third. */
class WalkingActor final : public CActor
{
public:
    int32_t m_Frames = 0;
    int32_t m_Landings = 0;

protected:
    bool ExecuteSecond(float) override
    {
        AddWay({ 1.0f, 0.0f, 0.0f });

        return ++m_Frames < 3;
    }

    void OnLanding(const CollisionHit&) override { ++m_Landings; }
};

static void TestActor(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeCollisionFile(20.0f, kStone, cgl::collision::CgoMesh::kNone));
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);

    auto Walker = std::make_unique<WalkingActor>();
    const CActor::Handle Which = Walker->GetHandle();
    CHECK(CActor::Find(Which) == Walker.get() && Walker->GetOwner().m_Serial == Which.m_Serial);

    // Put into the air it only knows how far the floor is; put on it from there, it lands.
    tp::K_MATH::CMatrix Place;
    Place.SetColumn(tp::K_MATH::kTranslationColumn, { 2.0f, 3.0f, 0.0f });
    Walker->PlaceAt(Place, false);
    CHECK(Walker->IsInAir() && !Walker->GetFloor().m_bHit && Walker->GetPosition().m_Y == 3.0f);
    Walker->PlaceAt(Place, true);
    CHECK(!Walker->IsInAir() && Walker->GetFloor().m_bHit && IsNear(Walker->GetPosition(), { 2.0f, 0.0f, 0.0f }));
    CHECK(Walker->m_Landings == 1);

    Walker->ApplyWay();
    const float Start = Walker->GetPosition().m_X;
    CHECK(Walker->Execute(kSeconds) && Walker->GetWay().m_X == 1.0f);
    Walker->ApplyWay();
    CHECK(Walker->GetPosition().m_X == Start + 1.0f && Walker->GetWay().m_X == 0.0f && Walker->GetLastWay().m_X == 1.0f);

    // A push from outside counts in the next frame, together with its own way.
    Walker->SetNextWay({ 0.0f, 0.0f, 2.0f });
    CHECK(Walker->Execute(kSeconds) && IsNear(Walker->GetWay(), { 1.0f, 0.0f, 2.0f }) && !Walker->Execute(kSeconds));

    // Over the edge there is no floor, and it stays where it is.
    Walker->SetPosition({ 30.0f, 1.0f, 0.0f });
    CHECK(!Walker->PutOnFloor(5.0f, false, 0.1f) && Walker->GetPosition().m_Y == 1.0f);
    Walker->SetWay({ 0.0f, -0.5f, 0.0f });
    CHECK(!Walker->CollideWithLevel(kSeconds, 0) && Walker->IsInAir() && Walker->GetWay().m_Y == -0.5f);
    Walker->ApplyWay();

    // A way that leads through the floor ends on it.
    Walker->SetPosition({ 2.0f, 0.3f, 0.0f });
    Walker->SetWay({ 0.4f, -0.8f, 0.0f });
    CHECK(Walker->CollideWithLevel(kSeconds, 0) && !Walker->IsInAir());
    Walker->ApplyWay();
    CHECK(std::fabs(Walker->GetPosition().m_Y) < 1e-4f && Walker->GetPosition().m_X > 2.1f && Walker->GetPosition().m_X < 2.2f);

    Walker.reset();
    CHECK(CActor::Find(Which) == nullptr);
    World.RemoveAll();
    World.Unload(Floor);
}

static void TestActorMan(void)
{
    static constexpr int32_t kFramesUntilDeleted = 5;

    ActorMan& Actors = ActorMan::GetInstance();
    CActor* const pFirst = Actors.Create(ActorMan::ClassNumber::Event, {});
    CActor* const pSecond = Actors.Create(ActorMan::ClassNumber::Event, {});
    const CActor::Handle First = pFirst->GetHandle();
    const CActor::Handle Second = pSecond->GetHandle();
    CHECK(Actors.GetActors().size() == 2 && pSecond->GetNumber() == pFirst->GetNumber() + 1);

    // Removed, it takes no more part, but its handle finds it for some frames.
    Actors.Remove(*pFirst);
    CHECK(Actors.GetActors().size() == 1 && CActor::Find(First) == pFirst && pFirst->IsDead());

    for (int32_t Frame = 1; Frame < kFramesUntilDeleted; ++Frame)
    {
        Actors.DeleteRemoved();
    }

    CHECK(CActor::Find(First) != nullptr);
    Actors.DeleteRemoved();
    CHECK(CActor::Find(First) == nullptr);

    Actors.Remove(*pSecond, true);
    CHECK(CActor::Find(Second) == nullptr && Actors.GetActors().empty());
}

/** @brief Commands for a test: write down a number, call a list, wait in two ways, begin again. */
enum TestCommand : uint32_t
{
    TestCommand_Note,
    TestCommand_Call,
    TestCommand_Wait,
    TestCommand_WaitFromHere,
    TestCommand_Restart,
    kTestCommands,
};

static std::vector<uint32_t> s_Notes;

static void TestActionCommands(void)
{
    using tp::fwk::ActionCommand;
    using tp::fwk::ActionCommandExecutorBase;

    static constexpr size_t kNotesOfLoop = 6;

    static const ActionCommandExecutorBase::Handler kHandlers[kTestCommands] = {
        [](ActionCommandExecutorBase&, const ActionCommand& Command) { s_Notes.push_back((&Command.m_Type)[1]); },
        [](ActionCommandExecutorBase& Executor, const ActionCommand& Command) { Executor.Call((&Command.m_Type)[1]); },
        [](ActionCommandExecutorBase& Executor, const ActionCommand& Command)
        {
            if (Executor.GetListTime() < Command.As<std::pair<uint32_t, float>>().second)
            {
                Executor.Wait();
            }
        },
        [](ActionCommandExecutorBase& Executor, const ActionCommand& Command)
        { Executor.WaitFor(Command.As<std::pair<uint32_t, float>>().second); },
        [](ActionCommandExecutorBase& Executor, const ActionCommand&)
        {
            if (s_Notes.size() < kNotesOfLoop)
            {
                Executor.Restart();
            }
        },
    };

    const auto Note = [](uint32_t Number) { return ActionFile::Make(TestCommand_Note, Number); };
    const auto Call = [](const char* Name) { return ActionFile::Make(TestCommand_Call, tp::fnd::HashText(Name)); };

    ActionFile Common;
    Common.Add("run", { Note(1), Call("inner"), Note(4), ActionFile::Make(TestCommand_Wait, 0.5f), Note(5) });
    Common.Add("inner", { Note(2), ActionFile::Make(TestCommand_Wait, 0.25f), Note(3) });
    Common.Add("endless", { Note(9), Call("endless") });
    ActionFile Own;
    Own.Add("inner", { Note(7) });

    const std::vector<uint8_t> CommonBytes = Common.Write();
    const std::vector<uint8_t> OwnBytes = Own.Write();
    const auto CommonFile = LoadActions(CommonBytes);
    const auto OwnFile = LoadActions(OwnBytes);
    CHECK(CommonFile->GetParam() != nullptr && CommonFile->Find(tp::fnd::HashText("inner")) != nullptr);
    CHECK(OwnFile->Find(tp::fnd::HashText("run")) == nullptr);

    // What need not wait is done at once, in the list that is called too; the caller goes on when that one is over.
    ActionCommandExecutorBase Executor(kHandlers);
    Executor.AddFile(*CommonFile);
    s_Notes.clear();
    CHECK(!Executor.Play("walk") && Executor.Play("run") && s_Notes == std::vector<uint32_t>({ 1, 2 }));
    CHECK(strcmp(Executor.GetListName(), "inner") == 0 && !Executor.Update(0.125f) && s_Notes.size() == 2);
    CHECK(!Executor.Update(0.125f) && s_Notes == std::vector<uint32_t>({ 1, 2, 3, 4 }) && strcmp(Executor.GetListName(), "run") == 0);
    CHECK(Executor.Update(0.5f) && s_Notes.back() == 5 && !Executor.IsPlaying());

    // A list of the file that came last wins, and one that calls itself comes to an end.
    Executor.AddFile(*OwnFile);
    s_Notes.clear();
    CHECK(Executor.Play("run") && s_Notes == std::vector<uint32_t>({ 1, 7, 4 }));
    CHECK(Executor.Play("endless") && !Executor.IsPlaying() && s_Notes.back() == 9);

    // Two waits from where they stand follow each other; a list that begins again does so at once, and its time with it.
    ActionFile Waits;
    const ActionFile::Command WaitFromHere = ActionFile::Make(TestCommand_WaitFromHere, 0.5f);
    const ActionFile::Command Again = ActionFile::Make(TestCommand_Restart);
    Waits.Add("waits", { Note(1), WaitFromHere, Note(2), WaitFromHere, Note(3) });
    Waits.Add("loop", { Note(1), WaitFromHere, Note(2), Again });
    const std::vector<uint8_t> WaitBytes = Waits.Write();
    const auto WaitFile = LoadActions(WaitBytes);
    Executor.RemoveFiles();
    Executor.AddFile(*WaitFile);
    s_Notes.clear();
    CHECK(Executor.Play("waits") && !Executor.Update(0.25f) && s_Notes.size() == 1);
    CHECK(!Executor.Update(0.25f) && s_Notes.size() == 2 && !Executor.Update(0.25f) && s_Notes.size() == 2);
    CHECK(Executor.Update(0.25f) && s_Notes == std::vector<uint32_t>({ 1, 2, 3 }));
    s_Notes.clear();
    CHECK(Executor.Play("loop") && !Executor.Update(0.5f) && s_Notes == std::vector<uint32_t>({ 1, 2, 1 }));
    CHECK(!Executor.Update(0.25f) && s_Notes.size() == 3 && !Executor.Update(0.25f) && s_Notes.size() == 5 && Executor.Update(0.5f));

    // Damaged: cut off anywhere, the file has nothing, or at least nothing that reaches past its end.
    for (size_t Size = 0; Size < CommonBytes.size(); Size += 4)
    {
        LoadActions({ CommonBytes.begin(), CommonBytes.begin() + static_cast<ptrdiff_t>(Size) });
    }
}

static void TestTurnByCamera(void)
{
    using tp::K_MATH::CVector;

    // Straight on, up in the picture is where the camera looks, and right is its right.
    const tp::K_MATH::CMatrix Ahead;
    CHECK(IsNear(snow::TurnByCamera(Ahead, { 0.0f, 1.0f }), { 0.0f, 0.0f, 1.0f }));
    CHECK(IsNear(snow::TurnByCamera(Ahead, { 0.5f, 0.0f }), { -0.5f, 0.0f, 0.0f }));
    CHECK(IsNear(snow::TurnByCamera(Ahead, { 0.04f, 0.0f }), CVector()));

    // Looking down or up changes nothing, and in a corner it is not longer.
    static constexpr float kSteep = 1.2f;
    const CVector Down = snow::TurnByCamera(tp::K_MATH::MakeRotationX(kSteep), { 1.0f, 1.0f });
    const CVector Up = snow::TurnByCamera(tp::K_MATH::MakeRotationX(-kSteep), { 1.0f, 1.0f });
    CHECK(IsNear(Down, Up) && IsNear(tp::K_MATH::GetLength(Down), 1.0f) && Down.m_X < 0.0f && Down.m_Z > 0.0f);
}

/** @brief The sticks and the buttons of the game, out of the devices. */
static void TestPlayerInput(void)
{
    using tp::hid::KeyCode;

    InputManager Manager;
    tp::hid::Keyboard::KeySet Keys;
    std::array<tp::hid::PadRawState, tp::hid::kPadCount> Pads;
    const PlayerInput& Input = Manager.GetPlayerInput();
    Manager.Update(Keys, {}, Pads, true);

    // Two keys are a corner of the stick; with the walking key it is a small way out.
    Keys.set(static_cast<size_t>(KeyCode::W));
    Keys.set(static_cast<size_t>(KeyCode::D));
    Keys.set(static_cast<size_t>(KeyCode::Space));
    Manager.Update(Keys, {}, Pads, true);
    CHECK(IsNear(Input.m_Move.m_X, sqrtf(0.5f)) && IsNear(Input.m_Move.m_Y, sqrtf(0.5f)) && Input.m_bJumpPressed);
    Keys.reset(static_cast<size_t>(KeyCode::D));
    Keys.set(static_cast<size_t>(KeyCode::Alt));
    Keys.set(static_cast<size_t>(KeyCode::F));
    Manager.Update(Keys, {}, Pads, true);
    CHECK(Input.m_Move.m_X == 0.0f && Input.m_Move.m_Y > 0.1f && Input.m_Move.m_Y < 0.5f && !Input.m_bJumpPressed && Input.m_bUsePressed);

    // The pad's stick is all the way out a little before its rim.
    static constexpr int32_t kNearRim = 31000;
    Keys.reset();
    Pads[0].m_bIsConnected = true;
    Pads[0].m_Buttons = tp::hid::PAD_A;
    Pads[0].m_LeftStickX = -kNearRim;
    Pads[0].m_RightStickX = kNearRim;
    Manager.Update(Keys, {}, Pads, true);
    CHECK(Input.m_Move.m_X == -1.0f && Input.m_Look.m_X > 0.5f && Input.m_bJumpPressed && !Input.m_bUsePressed);

    Manager.Update(Keys, {}, Pads, false);
    CHECK(Input.m_Move.m_X == 0.0f && Input.m_Look.m_X == 0.0f && !Input.m_bJumpPressed);
}

/** @brief Numbers to move by, near those of the game. */
static std::unique_ptr<snow::RunnerSpec> MakeRunnerSpec(void)
{
    auto Spec = std::make_unique<snow::RunnerSpec>();
    memset(Spec.get(), 0, sizeof(*Spec));
    Spec->m_WaistHeight = 1.0f;
    Spec->m_Radius = 0.5f;
    Spec->m_Gravity = 5.0f;
    Spec->m_StopTime = 0.075f;
    Spec->m_HighFall = 8.0f;

    for (snow::MoveStage* const pStage : { &Spec->m_Walk, static_cast<snow::MoveStage*>(&Spec->m_Run) })
    {
        pStage->m_Speed = 1.0f;
        pStage->m_Acceleration = 60.0f;
        pStage->m_Braking = 60.0f;
        pStage->m_TurnSpeed = 10.0f;
        pStage->m_StickLength = 0.1f;
    }

    Spec->m_Run.m_Speed = 6.0f;
    Spec->m_Run.m_StickLength = 0.85f;
    Spec->m_Jump = { 16.0f, 1.0f, 60.0f, 60.0f, 1.0f, 1.0f, 1.0f, snow::SpeedDirection::ByStick, {}, 0.1f };
    Spec->m_SecondJump = { 12.0f, 1.0f, 60.0f, 60.0f, 1.0f, 1.0f, 1.0f, snow::SpeedDirection::ByStick, {}, 0.3f };

    return Spec;
}

/** @brief Somebody on a square of twenty metres, with a stick and a button, without a model and without actions. */
static void TestPlayerMoves(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;

    class Walker final : public snow::ActorActionBody
    {
    public:
        bool m_bJumps = false;
        mutable std::vector<int32_t> m_Told; // what the scripts are to know

        bool IsJumpPressed(void) const noexcept override { return m_bJumps; }
        void TellScripts(int32_t Message) const override { m_Told.push_back(Message); }

        void Go(int32_t Frames)
        {
            for (int32_t Frame = 0; Frame < Frames; ++Frame)
            {
                PrepareExecute(kSeconds);
                Execute(kSeconds);
                UpdateModel(kSeconds);
                m_bJumps = false;
            }
        }
    };

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeCollisionFile(20.0f, kStone, cgl::collision::CgoMesh::kNone));
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);

    const std::unique_ptr<snow::RunnerSpec> Spec = MakeRunnerSpec();
    auto Who = std::make_unique<Walker>();
    Who->SetRunnerSpec(*Spec);
    Who->PlaceAt({}, true);
    Who->Go(3);
    CHECK(!Who->IsInAir() && Who->GetController().m_Mode == snow::MoveMode::Stand && IsNear(Who->GetPosition(), {}));

    // The stick a little out walks, all the way out runs, in both cases at the speed of the numbers after a moment.
    Who->SetStick({ 0.0f, 0.0f, 0.5f });
    Who->Go(30);
    CHECK(Who->GetController().m_Mode == snow::MoveMode::Walk && IsNear(tp::K_MATH::GetLength(Who->GetSpeedVector()), 1.0f));
    Who->SetStick({ 0.0f, 0.0f, 1.0f });
    Who->Go(30);
    CHECK(Who->GetController().m_Mode == snow::MoveMode::Run && IsNear(tp::K_MATH::GetLength(Who->GetSpeedVector()), 6.0f));
    CHECK(IsNear(Who->GetLastWay().m_Z, 6.0f * kSeconds) && Who->GetPosition().m_Y == 0.0f);

    // It turns to where the stick points, not at once, and walks on in that direction.
    Who->SetStick({ 1.0f, 0.0f, 0.0f });
    Who->Go(1);
    CHECK(Who->GetMatrix().GetColumn(tp::K_MATH::kForwardColumn).m_Z > 0.5f);
    Who->Go(40);
    CHECK(Who->GetMatrix().GetColumn(tp::K_MATH::kForwardColumn).m_X > 0.999f && Who->GetLastWay().m_X > 0.09f);

    // Let go, it stands after a moment.
    Who->SetStick({});
    Who->Go(20);
    CHECK(Who->GetController().m_Mode == snow::MoveMode::Stand && tp::K_MATH::GetLength(Who->GetLastWay()) < 0.001f);

    // A jump goes up, comes down where it began, and can be repeated once in the air, but no more.
    Who->m_bJumps = true;
    Who->Go(1);
    float Highest = 0.0f;
    int32_t Frames = 0;

    for (; Frames < 120 && (Frames < 5 || Who->IsInAir()); ++Frames)
    {
        Who->Go(1);
        Highest = std::max(Highest, Who->GetPosition().m_Y);
    }

    // The floor's height comes out of a ray, so it is not exactly the square's.
    CHECK(Highest > 2.0f && Highest < 3.0f && Frames > 30 && Frames < 60 && std::fabs(Who->GetPosition().m_Y) < 1e-4f);
    Who->Go(10);
    Who->m_bJumps = true;
    Who->Go(25);
    CHECK(Who->IsInAir());
    Who->m_bJumps = true;
    Who->Go(2);
    CHECK(Who->GetController().m_Mode == snow::MoveMode::SecondJump && Who->GetRiseSpeed() > 5.0f);
    Who->Go(25);
    Who->m_bJumps = true;
    Who->Go(2);
    CHECK(Who->GetController().m_JumpCount == 2 && Who->GetRiseSpeed() < 5.0f);
    CHECK(Who->m_Told == std::vector<int32_t>({ 219, 219, 219 }));

    // Over the edge it falls.
    Who->Go(120);
    Who->SetStick({ 1.0f, 0.0f, 0.0f });
    Who->Go(150);
    CHECK(Who->GetController().m_Mode == snow::MoveMode::Fall && Who->GetPosition().m_Y < -1.0f && Who->GetController().m_bFallsDeep);

    Who.reset();
    World.RemoveAll();
    World.Unload(Floor);
}

/** @brief The number of a floor: 0 is any floor, 100 tells the script of the map, and all others are deadly. */
static void TestFloorsWithNumbers(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;
    static constexpr int32_t kFrames = 5;

    class Walker final : public snow::ActorActionBody
    {
    public:
        mutable std::vector<int32_t> m_Told;
        int32_t m_Drowned = 0;

        void TellScripts(int32_t Message) const override { m_Told.push_back(Message); }
        void OnDeadlyGround(const CollisionHit& /*Ground*/) override { ++m_Drowned; }
    };

    struct Case
    {
        uint16_t m_Surface;
        bool m_bTells;
        bool m_bDrowns;
    };

    static constexpr Case kCases[] = { { kStone, false, false }, { kStone | 0xFF, false, false }, { kStone | 100, true, false },
                                       { kStone | 5, false, true } };

    CollisionWorld& World = CollisionWorld::GetInstance();
    const std::unique_ptr<snow::RunnerSpec> Spec = MakeRunnerSpec();

    for (const Case& Now : kCases)
    {
        CollisionMeshes Ground = World.Load(MakeCollisionFile(20.0f, Now.m_Surface, cgl::collision::CgoMesh::kNone));
        World.PlaceFixed(Ground, CollisionGroup::Floor, {}, nullptr);

        {
            Walker Who;
            Who.SetRunnerSpec(*Spec);
            Who.PlaceAt({}, true);

            for (int32_t Frame = 0; Frame < kFrames; ++Frame)
            {
                Who.PrepareExecute(kSeconds);
                Who.Execute(kSeconds);
                Who.UpdateModel(kSeconds);
            }

            CHECK(Who.m_Told == std::vector<int32_t>(Now.m_bTells ? kFrames : 0, 160));
            CHECK(Who.m_Drowned == (Now.m_bDrowns ? kFrames : 0));
        }

        World.RemoveAll();
        World.Unload(Ground);
    }
}

/** @brief The camera's way of going from one value to another: by a rate, or in a time. */
static void TestLerpParameter(void)
{
    static constexpr float kFrame = 1.0f / 60.0f;

    // By a rate: the share of what is left in every sixtieth of a second.
    lerp_parameter<float> ByRate = { 0.0f, 0.5f, 0.0f, 1e-3f };
    ByRate.SetTarget(1.0f);
    ByRate.Update(kFrame);
    CHECK(IsWithin(ByRate.Get(), 0.5f));
    ByRate.Update(kFrame);
    CHECK(IsWithin(ByRate.Get(), 0.75f) && IsWithin(ByRate.GetStep(), 0.25f) && ByRate.IsGoing());
    ByRate.Update(2.0f * kFrame);
    CHECK(ByRate.Get() == 1.0f && !ByRate.IsGoing());

    // It goes by a least step where the share would be smaller, but never past the target.
    lerp_parameter<float> AtLeast = { 0.0f, 0.1f, 0.4f, 1e-3f };
    AtLeast.SetTarget(1.0f);
    AtLeast.Update(kFrame);
    CHECK(IsWithin(AtLeast.Get(), 0.4f));
    AtLeast.Update(kFrame);
    AtLeast.Update(kFrame);
    CHECK(AtLeast.Get() == 1.0f);

    // In a time: slowly at both ends, half way after half of it, and there at the end.
    LerpOption InTime = LerpOption::InTime(1.0f, 0.5f);
    InTime.m_HandOver = 0.0f;
    lerp_parameter<float> Timed;
    Timed.Start(2.0f, 4.0f, InTime);
    Timed.Update(0.25f);
    CHECK(Timed.Get() > 2.0f && Timed.Get() < 2.5f && Timed.IsTimed());
    Timed.Update(0.25f);
    CHECK(IsWithin(Timed.Get(), 3.0f));
    Timed.Update(0.6f);
    CHECK(Timed.Get() == 4.0f && !Timed.IsGoing() && !Timed.IsTimed());

    // The rate takes over near the end of the time.
    lerp_parameter<float> HandedOver = { 0.0f, 0.1f, 0.0f, 1e-3f };
    HandedOver.Start(0.0f, 1.0f, LerpOption::InTime(1.0f, 0.5f));
    HandedOver.Update(0.85f);
    const float Before = HandedOver.Get();
    HandedOver.Update(kFrame);
    CHECK(Before < 1.0f && IsWithin(HandedOver.Get(), Before + (1.0f - Before) * 0.1f) && HandedOver.IsTimed());

    // Without a time, or with a rate of 1, it is there at once.
    Timed.Start(0.0f, 7.0f, LerpOption::InTime(0.0f, 0.5f));
    CHECK(Timed.Get() == 7.0f);
    Timed.Start(0.0f, 8.0f, LerpOption::ByRate(1.0f));
    CHECK(Timed.Get() == 8.0f);
}

/** @brief Values over one another, such as the camera's distance: the scene's, and what the player's movement adds. */
static void TestLayeredValue(void)
{
    static constexpr float kFrame = 1.0f / 60.0f;

    using Layers = LayeredValue<float, 3>;
    const LerpOption AtOnce = LerpOption::InTime(0.0f, 0.0f);
    Layers Value(10.0f);
    Value.SetUp(0, Layers::Kind::Replaces, 6.0f, true);
    Value.SetUp(1, Layers::Kind::Adds, 0.0f);
    Value.SetUp(2, Layers::Kind::Replaces, 0.0f);
    CHECK(Value.Get() == 6.0f);

    Value.Start(1, -0.5f, AtOnce);
    CHECK(Value.Get() == 5.5f && Value.Get(1) == 6.0f);
    Value.Start(0, 4.5f, AtOnce);
    CHECK(Value.Get() == 4.0f);

    // One that replaces what is under it begins there, and goes back there.
    Value.Start(2, 2.0f, LerpOption::ByRate(0.5f));
    CHECK(Value.Get() == 4.0f);
    Value.Update(kFrame);
    CHECK(IsWithin(Value.Get(), 3.0f));
    Value.End(2, LerpOption::ByRate(0.5f));
    Value.Update(kFrame);
    CHECK(IsWithin(Value.Get(), 3.5f) && !Value.IsOn(2));

    for (int32_t Frame = 0; Frame < 60; ++Frame)
    {
        Value.Update(kFrame);
    }

    CHECK(Value.Get() == 4.0f);
}

/** @brief The stick thrown to the other side: through the middle, quickly enough, by somebody who runs. */
static void TestStickHistory(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;
    static constexpr float kRunning = 6.0f;

    snow::RunStage Stage;
    memset(&Stage, 0, sizeof(Stage));
    Stage.m_TurnRoundSpeed = 4.0f;
    Stage.m_TurnRoundAngle = 1.2217f;
    Stage.m_TurnRoundTime = 0.16f;

    const auto Throw = [&](float Speed, std::initializer_list<StickInput> Sticks)
    {
        snow::StickHistory History;

        for (int32_t Frame = 0; Frame < 70; ++Frame)
        {
            History.Add({ 0.0f, 1.0f }, Speed, true, kSeconds);
        }

        for (const StickInput& Stick : Sticks)
        {
            History.Add(Stick, Speed, true, kSeconds);
        }

        return History;
    };

    const auto Straight = Throw(kRunning, { { 0.1f, 0.0f }, { 0.0f, -0.9f } }).Find(Stage, 0.7f);
    CHECK(Straight.has_value() && Straight->m_From.m_Y == 1.0f && Straight->m_To.m_Y == -0.9f);
    CHECK(!Throw(kRunning, {}).Find(Stage, 0.0f).has_value());

    // Not out far enough yet, round the edge, too slow a runner, and too slow a hand.
    const snow::StickHistory Half = Throw(kRunning, { { 0.0f, -0.5f } });
    CHECK(Half.Find(Stage, 0.0f).has_value() && !Half.Find(Stage, 0.7f).has_value());
    CHECK(!Throw(kRunning, { { 1.0f, 0.0f }, { 0.0f, -1.0f } }).Find(Stage, 0.7f).has_value());
    CHECK(!Throw(3.0f, { { 0.0f, -1.0f } }).Find(Stage, 0.7f).has_value());
    const StickInput Middle = {};
    CHECK(!Throw(kRunning, { Middle, Middle, Middle, Middle, Middle, Middle, Middle, Middle, Middle, Middle, { 0.0f, -1.0f } })
               .Find(Stage, 0.7f)
               .has_value());
}

/** @brief Turning round on the run, the dash, and leaning into a turn. */
static void TestPlayerDashes(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;
    static constexpr uint32_t kTurnFrames = 8;

    class Runner final : public snow::ActorActionBody
    {
    public:
        std::string GetRunAction(int32_t, bool) const override { return "run"; }

        void Hold(float X, float Y)
        {
            SetRawStick({ X, Y });
            SetStick(snow::TurnByCamera(CameraManager::GetInstance().GetMatrix(), { X, Y }));
        }

        void Go(int32_t Frames)
        {
            for (int32_t Frame = 0; Frame < Frames; ++Frame)
            {
                PrepareExecute(kSeconds);
                Execute(kSeconds);
                UpdateModel(kSeconds);
                LastUpdate(kSeconds);
            }
        }

        float GetSpeedNow(void) const { return tp::K_MATH::GetLength(GetSpeedVector()); }
        float GetAhead(const tp::K_MATH::CVector& Direction) const
        {
            return tp::K_MATH::DotProduct(GetMatrix().GetColumn(tp::K_MATH::kForwardColumn), Direction);
        }

        /** @brief How far the body leans to its left. */
        float GetLean(void) const
        {
            return tp::K_MATH::DotProduct(GetModelPlace().GetColumn(tp::K_MATH::kUpColumn), GetMatrix().GetColumn(tp::K_MATH::kLeftColumn));
        }
    };

    using Flags = snow::command::RaiseFlag;
    const auto Raise = [](uint32_t Flag, float Number) { return ActionFile::Make(Flags::kType, Flag, 0, Number, 0u, 0); };
    const auto Wait = [](int32_t Frames) { return ActionFile::Make(snow::command::WaitTime::kType, Frames); };

    const auto SetFactor = [](snow::Rate Which, float Factor)
    {
        const uint32_t Kind = static_cast<uint32_t>(Which) - static_cast<uint32_t>(snow::Rate::TopSpeed);

        return ActionFile::Make(snow::command::SpeedControl::kType, Factor, Kind);
    };

    // As the game's: the stick does nothing until the body is round.
    ActionFile Lists;
    Lists.Add("run", { Raise(Flags::Flag_DashMayBegin, 0.0f), Wait(4) });
    Lists.Add("run_turn_begin",
              { SetFactor(snow::Rate::Stick, 0.0f), SetFactor(snow::Rate::TurnSpeed, 0.0f),
                Raise(Flags::Flag_TurnRound, static_cast<float>(kTurnFrames)), Wait(kTurnFrames + 1), SetFactor(snow::Rate::Stick, 1.0f),
                SetFactor(snow::Rate::TurnSpeed, 1.0f), Wait(20), Raise(Flags::Flag_Over, 0.0f) });
    const std::vector<uint8_t> Bytes = Lists.Write();
    const auto Actions = LoadActions(Bytes);

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeCollisionFile(200.0f, kStone, cgl::collision::CgoMesh::kNone));
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);

    const std::unique_ptr<snow::RunnerSpec> Spec = MakeRunnerSpec();
    Spec->m_Run.m_TurnRoundSpeed = 4.0f;
    Spec->m_Run.m_TurnRoundAngle = 1.2217f;
    Spec->m_Run.m_TurnRoundTime = 0.16f;
    Spec->m_Run.m_TurnRoundStick = 0.7f;
    Spec->m_Run.m_LeanFrom = 1.0f;
    Spec->m_Run.m_LeanTo = 5.0f;
    Spec->m_Run.m_LeanAngle = 0.25f;
    Spec->m_Run.m_LeanFullAngle = 0.25f;
    Spec->m_Run.m_LeanRate = 0.1f;
    Spec->m_Run.m_LeanLeastSpeed = 2.0f;
    Spec->m_LeanEndRate = 0.08f;
    Spec->m_LeanTurnRate = 1.0f;
    static_cast<snow::MoveStage&>(Spec->m_Dash) = Spec->m_Run;
    Spec->m_Dash.m_Speed = 7.2f;
    Spec->m_FastDash = Spec->m_Dash;
    Spec->m_FastDash.m_Speed = 8.4f;
    Spec->m_DashTime = 0.5f;
    Spec->m_FastDashTime = 1.0f;

    auto Who = std::make_unique<Runner>();
    Who->SetRunnerSpec(*Spec);
    Who->AddActions(*Actions);
    Who->PlaceAt({}, true);
    Who->Hold(0.0f, 1.0f);
    Who->Go(30);
    const tp::K_MATH::CVector First = Who->GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    CHECK(Who->GetController().m_Mode == snow::MoveMode::Run && IsWithin(Who->GetSpeedNow(), 6.0f));

    // The stick to the other side: it turns round in the time that the action says, and runs on when that is over.
    Who->Hold(0.0f, -1.0f);
    Who->Go(1);
    CHECK(Who->GetController().m_BodyUse == snow::BodyUse::State && Who->GetAhead(First) > 0.99f && !Who->CanJump());
    Who->Go(kTurnFrames / 2);
    CHECK(std::fabs(Who->GetAhead(First)) < 0.5f);
    Who->Go(kTurnFrames / 2 + 1);
    CHECK(Who->GetAhead(First) < -0.999f && Who->GetController().m_BodyUse == snow::BodyUse::State);
    Who->Go(20);
    CHECK(Who->GetController().m_BodyUse == snow::BodyUse::Mode && Who->GetController().m_Mode == snow::MoveMode::Run && Who->CanJump());
    CHECK(Who->GetAhead(First) < -0.999f && IsWithin(Who->GetSpeedNow(), 6.0f));

    // Into a turn it leans to the inside, and comes upright again; the actor itself does not lean.
    Who->Go(60);
    CHECK(std::fabs(Who->GetLean()) < 0.001f);
    const tp::K_MATH::CVector Left = Who->GetMatrix().GetColumn(tp::K_MATH::kLeftColumn);
    Who->Hold(1.0f, -1.0f);
    Who->Go(5);
    const float Lean = Who->GetLean();
    CHECK(std::fabs(Lean) > 0.02f && std::fabs(Lean) < 0.25f && (Lean > 0.0f) == (Who->GetAhead(Left) > 0.0f));
    CHECK(IsWithin(Who->GetMatrix().GetColumn(tp::K_MATH::kUpColumn).m_Y, 1.0f));
    Who->Go(90);
    CHECK(std::fabs(Who->GetLean()) < 0.001f);

    // A run goes on as a run unless the option says otherwise. Then it becomes a dash, later a fast one, until the stick is let go.
    CHECK(Who->GetController().m_Mode == snow::MoveMode::Run && Who->GetController().m_RunTime == 0.0f);
    Who->SetDashesByItself(true);
    Who->Go(25);
    CHECK(Who->GetController().m_Mode == snow::MoveMode::Run);
    Who->Go(20);
    CHECK(Who->GetController().m_Mode == snow::MoveMode::Dash && !Who->IsFastDash() && IsWithin(Who->GetSpeedNow(), 7.2f));
    Who->Go(60);
    CHECK(Who->IsFastDash() && IsWithin(Who->GetSpeedNow(), 8.4f));
    Who->Hold(0.0f, 0.0f);
    Who->Go(4);
    CHECK(Who->IsDashing());
    Who->Go(3);
    CHECK(!Who->IsDashing() && !Who->GetController().m_bDashes && !Who->IsFastDash());

    Who.reset();
    World.RemoveAll();
    World.Unload(Floor);
}

/** @brief Actors as spheres: the heavier one stays where it is, the lighter one is pushed, and nobody goes through anybody. */
static void TestActorCrowd(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;

    class Person final : public CActor
    {
    public:
        Person(float X, float Z, float Weight)
        {
            m_WaistOffset = { 0.0f, 1.0f, 0.0f };
            m_Radius = 0.35f;
            m_Weight = Weight;
            m_Matrix.SetColumn(tp::K_MATH::kTranslationColumn, { X, 0.0f, Z });
        }

        bool IsSolid(void) const noexcept override { return true; }
        void OnTouch(CActor&) override { ++m_Touched; }

        int32_t m_Touched = 0;
    };

    const auto GetDistance = [](const CActor& Left, const CActor& Right)
    { return tp::K_MATH::GetLength(Left.GetPosition() + Left.GetWay() - Right.GetPosition() - Right.GetWay()); };

    Person Mover(0.0f, 0.0f, 70.0f);
    Person Heavy(0.0f, 0.75f, 200.0f);
    CHECK(!Heavy.IsTouching(Mover.GetWaist(), Mover.GetRadius()) && Heavy.IsTouching({ 0.0f, 1.0f, 0.1f }, Mover.GetRadius()));

    // Pushed out of the heavier one over the ground: to where the two just do not touch, on its own height.
    tp::K_MATH::CVector Center = { 0.1f, 1.2f, 0.25f };
    CHECK(Heavy.PushOut(Center, Mover.GetRadius(), true) && Center.m_Y == 1.2f);
    CHECK(IsWithin(tp::K_MATH::GetLength(Center - Heavy.GetWaist()), 0.71f));
    CHECK(!Heavy.PushOut(Center, Mover.GetRadius(), true));

    // The list of the actor manager: a light one with a heavy one behind it cannot give way, a light one alone can.
    ActorMan& Actors = ActorMan::GetInstance();
    Actors.DeleteAll();
    CHECK(ActorCrowd::Find({}, Mover).IsEmpty());

    Mover.SetWay({ 0.0f, 0.0f, 0.2f });
    Person Light(0.0f, 0.75f, 50.0f);
    CHECK(ActorCrowd({ &Light }).MakeRoom(Mover) && Light.HasWay() && Light.GetWay().m_Z > 0.1f);
    CHECK(IsWithin(Mover.GetWay().m_Z, 0.2f) && GetDistance(Mover, Light) >= 0.7f);

    Person Behind(0.0f, 1.46f, 200.0f);
    Light.DropWay();
    Mover.SetWay({ 0.0f, 0.0f, 0.2f });
    CHECK(!ActorCrowd({ &Light, &Behind }).MakeRoom(Mover) && !Behind.HasWay());
    CHECK(GetDistance(Mover, Light) >= 0.7f && Mover.GetWay().m_Z < 0.05f);

    ActorCrowd Pushed({ &Light });
    Light.SetWay({ 1.0f, 0.0f, 0.0f });
    CollisionWorld::GetInstance().RemoveAll();
    Pushed.MovePushed(kSeconds, 0);
    CHECK(!Light.HasWay());
}

/** @brief Who walks by itself gives way to the player and to others, stops when somebody else is there, too, and pushes nobody. */
static void TestActorMovement(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;

    class Person final : public CActor
    {
    public:
        Person(float X, float Z)
        {
            m_WaistOffset = { 0.0f, 1.0f, 0.0f };
            m_Radius = 0.5f;
            m_Matrix.SetColumn(tp::K_MATH::kTranslationColumn, { X, 0.0f, Z });
        }

        bool IsSolid(void) const noexcept override { return m_bIsSolid; }
        bool KeepsOthersOut(void) const noexcept override { return m_bKeepsOthersOut; }
        bool CollidesWithLevel(void) const noexcept override { return false; }
        void OnTouch(CActor&) override { ++m_Touched; }
        void OnBlocked(CActor&) override { ++m_Blocked; }

        bool m_bIsSolid = true;
        bool m_bKeepsOthersOut = true;
        int32_t m_Touched = 0;
        int32_t m_Blocked = 0;
    };

    ActorMovement Movement;
    const auto Go = [&Movement](Person& Who, const tp::K_MATH::CVector& Way, std::vector<CActor*> All)
    {
        Who.SetWay(Way);
        Movement.Begin(std::move(All), {});
        const std::vector<CActor*>& List = Movement.GetActors();
        Movement.Move(static_cast<size_t>(std::find(List.begin(), List.end(), &Who) - List.begin()), kSeconds, 0);
    };

    // The nearest to the player come first.
    Person Far(0.0f, 9.0f);
    Person Near(0.0f, 2.0f);
    Movement.Begin({ &Far, &Near }, {});
    CHECK(Movement.GetActors() == std::vector<CActor*>({ &Near, &Far }));
    Movement.Forget(Near);
    CHECK(Movement.GetActors()[0] == nullptr);

    // Alone it goes where it wants to.
    Person Walker(0.0f, 0.0f);
    Go(Walker, { 0.0f, 0.0f, 0.1f }, { &Walker, &Far });
    CHECK(IsWithin(Walker.GetPosition().m_Z, 0.1f) && Walker.m_Blocked == 0);

    // Past somebody who stands a little to the side, no further than it wanted, and that one stays where it is.
    Person Aside(0.3f, 1.05f);
    Go(Walker, { 0.0f, 0.0f, 0.1f }, { &Walker, &Aside });
    CHECK(Walker.GetPosition().m_X < 0.0f && Walker.m_Blocked == 1 && Walker.m_Touched == 0);
    CHECK(tp::K_MATH::GetLength(Walker.GetLastWay()) <= 0.1001f && Aside.GetPosition().m_X == 0.3f && !Aside.HasWay());
    CHECK(tp::K_MATH::GetLength(Walker.GetPosition() - Aside.GetPosition()) >= 1.0f);

    // Between two it stops. Of whom goes away nobody takes notice.
    Person Middle(0.0f, 0.0f);
    Person Left(-0.45f, 0.95f);
    Person Right(0.45f, 0.95f);
    Go(Middle, { 0.0f, 0.0f, 0.1f }, { &Middle, &Left, &Right });
    CHECK(Middle.GetPosition().m_Z == 0.0f && Middle.m_Blocked == 2 && Middle.m_Touched == 1);
    Go(Middle, { 0.0f, 0.0f, -0.1f }, { &Middle, &Left, &Right });
    CHECK(IsWithin(Middle.GetPosition().m_Z, -0.1f));

    // One that keeps nobody out goes through all, but hears of the first.
    Middle.m_bKeepsOthersOut = false;
    Middle.m_Touched = 0;
    Go(Middle, { 0.0f, 0.0f, 0.2f }, { &Middle, &Left, &Right });
    CHECK(IsWithin(Middle.GetPosition().m_Z, 0.1f) && Middle.m_Touched == 1);

    // Those that are not solid are not there. After the last way of a frame nobody moves any more.
    Middle.m_bKeepsOthersOut = true;
    Left.m_bIsSolid = Right.m_bIsSolid = false;
    Go(Middle, { 0.0f, 0.0f, 0.2f }, { &Middle, &Left, &Right });
    CHECK(IsWithin(Middle.GetPosition().m_Z, 0.3f));

    ActorStageMoveParam Row = {};
    Movement.TakeRow(Row);
    Go(Middle, { 0.0f, 0.0f, 0.2f }, { &Middle });
    CHECK(IsWithin(Middle.GetPosition().m_Z, 0.3f) && !Middle.HasWay());

    // People are in the way unless they are told not to be, and heavier than the player.
    CActorHumanNpc Villager;
    CHECK(Villager.IsSolid() && Villager.KeepsOthersOut() && Villager.GetWeight() == 200.0f);
    Villager.HandleScriptMessage(208, 0);
    CHECK(!Villager.IsSolid() && !Villager.KeepsOthersOut());
}

/** @brief Whoever walks a path stops for the player and goes through anybody else for three seconds, but only if they are in front. */
static void TestWalkersInWay(void)
{
    static constexpr float kSeconds = 0.5f;
    static constexpr uint32_t kPointCount = 2;
    static constexpr int32_t kThroughSteps = 6; // three seconds

    std::vector<uint8_t> File(2 * sizeof(uint32_t) + kPointCount * sizeof(uint32_t));
    memcpy(File.data(), "CPFd", 4);
    memcpy(File.data() + sizeof(uint32_t), &kPointCount, sizeof(kPointCount));
    AppendPathPoint(File, 0, { 0.0f, 0.0f, 0.0f }, 1, { 1 });
    AppendPathPoint(File, 1, { 0.0f, 0.0f, 30.0f }, 0, { 0 });
    const PathGraph Net = PathGraph::Read(File);

    CActorHumanNpc Walker;
    CActorHumanNpc Ahead;
    CActorHumanNpc Behind;
    Ahead.SetPosition({ 0.0f, 0.0f, 1.0f });
    Behind.SetPosition({ 0.0f, 0.0f, -1.0f });

    const auto Touch = [&Walker](CStateSeekByPath_Human& Way, const CActor& Other)
    { return Way.HandleMessage(Walker, { Other.GetHandle(), Walker.GetHandle(), StateMessage::kTouched, 0.0f, nullptr }); };

    // Without a way yet they only stop.
    CStateSeekByPath_Human Way(Net, 1, false);
    CHECK(Touch(Way, Ahead) && Walker.IsSolid());

    // The first steps may stand a while; then there is a way.
    CollisionWorld::GetInstance().RemoveAll();
    Way.Enter(Walker);

    for (int32_t Step = 0; Step < 20; ++Step)
    {
        Walker.GetSteering().LastUpdate(kSeconds);
        Walker.GetSteering().Execute(kSeconds);
        Way.Execute(Walker, kSeconds);
    }

    CHECK(!Touch(Way, Behind) && Walker.IsSolid());
    CHECK(Touch(Way, Ahead) && !Walker.IsSolid() && !Walker.KeepsOthersOut());

    for (int32_t Step = 0; Step < kThroughSteps; ++Step)
    {
        CHECK(!Walker.IsSolid());
        Way.Execute(Walker, kSeconds);
    }

    CHECK(Walker.IsSolid() && Walker.KeepsOthersOut());

    // The player is not gone through.
    Ahead.SetKind(CActor::Kind_Player);
    CHECK(Touch(Way, Ahead) && Walker.IsSolid());

    // Whoever stops walking is in the way again.
    Ahead.SetKind(CActor::Kind_Person);
    CHECK(Touch(Way, Ahead) && !Walker.IsSolid());
    Way.Exit(Walker);
    CHECK(Walker.IsSolid());
}

/** @brief Where the camera turns to when it keeps an eye on somebody, and when that is over. */
static void TestCameraLook(void)
{
    static constexpr float kDegree = std::numbers::pi_v<float> / 180.0f;

    class Target final : public CActor
    {
    public:
        Target(float X, float Y, float Z)
        {
            m_WaistOffset = { 0.0f, 1.0f, 0.0f };
            m_Matrix.SetColumn(tp::K_MATH::kTranslationColumn, { X, Y, Z });
        }
    };

    CameraLookParam Param = {};
    Param.m_BesideFar = 2.0f * kDegree;
    Param.m_BesideNear = 30.0f * kDegree;
    Param.m_BesideRange[0] = 2.0f;
    Param.m_BesideRange[1] = 7.0f;
    Param.m_Over[0] = Param.m_Over[1] = 15.0f;
    Param.m_LowestPitch = -20.0f;
    Param.m_HighestPitch = 40.0f;
    Param.m_YawRate = { 0.05f, 0.1f, { 0.0f, 1.0f } };
    Param.m_PitchRate = { 0.05f, 0.1f, { 0.0f, 1.0f } };
    Param.m_YawSpeed[1] = 100.0f;
    Param.m_PitchSpeed[1] = 50.0f;
    Param.m_NearMore = 2.0f;
    Param.m_NearBegin = 4.0f;
    Param.m_NearEnd = 2.0f;
    Param.m_EndsFrom = 20.0f;

    // To the side, as high as the middle that is looked at: it turns all the way, less what the target may be off.
    const Target Side(10.0f, 0.0f, 0.0f);
    const CameraLook::View View = { { 0.0f, 1.0f, 0.0f }, { 15.0f * kDegree, 0.0f } };
    CameraLook Look;
    Look.Set(Param, { Side.GetHandle(), 0 });
    CHECK(Look.Measure(View) && Look.MayBegin() && !Look.m_bIsBeside && Look.m_bIsLevel);
    Look.Begin(false);
    CHECK(Look.m_bIsOn && !Look.m_bIsLevel);
    Look.SetRatesNow();
    CHECK(Look.Measure(View) && IsWithin(Look.m_Goal.m_Yaw, 88.0f * kDegree) && IsWithin(Look.m_Goal.m_Pitch, 15.0f * kDegree));
    CHECK(!Look.IsOver() && !Look.GetMoreDistance(6.0f) && Look.GetYawSpeed() == 100.0f && Look.GetPitchSpeed() == 50.0f);

    // Inside of what it may be off nothing turns, unless the row says so.
    const CameraLook::View Turned = { View.m_Place, { 15.0f * kDegree, 89.0f * kDegree } };
    CHECK(Look.Measure(Turned) && Look.m_bIsBeside && Look.m_Goal.m_Yaw == Turned.m_Angles.m_Yaw);

    // Near and below: the camera goes farther away, and looks no lower than it may.
    const Target Below(0.0f, -30.0f, 3.0f);
    Look.Clear();
    CHECK(!Look.m_bIsOn && !Look.HasParam());
    Look.Set(Param, { Below.GetHandle(), 0 });
    CHECK(Look.Measure(View) && IsWithin(Look.m_Goal.m_Pitch, 40.0f * kDegree));
    CHECK(Look.GetMoreDistance(6.0f) && IsWithin(*Look.GetMoreDistance(6.0f), 1.0f));

    // It is over from 20 m on, and with somebody who is gone there is nothing to measure.
    CHECK(Look.IsOver());
    Look.Set(Param, {});
    CHECK(!Look.Measure(View));
}

/** @brief What scripts make the player do: walk to a place, look round, play an action; then the hands count again. */
static void TestScriptMode(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;

    using Action = snow::ScriptAction;

    ActionFile Lists;
    const auto Wait = [](int32_t Frames) { return ActionFile::Make(snow::command::WaitTime::kType, Frames); };
    Lists.Add("bow", { Wait(10) });
    Lists.Add("stay_rotate_l", { Wait(12) });
    const std::vector<uint8_t> Bytes = Lists.Write();
    const auto Actions = LoadActions(Bytes);

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeCollisionFile(200.0f, kStone, cgl::collision::CgoMesh::kNone));
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);
    const std::unique_ptr<snow::RunnerSpec> Spec = MakeRunnerSpec();

    auto Who = std::make_unique<snow::ActorPlayable>();
    Who->SetRunnerSpec(*Spec);
    Who->AddActions(*Actions);
    Who->PlaceAt({}, true);

    PlayerInput Held;
    Held.m_Move = { 0.0f, 1.0f };
    Held.m_bJumpPressed = true;
    int32_t Done = 0;

    const auto Go = [&](int32_t Frames)
    {
        for (int32_t Frame = 0; Frame < Frames; ++Frame)
        {
            Who->SetInput(Held, kSeconds);
            Who->PrepareExecute(kSeconds);
            Who->Execute(kSeconds);
            Who->UpdateModel(kSeconds);
            Who->LastUpdate(kSeconds);
        }
    };

    // It stands still although the stick is out and the button is pressed.
    Who->DoForScript({ .m_Kind = Action::Kind::Stand });
    Go(20);
    CHECK(Who->IsLedByScript() && !Who->AreHandsFree() && IsNear(Who->GetPosition(), {}) && !Who->IsInAir());

    // Running it lets the stick go in time to stop, and slides the last bit; it tells the script once.
    const auto OnDone = [&Done](void) { ++Done; };
    Who->DoForScript({ .m_Kind = Action::Kind::Seek, .m_bRuns = true, .m_Goal = { 3.0f, 0.0f, 4.0f }, .m_OnDone = OnDone });
    Go(20);
    CHECK(Done == 0 && Who->GetController().m_Mode == snow::MoveMode::Run);
    Go(120);
    CHECK(Done == 1 && IsNear(Who->GetPosition(), { 3.0f, 0.0f, 4.0f }) && Who->GetController().m_Mode == snow::MoveMode::Stand);

    // Walking is all that is allowed when the script says so, and a place that is near enough is not walked to.
    Who->DoForScript({ .m_Kind = Action::Kind::Seek, .m_Goal = { 3.0f, 0.0f, 6.0f }, .m_OnDone = OnDone });
    Go(30);
    CHECK(Who->GetController().m_Mode == snow::MoveMode::Walk);
    Go(120);
    CHECK(Done == 2 && IsNear(Who->GetPosition(), { 3.0f, 0.0f, 6.0f }));
    Who->SetNextScriptIgnored(1.0f);
    Who->DoForScript({ .m_Kind = Action::Kind::Seek, .m_Goal = { 3.0f, 0.0f, 6.5f }, .m_OnDone = OnDone });
    Go(3);
    CHECK(Done == 3 && IsNear(Who->GetPosition(), { 3.0f, 0.0f, 6.0f }));

    // An action of the script's. What is asked for while it looks round waits; after the last look it is free.
    Who->DoForScript({ .m_Kind = Action::Kind::PlayMotion, .m_Count = 1, .m_Motion = "bow", .m_OnDone = OnDone });
    Go(5);
    CHECK(Done == 3 && Who->IsActionPlaying("bow") && Who->GetController().m_BodyUse == snow::BodyUse::State);
    Go(10);
    CHECK(Done == 4 && Who->GetController().m_BodyUse == snow::BodyUse::Mode && Who->IsLedByScript());

    const float Yaw = Who->GetYaw() + 1.0f;
    Who->DoForScript({ .m_Kind = Action::Kind::Look, .m_Yaw = Yaw, .m_OnDone = OnDone });
    Who->DoForScript({ .m_Kind = Action::Kind::Look, .m_Yaw = Yaw + 0.05f, .m_OnDone = OnDone });
    Who->DoForScript({ .m_Kind = Action::Kind::Stand });
    CHECK(Who->GetScriptAction().m_Kind == Action::Kind::Look);
    Go(20);
    CHECK(Who->GetScriptAction().m_Kind == Action::Kind::Stand);

    const PlayerInput AsHeld = std::exchange(Held, PlayerInput());
    Who->DoForScript({ .m_Kind = Action::Kind::Look, .m_Yaw = Yaw, .m_OnDone = OnDone });
    Go(40);
    CHECK(IsWithin(std::remainder(Who->GetYaw() - Yaw, 2.0f * std::numbers::pi_v<float>), 0.0f));
    Held = AsHeld;
    Go(5);
    CHECK(!Who->IsLedByScript() && Who->AreHandsFree() && Who->GetController().m_Mode != snow::MoveMode::Stand);

    // Forbidden by a script until it is allowed again.
    Who->SetForbiddenByScript(snow::Forbidden_Run, true);
    Held.m_bJumpPressed = false;
    Go(60);
    CHECK(Who->GetController().m_Mode == snow::MoveMode::Walk);
    Who->SetForbiddenByScript(snow::Forbidden_Run, false);
    Go(30);
    CHECK(Who->GetController().m_Mode == snow::MoveMode::Run);

    // Water: a square of another group with a number, which says to the map's script what it was.
    static constexpr uint16_t kWater = 0x0305;

    ScriptCallbacks::GetInstance().Clear();
    CollisionMeshes Water = World.Load(MakeCollisionFile(200.0f, kWater, cgl::collision::CgoMesh::kNone));
    World.PlaceFixed(Water, CollisionGroup::Trigger, {}, nullptr);
    Go(2);
    const tp::K_MATH::CVector Under = Who->GetPosition();
    CHECK(Who->GetController().m_BodyUse == snow::BodyUse::State);
    const std::optional<ScriptCallbacks::Call> Told = ScriptCallbacks::GetInstance().TakeNext(false);
    CHECK(Told.has_value() && Told->m_Function == "PlayerDrawnCallback" && Told->m_Arguments[0].GetInt() == 5);
    Go(30);
    CHECK(IsNear(Who->GetPosition(), Under) && !Who->IsLedByScript());
    Who->DoForScript({ .m_Kind = Action::Kind::Stand });
    CHECK(!Who->IsLedByScript());

    ScriptCallbacks::GetInstance().Clear();
    Who.reset();
    World.RemoveAll();
    World.Unload(Floor);
    World.Unload(Water);
}

/** @brief Pushes that fade and a stick that an action holds. The way is a sum that the test makes for itself, in thirtieths of a second. */
static void TestActionPushes(void)
{
    static constexpr float kSpeed = 0.6f;
    static constexpr float kRate = 0.18f;
    static constexpr float kNothing = 0.0005f; // squared
    static constexpr float kQuarterTurn = 0.5f * std::numbers::pi_v<float>;

    using Power = snow::command::OuterPower;
    using Input = snow::command::ForceInputDirection;

    ActionFile Lists;
    const auto Wait = [](int32_t Frames) { return ActionFile::Make(snow::command::WaitTime::kType, Frames); };
    const auto Push = [](float Angle, uint8_t Replaces, Power::Scope Scope)
    { return ActionFile::Make(snow::command::OuterPowerByAngle::kType, kSpeed, kRate, Replaces, Scope, uint16_t{ 0 }, Angle); };
    const auto Hold = [](uint8_t IsOn, uint8_t OnlyWithoutStick, uint8_t MovesAtOnce)
    { return ActionFile::Make(Input::kType, kQuarterTurn, 0.5f, IsOn, OnlyWithoutStick, MovesAtOnce, uint8_t{ 0 }); };

    Lists.Add("blow", { Push(0.0f, 1, Power::Scope::Action), Wait(120) });
    Lists.Add("blow_twice", { Push(0.0f, 1, Power::Scope::None), Push(kQuarterTurn, 1, Power::Scope::None), Wait(120) });
    Lists.Add("hold", { Hold(1, 0, 0), Wait(5), Hold(0, 0, 1), Wait(120) });
    Lists.Add("hold_if_free", { Hold(1, 1, 0), Wait(120) });
    Lists.Add("bow", { Wait(120) });
    const std::vector<uint8_t> Bytes = Lists.Write();
    const auto Actions = LoadActions(Bytes);

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeCollisionFile(200.0f, kStone, cgl::collision::CgoMesh::kNone));
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);
    const std::unique_ptr<snow::RunnerSpec> Spec = MakeRunnerSpec();
    float Wanted = 0.0f;

    for (float Speed = kSpeed; Speed * Speed > kNothing; Speed *= 1.0f - kRate)
    {
        Wanted += Speed;
    }

    const auto Begin = [&](void)
    {
        auto Who = std::make_unique<snow::ActorPlayable>();
        Who->SetRunnerSpec(*Spec);
        Who->AddActions(*Actions);
        Who->PlaceAt({}, true);

        return Who;
    };

    const auto Go = [](snow::ActorPlayable& Who, const PlayerInput& Held, int32_t Frames, float Seconds)
    {
        for (int32_t Frame = 0; Frame < Frames; ++Frame)
        {
            Who.SetInput(Held, Seconds);
            Who.PrepareExecute(Seconds);
            Who.Execute(Seconds);
            Who.UpdateModel(Seconds);
            Who.LastUpdate(Seconds);
        }
    };

    // It goes as far at any length of a frame, but for what a step is long.
    for (const int32_t FramesPerSecond : { 60, 30, 120 })
    {
        static constexpr float kNear = 0.06f;

        const float Seconds = 1.0f / static_cast<float>(FramesPerSecond);
        const auto Who = Begin();
        Who->DoForScript({ .m_Kind = snow::ScriptAction::Kind::Stand });
        Go(*Who, {}, 2, Seconds);
        Who->PlayAction("blow");
        Go(*Who, {}, FramesPerSecond * 3 / 2, Seconds);
        const tp::K_MATH::CVector Place = Who->GetPosition();
        CHECK(std::fabs(Place.m_Z / Wanted - 1.0f) < (FramesPerSecond == 60 ? 0.001f : kNear) && IsWithin(Place.m_X, 0.0f));
    }

    static constexpr float kSixtieth = 1.0f / 60.0f;

    // The next action takes a push away that belongs to the one before, and a second push the first.
    const auto Who = Begin();
    Who->DoForScript({ .m_Kind = snow::ScriptAction::Kind::Stand });
    Go(*Who, {}, 2, kSixtieth);
    Who->PlayAction("blow");
    Go(*Who, {}, 3, kSixtieth);
    const float Way = Who->GetPosition().m_Z;
    CHECK(Way > 0.0f);
    Who->PlayAction("bow");
    Go(*Who, {}, 20, kSixtieth);
    CHECK(IsWithin(Who->GetPosition().m_Z, Way));
    Who->PlayAction("blow_twice");
    Go(*Who, {}, 3, kSixtieth);
    Who->PlayAction("bow");
    Go(*Who, {}, 90, kSixtieth);
    CHECK(IsWithin(Who->GetPosition().m_Z, Way) && std::fabs(Who->GetPosition().m_X / Wanted - 1.0f) < 0.001f);

    // The stick: what the action says, or only while the player lets it go. It goes by where the body looks, which turns after it.
    const auto GetHeld = [](const snow::ActorPlayable& Of) -> tp::K_MATH::CVector
    {
        const float Yaw = Of.GetYaw() + kQuarterTurn;

        return { 0.5f * std::sin(Yaw), 0.0f, 0.5f * std::cos(Yaw) };
    };

    PlayerInput Ahead;
    Ahead.m_Move = { 0.0f, 1.0f };
    Who->PlayAction("hold");
    Go(*Who, Ahead, 2, kSixtieth);
    CHECK(std::fabs(Who->GetYaw()) > 0.0f && IsNear(Who->GetForcedStick({ 0.0f, 0.0f, 1.0f }), GetHeld(*Who)));
    Go(*Who, Ahead, 10, kSixtieth);
    CHECK(IsNear(Who->GetForcedStick({ 0.0f, 0.0f, 1.0f }), { 0.0f, 0.0f, 1.0f }));
    Who->PlayAction("hold_if_free");
    Go(*Who, {}, 2, kSixtieth);
    CHECK(IsNear(Who->GetForcedStick({ 0.0f, 0.0f, 1.0f }), { 0.0f, 0.0f, 1.0f }) && IsNear(Who->GetForcedStick({}), GetHeld(*Who)));
    Who->PlayAction("bow");
    CHECK(IsNear(Who->GetForcedStick({}), {}));

    World.RemoveAll();
    World.Unload(Floor);
}

/** @brief A map that is seen from the side: the player goes along the picture, and in a room does not fight. */
static void TestSideView(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;

    using snow::ActionMode;

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeCollisionFile(20.0f, kStone, cgl::collision::CgoMesh::kNone));
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);
    const std::unique_ptr<snow::RunnerSpec> Spec = MakeRunnerSpec();
    Spec->m_RoomJump = Spec->m_Jump;
    Spec->m_RoomJump.m_JumpSpeed = 4.0f;
    Spec->m_FastDashTime = 1.0f;

    // The stick to the right and ahead. Without a camera the picture's left is the world's x, and its depth z.
    const auto Walk = [&](ActionMode Mode, bool AlongPicture)
    {
        snow::ActorPlayable Who;
        Who.SetRunnerSpec(*Spec);
        Who.PlaceAt({}, true);
        Who.SetActionMode(Mode);
        Who.SetGoesAlongPicture(AlongPicture);
        PlayerInput Held;
        Held.m_Move = { 0.6f, 0.6f };

        for (int32_t Frame = 0; Frame < 30; ++Frame)
        {
            Who.SetInput(Held, kSeconds);
            Who.PrepareExecute(kSeconds);
            Who.Execute(kSeconds);
            Who.UpdateModel(kSeconds);
            Who.LastUpdate(kSeconds);
        }

        return Who.GetPosition();
    };

    const auto IsAlongPicture = [](const tp::K_MATH::CVector& Place) { return Place.m_X < -0.1f && std::fabs(Place.m_Z) < 1e-4f; };

    CHECK(Walk(ActionMode::Field, false).m_Z > 0.1f);
    CGameTask::GetInstance().SetSideView(true);
    const tp::K_MATH::CVector Outside = Walk(ActionMode::Field, false);
    CHECK(Outside.m_X < -0.3f && std::fabs(Outside.m_Z) < 0.3f * std::fabs(Outside.m_X)); // it still turns to where it goes
    CHECK(IsAlongPicture(Walk(ActionMode::Room, false)));
    CHECK(IsAlongPicture(Walk(ActionMode::Field, true)));
    CGameTask::GetInstance().SetSideView(false);
    CHECK(Walk(ActionMode::Room, false).m_Z > 0.1f);

    // The names of the actions, the jump, and what is not done in a room.
    snow::ActorPlayable Who;
    Who.SetRunnerSpec(*Spec);
    Who.PlaceAt({}, true);
    CHECK(Who.GetStandAction() == "stay" && Who.GetRunAction(0, true) == "run_f_begin" && Who.GetJumpStage().m_JumpSpeed == 16.0f);
    CHECK(Who.GetJumpAction(snow::MoveKind::Run, false) == "move_jump");
    Who.SetActionMode(ActionMode::Room);
    Who.SetInput({}, kSeconds);
    Who.PrepareExecute(kSeconds);
    CHECK(Who.IsForbidden(snow::Forbidden_Attack) && Who.IsForbidden(snow::Forbidden_Dodge) && !Who.IsForbidden(snow::Forbidden_Jump));
    CHECK(Who.GetStandAction() == "rmstay" && Who.GetRunAction(0, true) == "rmrun_f_begin" && Who.GetJumpStage().m_JumpSpeed == 4.0f);
    CHECK(Who.GetJumpAction(snow::MoveKind::Run, false) == "rmmove_jump" && Who.GetJumpAction(snow::MoveKind::Dash, false) == "dash_jump");
    CHECK(Who.GetSecondJumpAction(snow::MoveKind::None) == "stay_double_jump" && !Who.CanDash());
    Who.SetActionMode(ActionMode::Other);
    CHECK(Who.GetWalkAction(1, false) == "mswalk_b");

    World.RemoveAll();
    World.Unload(Floor);
}

/** @brief The camera's shakes: how far, how long, and by which row. The sines go by chance, so only their bounds are known. */
static void TestCameraShakes(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;
    static constexpr float kAmplitude = 0.2f;

    const CameraShakeParam Param = { { 0.5f, 40.0f, 1.0f, { kAmplitude, 0.0f, 0.0f } }, {} };
    CameraShakes Shakes;
    tp::K_MATH::CMatrix Matrix;

    const auto Go = [&](int32_t Frames)
    {
        float Farthest = 0.0f;

        for (int32_t Frame = 0; Frame < Frames; ++Frame)
        {
            Matrix = {};
            Shakes.Update(Matrix, kSeconds);
            const tp::K_MATH::CVector Place = Matrix.GetColumn(tp::K_MATH::kTranslationColumn);
            CHECK(Place.m_Y == 0.0f && Place.m_Z == 0.0f);
            Farthest = std::max(Farthest, std::fabs(Place.m_X));
        }

        return Farthest;
    };

    CHECK(Go(2) == 0.0f);

    // It goes to the sides only, less and less, and is over after its half second.
    Shakes.Start(ShakeLayer::Action, Param, 1.0f);
    const float Early = Go(15);
    const float Late = Go(15);
    CHECK(Early > 0.5f * kAmplitude && Early <= kAmplitude && Late > 0.0f && Late <= 0.5f * kAmplitude + 0.001f);
    CHECK(Go(5) == 0.0f);

    // Stopped at once, or within a time; one without an end goes on until then.
    CameraShakeParam Endless = Param;
    Endless.m_Place.m_Seconds = 0.0f;
    Shakes.Start(ShakeLayer::ScriptKey, Endless, 0.5f);
    CHECK(Go(300) > 0.4f * kAmplitude && Go(60) <= 0.5f * kAmplitude);
    Shakes.Stop(ShakeLayer::ScriptKey, 0.25f);
    CHECK(Go(14) > 0.0f);
    Go(2);
    CHECK(Go(30) == 0.0f);
    Shakes.Start(ShakeLayer::Hit, Endless, 1.0f);
    Shakes.StopAll();
    CHECK(Go(30) == 0.0f);

    // A turn leaves the place alone.
    const CameraShakeParam Turns = { {}, { 0.5f, 40.0f, 1.0f, { 0.0f, 0.0f, 0.01f } } };
    CameraShakes Turning;
    Turning.Start(ShakeLayer::Action, Turns, 1.0f);
    Matrix = tp::K_MATH::MakeRotationY(1.0f);
    Matrix.SetColumn(tp::K_MATH::kTranslationColumn, { 1.0f, 2.0f, 3.0f });
    const tp::K_MATH::CVector Forward = Matrix.GetColumn(tp::K_MATH::kForwardColumn);
    const tp::K_MATH::CVector Up = Matrix.GetColumn(tp::K_MATH::kUpColumn);
    Turning.Update(Matrix, kSeconds);
    CHECK(IsNear(Matrix.GetColumn(tp::K_MATH::kTranslationColumn), { 1.0f, 2.0f, 3.0f }));
    CHECK(IsNear(Matrix.GetColumn(tp::K_MATH::kForwardColumn), Forward) && !IsNear(Matrix.GetColumn(tp::K_MATH::kUpColumn), Up));
}

/** @brief Outlines with corners that point inwards: the triangles have the same area, and none lies outside. */
static void TestTriangles(void)
{
    using tp::tanda::Vector2;

    const auto GetArea = [](std::span<const Vector2> Outline)
    {
        float Sum = 0.0f;

        for (const std::array<size_t, 3>& One : tp::tanda::CutIntoTriangles(Outline))
        {
            const Vector2& A = Outline[One[0]];
            const Vector2& B = Outline[One[1]];
            const Vector2& C = Outline[One[2]];
            Sum += std::fabs((B.m_X - A.m_X) * (C.m_Y - A.m_Y) - (C.m_X - A.m_X) * (B.m_Y - A.m_Y)) / 2.0f;
        }

        return Sum;
    };

    const Vector2 Square[] = { { 0, 0 }, { 2, 0 }, { 2, 2 }, { 0, 2 } };
    CHECK(tp::tanda::CutIntoTriangles(Square).size() == 2 && GetArea(Square) == 4.0f);

    // A frame that is open at one place: a fan from its first corner would cover the middle.
    const Vector2 Open[] = { { 0, 0 }, { 6, 0 }, { 6, 6 }, { 0, 6 }, { 0, 5 }, { 5, 5 }, { 5, 1 }, { 0, 1 } };
    CHECK(tp::tanda::CutIntoTriangles(Open).size() == std::size(Open) - 2 && GetArea(Open) == 16.0f);
    std::vector<Vector2> Backwards(std::rbegin(Open), std::rend(Open));
    CHECK(GetArea(Backwards) == 16.0f);

    const Vector2 Flat[] = { { 0, 0 }, { 1, 0 }, { 2, 0 }, { 3, 0 } };
    CHECK(tp::tanda::CutIntoTriangles(Flat).empty() && tp::tanda::CutIntoTriangles({}).empty());
}

int main(void)
{
    TestTriangles();
    TestHash();
    TestRelPtr();
    TestText();
    TestBxon();
    TestPack();
    TestTexHead();
    TestMeshHead();
    TestMaterial();
    TestMeshAsset();
    TestPassProgram();
    TestProjection();
    TestSceneConstants();
    TestLightConstants();
    TestTaskManager();
    TestSafeHandle();
    TestCHandleMan();
    TestActorManager();
    TestCTaskManager();
    TestPartGroups();
    TestFrustum();
    TestSceneCulling();
    TestTitleCamera();
    TestRotations();
    TestEmtPlayer();
    TestEmtKeys();
    TestLevel();
    TestVorbisTransform();
    TestVorbisCodebook();
    TestMusic();
    TestSoundSource();
    TestSoundBuses();
    TestSoundLimits();
    TestSoundSpace();
    TestSoundPaths();
    TestSoundCommands();
    TestReverbs();
    TestRoomVerb();
    TestReverbChannels();
    TestSoundEffects();
    TestSoundObjects();
    TestSoundFades();
    TestSoundValues();
    TestSoundContainers();
    TestSoundCrossFades();
    TestSoundModulators();
    TestPlayingIds();
    TestTandaTracks();
    TestTandaMarkers();
    TestTitleLogos();
    TestNameInput();
    TestTitleFlow();
    TestTitleWindows();
    TestTitleChapters();
    TestMovieReader();
    TestChapterTasks();
    TestChapterBegins();
    TestTitleLocked();
    TestTitleRepeat();
    TestInfoWindowText();
    TestInfoWindowRows();
    TestInfoWindow();
    TestPageCamera();
    TestPieceStreams();
    TestSaveData();
    TestSaveFolder();
    TestSavesAreKept();
    TestFilesAfterCredits();
    TestStaffRoll();
    TestSaveMenu();
    TestOptionSettings();
    TestOptionMenu();
    TestOptionOverlays();
    TestGameOver();
    TestFlagPoints();
    TestInput();
    TestHeldPointer();
    TestLockOnButtons();
    TestFont();
    TestSoftLetters();
    TestZstdVersion();
    TestKpk();
    TestLevelRecords();
    TestEnvironmentAreas();
    TestMotionFiles();
    TestMotionManagers();
    TestMotionsThatGo();
    TestFadeWithoutTime();
    TestSunDirection();
    TestCollisionFile();
    TestCollisionWorld();
    TestEffectPlace();
    TestDecalConstants();
    TestCollisionGrid();
    TestCollisionVolumes();
    TestAbandonedPack();
    TestLooseFiles();
    TestScriptTable();
    TestActor();
    TestActorMan();
    TestActionCommands();
    TestTurnByCamera();
    TestPlayerInput();
    TestPlayerMoves();
    TestFloorsWithNumbers();
    TestSpotLight();
    TestStageEnvironment();
    TestLocalSkyLight();
    TestSceneExposure();
    TestLerpParameter();
    TestLayeredValue();
    TestStickHistory();
    TestPlayerDashes();
    TestSideView();
    TestActorCrowd();
    TestActorMovement();
    TestWalkersInWay();
    TestCameraLook();
    TestScriptMode();
    TestActionPushes();
    TestCameraShakes();

    printf("libtp_tests: %d failures\n", s_Failures);

    return s_Failures;
}
