#include "game/GameSaveDataManager.h"

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <iterator>
#include <numeric>
#include <system_error>
#include <tuple>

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

static constexpr const wchar_t* kGamesOfPlayer = L"My Games";
static constexpr const wchar_t* kGameFolder = L"NieR Replicant ver.1.22474487139\\Steam";
static constexpr const wchar_t* kFileName = L"GAMEDATA";
static constexpr const wchar_t* kNewFileName = L"GAMEDATA.new";
static constexpr const wchar_t* kOldFileName = L"GAMEDATA.old";
static constexpr const wchar_t* kOurFolder = L"CapgrasDelusion\\save";
static constexpr const wchar_t* kGameIndex = L"data\\info.arc"; // in the folder where the game is installed
static constexpr const wchar_t* kWordsOfGame[] = { L"nier", L"replicant" };

static_assert(kFileSize == 295424); // 0x14007BB40
static_assert(kSlotSize == sizeof(GameSaveData) && kSlotChecksumStart == offsetof(GameSaveData, m_Checksum));

/** @brief The sizes of the parts, which the file tells about itself at 0x155. 0x1403B3D80 (read). */
static constexpr size_t kPartSizesStart = 0x155;
static constexpr uint32_t kPartSizes[] = { kFileSize, sizeof(SystemSaveData), kSlotSize, offsetof(SystemSaveData, m_Checksum),
                                           kSlotSummedSize, kSlotChecksumStart };

/** @brief What a new player's settings are, where they are not 0. Their meaning is known only of those with a name. */
template <typename T>
struct SettingAt
{
    size_t m_Place;
    T m_Value;
};

static constexpr SettingAt<uint8_t> kNewBytes[] = {
    { 0x50, 1 },  { 0x57, 1 },  { 0x64, 1 },  { 0x65, 1 },  { 0x7C, 1 },  { 0x84, 1 },  { 0x85, 1 },  { 0x87, 1 },  { 0x89, 1 },
    { 0x8A, 1 },  { 0xDC, 1 },  { 0xDD, 1 },  { 0xF4, 1 },  { 0xF5, 2 },  { 0xF7, 1 },  { 0xF8, 1 },  { 0x16D, 5 }, { 0x16F, 1 },
    { 0x171, 1 }, { 0x172, 1 }, { 0x173, 1 },
};

static constexpr SettingAt<uint32_t> kNewNumbers[] = {
    { 0xA4, 5 }, { 0xA8, 5 }, { 0xAC, 5 }, { 0xB0, 5 }, { 0xB4, 3 }, { 0xB8, 3 },    { 0xBC, 5 },    { 0xC0, 5 }, { 0xC4, 5 }, { 0xC8, 5 },
    { 0xCC, 5 }, { 0xD0, 5 }, { 0xD4, 5 }, { 0xD8, 5 }, { 0xE0, 5 }, { 0xE4, 1920 }, { 0xE8, 1080 }, { 0xEC, 2 }, { 0xF0, 2 }, { 0xFC, 1 },
    { 0x11C, 1 },
};

static constexpr SettingAt<float> kNewFactors[] = {
    { 0x90, 1.0f }, { 0x94, 1.0f }, { 0x98, 0.5f }, { 0x100, 1.0f }, { 0x104, 1.0f }, { 0x108, 1.0f },
};

/** @brief The keys, 0x125 to 0x152: this one stands for the usual one. */
static constexpr size_t kKeysStart = 0x125;
static constexpr size_t kKeysEnd = 0x153;
static constexpr uint8_t kUsualKey = 0xFF;

template <typename T, size_t N>
static void PutSettings(uint8_t* Data, const SettingAt<T> (&Settings)[N]) noexcept
{
    for (const SettingAt<T>& Setting : Settings)
    {
        memcpy(Data + Setting.m_Place, &Setting.m_Value, sizeof(T));
    }
}

