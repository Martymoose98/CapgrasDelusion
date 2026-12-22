#include "Verify.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <span>
#include <thread>

#include "Illumination.h"
#include "cgl/collision/CgoData.h"
#include "game/PhysicalChainTables.h"
#include "game/PhysicsBoneParam.h"
#include "libtp/gx/TexHead.h"
#include "libtp/mot/Cjf.h"
#include "libtp/mot/Cmf.h"
#include "libtp/mot/Pbc.h"
#include "libtp/mot/Pbs.h"
#include "libtp/res/Kpk.h"
#include "libtp/res/ResourcePack.h"

using tp::res::PackHeader;
using tp::res::tpArchiveFileParam;

static constexpr uint32_t kMaxThreads = 8; // the disk is the limit, and every thread may hold a whole file
static constexpr uint64_t kMaxPrintedFailures = 10;

struct Counts
{
    uint64_t m_Opened = 0;
    uint64_t m_Assets = 0;
    uint64_t m_Files = 0;
    uint64_t m_Textures = 0;
    uint64_t m_KnownFormats = 0;
    uint64_t m_Packages = 0;     // KPK files
    uint64_t m_PackageParts = 0; // that are not empty, those of packages in packages too
    uint64_t m_Motions = 0;
    uint64_t m_Skeletons = 0;
    uint64_t m_Collisions = 0; // CGOL files
    uint64_t m_CollisionMeshes = 0;
    uint64_t m_BoneFiles = 0; // .pbs
    uint64_t m_SwingingBones = 0;
    uint64_t m_BoneShapeFiles = 0; // .pbc
    uint64_t m_BoneShapes = 0;
    uint64_t m_ChainModels = 0;
    uint64_t m_Chains = 0;
    uint64_t m_ChainShapes = 0;
    IlluminationCounts m_Illumination;
    uint64_t m_UnpackedBytes = 0;
    uint64_t m_Failures = 0;

    void Add(const Counts& Other)
    {
        m_Opened += Other.m_Opened;
        m_Assets += Other.m_Assets;
        m_Files += Other.m_Files;
        m_Textures += Other.m_Textures;
        m_KnownFormats += Other.m_KnownFormats;
        m_Packages += Other.m_Packages;
        m_PackageParts += Other.m_PackageParts;
        m_Motions += Other.m_Motions;
        m_Skeletons += Other.m_Skeletons;
        m_Collisions += Other.m_Collisions;
        m_CollisionMeshes += Other.m_CollisionMeshes;
        m_BoneFiles += Other.m_BoneFiles;
        m_SwingingBones += Other.m_SwingingBones;
        m_BoneShapeFiles += Other.m_BoneShapeFiles;
        m_BoneShapes += Other.m_BoneShapes;
        m_ChainModels += Other.m_ChainModels;
        m_Chains += Other.m_Chains;
        m_ChainShapes += Other.m_ChainShapes;
        m_Illumination.Add(Other.m_Illumination);
        m_UnpackedBytes += Other.m_UnpackedBytes;
        m_Failures += Other.m_Failures;
    }
};

static bool HasRightHash(const tp::xon::hash_utf8_ptr& Name)
{
    return tp::fnd::HashText(Name.m_Text.Get()) == Name.m_Hash;
}

/** @brief Whether bytes that begin as a motion, a skeleton or collision can be read as such; anything else is not looked at. */
static bool CheckOldFile(std::span<const uint8_t> Bytes, Counts& Counted)
{
    static constexpr size_t kMagicLength = 3;

    if (Bytes.size() >= kMagicLength && memcmp(Bytes.data(), "CMF", kMagicLength) == 0)
    {
        ++Counted.m_Motions;

        return tp::mot::Cmf(Bytes).IsValid();
    }

    if (Bytes.size() >= kMagicLength && memcmp(Bytes.data(), "CJF", kMagicLength) == 0)
    {
        ++Counted.m_Skeletons;

        return tp::mot::Cjf(Bytes).IsValid();
    }

    if (Bytes.size() >= kMagicLength && memcmp(Bytes.data(), "CGO", kMagicLength) == 0)
    {
        const cgl::collision::CgoData Data(Bytes);

        ++Counted.m_Collisions;
        Counted.m_CollisionMeshes += Data.GetMeshCount();

        return Data.IsValid() && Data.GetUsedSize() == Bytes.size();
    }

    return true;
}

