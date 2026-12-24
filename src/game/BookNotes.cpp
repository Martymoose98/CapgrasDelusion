#include <algorithm>
#include <cmath>
#include <cstdio>

#include "capgras/Log.h"
#include "game/BookTabs.h"
#include "game/CItemDatabase.h"
#include "game/CPlayerParam.h"
#include "game/GameMenus.h"
#include "game/GameProgress.h"
#include "game/MapInfoWindow.h"
#include "game/MenuParams.h"
#include "game/WeaponMan.h"
#include "game/WordDatabase.h"

/**
 * @file
 * @brief The book's tab for notes: status, words, papers, pages about playing, fish and the stories of weapons.
 */

using tp::tanda::CompositionNode;

using News = GameProgress::News;

/** @brief The kinds of notes: their names, what the box says about them, and their icons. 0x140523CDE and 0x1405065F0 (read). */
struct NoteKind
{
    int32_t m_NameText;
    int32_t m_ExplanationText;
    const char* m_pIcon;
};

static constexpr NoteKind kNoteKinds[] = {
    { 6600100, 6600500, "icon_set.memo_01_status" }, { 6600200, 6600600, "icon_set.memo_02_ward" },
    { 6600300, 6600700, "icon_set.memo_03_record" }, { 6600400, 6600800, "icon_set.memo_04_tut" },
    { 6600900, 6601000, "icon_set.memo_05_fish" },   { 30036700, 30036800, "icon_set.memo_08_weapon" },
};

/** @brief The rows of the second list on the upper half, below "Tutorials". 0x1404FF590 (read). */
static constexpr int32_t kTutorialKinds[] = { 30037100, 30037200, 30037300, 30037400, 30037500, 30037600 };

/** @brief The number of a page about playing among the information windows: they begin with these. */
static constexpr int32_t kFirstTutorial = 2000;

static constexpr int32_t kNoRecord = -1;

bool BookNotes::Create(void)
{
    if (!CreateLists("menu_memo"))
    {
        return false;
    }

    const BookTools& Tools = GetTools();
    const CompositionNode* const pShort = m_pContent->FindComposition("down_scroll_list_a");
    const CompositionNode* const pLong = m_pContent->FindComposition("down_scroll_list_b");
    const CompositionNode* const pText = m_pContent->FindComposition("down_scroll_list_c");
    static constexpr const char* kList = "menu_select_scroll_list";

    if (pShort == nullptr || pLong == nullptr || pText == nullptr || !m_ShortList.Create(Tools, *pShort, kList, "") ||
        !m_LongList.Create(Tools, *pLong, kList, "") || !m_Text.Create(Tools, *pText, "detail_txt", "") ||
        !m_Story.Create(Tools, *m_pContent))
    {
        return false;
    }

    Tools.AttachTitleIcon(*m_pContent, "title_txt_icon_02");
    Tools.SetHeading(*m_pContent, "title_item_txt", std::string());
    ShowPart(Part::Status);

    return true;
}

void BookNotes::Open(void)
{
    m_bIsDetail = false;
    BookListTab::Open();
}

int32_t BookNotes::GetHeading(bool IsOverKinds) const
{
    static constexpr int32_t kNotes = 6600000;
    static constexpr int32_t kTutorials = 30037000;
    static constexpr int32_t kWeapons = 6300000;

    return IsOverKinds ? kNotes : GetKind() == Kind::Tutorials ? kTutorials : kWeapons;
}

std::vector<BookRow> BookNotes::MakeKinds(void) const
{
    std::vector<BookRow> Rows;

    for (const NoteKind& One : kNoteKinds)
    {
        Rows.push_back(
            { .m_Number = static_cast<int32_t>(Rows.size()), .m_Name = GetTools().GetText(One.m_NameText), .m_pIcon = One.m_pIcon });
    }

    return Rows;
}

