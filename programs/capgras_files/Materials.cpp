#include "Materials.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "libtp/gx/Material.h"
#include "libtp/gx/PassProgram.h"
#include "libtp/gx/ResShader.h"
#include "libtp/res/ResXonAssetParam.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/rs/MaterialPassInitializers.h"

using tp::gx::AssetMaterialInstanceV2;
using tp::gx::AssetMaterialV2;
using tp::gx::AssetPassProgram;
using tp::res::ResourcePack;
using tp::rs::MaterialPass;
using tp::rs::MaterialPSOInitializer;

static constexpr const char* kMaterialFolder = "material/"; // of the masters and their shaders
static constexpr const char* kMaterialPrefix = "/mtl_";
static constexpr size_t kShownNames = 6; // of masters in a line

/** @brief What the renderer sets itself: SceneMesh::CreateLevel and MaterialPSOInitializer::ChooseVariants. */
static constexpr const char* kSwitchesOfRenderer[] = {
    "TPSVAR_ENABLE_INSTANCING", "TPSVAR_ENABLE_LIGHTMAP",       "TPSVAR_BONE_INFLUENCE_COUNT", "TPSVAR_ENABLE_ALPHA_TEST",
    "TPSVAR_ENABLE_DISTORTION", "TPSVAR_ENABLE_DEPTH_OUTPUT",   "TPSVAR_ENABLE_ENLIGHTEN",
    "TPSVAR_ENABLE_DITHER",     "TPSVAR_ENABLE_ALPHA_DISSOLVE", "TPSVAR_ENABLE_RIM_EMISSIVE",  "TPSVAR_ENABLE_WORLD_OVERRIDE",
};

/** @brief The ways in which a mesh can be drawn with a material. */
static constexpr tp::gx::VariantOverride kInstancing[] = { { "TPSVAR_ENABLE_INSTANCING", 1 } };
static constexpr tp::gx::VariantOverride kLightmap[] = { { "TPSVAR_ENABLE_LIGHTMAP", 1 } };
static const tp::gx::MeshVariation kVariations[] = { {}, { {}, 1 }, { {}, 2 }, { {}, 4 }, { kInstancing }, { kLightmap } };

/** @brief Who has something in common, and how many they are. */
struct Users
{
    uint32_t m_MaterialCount = 0;
    std::set<std::string> m_Masters;

    void Add(const char* Master, uint32_t Count)
    {
        m_MaterialCount += Count;
        m_Masters.insert(Master);
    }

    void Print(void) const
    {
        printf("%9u %7zu ", m_MaterialCount, m_Masters.size());
        size_t Shown = 0;

        for (const std::string& Name : m_Masters)
        {
            printf(" %s", Shown < kShownNames ? Name.c_str() : "...");

            if (++Shown > kShownNames)
            {
                break;
            }
        }

        putchar('\n');
    }
};

/** @brief A name that shaders ask for, in one pass. */
using WantedName = std::tuple<uint32_t, const char*, std::string>;

class MaterialCheck
{
public:
    explicit MaterialCheck(const Game& Installed) : m_Installed(Installed)
    {
        m_Factory.Register("xap", [](void) { return std::make_unique<tp::res::ResXonAssetParam>(); });
        m_Factory.Register("shbin", [](void) { return std::make_unique<tp::gx::ResShader>(); });
        m_Factory.RegisterAsset<AssetPassProgram>(tp::gx::tpGxPassProgram::kTypeId);
        m_Factory.RegisterAsset<AssetMaterialV2>(tp::gx::tpGxMaterialV2::kTypeId);
        m_Factory.RegisterAsset<AssetMaterialInstanceV2>(tp::gx::tpGxMaterialInstanceV2::kTypeId);
    }

    bool Run(void);

private:
    using PackHandle = tp::fnd::SharedHandle<ResourcePack>;

    /** @brief The packs that have been opened, which hold each other. */
    using Packs = std::map<std::string, std::unique_ptr<ResourcePack>>;

