#include "game/StaffRollScreen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <span>
#include <utility>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/SkipMan.h"
#include "game/TaskSound.h"
#include "libtp/fnd/Hash.h"
#include "libtp/xon/ResXon.h"

using tp::tanda::CompositionNode;

static constexpr const char* kPicturePack = "ui/tanda/endroll/endroll";
static constexpr const char* kListPack = "param/xon/staff_roll_list";

std::vector<const char*> StaffRollScreen::GetPackNames(void) const
{
    std::vector<const char*> Names = { kPicturePack, kListPack };

    if (m_Order.m_bIsForOptions)
    {
        Names.push_back(EventCaptionBoardWidget::kPackName);
    }

    return Names;
}

/** @brief One of the lists, if its rows are inside the file. */
template <typename Table>
static const Table* FindTable(const tp::res::ResourcePack* pPack, const char* FileName, const auto& IsWhole)
{
    const tp::fnd::HashTextPtr Name(FileName);
    const auto* const pFile = pPack != nullptr ? dynamic_cast<const tp::xon::ResXon*>(pPack->Find(Name)) : nullptr;
    const Table* const pTable = pFile != nullptr ? pFile->GetPayload<Table>() : nullptr;

    if (pTable == nullptr || !IsWhole(capgras::ByteRange(pFile->GetHeader().data(), pFile->GetHeader().size()), *pTable))
    {
        return nullptr;
    }

    return pTable;
}

/** @brief 0x14042BDC0 (read). */
bool StaffRollScreen::LoadRows(std::vector<std::string>& Rows) const
{
    const tp::res::ResourcePack* const pPack = FindPack(kListPack);
    const auto IsWhole = [](const capgras::ByteRange& Bytes, const auto& Table)
    { return Bytes.ContainsArray(Table.m_Rows.Get(), Table.m_Count); };

    if (m_Order.m_List == StaffRoll::List::OlderGame)
    {
        const auto* const pOld = FindTable<OriginalStaffRollArrayParam>(pPack, "original_staff_data.bxon", IsWhole);

        if (pOld != nullptr)
        {
            Rows = StaffRoll::MakeRows(*pOld);
        }

        return pOld != nullptr;
    }

    const auto AreAllWhole = [&IsWhole](const capgras::ByteRange& Bytes, const ExclusionStaffListParam& Table)
    { return std::ranges::all_of(Table.m_Lists, [&](const ExclusionStaffListParam::List& One) { return IsWhole(Bytes, One); }); };

    const auto* const pAll = FindTable<StaffRollEnumArrayParam>(pPack, "nier_staff_roll.bxon", IsWhole);
    const auto* const pOut = FindTable<ExclusionStaffListParam>(pPack, "exclusion_staff_data.bxon", AreAllWhole);

    if (pAll == nullptr || pOut == nullptr)
    {
        return false;
    }

    Rows = StaffRoll::MakeRows(*pAll, *pOut, m_Order.m_List);

    return true;
}

/** @brief 0x14044F0F0 (read). */
bool StaffRollScreen::CreatePicture(void)
{
    static constexpr const char* kTitle = "NieR:Replicant"; // these two stand in the program
    static constexpr const char* kSubtitle = "th[E] lost world";
    static constexpr size_t kLongestName = 16;

    const bool IsBroken = m_Order.m_List == StaffRoll::List::Broken;
    m_pPicture = AddRoot(kPicturePack, "endroll.tanda", IsBroken ? "end_b_01" : "end_w_01");
    const CompositionNode* const pList = m_pPicture != nullptr ? m_pPicture->FindComposition("txt_list") : nullptr;

    if (pList == nullptr)
    {
        return false;
    }

    m_pPicture->UpdateTree(0.0f);

    for (size_t Number = 1;; ++Number)
    {
        char Name[kLongestName];
        snprintf(Name, sizeof(Name), "txt_%02zu", Number);
        CompositionNode* const pRow = pList->FindComposition(Name);

        if (pRow == nullptr)
        {
            break;
        }

        // The other text of a row is larger, and nobody uses it.
        for (const auto& Child : pRow->GetChildren())
        {
            Child->SetVisible(false);
        }

        m_Places.push_back({ pRow, pRow->GetOwnPosition().m_Y, std::nullopt });
    }

    std::vector<std::string> Rows;

    if (m_Places.size() < 2 || !LoadRows(Rows))
    {
        return false;
    }

    m_pTitle = m_pPicture->FindComposition("title");

    if (m_pTitle != nullptr)
    {
        m_Font.SetText(*m_pTitle, "txt01", kTitle);
        m_Font.SetText(*m_pTitle, "txt02", kSubtitle);
        m_pTitle->PlayMarker("hide");
    }

    if (m_Order.m_bIsForOptions)
    {
        if (const tp::res::ResourcePack* const pBoard = FindPack(EventCaptionBoardWidget::kPackName))
        {
            m_Board.SetFiles(*pBoard, m_Font);
        }

        m_pPicture->SetFade(0.0f);
    }

    const float RowHeight = std::fabs(m_Places[1].m_Y - m_Places[0].m_Y);
    m_Roll.SetLongest(m_Order.m_bIsForOptions ? StaffRoll::kLongestInOptions : StaffRoll::kLongestInStory);
    m_Roll.Begin(std::move(Rows), RowHeight, m_Places.size(), m_Order.m_Seconds);
    m_StepSeconds = 0.0f;
    m_Step = m_Order.m_bIsForOptions ? Step::Comes : Step::Rolls;
    capgras::Log("the credits: %d rows in %.1f s", static_cast<int>(m_Roll.GetCount()), m_Order.m_Seconds);

    if (m_Order.m_bShowsTitle && m_pTitle != nullptr && !m_Order.m_bIsForOptions)
    {
        m_pTitle->PlayMarker("open", true); // 0x14044F830 (read): nothing rolls until it has gone again
        m_Step = Step::Shows;
    }

    return true;
}

