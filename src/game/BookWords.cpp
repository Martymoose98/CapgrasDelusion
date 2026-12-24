#include <algorithm>
#include <cstdio>

#include "game/BookTabs.h"
#include "game/GameProgress.h"
#include "game/MapInfoWindow.h"
#include "game/MenuParts.h"
#include "game/WeaponMan.h"
#include "game/WordDatabase.h"

/**
 * @file
 * @brief The book's tab where words are put on magics, weapons and arts of fighting.
 */

using tp::tanda::CompositionNode;

/** @brief The kinds of targets. 0x140524B8E, 0x140500050 and 0x1405065F0 (read). */
struct WordKind
{
    int32_t m_NameText;
    int32_t m_ExplanationText;
    int32_t m_EmptyText;
    uint32_t m_Targets;
    const char* m_pIcon;
    int32_t m_AssignText;   // to give all of them the same words,
    int32_t m_AssignWindow; // and the window that asks first; 0 where that cannot be done
    int32_t m_SameWindow;   // all of them have these words already
};

static constexpr WordKind kWordKinds[] = {
    { 6100300, 6100700, 6101100, WordTarget::Kind_All, nullptr, 0, 0, 0 },
    { 6100400, 6100800, 6101200, WordTarget::Kind_Magic, "icon_set.skill_01_magic", 30035900, 2277, 2284 },
    { 6100500, 6100900, 6101300, WordTarget::Kind_Weapon, "icon_set.skill_02_wea", 30035800, 2276, 2283 },
    { 6100600, 6101000, 6101400, WordTarget::Kind_Art, "icon_set.skill_03_act", 30036000, 2278, 2285 },
};

/** @brief What can be done with a target; the numbers of the texts stand for it. 0x1404FF0C0 (read). */
enum WordAction : int32_t
{
    WordAction_RemoveAll = 6102300,
    WordAction_TakeBest = 6102400,
    WordAction_Return = 6102700,
    WordAction_AssignAll = 30035700,
    WordAction_NothingToAssign = 2293, // an information window
};

static constexpr int32_t kNoWord = WordDatabase::kNone;
static constexpr int32_t kNotSetText = 6101600;
static constexpr int32_t kTakeAwayText = 6103200;

static WordRecord::Place GetPlace(bool IsBefore) { return IsBefore ? WordRecord::Place_Before : WordRecord::Place_Behind; }

static bool IsUnder(const CompositionNode* pNode, float X, float Y)
{
    static constexpr float kWidth = 1920.0f;
    static constexpr float kHeight = 1080.0f;

    return pNode != nullptr && pNode->IsDrawn() && pNode->Contains({ X * kWidth, Y * kHeight });
}

static constexpr size_t kNameSize = 32;

static CompositionNode* FindNumbered(const CompositionNode* pOwner, const char* Name, size_t Number)
{
    char Full[kNameSize];
    snprintf(Full, sizeof(Full), "%s_%02zu", Name, Number + 1);

    return pOwner != nullptr ? pOwner->FindComposition(Full) : nullptr;
}

// ---- The page --------------------------------------------------------------------------------------------------------------------

bool BookWords::Create(void)
{
    const BookTools& Tools = GetTools();
    m_pContent = FindContent("menu_word");

    if (m_pContent == nullptr || !m_Kinds.Create(Tools, *m_pContent, "category_select_list", "_01") ||
        !m_Rows.Create(Tools, *m_pContent, "menu_select_scroll_list", "_01"))
    {
        return false;
    }

    Tools.AttachTitleIcon(*m_pContent, "title_txt_icon");
    const CompositionNode* const pEdit = m_pContent->FindComposition("word_edit");

    for (size_t Index = 0; Index < kLines; ++Index)
    {
        Line& New = m_LinePlaces[Index];
        New.m_pNode = FindNumbered(pEdit, "word_select_line", Index);

        if (New.m_pNode == nullptr)
        {
            return false;
        }

        New.m_pIcon = Tools.AttachIcon(*New.m_pNode);
        New.m_pNode->PlayMarker("hide");

        if (CompositionNode* const pCheck = menu_parts::Attach(*New.m_pNode, "check_icon", *Tools.m_pCheck, menu_parts::kCheck))
        {
            pCheck->PlayMarker("show");
        }

        for (size_t Part = 0; Part < kParts; ++Part)
        {
            New.m_Parts[Part] = FindNumbered(New.m_pNode, "word_topic_txt", Part);

            if (New.m_Parts[Part] != nullptr)
            {
                New.m_Marks[Part] = menu_parts::Attach(*New.m_Parts[Part], "decision_line", *Tools.m_pLine, menu_parts::kMenuLine);
                New.m_Parts[Part]->PlayMarker("hide");
            }
        }
    }

    for (size_t Part = 0; Part < kParts; ++Part)
    {
        const CompositionNode* const pSet = FindNumbered(pEdit, "word_select_list_set", Part);

        if (pSet == nullptr)
        {
            return false;
        }

        m_WordPlates[Part] = CreatePlate(*pSet, "select_list_a");

        for (size_t Index = 0; Index < kLines; ++Index)
        {
            char Name[kNameSize];
            snprintf(Name, sizeof(Name), "select_list_b_%02zu", Index + 1);
            m_MenuPlates[Part][Index] = CreatePlate(*pSet, Name);
        }
    }

    return true;
}

