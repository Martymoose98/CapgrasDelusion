/**
 * @brief icon_from_game: writes the icon of a program as an .ico file. Ours. The build uses it to give capgras the icon of the builder's
 * own copy of the game, which is therefore never part of this repository.
 */
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <vector>

#include <Windows.h>

static constexpr int32_t kExitFailure = 1;
static constexpr int32_t kExitUsage = 2;

#pragma pack(push, 1)

/** @brief The head of an icon, in a resource and in a file. */
struct IconDirectory
{
    uint16_t m_Reserved;
    uint16_t m_Type; // 1 for icons
    uint16_t m_Count;
};

/** @brief One picture of the icon. In a resource the picture's own number follows, in a file its place. */
struct IconEntry
{
    uint8_t m_Width;
    uint8_t m_Height;
    uint8_t m_ColorCount;
    uint8_t m_Reserved;
    uint16_t m_Planes;
    uint16_t m_BitCount;
    uint32_t m_Size;
};

struct ResourceIconEntry
{
    IconEntry m_Entry;
    uint16_t m_Number;
};

struct FileIconEntry
{
    IconEntry m_Entry;
    uint32_t m_Offset;
};

#pragma pack(pop)

static_assert(sizeof(ResourceIconEntry) == 14 && sizeof(FileIconEntry) == 16);

/** @brief The bytes of a resource; empty when there is none. They live as long as the module. */
static std::span<const uint8_t> FindBytes(HMODULE hModule, LPCWSTR Name, LPCWSTR Type)
{
    const HRSRC hFound = FindResourceW(hModule, Name, Type);
    const HGLOBAL hLoaded = hFound != nullptr ? LoadResource(hModule, hFound) : nullptr;

    return hLoaded != nullptr ? std::span<const uint8_t>(static_cast<const uint8_t*>(LockResource(hLoaded)), SizeofResource(hModule, hFound))
                              : std::span<const uint8_t>();
}

/** @brief The first icon group is the one that Explorer shows. */
static BOOL CALLBACK TakeFirst(HMODULE hModule, LPCWSTR Type, LPWSTR Name, LONG_PTR Result)
{
    *reinterpret_cast<std::span<const uint8_t>*>(Result) = FindBytes(hModule, Name, Type);

    return FALSE;
}

template <typename T>
static void Append(std::vector<uint8_t>& Target, const T& Value)
{
    const auto* Bytes = reinterpret_cast<const uint8_t*>(&Value);
    Target.insert(Target.end(), Bytes, Bytes + sizeof(Value));
}

static bool CollectIcon(HMODULE hModule, std::vector<uint8_t>& File)
{
    std::span<const uint8_t> Group;
    EnumResourceNamesW(hModule, RT_GROUP_ICON, &TakeFirst, reinterpret_cast<LONG_PTR>(&Group));

    if (Group.size() < sizeof(IconDirectory))
    {
        return false;
    }

    const auto& Directory = *reinterpret_cast<const IconDirectory*>(Group.data());
    const auto* Entries = reinterpret_cast<const ResourceIconEntry*>(Group.data() + sizeof(IconDirectory));

    if (Group.size() < sizeof(IconDirectory) + sizeof(ResourceIconEntry) * Directory.m_Count)
    {
        return false;
    }

    std::vector<uint8_t> Pictures;
    const size_t FirstPicture = sizeof(IconDirectory) + sizeof(FileIconEntry) * Directory.m_Count;
    Append(File, Directory);

    for (uint16_t Index = 0; Index < Directory.m_Count; ++Index)
    {
        const std::span<const uint8_t> Picture = FindBytes(hModule, MAKEINTRESOURCEW(Entries[Index].m_Number), RT_ICON);

        if (Picture.empty())
        {
            return false;
        }

        FileIconEntry Entry = { Entries[Index].m_Entry, static_cast<uint32_t>(FirstPicture + Pictures.size()) };
        Entry.m_Entry.m_Size = static_cast<uint32_t>(Picture.size());
        Append(File, Entry);
        Pictures.insert(Pictures.end(), Picture.begin(), Picture.end());
    }

    File.insert(File.end(), Pictures.begin(), Pictures.end());

    return true;
}

int wmain(int Count, wchar_t** Arguments)
{
    static constexpr int32_t kArgumentCount = 3;

    if (Count != kArgumentCount)
    {
        printf("icon_from_game <program> <out.ico>\n");
        return kExitUsage;
    }

    const HMODULE hModule = LoadLibraryExW(Arguments[1], nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    std::vector<uint8_t> File;

    if (hModule == nullptr || !CollectIcon(hModule, File))
    {
        printf("%ls: no icon in it\n", Arguments[1]);
        return kExitFailure;
    }

    FILE* Target = nullptr;

    if (_wfopen_s(&Target, Arguments[2], L"wb") != 0)
    {
        printf("%ls: cannot be written\n", Arguments[2]);
        return kExitFailure;
    }

    const bool IsWritten = fwrite(File.data(), 1, File.size(), Target) == File.size();
    fclose(Target);

    return IsWritten ? 0 : kExitFailure;
}