void SystemSaveData::Reset(uint32_t TextLanguage) noexcept
{
    static constexpr uint32_t kNormal = 1;
    static constexpr int32_t kFullVolume = 10;

    auto* const Data = reinterpret_cast<uint8_t*>(this);
    memset(this, 0, sizeof(*this));

    PutSettings(Data, kNewBytes);
    PutSettings(Data, kNewNumbers);
    PutSettings(Data, kNewFactors);
    memset(Data + kKeysStart, kUsualKey, kKeysEnd - kKeysStart);
    memcpy(Data + kPartSizesStart, kPartSizes, sizeof(kPartSizes));

    m_Version = kVersion;
    m_LayoutVersion = kLayoutVersion;
    m_Difficulty = kNormal;
    m_TextLanguage = TextLanguage;
    m_VoiceLanguage = 1;
    m_DecidesWithA = 1;
    m_MusicVolume = kFullVolume;
    m_EffectVolume = kFullVolume;
    m_SystemVolume = kFullVolume;
    m_VoiceVolume = kFullVolume;
}

/** @brief All bytes added up: 0x1403B2D40 and 0x1403BBC50 (read). */
static uint32_t GetChecksum(const uint8_t* Data, size_t Size)
{
    return std::accumulate(Data, Data + Size, uint32_t{ 0 });
}

/** @brief A folder that Windows knows, or an empty path. */
static std::filesystem::path GetKnownFolder(const KNOWNFOLDERID& Id)
{
    PWSTR Found = nullptr;
    const HRESULT Result = SHGetKnownFolderPath(Id, KF_FLAG_DEFAULT, nullptr, &Found);
    const std::filesystem::path Folder = SUCCEEDED(Result) ? std::filesystem::path(Found) : std::filesystem::path();
    CoTaskMemFree(Found);

    return Folder;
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
    m_KnownFile.clear();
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

    const bool IsWhole = System->m_Checksum == GetChecksum(Data.data(), offsetof(SystemSaveData, m_Checksum));

    // DELIBERATE DEVIATION: until 2026-12-24 this program left the old sum in the file when only the options were saved. Retail takes no
    // such file; ours does if it lies in this program's own folder and every save file in it is whole.
    const bool IsOurs = !m_Folder.empty() && std::filesystem::equivalent(Path.parent_path(), m_Folder, Error);

    if (System->m_Version != SystemSaveData::kVersion || (!IsWhole && !(IsOurs && HasOnlyOldSum(Data))))
    {
        return LoadResult::Damaged;
    }

    m_File = std::move(Data);
    m_KnownFile = Path;

    if (!IsWhole)
    {
        capgras::Log("the save file has an old sum of its settings; it is taken, for every save in it is whole");
        UpdateSystemChecksum();
    }

    return LoadResult::Loaded;
}