BookWords::Plate BookWords::CreatePlate(const CompositionNode& Owner, const char* Layer) const
{
    Plate New;
    New.m_pNode = Owner.FindComposition(Layer);
    const CompositionNode* const pList = New.m_pNode != nullptr ? New.m_pNode->FindComposition("word_select_list") : nullptr;

    for (size_t Row = 0; pList != nullptr && Row < Plate::kMostRows; ++Row)
    {
        New.m_Rows[Row] = FindNumbered(pList, "word_select_txt", Row);

        if (New.m_Rows[Row] == nullptr)
        {
            continue;
        }

        New.m_Rows[Row]->PlayMarker("normal");
        New.m_Lines[Row] = menu_parts::Attach(*New.m_Rows[Row], "decision_line", *GetTools().m_pLine, menu_parts::kMenuLine);
        New.m_Checks[Row] = menu_parts::Attach(*New.m_Rows[Row], "check_icon", *GetTools().m_pCheck, menu_parts::kCheck);

        if (New.m_Checks[Row] != nullptr)
        {
            New.m_Checks[Row]->PlayMarker("show");
        }
    }

    if (New.m_pNode != nullptr)
    {
        New.m_pNode->PlayMarker("hide");
    }

    return New;
}

/** @brief 0x140C11230 (measured): in English both words stand before the name, in Japanese it is between them, in French at the front. */
BookWords::Part BookWords::GetPart(size_t Column) const noexcept
{
    static constexpr Part kNameLast[kParts] = { Part::Before, Part::Behind, Part::Name };
    static constexpr Part kNameBetween[kParts] = { Part::Before, Part::Name, Part::Behind };
    static constexpr Part kNameFirst[kParts] = { Part::Name, Part::Before, Part::Behind };

    switch (GetTools().m_pFont->m_Language)
    {
    case TextLanguage::English:
    case TextLanguage::German:
        return kNameLast[Column];
    case TextLanguage::French:
    case TextLanguage::Italian:
    case TextLanguage::Spanish:
        return kNameFirst[Column];
    default:
        return kNameBetween[Column];
    }
}

void BookWords::Open(void)
{
    std::vector<BookRow> Rows;

    for (const WordKind& Kind : kWordKinds)
    {
        Rows.push_back({ .m_Number = static_cast<int32_t>(Rows.size()),
                         .m_Name = GetTools().GetText(Kind.m_NameText),
                         .m_pIcon = Kind.m_pIcon != nullptr ? Kind.m_pIcon : GetTools().GetAllIcon() });
    }

    m_Kinds.SetRows(std::move(Rows));
    ShowKinds();
}

void BookWords::ShowKinds(void)
{
    static constexpr int32_t kHeading = 6100000;

    m_State = State::Kinds;
    m_Rows.SetVisible(false);
    m_Kinds.SetVisible(true);
    GetTools().SetHeading(*m_pContent, "title_txt_01", GetTools().GetText(kHeading));
    GetTools().SetHeading(*m_pContent, "title_txt_02", GetTools().GetText(kHeading));
    ShowPicture();
}

/** @brief The name of a target with its two words, as the language puts them. 0x1403C2AC0 (read in part, without the colours). */
static std::string MakeName(const BookTools& Tools, const WordTarget& Target)
{
    const auto GetWord = [&Tools, &Target](WordRecord::Place Where) -> std::string
    {
        const int32_t Word = WordDatabase::Get(Target, Where);

        return Word != kNoWord ? Tools.GetText(WordDatabase::GetNameText(Word)) + " " : std::string();
    };

    const std::string Before = GetWord(WordRecord::Place_Before);
    const std::string Behind = GetWord(WordRecord::Place_Behind);
    const std::string Name = Tools.GetText(WordDatabase::GetNameText(Target));

    switch (Tools.m_pFont->m_Language)
    {
    case TextLanguage::English:
    case TextLanguage::German:
        return Before + Behind + Name;
    case TextLanguage::French:
    case TextLanguage::Italian:
    case TextLanguage::Spanish:
        return Name + " " + Before + Behind;
    default:
        return Before + Name + " " + Behind;
    }
}

