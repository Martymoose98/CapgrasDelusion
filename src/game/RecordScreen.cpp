#include "game/RecordScreen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string_view>
#include <utility>

#include "capgras/Log.h"
#include "game/MenuParts.h"
#include "game/TaskSound.h"
#include "game/WhiteBookScreen.h"

using tp::tanda::CompositionNode;

static constexpr const char* kBackPackName = "ui/tanda/common/back";
static constexpr size_t kNameSize = 32;

/** @brief Where a kind of paper is in the files. record_letter and its like in the widgets' parameters. */
struct RecordScreen::Look
{
    const char* m_PackName;
    const char* m_FileName;
    const char* m_Composition; // with the number of the paper, for those that have several
    const char* m_TextLayer;   // null without a text that moves
    const char* m_Arrows[2];
};

const RecordScreen::Look& RecordScreen::GetLook(Kind Which) noexcept
{
    static constexpr const char* kFlashPack = "ui/tanda/event/event_flash";

    static constexpr Look kLooks[] = {
        { "ui/tanda/menu/record_book/letter", "letter.tanda", "letter_%02d", "letter_txt", { "arrow_outline_up", "arrow_outline_down" } },
        { "ui/tanda/menu/record_book/log", "log.tanda", "log_%02d", "log_txt", { "arrow_white_up", "arrow_white_down" } },
        { "ui/tanda/menu/record_book/report", "report.tanda", "report_%02d", "report_txt", { "arrow_white_up", "arrow_white_down" } },
        { kFlashPack, "flash.tanda", "flash02", nullptr, {} },
        { kFlashPack, "flash.tanda", "flash01", nullptr, {} },
        { "ui/tanda/event/event_show_menu_pic", "show_menu_pic.tanda", "show_key", nullptr, {} },
    };

    return kLooks[static_cast<size_t>(Which)];
}

/** @brief By the thing, else by the name of the picture. 0x1404AC0F0 (read). */
const MenuParams::Document* RecordScreen::FindDocument(void) const noexcept
{
    const MenuParams& Params = MenuParams::GetInstance();

    if (const MenuParams::Document* const pByItem = m_Request.m_Item >= 0 ? Params.FindDocument(m_Request.m_Item) : nullptr)
    {
        return pByItem;
    }

    const auto Found = std::ranges::find(Params.GetDocuments(), m_Request.m_Picture, &MenuParams::Document::m_Picture);

    return !m_Request.m_Picture.empty() && Found != Params.GetDocuments().end() ? &*Found : nullptr;
}

std::vector<const char*> RecordScreen::GetPackNames(void) const
{
    std::vector<const char*> Names = { kBackPackName, menu_parts::kArrowPackName };

    if (const MenuParams::Document* const pDocument = FindDocument())
    {
        Names.push_back(GetLook(static_cast<Kind>(pDocument->m_Kind)).m_PackName);

        if (static_cast<Kind>(pDocument->m_Kind) == Kind::Fragments)
        {
            Names.push_back(WhiteBookScreen::kPackName);
        }
    }

    return Names;
}

bool RecordScreen::CreatePicture(void)
{
    static constexpr const char* kAllFragments = "key5";
    static constexpr int32_t kNextText = 100;
    static constexpr int32_t kFlashPages = 4;

    const MenuParams::Document* const pDocument = FindDocument();

    if (pDocument == nullptr)
    {
        capgras::Log("there is no paper for the thing %d or the picture \"%s\"", m_Request.m_Item, m_Request.m_Picture.c_str());
        return false;
    }

    if (m_Request.m_bHasBackground)
    {
        AddRoot(kBackPackName, "back.tanda", "menu_back");
    }

    m_Kind = static_cast<Kind>(pDocument->m_Kind);
    m_Seconds = 0.0f;

    const Look& How = GetLook(m_Kind);
    char Name[kNameSize];
    snprintf(Name, sizeof(Name), How.m_Composition, pDocument->m_Look + 1);
    m_pPaper = AddRoot(How.m_PackName, How.m_FileName, Name);

    if (m_pPaper == nullptr || (How.m_TextLayer != nullptr && !CreateText(How, GetText(pDocument->m_Text))))
    {
        return false;
    }

    if (m_Kind == Kind::FlashReport)
    {
        for (int32_t Page = 0; Page < kFlashPages; ++Page)
        {
            snprintf(Name, sizeof(Name), "flash01_%02d", Page + 1);
            const CompositionNode* const pPage = m_pPaper->FindComposition(Name);

            if (pPage != nullptr)
            {
                m_Tools.SetHeading(*pPage, "txt", GetText(pDocument->m_Text + kNextText * Page));
            }
        }
    }

    if (m_Kind == Kind::Fragments)
    {
        // The picture itself is the book's, in a place that this file has left for it.
        static constexpr menu_parts::Part kPicture = { WhiteBookScreen::kPackName, "menu.tanda", FragmentPicture::kComposition };

        const tp::res::ResourcePack* const pBook = FindPack(WhiteBookScreen::kPackName);

        if (pBook == nullptr || !m_Fragments.Create(m_Tools, menu_parts::Attach(*m_pPaper, "menu_key", *pBook, kPicture)))
        {
            return false;
        }

        for (size_t Which = 0; Which < FragmentPicture::kCount; ++Which)
        {
            m_Fragments.SetShown(Which, Which == 0 || pDocument->m_Picture == kAllFragments); // 0x14052DC90 (read)
        }

        m_Fragments.Rest();
    }

    if (m_Request.m_OpenSound >= 0)
    {
        TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(m_Request.m_OpenSound));
    }

    return true;
}