std::filesystem::path GameSaveDataManager::FindPlayersFile(void)
{
    std::filesystem::path Newest;
    const std::filesystem::path Documents = GetKnownFolder(FOLDERID_Documents);

    if (Documents.empty())
    {
        return Newest;
    }

    const std::filesystem::path Players = Documents / kGamesOfPlayer / kGameFolder;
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

GameSaveDataManager& GameSaveDataManager::GetInstance(void)
{
    static GameSaveDataManager s_Instance;

    return s_Instance;
}

std::filesystem::path GameSaveDataManager::GetDefaultFolder(void)
{
    const std::filesystem::path Local = GetKnownFolder(FOLDERID_LocalAppData);

    return Local.empty() ? Local : Local / kOurFolder;
}

/** @brief A folder's name without links and "..", as far as it is there; empty if that cannot be made out. */
static std::filesystem::path GetRealPath(const std::filesystem::path& Path)
{
    std::error_code Error;
    const std::filesystem::path Full = std::filesystem::absolute(Path, Error);

    if (Error)
    {
        return {};
    }

    const std::filesystem::path Real = std::filesystem::weakly_canonical(Full, Error);

    return Error ? std::filesystem::path() : Real;
}

static std::wstring GetSmallLetters(std::wstring Text)
{
    CharLowerBuffW(Text.data(), static_cast<DWORD>(Text.size()));

    return Text;
}

/** @brief Whether a path is another one or lies in it. */
static bool IsInside(const std::filesystem::path& Path, const std::filesystem::path& Folder)
{
    auto Part = Path.begin();

    for (const std::filesystem::path& Wanted : Folder)
    {
        if (Part == Path.end() || GetSmallLetters(Part->wstring()) != GetSmallLetters(Wanted.wstring()))
        {
            return false;
        }

        ++Part;
    }

    return true;
}

bool GameSaveDataManager::IsGamesFolder(const std::filesystem::path& Folder)
{
    const std::filesystem::path Real = GetRealPath(Folder);
    const std::filesystem::path Documents = GetKnownFolder(FOLDERID_Documents);

    if (Real.empty() || Documents.empty() || IsInside(Real, GetRealPath(Documents / kGamesOfPlayer)))
    {
        return true;
    }

    const auto HasGamesName = [](const std::filesystem::path& Part)
    {
        const std::wstring Name = GetSmallLetters(Part.wstring());

        return std::all_of(std::begin(kWordsOfGame), std::end(kWordsOfGame),
                           [&Name](const wchar_t* pWord) { return Name.find(pWord) != std::wstring::npos; });
    };

    if (std::any_of(Real.begin(), Real.end(), HasGamesName))
    {
        return true;
    }

    for (std::filesystem::path Above = Real; Above != Above.parent_path(); Above = Above.parent_path())
    {
        std::error_code Error;

        if (std::filesystem::exists(Above / kGameIndex, Error) || Error)
        {
            return true;
        }
    }

    return false;
}

std::filesystem::path GameSaveDataManager::GetFilePath(void) const
{
    return m_Folder.empty() ? m_Folder : m_Folder / kFileName;
}

GameSaveData& GameSaveDataManager::ChangeSlot(int32_t Slot) noexcept
{
    return *reinterpret_cast<GameSaveData*>(m_File.data() + kSlotsStart + static_cast<size_t>(Slot) * kSlotSize);
}

const GameSaveData* GameSaveDataManager::GetSlot(int32_t Slot) const noexcept
{
    const bool IsThere = HasSlot(Slot);

    return IsThere ? reinterpret_cast<const GameSaveData*>(m_File.data() + kSlotsStart + static_cast<size_t>(Slot) * kSlotSize) : nullptr;
}

std::string GameSaveDataManager::FindNewestName(void) const
{
    const auto GetOrder = [](const GameSaveDate& Date)
    { return std::tuple(Date.m_Year, Date.m_Month, Date.m_Day, Date.m_Hour, Date.m_Minute, Date.m_Second); };

    const GameSaveData* pNewest = nullptr;

    for (int32_t Slot = 0; Slot < kSlotCount; ++Slot)
    {
        const GameSaveData* const pFile = IsSlotValid(Slot) ? GetSlot(Slot) : nullptr;

        if (pFile != nullptr && (pNewest == nullptr || GetOrder(pFile->m_Date) > GetOrder(pNewest->m_Date)))
        {
            pNewest = pFile;
        }
    }

    return pNewest != nullptr ? std::string(pNewest->m_PlayerName, strnlen(pNewest->m_PlayerName, sizeof(pNewest->m_PlayerName))) : "";
}

/** @brief 0x140405E70 for the settings and 0x140079930 for the files (read). */
void GameSaveDataManager::MakeNewFile(uint32_t TextLanguage)
{
    m_File.assign(kFileSize, 0);
    ChangeSystemData().Reset(TextLanguage);

    for (int32_t Slot = 0; Slot < kSlotCount; ++Slot)
    {
        ChangeSlot(Slot).Reset();
    }
}

SystemSaveData& GameSaveDataManager::ChangeSettings(uint32_t TextLanguage)
{
    if (m_File.empty())
    {
        MakeNewFile(TextLanguage);
    }

    return ChangeSystemData();
}

bool GameSaveDataManager::HasOnlyOldSum(const std::vector<uint8_t>& Data) noexcept
{
    GameSaveDataManager Tried;
    Tried.m_File = Data;
    int32_t Files = 0;

    for (int32_t Slot = 0; Slot < kSlotCount; ++Slot)
    {
        if (Tried.HasSlot(Slot) && !Tried.IsSlotValid(Slot))
        {
            return false;
        }

        Files += Tried.HasSlot(Slot) ? 1 : 0;
    }

    return Files > 0;
}

void GameSaveDataManager::UpdateSystemChecksum(void) noexcept
{
    memcpy(m_File.data() + kPartSizesStart, kPartSizes, sizeof(kPartSizes));
    ChangeSystemData().m_Checksum = GetChecksum(m_File.data(), offsetof(SystemSaveData, m_Checksum));
}

/** @brief 0x1403BEA20 (read). Retail leaves out the seventh, which 0x1403BF700 copies together with its sum. */
void GameSaveDataManager::UpdateChecksums(void) noexcept
{
    UpdateSystemChecksum();

    for (int32_t Slot = 0; Slot < kSlotCount - 1; ++Slot)
    {
        if (HasSlot(Slot))
        {
            GameSaveData& Data = ChangeSlot(Slot);
            Data.m_Checksum = GetChecksum(reinterpret_cast<const uint8_t*>(&Data), kSlotSummedSize);
        }
    }
}

void GameSaveDataManager::StoreSlot(int32_t Slot, GameSaveData& Block, int32_t SavePoint, uint32_t TextLanguage, const GameSaveDate& Date)
{
    if (Slot < 0 || Slot >= kSlotCount)
    {
        return;
    }

    SystemSaveData& System = ChangeSettings(TextLanguage);

    // 0x1403BD9B0, but for the life that the player gets back.
    Block.m_Version = GameSaveData::kVersion;
    Block.m_Entrance = SavePoint;
    Block.m_Date = Date;

    // Retail copies the first part field by field: what lies between the fields is 0 in both.
    GameSaveData& Stored = ChangeSlot(Slot);
    Stored = Block;
    Block.m_bIsQuickSave_maybe = 0;

    System.m_SlotBits |= static_cast<uint8_t>(1u << Slot);

    if (Slot < kFirstOtherSlot)
    {
        System.m_LastSaveLanguage = TextLanguage;
        m_LastSlot = Slot;
    }

    UpdateChecksums();
}

bool GameSaveDataManager::CopyToSeventh(const GameSaveData& Game, uint32_t TextLanguage)
{
    static constexpr int32_t kSeventh = kSlotCount - 1;
    static constexpr uint32_t kUsualDifficulty = 1;

    if (!KeepAll())
    {
        return false;
    }

    SystemSaveData& System = ChangeSettings(TextLanguage);
    GameSaveData& Seventh = ChangeSlot(kSeventh);
    Seventh = HasSlot(m_LastSlot) ? *GetSlot(m_LastSlot) : Game;
    Seventh.m_Checksum = GetChecksum(reinterpret_cast<const uint8_t*>(&Seventh), kSlotSummedSize);

    System.m_Difficulty = kUsualDifficulty;
    std::ranges::fill(System.m_Clothes, uint32_t{ Clothes_Usual });
    System.m_EmilsClothes = Clothes_Usual;
    System.m_HasClothes[Clothes_Usual] = 1;
    System.m_HasClothes[Clothes_Kabuki] = 0;
    System.m_HasClothes[Clothes_Samurai] = 0;
    System.m_HasEmilsOrbs = 0;
    System.m_SlotBits = static_cast<uint8_t>(1u << kSeventh);

    static_assert(sizeof(System.m_ForbiddenName) == sizeof(Game.m_PlayerName));
    memcpy(System.m_ForbiddenName, Game.m_PlayerName, sizeof(System.m_ForbiddenName));
    UpdateChecksums();

    return true;
}

bool GameSaveDataManager::KeepFirstThree(void)
{
    static constexpr uint8_t kFirstThree = (1u << kFirstOtherSlot) - 1;

    if (!KeepAll())
    {
        return false;
    }

    if (!m_File.empty())
    {
        ChangeSystemData().m_SlotBits &= kFirstThree;
        UpdateChecksums();
    }

    return true;
}

static bool WriteAll(HANDLE hFile, const std::vector<uint8_t>& Data)
{
    DWORD Written = 0;

    return WriteFile(hFile, Data.data(), static_cast<DWORD>(Data.size()), &Written, nullptr) && Written == Data.size() &&
           FlushFileBuffers(hFile);
}

static std::string ToUtf8(const std::wstring& Text)
{
    const auto Length = static_cast<int>(Text.size());
    std::string Result(static_cast<size_t>(WideCharToMultiByte(CP_UTF8, 0, Text.data(), Length, nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, Text.data(), Length, Result.data(), static_cast<int>(Result.size()), nullptr, nullptr);

    return Result;
}

/** @brief A new file with these bytes. What has the name already is taken away first, so that nothing behind a link is written to. */
static bool WriteNewFile(const std::filesystem::path& Path, const std::vector<uint8_t>& Data)
{
    DeleteFileW(Path.c_str());
    const HANDLE hFile = CreateFileW(Path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (hFile == INVALID_HANDLE_VALUE)
    {
        return false;
    }

    const bool IsWritten = WriteAll(hFile, Data);
    CloseHandle(hFile);

    return IsWritten;
}

GameSaveDataManager::WriteResult GameSaveDataManager::Keep(const std::vector<uint8_t>& Data, const GameSaveDate& Now) const
{
    static constexpr int32_t kMostInSecond = 100;
    static constexpr size_t kLongestName = 64;

    if (m_Folder.empty())
    {
        return WriteResult::NoFolder;
    }

    const std::filesystem::path Folder = m_Folder / kKeptFolder;

    // As in Write: before the folder is made, and again when it is there.
    if (IsGamesFolder(Folder))
    {
        return WriteResult::GamesFolder;
    }

    std::error_code Error;
    std::filesystem::create_directories(Folder, Error);

    if (Error)
    {
        return WriteResult::Failed;
    }

    if (IsGamesFolder(Folder))
    {
        return WriteResult::GamesFolder;
    }

    for (int32_t Number = 1; Number <= kMostInSecond; ++Number)
    {
        wchar_t Name[kLongestName];
        swprintf_s(Name, L"%s_%04d_%02d_%02d_%02d_%02d_%02d", kFileName, Now.m_Year, Now.m_Month, Now.m_Day, Now.m_Hour, Now.m_Minute,
                   Now.m_Second);

        const std::wstring Another = Number == 1 ? L"" : L"_" + std::to_wstring(Number);
        const std::filesystem::path Path = Folder / (Name + Another);

        // CREATE_NEW: whatever has the name already stays as it is, and the copy gets another one.
        const HANDLE hFile = CreateFileW(Path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);

        if (hFile == INVALID_HANDLE_VALUE)
        {
            if (GetLastError() == ERROR_FILE_EXISTS)
            {
                continue;
            }

            return WriteResult::Failed;
        }

        const bool IsWritten = WriteAll(hFile, Data);
        CloseHandle(hFile);

        if (IsWritten)
        {
            // Without the way to it, which may have the player's name in it.
            capgras::Log("a copy of the save files is kept: %s\\%s, beside them", ToUtf8(kKeptFolder).c_str(),
                         ToUtf8(Path.filename().wstring()).c_str());
        }

        return IsWritten ? WriteResult::Written : WriteResult::Failed;
    }

    return WriteResult::Failed;
}

/** @brief Where nothing is ever written there is nothing to be lost either. */
bool GameSaveDataManager::KeepAll(void)
{
    if (m_File.empty() || m_Folder.empty() || IsGamesFolder(m_Folder))
    {
        return true;
    }

    UpdateSystemChecksum(); // so that the copy can be loaded like any other file

    if (Keep(m_File, GameSaveDate::GetNow()) == WriteResult::Written)
    {
        return true;
    }

    capgras::Log("no copy of the save files can be kept, so all of them stay as they are");

    return false;
}

GameSaveDataManager::WriteResult GameSaveDataManager::Write(void)
{
    if (m_Folder.empty() || m_File.empty())
    {
        return WriteResult::NoFolder;
    }

    UpdateSystemChecksum(); // the options change the settings without StoreSlot. In 0x1404BEB30 (read) retail does the same

    // Asked before the folder is made, and again when all of it is there.
    if (IsGamesFolder(m_Folder))
    {
        return WriteResult::GamesFolder;
    }

    std::error_code Error;
    std::filesystem::create_directories(m_Folder, Error);

    if (Error)
    {
        return WriteResult::Failed;
    }

    if (IsGamesFolder(m_Folder))
    {
        return WriteResult::GamesFolder;
    }

    const std::filesystem::path File = m_Folder / kFileName;
    const std::filesystem::path New = m_Folder / kNewFileName;
    const std::filesystem::path Old = m_Folder / kOldFileName;

    if (!WriteNewFile(New, m_File))
    {
        return WriteResult::Failed;
    }

    // It may be all that somebody has, though it could not be read, or another one was.
    if (std::filesystem::is_regular_file(File, Error) && !std::filesystem::equivalent(File, m_KnownFile, Error))
    {
        std::ifstream Stream(File, std::ios::binary);
        const std::vector<uint8_t> Refused{ std::istreambuf_iterator<char>(Stream), std::istreambuf_iterator<char>() };

        if (Keep(Refused, GameSaveDate::GetNow()) != WriteResult::Written)
        {
            capgras::Log("nothing is saved: the file that is there could not be copied first");

            return WriteResult::Failed;
        }
    }

    MoveFileExW(File.c_str(), Old.c_str(), MOVEFILE_REPLACE_EXISTING); // there is none before the first save

    if (!MoveFileExW(New.c_str(), File.c_str(), 0))
    {
        return WriteResult::Failed;
    }

    m_KnownFile = File;

    return WriteResult::Written;
}

/** @brief 0x1403BB9B0 (read): a file of the older version has only its first part, and the additions stay a new game's. */
bool GameSaveDataManager::LoadSlot(int32_t Slot, GameSaveData& Block) const noexcept
{
    static constexpr size_t kAdditionsStart = offsetof(GameSaveData, m_SnowFlags);
    static constexpr size_t kAdditionsSize = 0x8628;
    static constexpr int32_t kOldModels = 3; // what the higher numbers were good for was not seen

    const GameSaveData* const pStored = GetSlot(Slot);

    if (pStored == nullptr)
    {
        return false;
    }

    Block.Reset();
    memcpy(&Block, pStored, kAdditionsStart);

    if (pStored->m_Version >= GameSaveData::kVersion)
    {
        memcpy(&Block.m_SnowFlags, &pStored->m_SnowFlags, kAdditionsSize);
    }

    if (Block.m_PlayerModel >= kOldModels)
    {
        Block.m_PlayerModel -= kOldModels;
    }

    // 0x1403BBBC0: a text that fills its field to the end has no end.
    Block.m_PlayerName[sizeof(Block.m_PlayerName) - 1] = '\0';
    Block.m_Phase[sizeof(Block.m_Phase) - 1] = '\0';

    return true;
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