/** @brief Whether the bones that swing can be read: a .pbs, a .pbc, the chains in an .mdvl and the table that overwrites their values. */
static bool CheckSwingingBones(const char* Name, std::span<const uint8_t> Bytes, Counts& Counted)
{
    const char* Dot = strrchr(Name, '.');
    const std::string Extension = Dot != nullptr ? Dot : "";

    if (Extension == ".pbs")
    {
        const size_t Count = tp::mot::ReadPbs(Bytes).size();
        ++Counted.m_BoneFiles;
        Counted.m_SwingingBones += Count;

        return Count > 0;
    }

    if (Extension == ".pbc")
    {
        const tp::mot::tpMotPhyBoneCollision* Data = tp::mot::ReadPbc(Bytes);
        ++Counted.m_BoneShapeFiles;
        Counted.m_BoneShapes += Data != nullptr ? static_cast<uint64_t>(Data->m_ShapeCount) : 0;

        return Data != nullptr;
    }

    if (Extension == ".mdvl")
    {
        const tp::res::Kpk Model(Bytes);
        const PhysicalChainTables Tables = PhysicalChainTables::Read(Model);
        Counted.m_ChainModels += Tables.m_Chains.empty() ? 0 : 1;
        Counted.m_Chains += Tables.m_Chains.size();
        Counted.m_ChainShapes += Tables.m_Shapes.size();

        return PhysicalChainTables::CountDamaged(Model) == 0;
    }

    const tp::xon::BxonHeader* Bxon = tp::res::ResourcePack::GetBxon(Bytes.data(), static_cast<uint32_t>(Bytes.size()));
    const auto* Values = Bxon != nullptr ? Bxon->GetPayload<snow::physics_bone_param_package>() : nullptr;

    return Values == nullptr || Values->IsIntact(Bytes);
}

/** @brief Whether a KPK and every KPK in it can be read, and its last part ends where the file does. */
static bool CheckPackage(std::span<const uint8_t> File, Counts& Counted)
{
    const tp::res::Kpk Package(File);

    if (!Package.IsValid())
    {
        return false;
    }

    const uint8_t* End = nullptr;

    for (int32_t Index = 0; Index < Package.GetCount(); ++Index)
    {
        const std::span<const uint8_t> Part = Package.GetBytes(Index);

        if (Part.empty())
        {
            continue;
        }

        ++Counted.m_PackageParts;
        End = Part.data() + Part.size();

        if ((tp::res::Kpk::IsKpk(Part) && !CheckPackage(Part, Counted)) || !CheckOldFile(Part, Counted))
        {
            return false;
        }
    }

    return End == nullptr || End == File.data() + File.size();
}

/**
 * @brief Counts what is in one opened PACK, and holds it against its index entry and its own hashes.
 * @return null, or what is wrong.
 */
static const char* CheckPack(const tp::res::ResourcePack& Pack, const tpArchiveFileParam::File& Entry, Counts& Counted)
{
    const PackHeader& Header = Pack.GetHeader();
    const char* Problem = nullptr;

    if (Header.m_HeaderPartSize != Entry.m_HeaderPartSize || Header.m_DataPartSize != Entry.m_DataPartSize)
    {
        Problem = "the PACK and the index give different sizes";
    }

    if (!HasRightHash(Entry.m_Name))
    {
        Problem = "the index has the wrong hash for its name";
    }

    for (const PackHeader::Import& Import : Pack.GetImports())
    {
        Problem = HasRightHash(Import.m_Name) ? Problem : "an import has the wrong hash";
    }

    for (const PackHeader::Asset& Asset : Pack.GetAssets())
    {
        ++Counted.m_Assets;
        Problem = HasRightHash(Asset.m_Name) ? Problem : "an asset has the wrong hash";
    }

    for (const PackHeader::File& File : Pack.GetFiles())
    {
        ++Counted.m_Files;
        Problem = HasRightHash(File.m_Name) ? Problem : "a file has the wrong hash";

        const std::span<const uint8_t> Document(File.m_Document.Get(), File.m_DocumentSize);

        if (tp::res::Kpk::IsKpk(Document))
        {
            ++Counted.m_Packages;
            Problem = CheckPackage(Document, Counted) ? Problem : "an old package is damaged";
        }

        Problem = CheckOldFile(Document, Counted) ? Problem : "a skeleton, a motion or collision is damaged";
        Problem = CheckSwingingBones(File.m_Name.m_Text.Get(), Document, Counted) ? Problem : "a file of swinging bones is damaged";

        const tp::xon::BxonHeader* Bxon = tp::res::ResourcePack::GetBxon(File.m_Document.Get(), File.m_DocumentSize);

        if (Bxon == nullptr)
        {
            const char* Fault = CheckIllumination({ File.m_Document.Get(), File.m_DocumentSize }, Counted.m_Illumination);
            Problem = Fault != nullptr ? Fault : Problem;
        }

        if (Bxon == nullptr || Bxon->m_TypeId != tp::gx::tpGxTexHead::kTypeId)
        {
            continue;
        }

        ++Counted.m_Textures;
        const tp::gx::tpGxTexHead* Texture = Pack.GetPayload<tp::gx::tpGxTexHead>(File);

        if (Texture == nullptr || !Texture->IsIntact(Pack.GetHeaderPart()))
        {
            Problem = "a texture's header is damaged";
        }
        else if (tp::rhi::GetDxgiFormat(Texture->GetFormat()) == DXGI_FORMAT_UNKNOWN)
        {
            Problem = "a texture has an unknown format";
        }
        else
        {
            ++Counted.m_KnownFormats;
        }
    }

    return Problem;
}