/** @brief The magic that lies on a button, and the weapon in the hand, have a check mark. In 0x14052B4E0 (read). */
static bool IsInUse(const WordTarget& Target)
{
    if (Target.m_Kind == WordTarget::Kind_Weapon)
    {
        return Target.m_Number == WeaponMan::GetChosen();
    }

    for (int32_t Slot = 0; Slot < static_cast<int32_t>(GameSaveData::kMagicSlotCount); ++Slot)
    {
        if (GameProgress::GetInstance().GetMagicSlot(Slot) == Target.m_Number)
        {
            return true;
        }
    }

    return false;
}

static const char* GetIcon(const WordTarget& Target)
{
    if (Target.m_Kind == WordTarget::Kind_Weapon)
    {
        return BookWeaponPage::GetIcon(*WeaponMan::GetInstance().FindSpec(Target.m_Number));
    }

    return Target.m_Kind == WordTarget::Kind_Magic ? kWordKinds[1].m_pIcon : kWordKinds[3].m_pIcon;
}

std::vector<BookRow> BookWords::MakeRows(void) const
{
    std::vector<BookRow> Rows;

    for (const WordTarget& Target : m_Targets)
    {
        Rows.push_back({ .m_Number = static_cast<int32_t>(Rows.size()),
                         .m_Name = MakeName(GetTools(), Target),
                         .m_pIcon = GetIcon(Target),
                         .m_bIsChecked = IsInUse(Target) });
    }

    if (Rows.empty())
    {
        const WordKind& Kind = kWordKinds[m_Kinds.GetCursor()];
        Rows.push_back({ .m_Name = GetTools().GetText(Kind.m_EmptyText), .m_bIsGrey = true, .m_bIsNothing = true });
    }

    return Rows;
}

void BookWords::ShowRows(int32_t Cursor)
{
    static constexpr int32_t kHeading = 6100100;

    m_State = State::Rows;
    m_Targets = WordDatabase::FindTargets(kWordKinds[m_Kinds.GetCursor()].m_Targets);
    m_Rows.SetRows(MakeRows(), Cursor);
    m_Kinds.SetVisible(false);
    m_Rows.SetVisible(true);
    GetTools().SetHeading(*m_pContent, "title_txt_01", GetTools().GetText(kHeading));
    ShowPicture();
}

void BookWords::ShowPicture(void) const
{
    /** @brief In the order of the numbers of the magics from 3 on, of the kinds of weapons, and of the two arts. 0x140502F50 (read). */
    static constexpr const char* kMagics[] = { "weapon_skill_set.m_vulcan", "weapon_skill_set.m_vision", "weapon_skill_set.m_hand",
                                               "weapon_skill_set.m_lance",  "weapon_skill_set.m_round",  "weapon_skill_set.m_drain",
                                               "weapon_skill_set.m_wall",   "weapon_skill_set.m_ground" };
    static constexpr const char* kWeapons[] = { "weapon_skill_set.w_ssword", "weapon_skill_set.w_lsword", "weapon_skill_set.w_spear" };
    static constexpr const char* kArts[] = { "weapon_skill_set.p_guard", "weapon_skill_set.p_dodge" };
    static constexpr int32_t kFirstMagic = 3;
    static constexpr int32_t kFirstArt = 1;

    CompositionNode* const pPicture = m_pContent->FindComposition("target_img");
    const bool HasTarget = m_State != State::Kinds && !m_Targets.empty();

    if (pPicture == nullptr)
    {
        return;
    }

    pPicture->SetVisible(HasTarget);
    auto* const pIcon = HasTarget ? dynamic_cast<tp::tanda::SpriteNode*>(pPicture->Find("skill_icon_02")) : nullptr;

    if (pIcon == nullptr)
    {
        return;
    }

    const WordTarget& Target = m_Targets[static_cast<size_t>(m_Rows.GetCursor())];
    const char* pName = nullptr;

    if (Target.m_Kind == WordTarget::Kind_Weapon)
    {
        pName = kWeapons[static_cast<size_t>(WeaponMan::GetInstance().FindSpec(Target.m_Number)->m_Kind)];
    }
    else
    {
        pName = Target.m_Kind == WordTarget::Kind_Magic ? kMagics[Target.m_Number - kFirstMagic] : kArts[Target.m_Number - kFirstArt];
    }

    const tp::tanda::TextPictures::Picture Found = tp::tanda::FindCommonPicture(tp::fnd::HashText(pName));

    if (Found.m_pSprite != nullptr && Found.m_pSprite != pIcon->GetSprite())
    {
        // The one before it turns away while this one comes.
        if (auto* const pBefore = dynamic_cast<tp::tanda::SpriteNode*>(pPicture->Find("skill_icon_01")))
        {
            pBefore->SetPicture({ pIcon->GetSprite(), pIcon->GetTexture() });
        }

        pIcon->SetPicture(Found);
        pPicture->PlayMarker("cwr_in", true);
    }
    else if (!pPicture->IsAtMarker("cwr_in"))
    {
        pPicture->PlayMarker("cwr_show");
    }
}

