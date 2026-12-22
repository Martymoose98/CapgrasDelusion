#include "game/GameSaveDataManager.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <numeric>
#include <system_error>

#include <Windows.h>
#include <ShlObj.h>

#include "capgras/Log.h"
#include "game/CTitleTask.h"

static constexpr size_t kSlotsStart = 0x8160; // 0x14007B4E0: the system data, and 8 bytes to a multiple of 16
static constexpr size_t kSlotSize = 0x9260;
static constexpr size_t kFileSize = kSlotsStart + GameSaveDataManager::kSlotCount * kSlotSize;
static constexpr size_t kSlotSummedSize = 0xC20;    // 0x1403BBC50: only this much of a save file is in its checksum
static constexpr size_t kSlotChecksumStart = 0x9250;
static constexpr uint32_t kSlotVersions[] = { 200, 132 }; // 0x1403BD7B0

/** @brief The bits of SystemSaveData::m_SlotBits. */
static constexpr uint8_t kFirstFiles = 0x07;  // the three files of the menu
static constexpr uint8_t kSecondFiles = 0x38; // three more that are used on the way to ending E; the seventh is the game's own

static constexpr const wchar_t* kGameFolder = L"My Games\\NieR Replicant ver.1.22474487139\\Steam";
static constexpr const wchar_t* kFileName = L"GAMEDATA";

static_assert(kFileSize == 295424); // 0x14007BB40

/** @brief All bytes added up: 0x1403B2D40 and 0x1403BBC50 (read). */
static uint32_t GetChecksum(const uint8_t* Data, size_t Size)
{
    return std::accumulate(Data, Data + Size, uint32_t{ 0 });
}

/** @brief The whole file, or nothing when it is not there or not of the size a save file has. */
static std::vector<uint8_t> ReadSaveFile(const std::filesystem::path& Path)
{
    static constexpr DWORD kShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

    std::vector<uint8_t> Data;
    const HANDLE hFile = CreateFileW(Path.c_str(), GENERIC_READ, kShareAll, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (hFile == INVALID_HANDLE_VALUE)
    {
        return Data;
    }

    LARGE_INTEGER Size = {};
    DWORD ReadSize = 0;

    if (GetFileSizeEx(hFile, &Size) && Size.QuadPart == static_cast<LONGLONG>(kFileSize))
    {
        Data.resize(kFileSize);

        if (!ReadFile(hFile, Data.data(), static_cast<DWORD>(kFileSize), &ReadSize, nullptr) || ReadSize != kFileSize)
        {
            Data.clear();
        }
    }

    CloseHandle(hFile);

    return Data;
}

GameSaveDataManager::LoadResult GameSaveDataManager::Load(const std::filesystem::path& Path)
{
    m_File.clear();
    std::error_code Error;

    if (Path.empty() || !std::filesystem::is_regular_file(Path, Error))
    {
        return LoadResult::NoFile;
    }

    std::vector<uint8_t> Data = ReadSaveFile(Path);

    if (Data.empty())
    {
        capgras::NotBuilt(0x14007BB40, "save files of an earlier version of the game, which have another size");
        return LoadResult::Damaged;
    }

    const auto* System = reinterpret_cast<const SystemSaveData*>(Data.data());

    if (System->m_Version != SystemSaveData::kVersion ||
        System->m_Checksum != GetChecksum(Data.data(), offsetof(SystemSaveData, m_Checksum)))
    {
        return LoadResult::Damaged;
    }

    m_File = std::move(Data);

    return LoadResult::Loaded;
}

std::filesystem::path GameSaveDataManager::FindPlayersFile(void)
{
    std::filesystem::path Newest;
    PWSTR Documents = nullptr;

    if (FAILED(SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, &Documents)))
    {
        CoTaskMemFree(Documents);
        return Newest;
    }

    const std::filesystem::path Players = std::filesystem::path(Documents) / kGameFolder;
    CoTaskMemFree(Documents);

    std::filesystem::file_time_type NewestTime = std::filesystem::file_time_type::min();
    std::error_code Error;

    for (std::filesystem::directory_iterator Entry(Players, Error), End; !Error && Entry != End; Entry.increment(Error))
    {
        std::error_code FileError;
        const std::filesystem::path File = Entry->path() / kFileName;
        const std::filesystem::file_time_type Time = std::filesystem::last_write_time(File, FileError);

        if (!FileError && Time > NewestTime)
        {
            Newest = File;
            NewestTime = Time;
        }
    }

    return Newest;
}

const SystemSaveData* GameSaveDataManager::GetSystemData(void) const noexcept
{
    return !m_File.empty() ? reinterpret_cast<const SystemSaveData*>(m_File.data()) : nullptr;
}

bool GameSaveDataManager::HasSlot(int32_t Slot) const noexcept
{
    const SystemSaveData* System = GetSystemData();

    return System != nullptr && Slot >= 0 && Slot < kSlotCount && ((System->m_SlotBits >> Slot) & 1) != 0;
}

bool GameSaveDataManager::IsSlotValid(int32_t Slot) const noexcept
{
    if (!HasSlot(Slot))
    {
        return false;
    }

    const uint8_t* Data = m_File.data() + kSlotsStart + static_cast<size_t>(Slot) * kSlotSize;
    uint32_t Version = 0;
    uint32_t Checksum = 0;
    memcpy(&Version, Data, sizeof(Version));
    memcpy(&Checksum, Data + kSlotChecksumStart, sizeof(Checksum));

    const bool IsKnown = std::find(std::begin(kSlotVersions), std::end(kSlotVersions), Version) != std::end(kSlotVersions);

    return IsKnown && Checksum == GetChecksum(Data, kSlotSummedSize);
}

TitleSaveInfo GameSaveDataManager::GetTitleInfo(void) const noexcept
{
    TitleSaveInfo Info;
    const SystemSaveData* System = GetSystemData();

    if (System == nullptr)
    {
        return Info;
    }

    Info.m_bHasSave = (System->m_SlotBits & (kFirstFiles | kSecondFiles)) != 0;
    Info.m_bIsNewGameLocked = (System->m_SlotBits & kSecondFiles) != 0;
    Info.m_bShowsScene = (System->m_Endings & (kEndingD | kEndingE)) != 0;
    Info.m_bHasMusic = System->m_HasTitleMusic != 0;
    Info.m_Endings = System->m_Endings;
    Info.m_LastSaveLanguage = System->m_LastSaveLanguage;

    return Info;
}
