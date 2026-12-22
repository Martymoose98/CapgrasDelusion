#include "Levels.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "game/ResLevel.h"
#include "libtp/res/ResourcePack.h"

static constexpr const char* kLevelFolder = "level/";
static constexpr const char* kLevelEnding = ".blvl";
static constexpr const char* kBouncedLight = "_gi"; // <level>_gi and <level>_gi_albedo

struct KindCount
{
    uint32_t m_Records = 0;
    std::set<std::string> m_Levels;
    uint32_t m_Missing = 0;
};

using KindCounts = std::map<LevelRecordType, KindCount>;

static const char* GetKindName(LevelRecordType Type)
{
    switch (Type)
    {
    case LevelRecordType::RectangleLight:
        return "rectangle light";
    case LevelRecordType::StaticMesh:
        return "static mesh";
    case LevelRecordType::PointLight:
        return "point light";
    case LevelRecordType::SpotLight:
        return "spot light";
    case LevelRecordType::Effect:
        return "effect";
    case LevelRecordType::Sound:
        return "sound";
    case LevelRecordType::ClipBoxes:
        return "clip boxes";
    case LevelRecordType::LocalSkyLight:
        return "local sky light";
    case LevelRecordType::Gimmick:
        return "gimmick";
    case LevelRecordType::EmtGimmick:
        return "gimmick with motions";
    case LevelRecordType::GrayBoxCube:
        return "gray box: cube";
    case LevelRecordType::GrayBoxCylinder:
        return "gray box: cylinder";
    case LevelRecordType::GrayBoxStair:
        return "gray box: stairs";
    case LevelRecordType::LadderEnd:
        return "end of a ladder";
    case LevelRecordType::EventBox:
        return "event box";
    case LevelRecordType::EventCylinder:
        return "event cylinder";
    case LevelRecordType::EnvironmentArea:
        return "environment area";
    case LevelRecordType::Character:
        return "character";
    case LevelRecordType::Object:
        return "object";
    case LevelRecordType::ActorPointLight:
        return "point light, an actor";
    case LevelRecordType::ActorSpotLight:
        return "spot light, an actor";
    }

    return nullptr;
}

/** @brief False for a level that cannot be read, or that has a kind of record nobody knows. */
static bool CheckLevel(const Game& Installed, const tp::res::ResourcePack& Pack, const tp::res::PackHeader::File& File, KindCounts& Kinds)
{
    ResLevel Level;
    Level.SetHeader(File.m_Name.Get(), { File.m_Document.Get(), File.m_DocumentSize });
    Level.Init();

    if (Level.GetLevel() == nullptr)
    {
        return false;
    }

    const std::string LevelName = Pack.GetName().GetText();
    uint32_t RecordCount = 0;
    uint32_t UnknownCount = 0;
    std::map<std::string, uint32_t> Missing;

    Level.GetLevel()->ForEachRecord(
        [&](const LevelData::Layer&, const LevelData::Group&, const LevelRecord& Record)
        {
            KindCount& Kind = Kinds[Record.m_Type];
            const char* Name = GetRecordName(Record);

            ++RecordCount;
            ++Kind.m_Records;
            Kind.m_Levels.insert(LevelName);
            UnknownCount += GetRecordSize(Record.m_Type) == 0 ? 1 : 0;

            if (Name != nullptr && Installed.Find(Name).m_pFile == nullptr)
            {
                ++Kind.m_Missing;
                ++Missing[Name];
            }
        });

    printf("%-44s %6u records\n", LevelName.c_str(), RecordCount);

    for (const auto& [Name, Count] : Missing)
    {
        printf("    not in the archives: %s, %u times\n", Name.c_str(), Count);
    }

    return UnknownCount == 0;
}

bool CheckLevels(const Game& Installed)
{
    KindCounts Kinds;
    uint32_t LevelCount = 0;
    uint32_t FailureCount = 0;

    for (const Game::Part& Part : Installed.m_Parts)
    {
        tp::res::AssetArchive& Archive = *Part.m_pArchive;

        for (uint32_t Index = 0; Index < Archive.GetFileCount(); ++Index)
        {
            const tp::res::tpArchiveFileParam::File& Entry = Archive.GetFile(Index);
            const char* Name = Entry.m_Name.m_Text.Get();

            // Beside each level lie the PACKs of its bounced light, which are large and hold no level.
            if (strncmp(Name, kLevelFolder, strlen(kLevelFolder)) != 0 || strstr(Name, kBouncedLight) != nullptr)
            {
                continue;
            }

            std::vector<uint8_t> Unpacked;
            std::string Error;
            tp::res::ResourcePack Pack(Entry.m_Name.Get());

            if (!Archive.ReadHeaderPart(Entry, Unpacked, Error) || !Pack.Load(std::move(Unpacked), Error))
            {
                printf("FAILED %s: %s\n", Name, Error.c_str());
                ++FailureCount;
                continue;
            }

            for (const tp::res::PackHeader::File& File : Pack.GetFiles())
            {
                const std::string FileName = File.m_Name.m_Text.Get();

                if (FileName.ends_with(kLevelEnding))
                {
                    ++LevelCount;
                    FailureCount += CheckLevel(Installed, Pack, File, Kinds) ? 0 : 1;
                }
            }
        }
    }

    printf("\n%-4s %-24s %8s %8s %8s\n", "kind", "", "records", "levels", "missing");

    for (const auto& [Type, Kind] : Kinds)
    {
        const char* Name = GetKindName(Type);
        printf("%-4u %-24s %8u %8zu %8u\n", static_cast<uint32_t>(Type), Name != nullptr ? Name : "?", Kind.m_Records, Kind.m_Levels.size(),
               Kind.m_Missing);
    }

    printf("%u levels, %u failures\n", LevelCount, FailureCount);

    return FailureCount == 0;
}