// ---- The line of a target --------------------------------------------------------------------------------------------------------

/** @brief The list glides down with the book, and in its place there is the line with its three parts. 0x14050CD40 (read). */
void BookWords::OpenLine(void)
{
    m_State = State::Line;
    m_Column = 0;
    m_pContent->PlayMarker("down", true);
    Glide(true);

    for (Line& One : m_LinePlaces)
    {
        const bool IsIt = &One == &m_LinePlaces[static_cast<size_t>(m_Rows.GetPlace())];
        One.m_pNode->SetVisible(IsIt);
        One.m_pNode->PlayMarker(IsIt ? "open" : "hide", true);

        for (CompositionNode* const pPart : One.m_Parts)
        {
            pPart->PlayMarker(IsIt ? "open" : "hide", true);
        }

        BookTools::SetShown(*One.m_pNode, "line_unselected", !IsIt);
        BookTools::SetShown(*One.m_pNode, "line_select", IsIt);
    }

    WriteLine();
}

void BookWords::WriteLine(void) const
{
    const Line& Shown = m_LinePlaces[static_cast<size_t>(m_Rows.GetPlace())];
    const WordTarget& Target = m_Targets[static_cast<size_t>(m_Rows.GetCursor())];
    BookTools::ShowIcon(Shown.m_pIcon, GetIcon(Target));
    BookTools::SetShown(*Shown.m_pNode, "check_icon", IsInUse(Target));

    for (size_t Index = 0; Index < kParts; ++Index)
    {
        const Part What = GetPart(Index);
        std::string Text = GetTools().GetText(WordDatabase::GetNameText(Target));

        if (What != Part::Name)
        {
            const int32_t Word = WordDatabase::Get(Target, GetPlace(What == Part::Before));
            Text = GetTools().GetText(Word != kNoWord ? WordDatabase::GetNameText(Word) : kNotSetText);
        }

        GetTools().SetText(*Shown.m_Parts[Index], "txt", Text);

        if (Shown.m_Marks[Index] != nullptr)
        {
            Shown.m_Marks[Index]->PlayMarker(Index == m_Column ? "open" : "hide");
        }
    }
}

void BookWords::CloseLine(void)
{
    Line& Shown = m_LinePlaces[static_cast<size_t>(m_Rows.GetPlace())];
    Shown.m_pNode->PlayMarker("close");

    for (CompositionNode* const pPart : Shown.m_Parts)
    {
        pPart->PlayMarker("close");
    }

    m_pContent->PlayMarker("up_line", true);
    Glide(false);
    ShowRows(m_Rows.GetCursor());
}

// ---- What opens below a part -----------------------------------------------------------------------------------------------------

/** @brief The words that the player knows, and in front of the one that is there now a row to take it away. 0x140503470 (read). */
void BookWords::OpenPlate(void)
{
    const WordTarget& Target = m_Targets[static_cast<size_t>(m_Rows.GetCursor())];
    const Part What = GetPart(m_Column);
    m_Choices.clear();
    m_Choice = 0;
    m_FirstChoice = 0;
    m_Steps.Reset();

    if (What == Part::Name)
    {
        m_Choices = { WordAction_RemoveAll, WordAction_TakeBest };

        if (m_Kinds.GetCursor() != 0)
        {
            m_Choices.push_back(WordAction_AssignAll);
        }

        m_Choices.push_back(WordAction_Return);
        m_State = State::Menu;
    }
    else
    {
        const WordRecord::Place Where = GetPlace(What == Part::Before);
        const int32_t Now = WordDatabase::Get(Target, Where);

        for (const WordRecord& Word : WordDatabase::GetInstance().GetWords())
        {
            if ((Word.m_Places & Where) == 0 || !GameProgress::GetInstance().KnowsWord(Word.m_Number))
            {
                continue;
            }

            if (Word.m_Number == Now)
            {
                m_Choice = static_cast<int32_t>(m_Choices.size());
                m_Choices.push_back(kNoWord);
            }

            m_Choices.push_back(Word.m_Number);
        }

        if (m_Choices.empty())
        {
            GetTools().PlaySe(BookSound::Refused);
            ShowBox();

            return;
        }

        m_State = State::Words;
        m_pContent->PlayMarker("paper_open");
    }

    GetTools().PlaySe(BookSound::Choose);
    static constexpr size_t kFullMenu = 4; // the plate has another size for one line less
    const bool IsShort = m_State == State::Menu && m_Choices.size() < kFullMenu;
    CompositionNode* const pPlate = GetPlate().m_pNode;

    if (pPlate != nullptr)
    {
        pPlate->PlayMarker(IsShort ? "3line_open" : "open", true);
    }

    WritePlate();
    ShowBox();
}

