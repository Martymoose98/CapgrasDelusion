#pragma once

#include <string>
#include <utility>

#include "libtp/fnd/Text.h"
#include "libtp/res/ResourceLoader.h"

namespace tp::fwk
{

/** @brief The game's way to its PACKs: the loader, its folders, and which class each kind of file becomes. Class name from RTTI. */
class ResourceManager
{
public:
    /** @brief 0x1400536D0 (read at its callers). */
    static ResourceManager& GetInstance(void);

    /** @brief The archives' folder, and a developer's folder of single files for when there are no archives. 0x14003D8C0 (read). */
    void SetDataFolders(const char* DataFolder, const char* LooseFolder);

    /**
     * @brief Says which class the files with this extension become; before Initialize. Ours: in retail 0x14003D990 calls the game's own
     * function for that (0x14007CA60).
     */
    void RegisterKind(const char* Extension, res::ResourceFactory::Creator Function) { m_Factory.Register(Extension, std::move(Function)); }

    /** @brief Registers the kinds of files and opens the archives; once. 0x14003D990 with 0x14007CA60 (read). */
    bool Initialize(void);

    void Finalize(void);

    /** @brief 0x14003DE00 (read). */
    fnd::SharedHandle<res::ResourcePack> Load(const char* Name) { return m_Loader.Load(fnd::HashTextPtr(Name)); }

    /** @brief By the hash of the name, for tables that only keep that. Ours. */
    fnd::SharedHandle<res::ResourcePack> LoadByHash(uint32_t NameHash) { return m_Loader.LoadByHash(NameHash); }

    /** @brief 0x14003DDB0 (read): once a frame, from TaskResource. */
    void Update(void) { m_Loader.Update(); }

    res::ResourceLoader& GetLoader(void) noexcept { return m_Loader; }

private:
    void RegisterKinds(void);

    fnd::Text<128> m_DataFolder;
    fnd::Text<128> m_LooseFolder;
    res::ResourceFactory m_Factory;
    res::ResourceLoader m_Loader;
    bool m_bIsOpen = false;
};

} // namespace tp::fwk
