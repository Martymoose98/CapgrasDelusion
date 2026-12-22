#include "wwise/AkERPatterns.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <fstream>

#include "capgras/Log.h"

/** @brief Reads the game's program by the addresses that its code uses. Ours. */
class ProgramFile
{
public:
    explicit ProgramFile(const std::string& Path) : m_File(Path, std::ios::binary)
    {
        IMAGE_DOS_HEADER Dos = {};
        IMAGE_NT_HEADERS64 Header = {};

        if (!ReadRaw(0, &Dos, sizeof(Dos)) || Dos.e_magic != IMAGE_DOS_SIGNATURE || Dos.e_lfanew < 0 ||
            !ReadRaw(static_cast<uint64_t>(Dos.e_lfanew), &Header, sizeof(Header)) || Header.Signature != IMAGE_NT_SIGNATURE)
        {
            return;
        }

        m_ImageBase = Header.OptionalHeader.ImageBase;
        m_Sections.resize(Header.FileHeader.NumberOfSections);
        const uint64_t First = Dos.e_lfanew + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + Header.FileHeader.SizeOfOptionalHeader;

        if (!ReadRaw(First, m_Sections.data(), m_Sections.size() * sizeof(IMAGE_SECTION_HEADER)))
        {
            m_Sections.clear();
        }
    }

    template <typename T>
    bool Read(uint64_t Address, T* Output, size_t Count)
    {
        const uint64_t Offset = Address - m_ImageBase;
        const uint64_t Size = Count * sizeof(T);

        for (const IMAGE_SECTION_HEADER& Section : m_Sections)
        {
            if (Offset >= Section.VirtualAddress && Offset + Size <= uint64_t{ Section.VirtualAddress } + Section.SizeOfRawData)
            {
                return ReadRaw(Offset - Section.VirtualAddress + Section.PointerToRawData, Output, Size);
            }
        }

        return false;
    }

private:
    bool ReadRaw(uint64_t Offset, void* Output, size_t Size)
    {
        m_File.clear();
        m_File.seekg(static_cast<std::streamoff>(Offset));
        m_File.read(static_cast<char*>(Output), static_cast<std::streamsize>(Size));

        return m_File.good();
    }

    std::ifstream m_File;
    uint64_t m_ImageBase = 0;
    std::vector<IMAGE_SECTION_HEADER> m_Sections;
};

/** @brief A room as the program has it. */
struct PatternRecord
{
    uint64_t m_Name;
    uint32_t m_LeftCount;
    uint32_t m_LeftPadding;
    uint64_t m_Left;
    uint32_t m_RightCount;
    uint32_t m_RightPadding;
    uint64_t m_Right;
};

static bool ReadTaps(ProgramFile& Program, uint64_t Address, uint32_t Count, std::vector<AkERTap>& Taps)
{
    static constexpr uint32_t kMaxCount = 64;     // retail's reflections hold no more (0x140A52F20)
    static constexpr float kLongestTime = 1000.0f; // ours, to know a wrong table: the program's end below 170 ms

    if (Count == 0 || Count > kMaxCount)
    {
        return false;
    }

    Taps.resize(Count);
    const auto IsSooner = [](const AkERTap& Left, const AkERTap& Right) { return Left.m_Time < Right.m_Time; };
    const auto IsFine = [](const AkERTap& Tap) { return Tap.m_Time >= 0.0f && Tap.m_Time < kLongestTime && std::abs(Tap.m_Gain) <= 1.0f; };

    return Program.Read(Address, Taps.data(), Count) && std::all_of(Taps.begin(), Taps.end(), IsFine) &&
           std::is_sorted(Taps.begin(), Taps.end(), IsSooner);
}

bool AkERPatternMgr::Load(const std::string& ProgramPath)
{
    static constexpr uint64_t kTableAddress = 0x140D38F90;
    static constexpr size_t kPatternCount = 31;

    ProgramFile Program(ProgramPath);
    std::vector<PatternRecord> Records(kPatternCount);
    m_Patterns.assign(kPatternCount, {});
    bool IsFine = Program.Read(kTableAddress, Records.data(), Records.size());

    for (size_t Index = 0; IsFine && Index < kPatternCount; ++Index)
    {
        const PatternRecord& Record = Records[Index];
        AkERPattern& Pattern = m_Patterns[Index];
        IsFine = ReadTaps(Program, Record.m_Left, Record.m_LeftCount, Pattern.m_Left) &&
                 ReadTaps(Program, Record.m_Right, Record.m_RightCount, Pattern.m_Right);
    }

    if (!IsFine)
    {
        capgras::Log("no early reflections for RoomVerb: the game's program is not there or has another table");
        m_Patterns.clear();
    }

    return IsFine;
}