const BookWords::Plate& BookWords::GetPlate(void) const noexcept
{
    return m_State == State::Words ? m_WordPlates[m_Column] : m_MenuPlates[m_Column][static_cast<size_t>(m_Rows.GetPlace())];
}

void BookWords::ClosePlate(void)
{
    if (CompositionNode* const pPlate = GetPlate().m_pNode)
    {
        pPlate->PlayMarker(pPlate->IsAtMarker("3line_show") || pPlate->IsAtMarker("3line_open") ? "3line_close" : "close");
    }

    if (m_State == State::Words)
    {
        m_pContent->PlayMarker("paper_close");
    }

    m_State = State::Line;
    WriteLine();
    ShowBox();
}

/** @brief How many rows are seen on the plate for words: its page is cut at five of them (measured). */
static constexpr int32_t kSeenWords = 5;

void BookWords::WritePlate(void) const
{
    const Plate& Shown = GetPlate();
    const WordTarget& Target = m_Targets[static_cast<size_t>(m_Rows.GetCursor())];
    const bool HasWords = m_State == State::Words;
    const int32_t Now = HasWords ? WordDatabase::Get(Target, GetPlace(GetPart(m_Column) == Part::Before)) : kNoWord;

    for (size_t Index = 0; Index < Plate::kMostRows; ++Index)
    {
        const size_t Number = static_cast<size_t>(m_FirstChoice) + Index;
        const bool IsThere = Number < m_Choices.size() && (!HasWords || Index < static_cast<size_t>(kSeenWords));

        if (Shown.m_Rows[Index] == nullptr)
        {
            continue;
        }

        Shown.m_Rows[Index]->SetVisible(IsThere);

        if (!IsThere)
        {
            continue;
        }

        const int32_t Choice = m_Choices[Number];
        const int32_t Text = !HasWords ? Choice : Choice == kNoWord ? kTakeAwayText : WordDatabase::GetNameText(Choice);
        GetTools().SetText(*Shown.m_Rows[Index], "txt", Text);
        BookTools::SetShown(*Shown.m_Rows[Index], "check_icon", HasWords && Choice != kNoWord && Choice == Now);

        if (Shown.m_Lines[Index] != nullptr)
        {
            Shown.m_Lines[Index]->PlayMarker(static_cast<int32_t>(Number) == m_Choice ? "open" : "hide");
        }
    }

    if (CompositionNode* const pBar = HasWords ? Shown.m_pNode->FindComposition("scroll") : nullptr)
    {
        const auto Count = static_cast<int32_t>(m_Choices.size());
        pBar->SetVisible(Count > kSeenWords);
        pBar->SetTimeShare(static_cast<float>(kSeenWords) / static_cast<float>(std::max(Count, kSeenWords)));

        if (tp::tanda::NodeBase* const pMoved = pBar->Find("bar"))
        {
            pMoved->SetOffset({ 0.0f, pBar->GetSize().m_Y * static_cast<float>(m_FirstChoice) / static_cast<float>(std::max(Count, 1)) });
        }
    }

    if (HasWords)
    {
        ShowEffects();
    }
}

/** @brief How strong a word is among those of its kind, from 1 to 10: "Lv.". 0x1403C62E0 (inferred from what is shown). */
static int32_t GetWordLevel(const WordRecord& Word)
{
    static constexpr int32_t kValues[] = { 2, 4, 6, 8, 10, 12, 15, 20, 25, 30 };

    return static_cast<int32_t>(std::ranges::lower_bound(kValues, Word.GetValue()) - std::begin(kValues)) + 1;
}

