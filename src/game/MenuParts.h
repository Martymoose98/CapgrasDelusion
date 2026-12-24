#pragma once

#include <memory>
#include <string_view>

#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The small parts that all menus share. Each has a file of its own, and the menus leave empty compositions for them; in retail a
 * widget of the part's class goes there (CommonCircleMWidget and its like, whose parameters name the file and the composition).
 */
namespace menu_parts
{

struct Part
{
    const char* m_PackName;
    const char* m_FileName;
    const char* m_Composition;
};

static constexpr const char* kCirclePackName = "ui/tanda/system_menu/circle";
static constexpr const char* kCheckPackName = "ui/tanda/common/check_icon";
static constexpr const char* kArrowPackName = "ui/tanda/common/arrow";
static constexpr const char* kLinePackName = "ui/tanda/common/decision_line";
static constexpr const char* kIconPackName = "ui/tanda/common/menu_icon";
static constexpr const char* kTitleIconPackName = "ui/tanda/common/title_icon";
static constexpr const char* kMarkPackName = "ui/tanda/common/decision_mark";
static constexpr const char* kNewPackName = "ui/tanda/common/new_icon";
static constexpr const char* kNoticePackName = "ui/tanda/common/notice_icon";

static constexpr Part kCircleS = { kCirclePackName, "circle.tanda", "circle_s" }; // round a button of the home
static constexpr Part kCircleM = { kCirclePackName, "circle.tanda", "circle_m" }; // round a row
static constexpr Part kCheck = { kCheckPackName, "check_icon.tanda", "check_icon" };
static constexpr Part kArrowUp = { kArrowPackName, "arrow.tanda", "arrow_outline_up" };
static constexpr Part kArrowDown = { kArrowPackName, "arrow.tanda", "arrow_outline_down" };
static constexpr Part kArrowLeft = { kArrowPackName, "arrow.tanda", "arrow_outline_left" };
static constexpr Part kArrowRight = { kArrowPackName, "arrow.tanda", "arrow_outline_right" };
static constexpr Part kBlackArrowUp = { kArrowPackName, "arrow.tanda", "arrow_black_up" };
static constexpr Part kBlackArrowDown = { kArrowPackName, "arrow.tanda", "arrow_black_down" };
static constexpr Part kBlackArrowLeft = { kArrowPackName, "arrow.tanda", "arrow_black_left" };
static constexpr Part kBlackArrowRight = { kArrowPackName, "arrow.tanda", "arrow_black_right" };
static constexpr Part kMenuLine = { kLinePackName, "line.tanda", "menu_line" }; // on the pages of the book
static constexpr Part kTalkLine = { kLinePackName, "line.tanda", "talk_line" }; // on the dark
static constexpr Part kShopLine = { kLinePackName, "line.tanda", "shop_line" };
static constexpr Part kIcon = { kIconPackName, "menu_icon.tanda", "menu_icon" };       // in front of a row
static constexpr Part kTitleIcon = { kTitleIconPackName, "title_icon.tanda", "com" }; // in front of a heading
static constexpr Part kNew = { kNewPackName, "new_icon.tanda", "new_icon" }; // on what the player has not looked at yet
static constexpr Part kNoticeWhite = { kNoticePackName, "notice_icon.tanda", "notice_icon_w" }; // something is not right with a row
static constexpr Part kNoticeBlack = { kNoticePackName, "notice_icon.tanda", "notice_icon b" }; // spelled so in the file
static constexpr Part kMark = { kMarkPackName, "mark.tanda", "mark" }; // on a button

/** @brief An arrow stands still; without markers it would go through its other pictures too, those for a press of the button (inferred). */
inline void HoldArrow(const tp::tanda::CompositionNode& Arrow)
{
    for (const std::unique_ptr<tp::tanda::NodeBase>& Child : Arrow.GetChildren())
    {
        auto* const pMoves = dynamic_cast<tp::tanda::CompositionNode*>(Child.get());

        if (pMoves == nullptr)
        {
            continue;
        }

        pMoves->PlayMarker("open", true);

        for (const std::unique_ptr<tp::tanda::NodeBase>& Inner : pMoves->GetChildren())
        {
            if (auto* const pPressed = dynamic_cast<tp::tanda::CompositionNode*>(Inner.get()))
            {
                pPressed->PlayMarker("show", true);
            }
        }
    }
}

/** @brief Puts a part into its place. @return the part, to play its markers; null if the place or the file is not there */
inline tp::tanda::CompositionNode* Attach(const tp::tanda::CompositionNode& Owner, const char* Layer, const tp::res::ResourcePack& Pack,
                                          const Part& What)
{
    tp::tanda::CompositionNode* const pPlace = Owner.FindComposition(Layer);
    std::unique_ptr<tp::tanda::CompositionNode> New =
        pPlace != nullptr ? tp::tanda::CompositionNode::Create(Pack, What.m_FileName, What.m_Composition) : nullptr;
    tp::tanda::CompositionNode* const pNew = New.get();

    if (pNew != nullptr)
    {
        if (std::string_view(What.m_PackName) == kArrowPackName)
        {
            HoldArrow(*pNew);
        }

        pPlace->Attach(std::move(New));
    }

    return pNew;
}

/**
 * @brief The bar beside a list is as long as the share of the rows that are seen, 0x140467A20 (read): the time of its composition says how
 * far down its end is. How far down it begins is inferred.
 */
inline void MoveScrollBar(tp::tanda::CompositionNode& Bar, size_t First, size_t Seen, size_t Count)
{
    const auto Whole = static_cast<float>(Count);
    Bar.SetTimeShare(Seen < Count ? static_cast<float>(Seen) / Whole : 1.0f);

    if (tp::tanda::NodeBase* const pMoved = Bar.Find("bar"))
    {
        pMoved->SetOffset({ 0.0f, Bar.GetSize().m_Y * static_cast<float>(First) / Whole });
    }
}

} // namespace menu_parts
