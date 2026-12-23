#include "tagscript/Program.h"

#include <cstring>

namespace tagscript
{

using Bytes = std::span<const uint8_t>;

/** @brief Every part of a file begins with a mark of four letters and the number of the bytes that follow. */
struct ChunkHeader
{
    char m_Mark[4];
    uint32_t m_Size;
};

/** @brief A row of "sary", the list of the programs, sorted by their names. */
struct ProgramEntry
{
    uint32_t m_Unknown00;
    uint32_t m_Name; // in "strd", as the next one
    uint32_t m_Program;
};

/** @brief A row of "smtb", the list of the functions, sorted by their names but for the first. */
struct FunctionEntry
{
    uint32_t m_Unknown00;
    uint32_t m_Name;
    uint32_t m_Start; // in the code
    uint32_t m_Unknown0C;
    uint32_t m_ArgumentCount;
};

static_assert(sizeof(ProgramEntry) == 12 && sizeof(FunctionEntry) == 20);

template <typename T>
static bool ReadAt(Bytes From, size_t Offset, T& Value) noexcept
{
    if (Offset > From.size() || sizeof(T) > From.size() - Offset)
    {
        return false;
    }

    memcpy(&Value, From.data() + Offset, sizeof(T));

    return true;
}

/** @brief The bytes of the first part with this mark, of parts that lie one after the other. */
static Bytes FindChunk(Bytes Parts, const char* Mark) noexcept
{
    ChunkHeader Header = {};

    for (size_t Offset = 0; ReadAt(Parts, Offset, Header) && Header.m_Size <= Parts.size() - Offset - sizeof(Header);
         Offset += sizeof(Header) + Header.m_Size)
    {
        if (memcmp(Header.m_Mark, Mark, sizeof(Header.m_Mark)) == 0)
        {
            return Parts.subspan(Offset + sizeof(Header), Header.m_Size);
        }
    }

    return {};
}

static std::string_view ReadText(Bytes Texts, size_t Offset) noexcept
{
    if (Offset >= Texts.size())
    {
        return {};
    }

    const char* const pText = reinterpret_cast<const char*>(Texts.data() + Offset);

    return { pText, strnlen(pText, Texts.size() - Offset) };
}

size_t Program::GetCount(Bytes File) noexcept { return FindChunk(FindChunk(File, "sall"), "sary").size() / sizeof(ProgramEntry); }

std::string_view Program::GetName(Bytes File, size_t Index) noexcept
{
    const Bytes All = FindChunk(File, "sall");
    ProgramEntry Entry = {};

    return ReadAt(FindChunk(All, "sary"), Index * sizeof(Entry), Entry) ? ReadText(FindChunk(All, "strd"), Entry.m_Name)
                                                                      : std::string_view();
}

Program Program::Find(Bytes File, std::string_view Name)
{
    const Bytes All = FindChunk(File, "sall");
    const Bytes Texts = FindChunk(All, "strd");
    const Bytes Entries = FindChunk(All, "sary");
    ProgramEntry Entry = {};

    for (size_t Offset = 0; ReadAt(Entries, Offset, Entry); Offset += sizeof(Entry))
    {
        ChunkHeader Header = {};

        if (ReadText(Texts, Entry.m_Name) != Name || !ReadAt(Texts, Entry.m_Program, Header) ||
            Header.m_Size > Texts.size() - Entry.m_Program - sizeof(Header))
        {
            continue;
        }

        const Bytes Parts = Texts.subspan(Entry.m_Program + sizeof(Header), Header.m_Size);
        Program Found;
        Found.m_Code = FindChunk(Parts, "sone");
        Found.m_Functions = FindChunk(Parts, "smtb");
        Found.m_Globals = FindChunk(Parts, "dict");
        Found.m_Texts = Texts;

        return Found;
    }

    return {};
}

int32_t Program::FindFunction(std::string_view Name) const noexcept
{
    FunctionEntry Entry = {};

    for (size_t Index = 0; ReadAt(m_Functions, Index * sizeof(Entry), Entry); ++Index)
    {
        if (ReadText(m_Texts, Entry.m_Name) == Name)
        {
            return static_cast<int32_t>(Index);
        }
    }

    return kNotFound;
}

std::string_view Program::GetFunctionName(int32_t Function) const noexcept
{
    FunctionEntry Entry = {};

    return Function >= 0 && ReadAt(m_Functions, static_cast<size_t>(Function) * sizeof(Entry), Entry) ? ReadText(m_Texts, Entry.m_Name)
                                                                                                      : std::string_view();
}

std::optional<uint32_t> Program::GetFunctionStart(int32_t Function) const noexcept
{
    FunctionEntry Entry = {};

    if (Function < 0 || !ReadAt(m_Functions, static_cast<size_t>(Function) * sizeof(Entry), Entry) || Entry.m_Start >= m_Code.size())
    {
        return std::nullopt;
    }

    return Entry.m_Start;
}

size_t Program::GetArgumentCount(int32_t Function) const noexcept
{
    FunctionEntry Entry = {};

    return Function >= 0 && ReadAt(m_Functions, static_cast<size_t>(Function) * sizeof(Entry), Entry) ? Entry.m_ArgumentCount : 0;
}

std::string_view Program::GetText(uint32_t Offset) const noexcept { return ReadText(m_Texts, Offset); }

} // namespace tagscript