/** @brief What the marked word would change, for all that words can do for this target. 0x140530F70 (read in part). */
void BookWords::ShowEffects(void) const
{
    static constexpr int32_t kFirstEffect = 6110000;   // six of them,
    static constexpr int32_t kSecondEffects = 6111000; // and the other six
    static constexpr int32_t kEffectsInARow = 6;
    static constexpr int32_t kNoEffect = 6112600;
    static constexpr int32_t kPlus = 6113000;
    static constexpr int32_t kMinus = 6113100;
    static constexpr int32_t kPercent = 6113400;
    static constexpr int32_t kLevel = 6113300;
    static constexpr int32_t kArrow = 6103100;
    static constexpr size_t kPlaces = 6;

    const CompositionNode* const pPaper = m_pContent->FindComposition("explanation_c");

    if (pPaper == nullptr)
    {
        return;
    }

    const BookTools& Tools = GetTools();
    const WordDatabase& Words = WordDatabase::GetInstance();
    const WordTarget& Target = m_Targets[static_cast<size_t>(m_Rows.GetCursor())];
    const bool IsBefore = GetPart(m_Column) == Part::Before;
    const WordRecord* const pOther = Words.Find(WordDatabase::Get(Target, GetPlace(!IsBefore)));
    const WordRecord* const pNow = Words.Find(WordDatabase::Get(Target, GetPlace(IsBefore)));
    const WordRecord* const pThen = Words.Find(m_Choices[static_cast<size_t>(m_Choice)]);

    const auto Describe = [&Tools](const WordRecord* pWord) -> std::string
    {
        return pWord != nullptr ? Tools.GetText(WordDatabase::GetNameText(pWord->m_Number)) + " " + Tools.GetText(kLevel) +
                                      std::to_string(GetWordLevel(*pWord))
                                : Tools.GetText(kNotSetText);
    };

    Tools.SetText(*pPaper, "before_txt", Describe(pNow));
    Tools.SetText(*pPaper, "arrow_txt", kArrow);
    Tools.SetText(*pPaper, "after_txt", Describe(pThen));

    std::array<WordRecord::Effect, kPlaces> Shown = {};
    size_t Count = 0;

    for (int32_t Index = 0; Index < static_cast<int32_t>(WordRecord::kEffects) && Count < kPlaces; ++Index)
    {
        const WordRecord Probe = { 0, 0, static_cast<WordRecord::Effect>(Index), {}, 0 };

        if (WordDatabase::IsUseful(Probe, Target))
        {
            Shown[Count++] = Probe.m_Effect;
        }
    }

    for (size_t Place = 0; Place < kPlaces; ++Place)
    {
        const CompositionNode* const pLine = FindNumbered(pPaper, "explanation_c_txt", Place);
        const bool IsThere = Place < Count;

        for (const char* const pBracket : { "kakko_l", "kakko_r" })
        {
            // The numbers of the brackets go another way than those of the lines (measured in the file).
            static constexpr const char* kNumbers[kPlaces] = { "_01", "_02", "_03", "_06", "_04", "_05" };
            BookTools::SetShown(*pPaper, (std::string(pBracket) + kNumbers[Place]).c_str(), IsThere);
        }

        if (pLine == nullptr)
        {
            continue;
        }

        const auto GetValue = [&Shown, Place](const WordRecord* pWord)
        { return pWord != nullptr ? static_cast<int32_t>(pWord->m_Values[static_cast<size_t>(Shown[Place])]) : 0; };

        const auto Format = [&Tools, &Shown, Place](int32_t Value) -> std::string
        {
            const int32_t Sign = Shown[Place] == WordRecord::Effect::MagicCost ? kMinus : kPlus;

            return Value != 0 ? Tools.GetText(Sign) + std::to_string(Value) + Tools.GetText(kPercent) : Tools.GetText(kNoEffect);
        };

        const int32_t Index = static_cast<int32_t>(Shown[Place]);
        const int32_t Title = Index < kEffectsInARow ? kFirstEffect + Index * BookTools::kNextText
                                                     : kSecondEffects + (Index - kEffectsInARow) * BookTools::kNextText;
        const int32_t Now = GetValue(pOther) + GetValue(pNow);
        const int32_t Then = GetValue(pOther) + GetValue(pThen);
        Tools.SetText(*pLine, "title_txt", IsThere ? Tools.GetText(Title) : std::string());
        Tools.SetText(*pLine, "before_txt", IsThere ? Format(Now) : std::string());
        Tools.SetText(*pLine, "arrow_txt", IsThere ? Tools.GetText(kArrow) : std::string());
        Tools.SetText(*pLine, "after_txt", IsThere ? Format(Then) : std::string());
        Tools.SetGrey(*pLine, "before_txt", Now == 0);
        Tools.SetGrey(*pLine, "after_txt", Then == 0);
    }
}

int32_t BookWords::FindPlateRowAt(float X, float Y) const
{
    const Plate& Shown = GetPlate();

    for (size_t Index = 0; Index < Plate::kMostRows; ++Index)
    {
        const int32_t Number = m_FirstChoice + static_cast<int32_t>(Index);

        if (Number < static_cast<int32_t>(m_Choices.size()) && IsUnder(Shown.m_Rows[Index], X, Y))
        {
            return Number;
        }
    }

    return -1;
}