    ResourcePack* Load(const char* Name, Packs& Known);
    void CheckMaster(const std::string& MasterName, const std::vector<std::string>& Materials);
    void CheckMaterial(const AssetMaterialInstanceV2& Material);
    void AddShaders(uint32_t Pass, const AssetPassProgram& Program, const tp::gx::tpGxPassProgram::Entry& Entry,
                    const AssetMaterialInstanceV2& Material, std::set<WantedName>& Wanted);
    void CheckSwitches(const AssetMaterialV2& Master);
    const tp::rhi::ShaderReflection& Reflect(const tp::gx::ResShader& File);
    void Print(void) const;

    const Game& m_Installed;
    tp::res::ResourceFactory m_Factory;
    std::map<const tp::gx::ResShader*, tp::rhi::ShaderReflection> m_Reflections; // of one master
    std::map<WantedName, Users> m_Wanted;
    std::map<std::pair<std::string, std::string>, Users> m_NoShader;                     // pass and the switches
    std::map<std::string, std::pair<std::set<std::string>, std::string>> m_FreeSwitches; // programs, and the values
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> m_DrawnCounts;                     // by pass and variation: materials with a shader
    uint32_t m_MaterialCount = 0;
    uint32_t m_FailureCount = 0;
};

ResourcePack* MaterialCheck::Load(const char* Name, Packs& Known)
{
    if (const auto Found = Known.find(Name); Found != Known.end())
    {
        return Found->second.get();
    }

    const Game::FoundFile File = m_Installed.Find(Name);
    auto Pack = std::make_unique<ResourcePack>(tp::fnd::HashTextPtr(Name));
    std::vector<uint8_t> Unpacked;
    std::string Error = "not in the archives";

    if (File.m_pFile == nullptr || !File.m_pArchive->ReadHeaderPart(*File.m_pFile, Unpacked, Error) ||
        !Pack->Load(std::move(Unpacked), Error))
    {
        printf("FAILED %s: %s\n", Name, Error.c_str());
        ++m_FailureCount;
        return Known[Name].get();
    }

    Pack->CreateResources(m_Factory);

    for (ResourcePack::Depend& Needed : Pack->GetDepends())
    {
        // Textures are of no interest here.
        if (strncmp(Needed.m_Name.GetText(), kMaterialFolder, strlen(kMaterialFolder)) == 0)
        {
            Needed.m_Pack = PackHandle(Load(Needed.m_Name.GetText(), Known));
        }
    }

    Pack->InitResources();
    ResourcePack* const pResult = Pack.get();
    Known[Name] = std::move(Pack);

    return pResult;
}

const tp::rhi::ShaderReflection& MaterialCheck::Reflect(const tp::gx::ResShader& File)
{
    const auto [Place, bIsNew] = m_Reflections.try_emplace(&File);

    if (bIsNew && !Place->second.Initialize(File.GetBytecode()))
    {
        printf("FAILED %s: not a shader\n", File.GetName());
        ++m_FailureCount;
    }

    return Place->second;
}

void MaterialCheck::AddShaders(uint32_t Pass, const AssetPassProgram& Program, const tp::gx::tpGxPassProgram::Entry& Entry,
                               const AssetMaterialInstanceV2& Material, std::set<WantedName>& Wanted)
{
    const auto HasBuffer = [&Material](const std::string& Name)
    {
        const auto Buffers = Material.GetConstantBuffers();

        return std::any_of(Buffers.begin(), Buffers.end(), [&Name](const auto& Known) { return Name == Known.m_Name.m_Text.Get(); });
    };

    const auto HasTexture = [&Material](const std::string& Name)
    {
        const auto Slots = Material.GetTextureSlots();

        return std::any_of(Slots.begin(), Slots.end(), [&Name](const auto& Known) { return Name == Known.m_Register.m_Text.Get(); });
    };

    for (const tp::gx::ResShader* const pFile : Program.FindFiles(Entry))
    {
        if (pFile == nullptr)
        {
            continue;
        }

        const tp::rhi::ShaderReflection& Reflection = Reflect(*pFile);

        for (const auto& Buffer : Reflection.m_ConstantBuffers)
        {
            if (!HasBuffer(Buffer.m_Name))
            {
                Wanted.insert({ Pass, "constants", Buffer.m_Name });
            }
        }

        for (const auto& Texture : Reflection.m_Resources)
        {
            if (!HasTexture(Texture.m_Name))
            {
                Wanted.insert({ Pass, "texture", Texture.m_Name });
            }
        }
    }

    // What the pixel shader takes comes out of the vertex shader.
    if (const tp::gx::ResShader* const pVertex = Program.FindFiles(Entry).front(); pVertex != nullptr)
    {
        for (const auto& Input : Reflect(*pVertex).m_Inputs)
        {
            Wanted.insert({ Pass, "vertices", Input.m_Semantic + std::to_string(Input.m_SemanticIndex) });
        }
    }
}

