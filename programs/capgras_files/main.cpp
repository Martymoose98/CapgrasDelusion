/**
 * @brief capgras_files: finds, unpacks and opens the files of NieR Replicant ver.1.22474487139. The program is ours; the
 * library it calls is the reconstruction.
 */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

#include "Game.h"

static constexpr int32_t kExitFailure = 1;
static constexpr int32_t kExitUsage = 2;

static int32_t PrintUsage(void)
{
    puts("capgras_files list    <game folder> [pattern]     the files; * and ? work in the pattern\n"
         "capgras_files extract <game folder> <name> <out>  one file, unpacked, as a PACK");

    return kExitUsage;
}

/**
 * @brief Whether Text matches Pattern, where * is any run of characters and ? any one.
 */
static bool MatchesPattern(const char* Text, const char* Pattern)
{
    const char* pStar = nullptr;
    const char* pRetry = nullptr;

    while (*Text != '\0')
    {
        if (*Pattern == '*')
        {
            pStar = ++Pattern;
            pRetry = Text;
        }
        else if (*Pattern == '?' || *Pattern == *Text)
        {
            ++Pattern;
            ++Text;
        }
        else if (pStar != nullptr)
        {
            Pattern = pStar;
            Text = ++pRetry;
        }
        else
        {
            return false;
        }
    }

    while (*Pattern == '*')
    {
        ++Pattern;
    }

    return *Pattern == '\0';
}

static int32_t List(const Game& Installed, const char* Pattern)
{
    printf("%-12s %12s %10s %10s %10s  %s\n", "archive", "offset", "packed", "header", "data", "name");

    for (const Game::Part& Part : Installed.m_Parts)
    {
        const tp::res::AssetArchive& Archive = *Part.m_pArchive;

        for (uint32_t Index = 0; Index < Archive.GetFileCount(); ++Index)
        {
            const tp::res::tpArchiveFileParam::File& File = Archive.GetFile(Index);
            const char* pName = File.m_Name.m_Text.Get();

            if (MatchesPattern(pName, Pattern))
            {
                printf("%-12s %12llu %10u %10u %10u  %s\n", Archive.GetArchive(File.m_Archive).m_Name.Get(), File.GetOffset(),
                       File.m_StoredSize, File.m_HeaderPartSize, File.m_DataPartSize, pName);
            }
        }
    }

    return 0;
}

/**
 * @brief Finds and unpacks one file; says what failed.
 */
static bool ReadByName(const Game& Installed, const char* Name, std::vector<uint8_t>& Unpacked)
{
    const Game::FoundFile Found = Installed.Find(Name);

    if (Found.m_pFile == nullptr)
    {
        fprintf(stderr, "no file is called %s\n", Name);
        return false;
    }

    std::string Error;

    if (!Found.m_pArchive->ReadFile(*Found.m_pFile, Unpacked, Error))
    {
        fprintf(stderr, "%s: %s\n", Name, Error.c_str());
        return false;
    }

    return true;
}

static int32_t Extract(const Game& Installed, const char* Name, const char* OutPath)
{
    std::vector<uint8_t> Unpacked;

    if (!ReadByName(Installed, Name, Unpacked))
    {
        return kExitFailure;
    }

    FILE* pOut = nullptr;

    if (fopen_s(&pOut, OutPath, "wb") != 0)
    {
        fprintf(stderr, "cannot write %s\n", OutPath);
        return kExitFailure;
    }

    const bool bWritten = fwrite(Unpacked.data(), 1, Unpacked.size(), pOut) == Unpacked.size();
    const bool bClosed = fclose(pOut) == 0;

    if (!bWritten || !bClosed)
    {
        fprintf(stderr, "cannot write all of %s\n", OutPath);
        return kExitFailure;
    }

    printf("%zu bytes\n", Unpacked.size());

    return 0;
}

static int32_t Run(int32_t ArgumentCount, char** Arguments)
{
    if (ArgumentCount < 3)
    {
        return PrintUsage();
    }

    const char* pCommand = Arguments[1];
    const bool bList = strcmp(pCommand, "list") == 0 && ArgumentCount <= 4;
    const bool bExtract = strcmp(pCommand, "extract") == 0 && ArgumentCount == 5;

    if (!bList && !bExtract)
    {
        return PrintUsage();
    }

    Game Installed;

    if (!Installed.Open(Arguments[2]))
    {
        return kExitFailure;
    }

    if (bList)
    {
        return List(Installed, ArgumentCount == 4 ? Arguments[3] : "*");
    }

    return Extract(Installed, Arguments[3], Arguments[4]);
}

int main(int ArgumentCount, char** Arguments)
{
    try
    {
        return Run(ArgumentCount, Arguments);
    }
    catch (const std::exception& Failure)
    {
        fprintf(stderr, "%s\n", Failure.what()); // out of memory, or a path Windows refuses
        return kExitFailure;
    }
}