void StaffRollScreen::Release(void)
{
    if (m_Order.m_bIsForOptions)
    {
        SkipMan::GetInstance().Reset();
        SkipMan::GetInstance().SetBoard(nullptr);
    }

    m_Board = {};
    m_Places.clear();
    m_pPicture = nullptr;
    m_pTitle = nullptr;
}

/** @brief At 0x140497755 (read): with the music, and the player may end it from now on. */
void StaffRollScreen::BeginRolling(void)
{
    m_Board.SetBlack(true);
    m_Board.Open(false);
    SkipMan::GetInstance().SetBoard(&m_Board);
    SkipMan::GetInstance().Begin();
    TaskSound::GetInstance().PlayBgm(m_Order.m_Music);
    m_Step = Step::Rolls;
}

void StaffRollScreen::ShowRows(void)
{
    for (size_t Index = 0; Index < m_Places.size(); ++Index)
    {
        Place& Next = m_Places[Index];
        const std::optional<StaffRoll::Shown> Now = m_Roll.GetShown(Index);
        const std::optional<size_t> Row = Now ? std::optional(Now->m_Row) : std::nullopt;

        if (Next.m_Row != Row)
        {
            Next.m_Row = Row;
            const std::string Text = Row ? m_Roll.GetText(*Row) : std::string();

            if (tp::tanda::NodeBase* const pText = Next.m_pNode->Find("item_txt"))
            {
                pText->SetVisible(Row.has_value());
                m_Font.SetText(*Next.m_pNode, "item_txt", Text);
            }
        }

        if (Now)
        {
            Next.m_pNode->SetOffset({ 0.0f, Now->m_Y - Next.m_Y });
        }
    }
}

/**
 * @brief 0x14042B830 (read). For the options 0x140496820 with 0x140493C56 (read) in addition: the picture goes white, waits a moment, and
 * comes back at the end.
 *
 * DELIBERATE DEVIATION: the white is that of the credits themselves. Retail lays a colour over everything and takes it away behind them.
 */
void StaffRollScreen::UpdateMenu(const MenuInput&, float DeltaSeconds)
{
    static constexpr float kComeSeconds = 2.0f; // 0x140D4F098
    static constexpr float kWaitSeconds = 0.3f; // 0x140ACE430
    static constexpr float kGoSeconds = 1.0f;
    static constexpr float kMusicSeconds = 0.5f;

    if (IsClosing())
    {
        return;
    }

    m_StepSeconds += DeltaSeconds;

    if (m_Step == Step::Comes)
    {
        m_pPicture->SetFade(std::min(m_StepSeconds / kComeSeconds, 1.0f));

        if (m_StepSeconds >= kComeSeconds + kWaitSeconds)
        {
            BeginRolling();
        }

        return;
    }

    if (m_Step == Step::Shows)
    {
        m_Step = m_pTitle->IsAtMarker("open") ? Step::Shows : Step::Rolls;

        return;
    }

    if (m_Step == Step::Goes)
    {
        m_pPicture->SetFade(std::max(1.0f - m_StepSeconds / kGoSeconds, 0.0f));

        if (m_StepSeconds >= kGoSeconds)
        {
            Close();
        }

        return;
    }

    if (m_Order.m_bUpdatesSkip)
    {
        SkipMan::GetInstance().Update(DeltaSeconds, m_Input.GetSkipInput());
    }

    m_Roll.Update(DeltaSeconds);
    ShowRows();

    if (!m_Roll.IsOver() && !(m_Order.m_bIsForOptions && SkipMan::GetInstance().IsWanted()))
    {
        return;
    }

    if (m_Order.m_bIsForOptions)
    {
        SkipMan::GetInstance().Reset();
        m_Board.Close(false);
        TaskSound::GetInstance().StopBgm(kMusicSeconds);
        m_StepSeconds = 0.0f;
        m_Step = Step::Goes;
    }
    else
    {
        Close(); // the white stays until the script goes on
    }
}
