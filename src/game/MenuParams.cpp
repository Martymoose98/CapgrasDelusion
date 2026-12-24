#include "game/MenuParams.h"

#include <algorithm>
#include <iterator>
#include <span>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/xon/ResXon.h"

/** @brief The payload of a list of pages about playing. */
struct TutorialList
{
    static constexpr uint32_t kTypeId = 0xC0465F54;

    int32_t m_Count;
    tp::fnd::RelPtr<int32_t> m_Numbers;
};

/** @brief A row of ui_documents_param_list.bxon. */
struct DocumentRecord
{
    int32_t m_Look;
    int32_t m_Text;
    int32_t m_Item;
    tp::fnd::RelPtr<char> m_Picture;
    uint8_t m_Kind;
    uint8_t m_Filler[3];
};

static_assert(sizeof(DocumentRecord) == 20);

struct DocumentList
{
    static constexpr uint32_t kTypeId = 0x1DF4B9CF;

    int32_t m_Count;
    tp::fnd::RelPtr<DocumentRecord> m_Documents;
};

/** @brief The head of fishing_param.bxon: a row for each kind of fish, of which only the thing that it is is used here. */
struct FishList
{
    static constexpr uint32_t kTypeId = 0x22F971C0;
    static constexpr size_t kCount = 24;

    struct Row
    {
        int32_t m_Item;
        int32_t m_Unknown_04[9];
    };

    Row m_Rows[kCount];
};

/** @brief The payload of a file, if it is there and of that kind. */
template <typename T>
static const T* FindList(const tp::res::ResourcePack& Pack, const char* FileName)
{
    const auto* const pFile = dynamic_cast<const tp::xon::ResXon*>(Pack.Find(tp::fnd::HashTextPtr(FileName)));
    const T* const pList = pFile != nullptr ? pFile->GetPayload<T>() : nullptr;

    if (pList == nullptr)
    {
        capgras::Log("%s cannot be used", FileName);
    }

    return pList;
}

/** @brief The rows of a list, or none if they leave the file. */
template <typename T>
static std::span<const T> GetRows(const tp::res::ResourcePack& Pack, const char* FileName, const tp::fnd::RelPtr<T>& First, int32_t Count)
{
    const std::span<const uint8_t> File = Pack.Find(tp::fnd::HashTextPtr(FileName))->GetHeader();
    const bool IsInside =
        Count >= 0 && capgras::ByteRange(File.data(), File.size()).ContainsArray(First.Get(), static_cast<uint32_t>(Count));

    return IsInside ? std::span<const T>(First.Get(), static_cast<size_t>(Count)) : std::span<const T>();
}

MenuParams& MenuParams::GetInstance(void)
{
    static MenuParams s_Instance;

    return s_Instance;
}

void MenuParams::Clear(void) noexcept
{
    m_Tutorials.clear();
    m_KaineTutorials.clear();
    m_Documents.clear();
    m_Fish.clear();
}

/** @brief One list for each file, and before them one with all of them. */
static std::vector<std::vector<int32_t>> LoadTutorials(const tp::res::ResourcePack& Pack, std::span<const char* const> FileNames)
{
    std::vector<std::vector<int32_t>> Lists(1);

    for (const char* const pName : FileNames)
    {
        std::vector<int32_t> New;

        if (const TutorialList* const pList = FindList<TutorialList>(Pack, pName))
        {
            const std::span<const int32_t> Numbers = GetRows(Pack, pName, pList->m_Numbers, pList->m_Count);
            New.assign(Numbers.begin(), Numbers.end());
        }

        Lists.front().insert(Lists.front().end(), New.begin(), New.end());
        Lists.push_back(std::move(New));
    }

    return Lists;
}

void MenuParams::Load(const tp::res::ResourcePack& Tutorials, const tp::res::ResourcePack& Documents, const tp::res::ResourcePack& Fish)
{
    static constexpr const char* kTutorials[] = { "tutorial_basic_operation_list.bxon", "tutorial_attack_operation_list.bxon",
                                                  "tutorial_magic_list.bxon", "tutorial_menu_list.bxon", "tutorial_others_list.bxon" };
    static constexpr const char* kKaineTutorials[] = { "tutorial_kaine_basic_operation_list.bxon",
                                                       "tutorial_kaine_attack_operation_list.bxon", "tutorial_kaine_menu_list.bxon",
                                                       "tutorial_kaine_others_list.bxon" };
    static constexpr const char* kDocuments = "ui_documents_param_list.bxon";
    static constexpr const char* kFish = "fishing_param.bxon";

    Clear();
    m_Tutorials = LoadTutorials(Tutorials, kTutorials);
    m_KaineTutorials = LoadTutorials(Tutorials, kKaineTutorials);

    if (const DocumentList* const pList = FindList<DocumentList>(Documents, kDocuments))
    {
        for (const DocumentRecord& One : GetRows(Documents, kDocuments, pList->m_Documents, pList->m_Count))
        {
            const char* const pPicture = One.m_Picture.Get();
            m_Documents.push_back({ One.m_Look, One.m_Text, One.m_Item, pPicture != nullptr ? pPicture : "", One.m_Kind });
        }
    }

    if (const FishList* const pList = FindList<FishList>(Fish, kFish))
    {
        std::ranges::transform(pList->m_Rows, std::back_inserter(m_Fish), &FishList::Row::m_Item);
    }
}

static const std::vector<int32_t>& GetList(const std::vector<std::vector<int32_t>>& Lists, size_t Kind) noexcept
{
    static const std::vector<int32_t> s_Nothing;

    return Kind < Lists.size() ? Lists[Kind] : s_Nothing;
}

const std::vector<int32_t>& MenuParams::GetTutorials(size_t Kind) const noexcept { return GetList(m_Tutorials, Kind); }

const std::vector<int32_t>& MenuParams::GetKaineTutorials(size_t Kind) const noexcept { return GetList(m_KaineTutorials, Kind); }

const MenuParams::Document* MenuParams::FindDocument(int32_t Item) const noexcept
{
    const auto Found = std::ranges::find(m_Documents, Item, &Document::m_Item);

    return Found != m_Documents.end() ? &*Found : nullptr;
}