void MaterialCheck::CheckMaterial(const AssetMaterialInstanceV2& Material)
{
    std::set<WantedName> Wanted;

    for (uint32_t Pass = 0; Pass < static_cast<uint32_t>(MaterialPass::Count); ++Pass)
    {
        const MaterialPSOInitializer& Initializer = MaterialPSOInitializer::Get(static_cast<MaterialPass>(Pass));

        if (!Initializer.IsTarget(Material.GetFlags()))
        {
            continue;
        }

        const AssetPassProgram* const pProgram = Material.FindPassProgram(Initializer.GetPassName());

        if (pProgram == nullptr)
        {
            m_NoShader[{ Initializer.GetPassName(), "no program" }].Add(Material.GetMasterName(), 1);
            continue;
        }

        for (uint32_t Variation = 0; Variation < std::size(kVariations); ++Variation)
        {
            const tp::gx::VariantValues Values = Initializer.ChooseVariants(*pProgram, Material, kVariations[Variation]);
            const tp::gx::tpGxPassProgram::Entry* const pEntry = pProgram->FindEntry(Values);

            if (pEntry == nullptr)
            {
                m_NoShader[{ Initializer.GetPassName(), "no entry" }].Add(Material.GetMasterName(), 1);
                continue;
            }

            ++m_DrawnCounts[{ Pass, Variation }];
            AddShaders(Pass, *pProgram, *pEntry, Material, Wanted);
        }
    }

    for (const WantedName& One : Wanted)
    {
        m_Wanted[One].Add(Material.GetMasterName(), 1);
    }
}

/** @brief The switches with more than one value that stay at their default whatever the material. */
void MaterialCheck::CheckSwitches(const AssetMaterialV2& Master)
{
    for (uint32_t Pass = 0; Pass < static_cast<uint32_t>(MaterialPass::Count); ++Pass)
    {
        const AssetPassProgram* const pProgram =
            Master.FindPassProgram(MaterialPSOInitializer::Get(static_cast<MaterialPass>(Pass)).GetPassName());

        if (pProgram == nullptr)
        {
            continue;
        }

        for (const tp::gx::tpGxPassProgram::Variant& Switch : pProgram->GetVariants())
        {
            const char* const Name = Switch.m_Name.m_Text.Get();
            const auto IsOurs = [Name](const char* Known) { return strcmp(Known, Name) == 0; };
            int32_t Value = 0;

            if (Switch.m_ValueCount < 2 || Master.FindVariant(Switch.m_Name.m_Hash, Value) ||
                std::any_of(std::begin(kSwitchesOfRenderer), std::end(kSwitchesOfRenderer), IsOurs))
            {
                continue;
            }

            auto& [Programs, Values] = m_FreeSwitches[Name];
            Programs.insert(pProgram->GetFileName());
            Values = "default " + std::to_string(Switch.m_Default) + ", values";

            for (const int32_t One : Switch.GetValues())
            {
                Values += " " + std::to_string(One);
            }
        }
    }
}

