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
#include "Levels.h"
#include "Materials.h"
#include "Scripts.h"
#include "Verify.h"
#include "libtp/gx/TexHead.h"
#include "libtp/res/ResourcePack.h"

static constexpr int32_t kExitFailure = 1;
static constexpr int32_t kExitUsage = 2;

static int32_t PrintUsage(void)
{
    puts("capgras_files list    <game folder> [pattern]     the files; * and ? work in the pattern\n"
         "capgras_files info    <game folder> <name>        what is in one file\n"
         "capgras_files extract <game folder> <name> <out>  one file, unpacked, as a PACK\n"
         "capgras_files levels  <game folder>               reads every level and looks for all it names\n"
         "capgras_files materials <game folder>            what the shaders of every material ask the renderer for\n"
         "capgras_files scripts <game folder> [name]        runs every script, or one, until its map is set up;\n"
         "                                                  <name> --trace prints every command it calls; --walk goes\n"
         "                                                  to every place of a map and says which lead to another\n"
         "capgras_files verify  <game folder> [--full]      opens every file and counts; --full unpacks every byte");

    return kExitUsage;
}

/**
 * @brief Whether Text matches Pattern, where * is any run of characters and ? any one.
 */
static bool MatchesPattern(const char* Text, const char* Pattern)
{
    const char* Star = nullptr;
    const char* Retry = nullptr;

    while (*Text != '\0')
    {
        if (*Pattern == '*')
        {
            Star = ++Pattern;
            Retry = Text;
        }
        else if (*Pattern == '?' || *Pattern == *Text)
        {
            ++Pattern;
            ++Text;
        }
        else if (Star != nullptr)
        {
            Pattern = Star;
            Text = ++Retry;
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
            const char* Name = File.m_Name.m_Text.Get();

            if (MatchesPattern(Name, Pattern))
            {
                printf("%-12s %12llu %10u %10u %10u  %s\n", Archive.GetArchive(File.m_Archive).m_Name.Get(), Archive.GetFileOffset(File),
                       File.m_StoredSize, File.m_HeaderPartSize, File.m_DataPartSize, Name);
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

    FILE* Out = nullptr;

    if (fopen_s(&Out, OutPath, "wb") != 0)
    {
        fprintf(stderr, "cannot write %s\n", OutPath);
        return kExitFailure;
    }

    const bool Written = fwrite(Unpacked.data(), 1, Unpacked.size(), Out) == Unpacked.size();
    const bool Closed = fclose(Out) == 0;

    if (!Written || !Closed)
    {
        fprintf(stderr, "cannot write all of %s\n", OutPath);
        return kExitFailure;
    }

    printf("%zu bytes\n", Unpacked.size());

    return 0;
}

static void PrintEntry(const char* Kind, const char* Name, const uint8_t* Document, uint32_t DocumentSize)
{
    const tp::xon::BxonHeader* Bxon = tp::res::ResourcePack::GetBxon(Document, DocumentSize);

    printf("  %-7s %-40s %8u  %s", Kind, Name, DocumentSize, Bxon != nullptr ? Bxon->m_TypeName.Get() : "a raw older format");
}

static void PrintTexture(const tp::gx::tpGxTexHead& Texture)
{
    const char* Format = tp::rhi::GetDxgiFormatName(tp::rhi::GetDxgiFormat(Texture.GetFormat()));

    printf("          %ux%ux%u %s %s, %u mips, %u subresources, %u bytes\n", Texture.m_Width, Texture.m_Height, Texture.m_Depth,
           tp::gx::GetDimensionName(Texture.m_Dimension), Format != nullptr ? Format : "of an unknown format", Texture.m_MipCount,
           Texture.m_SubresourceCount, Texture.m_DataSize);
}

static int32_t Info(const Game& Installed, const char* Name)
{
    std::vector<uint8_t> Unpacked;

    if (!ReadByName(Installed, Name, Unpacked))
    {
        return kExitFailure;
    }

    tp::res::ResourcePack Pack{ tp::fnd::HashTextPtr(Name) };
    std::string Error;

    if (!Pack.Load(std::move(Unpacked), Error))
    {
        fprintf(stderr, "%s: %s\n", Name, Error.c_str());
        return kExitFailure;
    }

    const tp::res::PackHeader& Header = Pack.GetHeader();
    printf("%s: PACK v%u, header part %u bytes, data part %u bytes\n", Pack.GetName().GetText(), Header.m_Version, Header.m_HeaderPartSize,
           Header.m_DataPartSize);

    for (const tp::res::PackHeader::Import& Import : Pack.GetImports())
    {
        printf("  %-7s %s\n", "import", Import.m_Name.m_Text.Get());
    }

    for (const tp::res::PackHeader::Asset& Asset : Pack.GetAssets())
    {
        PrintEntry("asset", Asset.m_Name.m_Text.Get(), Asset.m_Document.Get(), Asset.m_DocumentSize);
        putchar('\n');
    }

    for (const tp::res::PackHeader::File& File : Pack.GetFiles())
    {
        PrintEntry("file", File.m_Name.m_Text.Get(), File.m_Document.Get(), File.m_DocumentSize);

        if (File.HasData())
        {
            printf(", data +0x%X, %zu bytes", File.GetDataOffset(), Pack.GetData(File).size());
        }

        putchar('\n');

        const tp::gx::tpGxTexHead* Texture = Pack.GetPayload<tp::gx::tpGxTexHead>(File);

        if (Texture != nullptr)
        {
            PrintTexture(*Texture);
        }
    }

    return 0;
}

static int32_t Run(int32_t ArgumentCount, char** Arguments)
{
    if (ArgumentCount < 3)
    {
        return PrintUsage();
    }

    const char* Command = Arguments[1];
    const bool IsList = strcmp(Command, "list") == 0 && ArgumentCount <= 4;
    const bool IsInfo = strcmp(Command, "info") == 0 && ArgumentCount == 4;
    const bool IsLevels = strcmp(Command, "levels") == 0 && ArgumentCount == 3;
    const bool IsMaterials = strcmp(Command, "materials") == 0 && ArgumentCount == 3;
    const char* const LastArgument = Arguments[ArgumentCount - 1];
    const bool IsTraced = strcmp(Command, "scripts") == 0 && ArgumentCount == 5 && strcmp(LastArgument, "--trace") == 0;
    const bool IsWalk = strcmp(Command, "scripts") == 0 && ArgumentCount <= 5 && strcmp(LastArgument, "--walk") == 0;
    const bool IsScripts = IsTraced || IsWalk || (strcmp(Command, "scripts") == 0 && ArgumentCount <= 4);
    const bool IsFullVerify = strcmp(Command, "verify") == 0 && ArgumentCount == 4 && strcmp(Arguments[3], "--full") == 0;
    const bool IsVerify = IsFullVerify || (strcmp(Command, "verify") == 0 && ArgumentCount == 3);
    const bool IsExtract = strcmp(Command, "extract") == 0 && ArgumentCount == 5;

    if (!IsList && !IsInfo && !IsExtract && !IsLevels && !IsMaterials && !IsScripts && !IsVerify)
    {
        return PrintUsage();
    }

    Game Installed;

    if (!Installed.Open(Arguments[2]))
    {
        return kExitFailure;
    }

    if (IsList)
    {
        return List(Installed, ArgumentCount == 4 ? Arguments[3] : "*");
    }

    if (IsInfo)
    {
        return Info(Installed, Arguments[3]);
    }

    if (IsLevels)
    {
        return CheckLevels(Installed) ? 0 : kExitFailure;
    }

    if (IsMaterials)
    {
        return CheckMaterials(Installed) ? 0 : kExitFailure;
    }

    if (IsScripts)
    {
        const bool HasName = ArgumentCount >= 4 && strncmp(Arguments[3], "--", 2) != 0;
        const ScriptCheck What = IsWalk ? ScriptCheck::Walk : IsTraced ? ScriptCheck::Trace : ScriptCheck::SetUp;

        return CheckScripts(Installed, HasName ? Arguments[3] : "", What) ? 0 : kExitFailure;
    }

    if (IsVerify)
    {
        return Verify(Installed, IsFullVerify) ? 0 : kExitFailure;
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