std::vector<BookRow> BookNotes::MakeRows(size_t) const
{
    if (GetKind() == Kind::Stories)
    {
        return BookWeapons::MakeWeaponKinds(GetTools());
    }

    std::vector<BookRow> Rows;

    for (const int32_t Text : kTutorialKinds)
    {
        Rows.push_back({ .m_Number = static_cast<int32_t>(Rows.size()), .m_Name = GetTools().GetText(Text) });
    }

    return Rows;
}

/** @brief A list that has only a line that says so. */
static std::vector<BookRow> MakeNothing(const BookTools& Tools, int32_t Text)
{
    return { { .m_Name = Tools.GetText(Text), .m_bIsGrey = true, .m_bIsNothing = true } };
}

// ---- Words -----------------------------------------------------------------------------------------------------------------------

/** @brief For what a word can be used. 0x1403C61C0 (read). */
static int32_t GetUseText(const WordRecord& Word)
{
    static constexpr int32_t kMagic = 6620500;
    static constexpr int32_t kWeapons = 6620600;
    static constexpr int32_t kArts = 6620700;
    static constexpr int32_t kMagicAndWeapons = 6620800;

    const bool HasMagic = WordDatabase::IsUseful(Word, { WordTarget::Kind_Magic, 0, 0 });
    const bool HasWeapons = WordDatabase::IsUseful(Word, { WordTarget::Kind_Weapon, 0, 0 });

    return HasMagic && HasWeapons ? kMagicAndWeapons : HasMagic ? kMagic : HasWeapons ? kWeapons : kArts;
}

/** @brief All words that there are, those that the player does not know without a name. 0x1404FDA80 (read in part). */
std::vector<BookRow> BookNotes::MakeWords(void) const
{
    static constexpr int32_t kUnknown = 6620300;

    const GameProgress& Progress = GameProgress::GetInstance();
    std::vector<BookRow> Rows;

    for (const WordRecord& Word : WordDatabase::GetInstance().GetWords())
    {
        const bool IsKnown = Progress.KnowsWord(Word.m_Number);
        Rows.push_back({ .m_Number = Word.m_Number,
                         .m_Name = GetTools().GetText(IsKnown ? WordDatabase::GetNameText(Word.m_Number) : kUnknown),
                         .m_Right = IsKnown ? GetTools().GetText(GetUseText(Word)) : std::string(),
                         .m_bIsNew = IsKnown && Progress.IsNew(News::Word, Word.m_Number),
                         .m_bIsNothing = !IsKnown });
    }

    return Rows;
}

/** @brief What a word does: for what, which number, and by how much. 0x1403C5360 (read), but for what is said about its condition. */
static std::string DescribeWord(const BookTools& Tools, const WordRecord& Word)
{
    static constexpr int32_t kFirstEffect = 6621200;
    static constexpr int32_t kPlus = 6113000;
    static constexpr int32_t kMinus = 6113100;
    static constexpr int32_t kPercent = 6113400;

    const bool IsCost = Word.m_Effect == WordRecord::Effect::MagicCost; // less is better

    return Tools.GetText(kFirstEffect + static_cast<int32_t>(Word.m_Effect) * BookTools::kNextText) +
           Tools.GetText(IsCost ? kMinus : kPlus) + std::to_string(Word.GetValue()) + Tools.GetText(kPercent);
}

// ---- Papers, pages, fish and stories ---------------------------------------------------------------------------------------------

/** @brief 0x1404FCB90 (read). */
std::vector<BookRow> BookNotes::MakeDocuments(void) const
{
    static constexpr int32_t kNone = 6630100;
    static constexpr float kReport = 2.0f;

    const GameProgress& Progress = GameProgress::GetInstance();
    std::vector<BookRow> Rows;

    for (const ItemRecord& Record : CItemDatabase::GetInstance().GetRecords())
    {
        if ((Record.m_Flags & ItemRecord::Flag_Document) == 0 || Progress.GetItemCount(Record.m_Number) == 0 ||
            MenuParams::GetInstance().FindDocument(Record.m_Number) == nullptr)
        {
            continue;
        }

        Rows.push_back(
            { .m_Number = Record.m_Number,
              .m_Name = GetTools().GetText(Record.m_NameText),
              .m_pIcon = Record.GetEffect(ItemEffect::Kind::Paper) == kReport ? "icon_set.memo_07_report" : "icon_set.memo_06_letter",
              .m_bIsNew = Progress.IsNew(News::Item, Record.m_Number) });
    }

    return !Rows.empty() ? Rows : MakeNothing(GetTools(), kNone);
}

