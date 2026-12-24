#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "libtp/res/ResourcePack.h"

/** @brief Small lists that the menus have in files of their own. Ours: in retail each menu looks into its file itself. */
class MenuParams
{
public:
    static constexpr const char* kTutorialsPackName = "ui/menu_param/ui_tutorial_param";
    static constexpr const char* kDocumentsPackName = "ui/menu_param/ui_documents_param";
    static constexpr const char* kFishPackName = "param/xon/fishing_param";

    /** @brief A letter or another paper that the player can read again. */
    struct Document
    {
        int32_t m_Look;        // which paper: 0 to 8
        int32_t m_Text;        // in nier_text.txd
        int32_t m_Item;        // the thing that it is, or -1
        std::string m_Picture; // empty for most
        int32_t m_Kind;        // what is on it: 0 for writing
    };

    static MenuParams& GetInstance(void);

    /** @brief The PACKs are not needed afterwards. */
    void Load(const tp::res::ResourcePack& Tutorials, const tp::res::ResourcePack& Documents, const tp::res::ResourcePack& Fish);
    void Clear(void) noexcept;

    /**
     * @brief The pages about playing of a kind, as numbers of information windows; 0 for all kinds. 0x1404FD0A0 (read). On the way to
     * ending E they are others, and there are none about magic.
     */
    const std::vector<int32_t>& GetTutorials(size_t Kind) const noexcept;
    const std::vector<int32_t>& GetKaineTutorials(size_t Kind) const noexcept;

    const std::vector<Document>& GetDocuments(void) const noexcept { return m_Documents; }

    /** @brief By the thing that it is, or null. */
    const Document* FindDocument(int32_t Item) const noexcept;

    /** @brief The things that the 24 kinds of fish are. */
    const std::vector<int32_t>& GetFish(void) const noexcept { return m_Fish; }

private:
    MenuParams(void) = default;

    std::vector<std::vector<int32_t>> m_Tutorials;
    std::vector<std::vector<int32_t>> m_KaineTutorials;
    std::vector<Document> m_Documents;
    std::vector<int32_t> m_Fish;
};