void RecordScreen::Release(void)
{
    m_pPaper = nullptr;
    m_pText = nullptr;
    m_Arrows = {};
    m_Fragments = {};
}

// ---- A text that is longer than its paper ----------------------------------------------------------------------------------------

static constexpr float kLineHeight = 42.0f; // in the three files

bool RecordScreen::CreateText(const Look& How, const std::string& Text)
{
    CompositionNode* const pArea = m_pPaper->FindComposition(How.m_TextLayer);
    auto* const pText = pArea != nullptr ? dynamic_cast<tp::tanda::TextNode*>(pArea->Find("txt")) : nullptr;

    if (pText == nullptr || m_Font.m_pFont == nullptr)
    {
        return false;
    }

    // Without markers the composition would begin again and again, and in that of the letters the text jumps for a moment then.
    pArea->SetTimeShare(0.0f);
    m_pText = pText;

    std::string Broken;
    int32_t Lines = 0;

    for (const std::string_view Line : pText->BreakText(Text, *m_Font.m_pFont, m_Font.GetLineBreak()))
    {
        Broken += (Lines > 0 ? "\n" : "") + std::string(Line);
        ++Lines;
    }

    m_Font.SetText(*pArea, "txt", Broken);

    const std::vector<tp::tanda::Vector2> Mask = pArea->GetMask();
    const auto [Top, Bottom] = std::ranges::minmax_element(Mask, {}, &tp::tanda::Vector2::m_Y);
    const float Seen = !Mask.empty() ? Bottom->m_Y - Top->m_Y : pArea->GetSize().m_Y;

    // Retail goes on line by line as long as less than half a line would be missing at the end.
    static constexpr float kTooFar = 0.5f;
    const float Hidden = static_cast<float>(Lines) - Seen / kLineHeight;
    m_LastFirst = std::max(static_cast<int32_t>(std::floor(Hidden + kTooFar)), 0);
    m_First = 0;
    m_Steps.Reset();

    static constexpr menu_parts::Part kArrows[] = { menu_parts::kArrowUp, menu_parts::kArrowDown };

    for (size_t Index = 0; Index < std::size(kArrows); ++Index)
    {
        if (m_Tools.m_pArrow != nullptr)
        {
            menu_parts::Attach(*m_pPaper, How.m_Arrows[Index], *m_Tools.m_pArrow, kArrows[Index]);
        }

        m_Arrows[Index] = m_pPaper->FindComposition(How.m_Arrows[Index]);
    }

    ShowArrows();

    return true;
}

void RecordScreen::ShowArrows(void) const
{
    const bool IsShown[] = { m_First > 0, m_First < m_LastFirst };

    for (size_t Index = 0; Index < m_Arrows.size(); ++Index)
    {
        if (m_Arrows[Index] != nullptr)
        {
            m_Arrows[Index]->SetVisible(IsShown[Index]);
        }
    }
}

void RecordScreen::Scroll(int32_t Step)
{
    static constexpr uint32_t kScrollSound = 4;

    const int32_t Wanted = std::clamp(m_First + Step, 0, m_LastFirst);

    if (Wanted != std::exchange(m_First, Wanted))
    {
        m_pText->SetOffset({ 0.0f, -kLineHeight * static_cast<float>(m_First) });
        ShowArrows();
        TaskSound::GetInstance().PlaySe(kScrollSound);
    }
}

// ---- A frame ---------------------------------------------------------------------------------------------------------------------

bool RecordScreen::IsMoving(void) const noexcept
{
    const bool MovesByItself = m_Kind == Kind::FlashLog || m_Kind == Kind::FlashReport;

    return !IsReady() || (MovesByItself && m_pPaper != nullptr && m_pPaper->IsAtMarker("open"));
}

void RecordScreen::End(void)
{
    if (!IsReady() || IsClosing())
    {
        return;
    }

    Close();
    SetGameHeld(false);

    if (m_Request.m_CloseSound >= 0)
    {
        TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(m_Request.m_CloseSound));
    }
}

void RecordScreen::UpdateMenu(const MenuInput& Input, float DeltaSeconds)
{
    static constexpr float kShortest = 0.5f; // before it can be closed

    if (!m_Request.m_bWaitsForPlayer || IsClosing())
    {
        return;
    }

    m_Seconds = std::min(m_Seconds + DeltaSeconds, kShortest);

    if (m_Request.m_bIsFromBook)
    {
        m_Help.Show(book_help::kOnlyBack);
    }

    if (Input.IsDecidePressed() || Input.IsClicked() || Input.IsCancelPressed())
    {
        if (m_Seconds >= kShortest)
        {
            End();
        }

        return;
    }

    if (m_pText == nullptr)
    {
        return;
    }

    if (const int32_t Step = m_Steps.FindStep(Input.GetUp(), Input.GetDown(), DeltaSeconds); Step != 0)
    {
        Scroll(Step);
    }
    else if (Input.m_Wheel != 0)
    {
        Scroll(Input.m_Wheel > 0 ? -1 : 1);
    }
}