/** @brief Those that have been there once. 0x1404FD0A0 (read). */
std::vector<BookRow> BookNotes::MakeTutorials(size_t Which) const
{
    static constexpr int32_t kNone = 6640100;

    const GameProgress& Progress = GameProgress::GetInstance();
    std::vector<BookRow> Rows;

    for (const int32_t Number : MenuParams::GetInstance().GetTutorials(Which))
    {
        const int32_t Tutorial = Number - kFirstTutorial;
        const std::optional<InfoWindowText> Page =
            Progress.HasSeenTutorial(Tutorial) ? MapInfoWindow::GetInstance().FindText(Number) : std::nullopt;

        if (Page && !Page->m_Title.empty())
        {
            Rows.push_back({ .m_Number = Number, .m_Name = Page->m_Title, .m_bIsNew = Progress.IsNew(News::Tutorial, Tutorial) });
        }
    }

    return !Rows.empty() ? Rows : MakeNothing(GetTools(), kNone);
}

/** @brief 0x1404FC700 (read). */
std::vector<BookRow> BookNotes::MakeFish(void) const
{
    static constexpr int32_t kNone = 6640900;

    const GameSaveData& Data = GameProgress::GetInstance().GetData();
    const std::vector<int32_t> Fish = MenuParams::GetInstance().GetFish();
    std::vector<BookRow> Rows;

    for (size_t Which = 0; Which < Fish.size() && Which < GameSaveData::kFishCount; ++Which)
    {
        const ItemRecord* const pItem = CItemDatabase::GetInstance().Find(Fish[Which]);

        if (Data.m_FishSizes[Which] >= 0.0 && pItem != nullptr)
        {
            Rows.push_back({ .m_Number = static_cast<int32_t>(Which),
                             .m_Name = GetTools().GetText(pItem->m_NameText),
                             .m_pIcon = "icon_set.item_03_fish",
                             .m_bIsNew = Data.m_NewFish[Which] != 0 });
        }
    }

    return !Rows.empty() ? Rows : MakeNothing(GetTools(), kNone);
}

/** @brief The weapons once more; a new piece of a story has the mark. In 0x1404FFCA0 (read at its caller). */
std::vector<BookRow> BookNotes::MakeStories(size_t WeaponKind) const
{
    static constexpr int32_t kMissing = 6303500;

    const GameProgress& Progress = GameProgress::GetInstance();
    std::vector<BookRow> Rows;
    size_t Missing = 0;

    for (int32_t Weapon = 0; Weapon < static_cast<int32_t>(GameSaveData::kWeaponCount); ++Weapon)
    {
        const snow::WeaponSpec* const pSpec = WeaponMan::GetInstance().FindSpec(Weapon);
        const int32_t Level = Progress.GetData().m_WeaponLevels[Weapon];

        if (pSpec == nullptr || (WeaponKind != 0 && static_cast<size_t>(pSpec->m_Kind) + 1 != WeaponKind))
        {
            continue;
        }

        if (Level < 0)
        {
            Missing += pSpec->m_IsNotCounted == 0 ? 1 : 0;
            continue;
        }

        bool IsNew = false;

        for (int32_t Piece = 0; Piece <= Level; ++Piece)
        {
            IsNew |= Progress.IsNew(News::Story, Weapon * static_cast<int32_t>(snow::WeaponSpec::kLevels) + Piece);
        }

        Rows.push_back({ .m_Number = Weapon,
                         .m_Name = GetTools().GetText(pSpec->m_NameText),
                         .m_pIcon = BookWeaponPage::GetIcon(*pSpec),
                         .m_bIsNew = IsNew });
    }

    Rows.insert(Rows.end(), Missing, { .m_Number = kNoRecord, .m_Name = GetTools().GetText(kMissing), .m_bIsNothing = true });

    return Rows;
}