void BookWords::UpdatePlate(const MenuInput& Input, float DeltaSeconds)
{
    if (Input.IsCancelPressed())
    {
        GetTools().PlaySe(BookSound::Back);
        ClosePlate();

        return;
    }

    const auto Count = static_cast<int32_t>(m_Choices.size());
    const int32_t Step = m_Steps.FindStep(Input.GetUp(), Input.GetDown(), DeltaSeconds);
    const int32_t Pointed = Step == 0 && Input.m_bHasMouseMoved ? FindPlateRowAt(Input.m_MouseX, Input.m_MouseY) : -1;
    int32_t Wanted = Pointed >= 0 ? Pointed : (m_Choice + Step + Count) % Count;

    if (Step == 0 && Input.m_Wheel != 0)
    {
        Wanted = std::clamp(m_Choice + (Input.m_Wheel > 0 ? -1 : 1), 0, Count - 1);
    }

    if (Wanted != m_Choice)
    {
        m_Choice = Wanted;
        m_FirstChoice = m_State == State::Words ? BookList::FindFirst(m_FirstChoice, m_Choice, kSeenWords, Count) : 0;
        GetTools().PlaySe(BookSound::Step);
        WritePlate();
        ShowBox();
    }

    const bool IsClicked = Input.IsClicked() && FindPlateRowAt(Input.m_MouseX, Input.m_MouseY) == m_Choice;

    if (Input.IsDecidePressed() || IsClicked)
    {
        m_State == State::Words ? ChooseWord() : ChooseAction();
    }
}

void BookWords::ChooseWord(void)
{
    const WordTarget& Target = m_Targets[static_cast<size_t>(m_Rows.GetCursor())];
    GetTools().PlaySe(BookSound::SetWord);
    WordDatabase::GetInstance().Set(Target, GetPlace(GetPart(m_Column) == Part::Before), m_Choices[static_cast<size_t>(m_Choice)]);
    ClosePlate();
}

/** @brief Whether all targets of the kind have the same two words already. In 0x14050D0C0 (read). */
static bool HaveSameWords(const WordTarget& Model)
{
    const auto IsSame = [&Model](const WordTarget& Other)
    {
        return WordDatabase::Get(Other, WordRecord::Place_Before) == WordDatabase::Get(Model, WordRecord::Place_Before) &&
               WordDatabase::Get(Other, WordRecord::Place_Behind) == WordDatabase::Get(Model, WordRecord::Place_Behind);
    };

    return std::ranges::all_of(WordDatabase::FindTargets(Model.m_Kind), IsSame);
}

void BookWords::ChooseAction(void)
{
    const WordDatabase& Words = WordDatabase::GetInstance();
    const WordTarget Target = m_Targets[static_cast<size_t>(m_Rows.GetCursor())];
    const WordKind& Kind = kWordKinds[m_Kinds.GetCursor()];

    switch (m_Choices[static_cast<size_t>(m_Choice)])
    {
    case WordAction_RemoveAll:
        GetTools().PlaySe(BookSound::Choose);
        Words.Set(Target, WordRecord::Place_Before, kNoWord);
        Words.Set(Target, WordRecord::Place_Behind, kNoWord);
        ClosePlate();
        break;

    case WordAction_TakeBest:
        GetTools().PlaySe(BookSound::SetWord);
        Words.Set(Target, WordRecord::Place_Before, Words.FindBest(Target, WordRecord::Place_Before));
        Words.Set(Target, WordRecord::Place_Behind, Words.FindBest(Target, WordRecord::Place_Behind));
        ClosePlate();
        break;

    case WordAction_AssignAll:
    {
        const bool HasNone = WordDatabase::Get(Target, WordRecord::Place_Before) == kNoWord &&
                             WordDatabase::Get(Target, WordRecord::Place_Behind) == kNoWord;
        const bool HasToAsk = !HasNone && !HaveSameWords(Target);
        GetTools().PlaySe(BookSound::Choose);
        ClosePlate();
        MapInfoWindow::GetInstance().Open(HasNone ? WordAction_NothingToAssign : HasToAsk ? Kind.m_AssignWindow : Kind.m_SameWindow);
        m_State = HasToAsk ? State::Asks : State::Line;
        break;
    }

    default:
        GetTools().PlaySe(BookSound::Choose);
        ClosePlate();
        CloseLine();
        break;
    }
}

// ---- A frame ---------------------------------------------------------------------------------------------------------------------

void BookWords::ShowBox(void)
{
    static constexpr int32_t kNoWordBefore = 6102000;
    static constexpr int32_t kNoWordBehind = 6102100;
    static constexpr int32_t kActionTexts[][2] = { { WordAction_RemoveAll, 6102800 },
                                                   { WordAction_TakeBest, 6102900 },
                                                   { WordAction_Return, 6103000 } };

    const BookTools& Tools = GetTools();

    if (m_State == State::Kinds)
    {
        Tools.ShowBox(kWordKinds[m_Kinds.GetCursor()].m_ExplanationText);
        return;
    }

    if (m_State == State::Menu)
    {
        const int32_t Action = m_Choices[static_cast<size_t>(m_Choice)];
        const auto Found = std::ranges::find(kActionTexts, Action, [](const auto& One) { return One[0]; });
        Tools.ShowBox(Found != std::end(kActionTexts) ? (*Found)[1] : kWordKinds[m_Kinds.GetCursor()].m_AssignText);

        return;
    }

    if (m_State == State::Line && GetPart(m_Column) != Part::Name)
    {
        const WordRecord::Place Where = GetPlace(GetPart(m_Column) == Part::Before);
        const auto IsKnown = [Where](const WordRecord& Word)
        { return (Word.m_Places & Where) != 0 && GameProgress::GetInstance().KnowsWord(Word.m_Number); };

        if (std::ranges::none_of(WordDatabase::GetInstance().GetWords(), IsKnown))
        {
            Tools.ShowBox(Where == WordRecord::Place_Before ? kNoWordBefore : kNoWordBehind);
            return;
        }
    }

    Tools.HideBox();
}

