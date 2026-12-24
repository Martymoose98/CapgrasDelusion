#include "libtp/fwk/ResourceManager.h"

#include "capgras/Log.h"
#include "libtp/eft/ResEfd.h"
#include "libtp/fwk/ResActionCommand.h"
#include "libtp/gi/ResEnlightenAlbedo.h"
#include "libtp/gi/ResEnlightenLightmapUV.h"
#include "libtp/gi/ResEnlightenProbe.h"
#include "libtp/gi/ResEnlightenSystem.h"
#include "libtp/gx/Material.h"
#include "libtp/gx/MeshAsset.h"
#include "libtp/gx/PassProgram.h"
#include "libtp/gx/ResMesh.h"
#include "libtp/gx/ResShader.h"
#include "libtp/gx/ResTexture.h"
#include "libtp/gx/Skylight.h"
#include "libtp/mot/ResCJF.h"
#include "libtp/mot/ResMotionPack.h"
#include "libtp/mot/ResPBC.h"
#include "libtp/mot/ResPBS.h"
#include "libtp/res/ResFile.h"
#include "libtp/tanda/ResFontSdf.h"
#include "libtp/res/ResXonAssetParam.h"
#include "libtp/tanda/ResTanda.h"
#include "libtp/xon/ResXon.h"

namespace tp::fwk
{

/** @brief A kind of file whose class is not built yet, and where retail keeps that class's type information. */
struct UnbuiltKind
{
    const char* m_Extension;
    uint64_t m_ClassInfo;
};

// The order of 0x14003D990, then of 0x14007CA60, which adds the Cavia formats. The game registers those that are built itself.
static constexpr UnbuiltKind kUnbuiltKinds[] = {
    { "rskl", 0x1451EC2B0 },
    { "cta", 0x1451EC250 },    { "cuf", 0x1451EC310 },    { "msp", 0x14176F320 },
    { "timl", 0x14512D300 },   { "act", 0x14512D0C0 },    { "lpdl", 0x14512D180 },
    { "cpfl", 0x14512CF40 },
};

ResourceManager& ResourceManager::GetInstance(void)
{
    static ResourceManager s_Instance;

    return s_Instance;
}

void ResourceManager::SetDataFolders(const char* DataFolder, const char* LooseFolder)
{
    m_DataFolder.Set(DataFolder);
    m_LooseFolder.Set(LooseFolder);
}

void ResourceManager::RegisterKinds(void)
{
    m_Factory.Register("efd", [](void) { return std::make_unique<eft::ResEfd>(); });
    m_Factory.Register("cjf", [](void) { return std::make_unique<mot::ResCJF>(); });
    m_Factory.Register("cmfl", [](void) { return std::make_unique<mot::ResMotionPack>(); });
    m_Factory.Register("bact", [](void) { return std::make_unique<ResActionCommand>(); });
    m_Factory.Register("pbs", [](void) { return std::make_unique<mot::ResPBS>(); });
    m_Factory.Register("pbc", [](void) { return std::make_unique<mot::ResPBC>(); });
    m_Factory.Register("bxon", [](void) { return std::make_unique<xon::ResXon>(); });
    m_Factory.Register("xap", [](void) { return std::make_unique<res::ResXonAssetParam>(); });
    m_Factory.Register("rmesh", [](void) { return std::make_unique<gx::ResMesh>(); });
    m_Factory.Register("rtex", [](void) { return std::make_unique<gx::ResTexture>(); });
    m_Factory.Register("shbin", [](void) { return std::make_unique<gx::ResShader>(); });
    m_Factory.Register("tanda", [](void) { return std::make_unique<tanda::ResTanda>(); });
    m_Factory.Register("bfnt", [](void) { return std::make_unique<tanda::ResFontSdf>(); });
    m_Factory.Register("system_sse", [](void) { return std::make_unique<gi::ResEnlightenSystem>(); });
    m_Factory.Register("ps_sse", [](void) { return std::make_unique<gi::ResEnlightenProbe>(); });
    m_Factory.Register("uvlmap", [](void) { return std::make_unique<gi::ResEnlightenLightmapUV>(); });
    m_Factory.Register("albedo", [](void) { return std::make_unique<gi::ResEnlightenAlbedo>(); });

    // Retail's class for it is the game's ResTXD (0x140C95078), which does nothing with the bytes either.
    m_Factory.Register("txd", [](void) { return std::make_unique<res::ResFile>(); });

    // The scenes of a map's script: ResEMTL (0x140C86EB8), which only keeps the file's address.
    m_Factory.Register("emtl", [](void) { return std::make_unique<res::ResFile>(); });
    m_Factory.Register("emt", [](void) { return std::make_unique<res::ResFile>(); });

    // The information windows' texts: ResINW (0x140C86FA0).
    m_Factory.Register("inw", [](void) { return std::make_unique<res::ResFile>(); });

    // What is said: ResTKD for the talks and the names of the speakers, ResRAW for the radio, ResCAP for the captions. Ours
    // only keep the bytes; whoever shows the texts reads them.
    for (const char* const Extension : { "tkd", "tnd", "raw", "cap" })
    {
        m_Factory.Register(Extension, [](void) { return std::make_unique<res::ResFile>(); });
    }

    // The tables of the things and the quests: CItemDatabase and the one at 0x144374A00 read them themselves.
    m_Factory.Register("itdll", [](void) { return std::make_unique<res::ResFile>(); });
    m_Factory.Register("qstl", [](void) { return std::make_unique<res::ResFile>(); });

    // Lines and lists of the older engine: ResSCRL (0x140C94F98), which only keeps the file's address.
    m_Factory.Register("scrl", [](void) { return std::make_unique<res::ResFile>(); });

    // The curves of a scene that are files of their own, whose class information is at 0x14512CFA0.
    m_Factory.Register("crvl", [](void) { return std::make_unique<res::ResFile>(); });

    m_Factory.RegisterAsset<gx::AssetPassProgram>(gx::tpGxPassProgram::kTypeId);
    m_Factory.RegisterAsset<gx::AssetMaterialV2>(gx::tpGxMaterialV2::kTypeId);
    m_Factory.RegisterAsset<gx::AssetMaterialInstanceV2>(gx::tpGxMaterialInstanceV2::kTypeId);
    m_Factory.RegisterAsset<gx::AssetMeshV2>(gx::tpGxMeshAssetV2::kTypeId);
    m_Factory.RegisterAsset<gx::AssetSkylight>(gx::tpGxSkyLight::kTypeId);

    for (const UnbuiltKind& Kind : kUnbuiltKinds)
    {
        const auto Report = [&Kind](void) -> std::unique_ptr<res::Resource>
        {
            capgras::NotBuilt(Kind.m_ClassInfo, (std::string("the class of .") + Kind.m_Extension + " files").c_str());
            return nullptr;
        };

        m_Factory.Register(Kind.m_Extension, Report);
    }
}

bool ResourceManager::Initialize(void)
{
    if (m_bIsOpen)
    {
        return true;
    }

    std::string Error;
    RegisterKinds();
    m_bIsOpen = m_Loader.Initialize(m_Factory, m_DataFolder.Get(), m_LooseFolder.Get(), Error);

    if (!m_bIsOpen)
    {
        capgras::Log("no game data: %s", Error.c_str());
    }

    return m_bIsOpen;
}

void ResourceManager::Finalize(void)
{
    m_Loader.Finalize();
    m_bIsOpen = false;
}

} // namespace tp::fwk