// ---- The lower half --------------------------------------------------------------------------------------------------------------

void BookNotes::ShowPart(Part Which)
{
    static constexpr const char* kLayers[] = { "down_status", "down_scroll_list_a", "down_scroll_list_b", "down_scroll_list_c",
                                               "down_story" };
    static constexpr int32_t kRuledLines = 11;
    static constexpr size_t kNameSize = 16;

    m_Part = Which;

    for (size_t Index = 0; Index < std::size(kLayers); ++Index)
    {
        if (CompositionNode* const pLayer = m_pContent->FindComposition(kLayers[Index]))
        {
            pLayer->SetVisible(Index == static_cast<size_t>(Which));
            pLayer->PlayMarker("show");
        }
    }

    // The page of a story is ruled in another way, and has its own lines.
    for (int32_t Line = 1; Line <= kRuledLines; ++Line)
    {
        char Name[kNameSize];
        snprintf(Name, sizeof(Name), "line_d_%02d", Line);
        BookTools::SetShown(*m_pContent, Name, Which != Part::Story);
    }
}

/** @brief 0x140532F50 (read). */
void BookNotes::ShowStatus(void)
{
    enum StatusText : int32_t
    {
        StatusText_Heading = 6600100,
        StatusText_Level = 6610100, // and those behind it, in the order of the lines
        StatusText_Unit = 6611200,
    };

    static constexpr size_t kLines = 11;
    static constexpr int32_t kSecondsPerMinute = 60;
    static constexpr int32_t kMinutesPerHour = 60;
    static constexpr int32_t kMostHours = 999;
    static constexpr size_t kTimeSize = 32;

    const BookTools& Tools = GetTools();
    const CompositionNode* const pStatus = m_pContent->FindComposition("down_status");
    ShowPart(Part::Status);
    Tools.SetHeading(*m_pContent, "title_txt_02", Tools.GetText(StatusText_Heading));

    if (pStatus == nullptr)
    {
        return;
    }

    const CPlayerParam& Player = CPlayerParam::Get(0);
    const GameSaveData& Data = GameProgress::GetInstance().GetData();
    const bool IsKaine = Data.m_bIsKaineStory == 1;
    const int32_t Experience = IsKaine ? Data.m_KaineExperience : Data.m_Experience[0];
    const bool IsLast = Player.GetLevel() >= CPlayerParam::kLastLevel;
    const auto Seconds = static_cast<int32_t>(Data.m_PlaySeconds);
    const int32_t Hours = std::min(Seconds / (kSecondsPerMinute * kMinutesPerHour), kMostHours);
    char Time[kTimeSize];
    snprintf(Time, sizeof(Time), "%d : %02d : %02d", Hours, Seconds / kSecondsPerMinute % kMinutesPerHour, Seconds % kSecondsPerMinute);

    /** @brief Two numbers have a stroke between them; most lines have only the second one. */
    struct Line
    {
        std::string m_Now;
        std::string m_Value;
    };

    const Line Lines[kLines] = {
        { {}, std::to_string(Player.GetLevel() + 1) },
        { {}, std::to_string(Experience) },
        { {}, std::to_string(Player.GetMissingExperience()) },
        { std::to_string(Player.GetLife()), std::to_string(Player.GetMaxLife()) },
        { std::to_string(static_cast<int32_t>(std::floor(Player.GetMagic()))),
          std::to_string(static_cast<int32_t>(std::floor(Player.GetMaxMagic()))) },
        { {}, std::to_string(Player.GetAttack()) },
        { {}, std::to_string(Player.GetDefence()) },
        { {}, std::to_string(Player.GetMagicAttack_maybe()) },
        { {}, std::to_string(Player.GetMagicDefence_maybe()) },
        { {}, std::to_string(Data.m_Money) + " " + Tools.GetText(StatusText_Unit) },
        { {}, Time },
    };

    for (size_t Index = 0; Index < kLines; ++Index)
    {
        char Name[kTimeSize];
        snprintf(Name, sizeof(Name), "status_txt_%02zu", Index + 1);

        if (const CompositionNode* const pLine = pStatus->FindComposition(Name))
        {
            Tools.SetText(*pLine, "title_txt", StatusText_Level + static_cast<int32_t>(Index) * BookTools::kNextText);
            Tools.SetText(*pLine, "num_txt_01", Lines[Index].m_Now);
            Tools.SetText(*pLine, "num_txt_02", Lines[Index].m_Value);
            BookTools::SetShown(*pLine, "slash", !Lines[Index].m_Now.empty());
        }
    }

    const auto ShowBar = [pStatus](const char* Layer, float Share)
    {
        if (CompositionNode* const pBar = pStatus->FindComposition(Layer))
        {
            pBar->SetTimeShare(std::clamp(Share, 0.0f, 1.0f));
        }
    };

    const snow::StatusSpecLevel* const pLevel = Player.GetLevelSpec();
    const int32_t Whole = Experience + Player.GetMissingExperience();
    ShowBar("sta_total_bar", pLevel != nullptr && Whole > 0 ? static_cast<float>(Experience) / static_cast<float>(Whole) : 0.0f);
    ShowBar("sta_hp_bar", static_cast<float>(Player.GetLife()) / static_cast<float>(std::max(Player.GetMaxLife(), 1)));
    ShowBar("sta_mp_bar", Player.GetMagic() / std::max(Player.GetMaxMagic(), 1.0f));

    for (const char* const pLayer : { "sta_total_bar", "sta_ga_total", "sta_ga_total_2" })
    {
        BookTools::SetShown(*pStatus, pLayer, !IsLast);
    }
}