void MaterialCheck::CheckMaster(const std::string& MasterName, const std::vector<std::string>& Materials)
{
    Packs Known;
    const ResourcePack* const pMaster = Load(MasterName.c_str(), Known);
    const AssetMaterialV2* const pAsset = pMaster != nullptr ? pMaster->GetAsset<AssetMaterialV2>() : nullptr;
    uint32_t PreviousCount = m_MaterialCount;

    if (pAsset == nullptr)
    {
        return;
    }

    CheckSwitches(*pAsset);

    for (const std::string& Name : Materials)
    {
        const ResourcePack* const pPack = Load(Name.c_str(), Known);

        if (const auto* const pMaterial = pPack != nullptr ? pPack->GetAsset<AssetMaterialInstanceV2>() : nullptr; pMaterial != nullptr)
        {
            ++m_MaterialCount;
            CheckMaterial(*pMaterial);
        }
    }

    printf("%-28s %5u materials, %5zu shaders in use\n", pAsset->GetMasterName(), m_MaterialCount - PreviousCount, m_Reflections.size());
    m_Reflections.clear();

    // The packs hold each other: the materials first, then what they need.
    for (auto& [Name, Pack] : Known)
    {
        if (Pack != nullptr)
        {
            Pack->ReleaseResources();
        }
    }
}

void MaterialCheck::Print(void) const
{
    printf("\n%-20s %-10s %-34s %9s %7s\n", "pass", "kind", "wanted from the renderer", "materials", "masters");

    for (const auto& [Name, Who] : m_Wanted)
    {
        const auto& [Pass, Kind, Text] = Name;
        printf("%-20s %-10s %-34s ", MaterialPSOInitializer::Get(static_cast<MaterialPass>(Pass)).GetPassName(), Kind, Text.c_str());
        Who.Print();
    }

    printf("\nswitches that nobody sets\n");

    for (const auto& [Name, What] : m_FreeSwitches)
    {
        printf("%-44s %3zu programs, %s\n", Name.c_str(), What.first.size(), What.second.c_str());
    }

    printf("\nmaterials without a shader\n");

    for (const auto& [Name, Who] : m_NoShader)
    {
        printf("%-20s %-12s ", Name.first.c_str(), Name.second.c_str());
        Who.Print();
    }
}

bool MaterialCheck::Run(void)
{
    std::map<std::string, std::vector<std::string>> Masters;

    for (const Game::Part& Part : m_Installed.m_Parts)
    {
        tp::res::AssetArchive& Archive = *Part.m_pArchive;

        for (uint32_t Index = 0; Index < Archive.GetFileCount(); ++Index)
        {
            const tp::res::tpArchiveFileParam::File& Entry = Archive.GetFile(Index);
            const char* const Name = Entry.m_Name.m_Text.Get();

            if (strstr(Name, kMaterialPrefix) == nullptr)
            {
                continue;
            }

            std::vector<uint8_t> Unpacked;
            std::string Error;
            ResourcePack Pack(Entry.m_Name.Get());

            if (!Archive.ReadHeaderPart(Entry, Unpacked, Error) || !Pack.Load(std::move(Unpacked), Error))
            {
                printf("FAILED %s: %s\n", Name, Error.c_str());
                ++m_FailureCount;
                continue;
            }

            for (const tp::res::PackHeader::Import& Import : Pack.GetImports())
            {
                static constexpr const char* kMasterFolder = "material/master/";

                if (strncmp(Import.m_Name.m_Text.Get(), kMasterFolder, strlen(kMasterFolder)) == 0)
                {
                    Masters[Import.m_Name.m_Text.Get()].push_back(Name);
                }
            }
        }
    }

    for (const auto& [MasterName, Materials] : Masters)
    {
        CheckMaster(MasterName, Materials);
    }

    Print();
    printf("\n%u materials of %zu masters, %u failures\n", m_MaterialCount, Masters.size(), m_FailureCount);

    return m_FailureCount == 0;
}

bool CheckMaterials(const Game& Installed)
{
    return MaterialCheck(Installed).Run();
}