static Counts VerifyPart(const Game::Part& Part, bool Full)
{
    tp::res::AssetArchive& Archive = *Part.m_pArchive;

    // In the order they lie on the disk.
    std::vector<const tpArchiveFileParam::File*> Entries(Archive.GetFileCount());

    for (uint32_t Index = 0; Index < Archive.GetFileCount(); ++Index)
    {
        Entries[Index] = &Archive.GetFile(Index);
    }

    std::sort(Entries.begin(), Entries.end(), [](const tpArchiveFileParam::File* Left, const tpArchiveFileParam::File* Right)
              { return std::pair(Left->m_Archive, Left->m_OffsetInUnits) < std::pair(Right->m_Archive, Right->m_OffsetInUnits); });

    std::atomic<size_t> Next = 0;
    std::mutex TotalLock;
    Counts Total;

    const auto Work = [&](void)
    {
        for (size_t Index = Next++; Index < Entries.size(); Index = Next++)
        {
            const tpArchiveFileParam::File& Entry = *Entries[Index];
            tp::res::ResourcePack Pack(Entry.m_Name.Get());
            Counts Counted;
            std::string Error;

            try
            {
                std::vector<uint8_t> Unpacked;
                const bool IsRead = Full ? Archive.ReadFile(Entry, Unpacked, Error) : Archive.ReadHeaderPart(Entry, Unpacked, Error);
                Counted.m_UnpackedBytes = IsRead ? Unpacked.size() : 0;

                if (IsRead && Pack.Load(std::move(Unpacked), Error))
                {
                    ++Counted.m_Opened;
                    const char* Problem = CheckPack(Pack, Entry, Counted);
                    Error = Problem != nullptr ? Problem : "";
                }
            }
            catch (const std::exception& Failure)
            {
                Error = Failure.what();
            }

            const std::lock_guard<std::mutex> Guard(TotalLock);

            if (!Error.empty())
            {
                ++Counted.m_Failures;

                if (Total.m_Failures < kMaxPrintedFailures)
                {
                    printf("  FAILED %s: %s\n", Entry.m_Name.m_Text.Get(), Error.c_str());
                }
            }

            Total.Add(Counted);
        }
    };

    std::vector<std::jthread> Threads;

    for (uint32_t Count = std::clamp(std::thread::hardware_concurrency(), 1u, kMaxThreads); Count > 0; --Count)
    {
        Threads.emplace_back(Work);
    }

    Threads.clear(); // waits for them

    return Total;
}

bool Verify(const Game& Installed, bool Full)
{
    uint64_t Failures = 0;

    for (const Game::Part& Part : Installed.m_Parts)
    {
        const auto Start = std::chrono::steady_clock::now();
        const Counts Total = VerifyPart(Part, Full);
        const std::chrono::duration<double> Seconds = std::chrono::steady_clock::now() - Start;

        printf("%s\n", Part.m_Name.c_str());
        printf("  files in the index       %8u\n", Part.m_pArchive->GetFileCount());
        printf("  opened as a PACK         %8llu\n", Total.m_Opened);
        printf("  entries in them          %8llu  (%llu assets, %llu files)\n", Total.m_Assets + Total.m_Files, Total.m_Assets,
               Total.m_Files);
        printf("  textures                 %8llu  (%llu with a known format)\n", Total.m_Textures, Total.m_KnownFormats);
        printf("  old packages             %8llu  (%llu parts)\n", Total.m_Packages, Total.m_PackageParts);
        printf("  motions                  %8llu  (%llu skeletons)\n", Total.m_Motions, Total.m_Skeletons);
        printf("  collision                %8llu  (%llu meshes)\n", Total.m_Collisions, Total.m_CollisionMeshes);
        printf("  swinging bones           %8llu  (%llu files; %llu shapes in %llu)\n", Total.m_SwingingBones, Total.m_BoneFiles,
               Total.m_BoneShapes, Total.m_BoneShapeFiles);
        printf("  swinging chains          %8llu  (%llu models; %llu shapes)\n", Total.m_Chains, Total.m_ChainModels, Total.m_ChainShapes);
        printf("  lighting: systems        %8llu  (%llu with a lightmap)\n", Total.m_Illumination.m_Systems,
               Total.m_Illumination.m_Lightmaps);
        printf("  lighting: probe sets     %8llu  (%llu probes)\n", Total.m_Illumination.m_ProbeSets, Total.m_Illumination.m_Probes);
        printf("  lighting: UVs, albedo    %8llu, %llu\n", Total.m_Illumination.m_UvMaps, Total.m_Illumination.m_AlbedoMaps);
        printf("  failures                 %8llu\n", Total.m_Failures);
        printf("  unpacked %llu bytes (%s) in %.1f s\n", Total.m_UnpackedBytes, Full ? "whole files" : "header parts", Seconds.count());

        Failures += Total.m_Failures;
    }

    return Failures == 0;
}