void BookNotes::OpenList(std::vector<BookRow> Rows)
{
    /** @brief The line over each of the lists. */
    static constexpr int32_t kHeadings[] = { 0, 6620000, 6630000, 6640000, 6640400, 6300100 };
    static constexpr int32_t kShareTitle = 6620100;
    static constexpr int32_t kShareUnit = 6620200;

    const BookTools& Tools = GetTools();
    ShowPart(GetKind() == Kind::Words ? Part::ShortList : Part::LongList);
    Tools.SetHeading(*m_pContent, "title_txt_02", Tools.GetText(kHeadings[static_cast<size_t>(GetKind())]));
    GetLowerList().SetRows(std::move(Rows), 0);

    const CompositionNode* const pPage = m_pContent->FindComposition("down_scroll_list_a");

    if (const CompositionNode* const pShare = pPage != nullptr ? pPage->FindComposition("collect_txt") : nullptr)
    {
        Tools.SetText(*pShare, "title_txt", kShareTitle);
        Tools.SetText(*pShare, "num_txt", std::to_string(WordDatabase::GetInstance().GetKnownShare()));
        Tools.SetText(*pShare, "per_txt", kShareUnit);
    }
}

void BookNotes::OpenDetail(void)
{
    static constexpr int32_t kStories = 30036700;

    BookRow& Row = GetLowerList().GetRow();
    GameProgress& Progress = GameProgress::GetInstance();
    GetTools().PlaySe(BookSound::Choose);

    if (GetKind() == Kind::Documents)
    {
        Progress.SetNew(News::Item, Row.m_Number, false);
        Row.m_bIsNew = false;
        m_LongList.Show();
        GameMenus::GetInstance().OpenDocument(Row.m_Number);

        return;
    }

    m_bIsDetail = true;

    if (GetKind() == Kind::Stories)
    {
        m_Story.ShowStory(Row.m_Number);
        ShowPart(Part::Story);
        GetTools().SetHeading(*m_pContent, "title_txt_02", GetTools().GetText(kStories));
    }
    else if (const std::optional<InfoWindowText> Page = MapInfoWindow::GetInstance().FindText(Row.m_Number))
    {
        Progress.SetNew(News::Tutorial, Row.m_Number - kFirstTutorial, false);
        ShowPart(Part::Text);
        GetTools().SetHeading(*m_pContent, "title_txt_02", Page->m_Title);
        m_Text.SetText(Page->m_Text);
    }

    Row.m_bIsNew = false;
    ShowBox();
}