void BookWords::Update(const MenuInput& Input, float DeltaSeconds)
{
    // The list and the line take each other's place while the book glides.
    if (!m_pContent->IsAtMarker("show") && !m_pContent->IsAtMarker("paper_show"))
    {
        return;
    }

    switch (m_State)
    {
    case State::Kinds:
        if (m_Kinds.Move(Input, DeltaSeconds))
        {
            ShowBox();
        }

        if (m_Kinds.IsChosen(Input))
        {
            GetTools().PlaySe(BookSound::Choose);
            ShowRows(0);
            ShowBox();
        }

        break;

    case State::Rows:
        if (Input.IsCancelPressed())
        {
            GetTools().PlaySe(BookSound::Back);
            ShowKinds();
            ShowBox();
        }
        else if (m_Rows.Move(Input, DeltaSeconds))
        {
            ShowPicture();
        }
        else if (m_Rows.IsChosen(Input) && !m_Rows.GetRow().m_bIsNothing)
        {
            GetTools().PlaySe(BookSound::Choose);
            OpenLine();
        }

        break;

    case State::Line:
    {
        const uint8_t Left = Input.GetLeft();
        const uint8_t Right = Input.GetRight();
        const Line& Shown = m_LinePlaces[static_cast<size_t>(m_Rows.GetPlace())];
        size_t Wanted = m_Column;

        for (size_t Part = 0; Input.m_bHasMouseMoved && Part < kParts; ++Part)
        {
            Wanted = IsUnder(Shown.m_Parts[Part], Input.m_MouseX, Input.m_MouseY) ? Part : Wanted;
        }

        const bool IsOnPart = IsUnder(Shown.m_Parts[Wanted], Input.m_MouseX, Input.m_MouseY);
        Wanted = (Left & BUTTON_PRESSED) != 0 ? (m_Column + kParts - 1) % kParts : Wanted;
        Wanted = (Right & BUTTON_PRESSED) != 0 ? (m_Column + 1) % kParts : Wanted;

        if (Wanted != m_Column)
        {
            m_Column = Wanted;
            GetTools().PlaySe(BookSound::Step);
            WriteLine();
            ShowBox();
        }

        if (Input.IsCancelPressed())
        {
            GetTools().PlaySe(BookSound::Back);
            CloseLine();
        }
        else if (Input.IsDecidePressed() || (Input.IsClicked() && IsOnPart))
        {
            OpenPlate();
        }

        break;
    }

    case State::Words:
    case State::Menu:
        UpdatePlate(Input, DeltaSeconds);
        break;

    case State::Asks:
        if (!MapInfoWindow::GetInstance().IsOpen())
        {
            const WordTarget Model = m_Targets[static_cast<size_t>(m_Rows.GetCursor())];

            for (const WordTarget& Other :
                 MapInfoWindow::GetInstance().GetLastChoice() == 0 ? WordDatabase::FindTargets(Model.m_Kind) : std::vector<WordTarget>())
            {
                for (const WordRecord::Place Where : { WordRecord::Place_Before, WordRecord::Place_Behind })
                {
                    WordDatabase::GetInstance().Set(Other, Where, WordDatabase::Get(Model, Where));
                }
            }

            m_State = State::Line;
            WriteLine();
        }

        break;
    }
}

std::span<const ButtonHelp::Entry> BookWords::GetHelp(void) const
{
    static constexpr ButtonHelp::Entry kLine[] = { { ButtonHelp::Button::LeftRight, ButtonHelp::Words::Select },
                                                   book_help::kConfirm,
                                                   book_help::kBack };

    switch (m_State)
    {
    case State::Kinds:
        return book_help::kList;
    case State::Rows:
        return m_Targets.empty() ? std::span<const ButtonHelp::Entry>(book_help::kEmptyList)
                                 : std::span<const ButtonHelp::Entry>(book_help::kList);
    case State::Line:
    case State::Asks:
        return kLine;
    default:
        return book_help::kDialog;
    }
}