/** @brief The units of a fish go by the language: inches and pounds, but for three of them. 0x1403A7CE0 and 0x1403A80B0 (read). */
static std::string FormatFish(double Value, bool IsWeight, TextLanguage Language)
{
    static constexpr double kCentimetresPerInch = 2.54;
    static constexpr double kGramsPerPound = 453.6;
    static constexpr double kGramsPerKilogram = 1000.0;
    static constexpr double kHundredth = 100.0;
    static constexpr size_t kNumberSize = 32;

    const bool IsMetric = Language >= TextLanguage::French && Language <= TextLanguage::Italian;
    const double Unit = IsWeight ? (IsMetric ? kGramsPerKilogram : kGramsPerPound) : (IsMetric ? 1.0 : kCentimetresPerInch);
    char Number[kNumberSize];
    snprintf(Number, sizeof(Number), "%.2f", std::floor(Value / Unit * kHundredth) / kHundredth);

    return Number;
}

void BookNotes::ShowBox(void)
{
    static constexpr int32_t kViewTutorial = 6640200;
    static constexpr int32_t kUnknownWord = 30036900;
    static constexpr int32_t kViewStory = 30036800;
    static constexpr int32_t kMissingStory = 30034800;
    static constexpr int32_t kSizeTitle = 6640500;
    static constexpr int32_t kWeightTitle = 6640600;
    static constexpr int32_t kSizeUnit = 6640700;
    static constexpr int32_t kWeightUnit = 6640800;

    const BookTools& Tools = GetTools();

    if (m_State != State::Page)
    {
        Tools.ShowBox(kNoteKinds[m_Kinds.GetCursor()].m_ExplanationText);
        return;
    }

    if (m_bIsDetail || GetKind() == Kind::Status || GetKind() == Kind::Documents)
    {
        Tools.HideBox();
        return;
    }

    const BookRow& Row = GetLowerList().GetRow();

    if (GetKind() == Kind::Words)
    {
        const WordRecord* const pWord = !Row.m_bIsNothing ? WordDatabase::GetInstance().Find(Row.m_Number) : nullptr;
        Tools.ShowBox(pWord != nullptr ? DescribeWord(Tools, *pWord) : Tools.GetText(kUnknownWord));
    }
    else if (GetKind() == Kind::Stories)
    {
        Tools.ShowBox(Row.m_bIsNothing ? kMissingStory : kViewStory);
    }
    else if (Row.m_bIsNothing)
    {
        Tools.HideBox();
    }
    else if (GetKind() == Kind::Tutorials)
    {
        Tools.ShowBox(kViewTutorial);
    }
    else
    {
        const GameSaveData& Data = GameProgress::GetInstance().GetData();
        const auto Fish = static_cast<size_t>(Row.m_Number);
        const TextLanguage Language = Tools.m_pFont->m_Language;
        const BookTools::Compared Lines[] = {
            { Tools.GetText(kSizeTitle), FormatFish(Data.m_FishSizes[Fish], false, Language) + Tools.GetText(kSizeUnit), {} },
            { Tools.GetText(kWeightTitle), FormatFish(Data.m_FishWeights[Fish], true, Language) + Tools.GetText(kWeightUnit), {} },
        };
        Tools.ShowBox(Lines);
    }
}

// ---- A frame ---------------------------------------------------------------------------------------------------------------------

void BookNotes::UpdatePage(const MenuInput& Input, float DeltaSeconds)
{
    static constexpr int32_t kTutorialLines = 9;
    static constexpr int32_t kStoryLines = 11;

    const bool HasList = GetKind() != Kind::Status && !m_bIsDetail;

    if (Input.IsCancelPressed())
    {
        if (m_bIsDetail)
        {
            // Back to the list on the same half.
            m_bIsDetail = false;
            GetTools().PlaySe(BookSound::Back);
            const int32_t Cursor = m_LongList.GetCursor();
            const auto Which = static_cast<size_t>(m_Rows.GetCursor());
            OpenList(GetKind() == Kind::Stories ? MakeStories(Which) : MakeTutorials(Which));
            m_LongList.SetRows(m_LongList.GetRows(), Cursor);
        }
        else
        {
            m_State = GetKind() == Kind::Stories || GetKind() == Kind::Tutorials ? State::Rows : State::Kinds;
            Glide(false);
        }

        ShowBox();

        return;
    }

    if (m_bIsDetail)
    {
        m_Part == Part::Story ? m_Story.GetStory().Move(Input, DeltaSeconds, kStoryLines)
                              : m_Text.Move(Input, DeltaSeconds, kTutorialLines);
        return;
    }

    if (!HasList)
    {
        return;
    }

    BookList& List = GetLowerList();
    const int32_t Before = List.GetCursor();

    if (List.Move(Input, DeltaSeconds))
    {
        // Words and fish have nothing behind them: they are looked at as soon as the mark has gone over them.
        BookRow& Left = List.GetRows()[static_cast<size_t>(Before)];

        if (GetKind() == Kind::Words && !Left.m_bIsNothing)
        {
            GameProgress::GetInstance().SetNew(News::Word, Left.m_Number, false);
            Left.m_bIsNew = false;
            List.Show();
        }
        else if (GetKind() == Kind::Fish && !Left.m_bIsNothing)
        {
            GameProgress::GetInstance().GetData().m_NewFish[Left.m_Number] = 0;
            Left.m_bIsNew = false;
            List.Show();
        }

        ShowBox();
    }

    if (List.IsChosen(Input) && !List.GetRow().m_bIsNothing && GetKind() != Kind::Words && GetKind() != Kind::Fish)
    {
        OpenDetail();
    }
}

void BookNotes::Update(const MenuInput& Input, float DeltaSeconds)
{
    if (m_State == State::Page)
    {
        UpdatePage(Input, DeltaSeconds);
        return;
    }

    const bool IsOverKinds = m_State == State::Kinds;
    const bool HasSecondList = GetKind() == Kind::Stories || GetKind() == Kind::Tutorials;

    if (!IsOverKinds || HasSecondList || !m_Kinds.IsChosen(Input))
    {
        if (UpdateLists(Input, DeltaSeconds))
        {
            const auto Which = static_cast<size_t>(m_Rows.GetCursor());
            GetTools().PlaySe(BookSound::Choose);
            OpenList(GetKind() == Kind::Stories ? MakeStories(Which) : MakeTutorials(Which));
            m_State = State::Page;
            Glide(true);
            ShowBox();
        }

        return;
    }

    GetTools().PlaySe(BookSound::Choose);

    switch (GetKind())
    {
    case Kind::Status:
        ShowStatus();
        break;
    case Kind::Words:
        OpenList(MakeWords());
        break;
    case Kind::Documents:
        OpenList(MakeDocuments());
        break;
    default:
        OpenList(MakeFish());
        break;
    }

    m_State = State::Page;
    Glide(true);
    ShowBox();
}

std::span<const ButtonHelp::Entry> BookNotes::GetHelp(void) const
{
    if (m_State != State::Page)
    {
        return book_help::kList;
    }

    if (m_bIsDetail || GetKind() == Kind::Status)
    {
        return book_help::kOnlyBack;
    }

    return GetKind() == Kind::Words || GetKind() == Kind::Fish ? std::span<const ButtonHelp::Entry>(book_help::kScroll)
                                                               : std::span<const ButtonHelp::Entry>(book_help::kDialog);
}
