#include "game/InfoWindow.h"

#include <algorithm>
#include <utility>

#include "capgras/Log.h"
#include "game/TextTable.h"
#include "game/TextTags.h"

static constexpr float kTextSeconds = 0.25f; // 0x1404634A0: how long a text is there before the choices count
static constexpr int32_t kNoIndex = 1;       // 0x14045FF10: where "cancel" moves the selection
static constexpr int32_t kTitleColumn = 12;  // 0x140460A10 with the reader of the rows, 0x1400BE230; the first is the number
static constexpr int32_t kNextColumn = 1;    // the field +4 of a row, 0x1400BE130
static constexpr int32_t kStartCallsColumn = 6; // inferred from the names in the one row that has them
static constexpr int32_t kEndCallsColumn = 7;   // the field +0x20 of a row, 0x1400BE080
static constexpr std::string_view kLineEnds = "\r\n";

/** @brief The tags a text can have, 0x1412E2198 (read). The first that fits counts. */
enum class TagKind : uint32_t
{
    None,
    Choice,
    Cancel,
    Unbuilt,
};

struct TagName
{
    std::string_view m_Start;
    TagKind m_Kind;
};

static constexpr TagName kTags[] = {
    { "<SE", TagKind::Unbuilt },    { "<FONT", TagKind::Unbuilt }, { "<WAIT", TagKind::Unbuilt },
    { "<ICON", TagKind::Unbuilt },  { "<LIST", TagKind::Unbuilt }, { "<@LIST", TagKind::Unbuilt },
    { "<ALT", TagKind::Choice },    { "<@ALT", TagKind::Choice },  { "<CANCEL", TagKind::Cancel },
};

static TagKind GetTagKind(std::string_view Text)
{
    for (const TagName& Tag : kTags)
    {
        if (Text.starts_with(Tag.m_Start))
        {
            return Tag.m_Kind;
        }
    }

    return TagKind::None;
}

/** @brief What is between a tag's brackets, taken off Text together with them; there can be another tag inside. */
static std::string_view TakeTag(std::string_view& Text)
{
    int32_t Depth = 0;

    for (size_t Index = 0; Index < Text.size(); ++Index)
    {
        Depth += Text[Index] == '<' ? 1 : Text[Index] == '>' ? -1 : 0;

        if (Depth == 0)
        {
            const std::string_view Tag = Text.substr(1, Index - 1);
            Text.remove_prefix(Index + 1);

            return Tag;
        }
    }

    return std::exchange(Text, {});
}

/** @brief ALT=number,calls */
static InfoWindowChoice ParseChoice(std::string_view Tag)
{
    TakeTextUntil(Tag, "=");
    const int32_t Next = ReadTextNumber(TakeTextUntil(Tag, ","), InfoWindowChoice::kEnds);

    return { Next, std::string(Tag) };
}

InfoWindowText ParseInfoWindowText(std::string_view Title, std::string_view Text)
{
    static constexpr std::string_view kTagEnd = ">";
    static constexpr std::string_view kChoiceEnd = "</ALT>";

    InfoWindowText Result;
    Result.m_Title = Title;
    std::string Counted;

    while (!Text.empty())
    {
        switch (GetTagKind(Text))
        {
        case TagKind::Choice:
        {
            Result.m_Results.push_back(ParseChoice(TakeTag(Text)));
            const std::string_view Choice = TakeTextUntil(Text, kChoiceEnd);
            Text.remove_prefix(std::min<size_t>(Text.size(), 1)); // the end of its line (0x1404618E0)
            Result.m_Choices.emplace_back(Choice);
            Counted += Choice;
            break;
        }
        case TagKind::Unbuilt:
            capgras::NotBuilt(0x1404620A0, "the tags for sounds, colours, waits, icons and lists in an information window");
            [[fallthrough]];
        case TagKind::Cancel:
            TakeTextUntil(Text, kTagEnd);
            break;
        default:
        {
            // What only looks like a tag is text. 0x140460F50 (read)
            const std::string_view Part = Text.substr(0, Text.find('<', 1));
            Text.remove_prefix(Part.size());
            Result.m_Text += Part;
            Counted += Part;
            break;
        }
        }
    }

    const size_t Last = Counted.find_last_not_of(kLineEnds);

    if (Last != std::string::npos)
    {
        Result.m_LineCount = 1 + static_cast<int32_t>(std::count(Counted.begin(), Counted.begin() + static_cast<ptrdiff_t>(Last), '\n'));
    }

    return Result;
}

bool InfoWindowTexts::Load(const tp::res::ResourcePack& Pack, TextLanguage Language)
{
    const std::string FileName = std::string("InfoWindow.") + GetTextFileLanguage(Language) + ".inw";
    const tp::res::Resource* File = Pack.Find(tp::fnd::HashTextPtr(FileName.c_str()));

    if (File == nullptr)
    {
        capgras::Log("no texts for the information windows: %s is not in its PACK", FileName.c_str());
        return false;
    }

    return Read({ reinterpret_cast<const char*>(File->GetHeader().data()), File->GetHeader().size() });
}

bool InfoWindowTexts::Read(std::string_view File)
{
    TextRow Source;

    while (TakeTextRow(File, Source))
    {
        Row Texts;

        for (int32_t Column = 1; Column <= kTitleColumn; ++Column)
        {
            const std::string_view Value = TakeTextColumn(Source.m_Columns);

            if (Column == kNextColumn)
            {
                Texts.m_Next = ReadTextNumber(Value, InfoWindowChoice::kEnds);
            }
            else if (Column == kStartCallsColumn)
            {
                Texts.m_StartCalls = Value;
            }
            else if (Column == kEndCallsColumn)
            {
                Texts.m_EndCalls = Value;
            }

            Texts.m_Title = Value;
        }

        // The column behind it. A window can have several rows, one shown after the other; the title's have one.
        Texts.m_Text = TakeTextColumn(Source.m_Columns);
        m_Rows.try_emplace(static_cast<uint32_t>(Source.m_Number), std::move(Texts));
    }

    return !m_Rows.empty();
}

std::optional<InfoWindowText> InfoWindowTexts::Find(uint32_t Number, std::span<const int32_t> Parameters) const
{
    const auto Found = m_Rows.find(Number);

    if (Found == m_Rows.end())
    {
        return std::nullopt;
    }

    InfoWindowText Text = ParseInfoWindowText(Found->second.m_Title, ReplaceTextTags(Found->second.m_Text, Parameters));
    Text.m_Next = Found->second.m_Next;
    Text.m_StartCalls = Found->second.m_StartCalls;
    Text.m_EndCalls = Found->second.m_EndCalls;

    return Text;
}

void InfoWindow::Open(const InfoWindowText& Text)
{
    if (IsOpen())
    {
        m_View.HideWindow();
    }

    m_Text = Text;
    m_Choice = kNoChoice;
    m_State = State::Starting;
}

void InfoWindow::Reset(void)
{
    m_View.HideWindow();
    m_State = State::Closed;
}

void InfoWindow::Update(const MenuInput& Input, float DeltaSeconds)
{
    switch (m_State)
    {
    case State::Closed:
        break;
    case State::Starting:
        // 0x14045E650. The first choice is chosen at first, whatever the text says.
        m_View.OpenWindow(m_Text);
        m_View.PlaySe(InfoWindowSound::Open);
        m_Selection.Reset(static_cast<int32_t>(m_Text.m_Choices.size()), ButtonSelectionController::Orientation::Horizontal, 0);
        m_MarkedChoice = kNoChoice;
        m_State = State::Opening;
        break;
    case State::Opening:
        // 0x14045E7D0
        m_TextSeconds = 0.0f;
        m_State = State::Text;
        m_View.ShowText(m_Text);
        break;
    case State::Text:
        UpdateText(DeltaSeconds);
        break;
    case State::Choices:
        UpdateChoices(Input, DeltaSeconds);
        break;
    case State::Waiting:
        // 0x14045FE20 with 0x140077F70
        if (Input.IsDecidePressed() || Input.IsClicked() || Input.IsCancelPressed() || Input.IsStartPressed())
        {
            Close();
        }

        break;
    case State::Closing:
        // 0x14045E830: the window's own closing is cut short after one frame.
        m_View.HideWindow();
        m_State = State::Closed;
        break;
    }
}

/** @brief 0x14045FD60 (read). */
void InfoWindow::UpdateText(float DeltaSeconds)
{
    m_TextSeconds += DeltaSeconds;

    if (m_TextSeconds < kTextSeconds)
    {
        return;
    }

    if (m_Text.m_Choices.empty())
    {
        m_State = State::Waiting;
        m_View.ShowWaitIcon(); // 0x14045E8D0
        return;
    }

    m_State = State::Choices;
    m_View.PlaySe(InfoWindowSound::Cursor);
}

/** @brief 0x14045FF10 (read), without the choice a text can name for "cancel": see ParseInfoWindowText. */
void InfoWindow::UpdateChoices(const MenuInput& Input, float DeltaSeconds)
{
    const int32_t Hovered = Input.m_bHasMouseMoved ? m_View.FindChoiceAt(Input.m_MouseX, Input.m_MouseY) : kNoChoice;
    m_Selection.Update(Input, Hovered, DeltaSeconds);

    // 0x1400891A0 and 0x140089260
    if (Input.IsDecidePressed() || Input.IsStartPressed() || (Input.IsClicked() && Hovered == m_Selection.GetSelection()))
    {
        m_View.PlaySe(InfoWindowSound::Decide);
        m_Choice = m_Selection.GetSelection();
        m_View.HideChoices();
        Close();
        return;
    }

    if (Input.IsCancelPressed())
    {
        m_Selection.SetSelection(kNoIndex);
    }

    const int32_t Selected = m_Selection.GetSelection();

    if (Selected == m_MarkedChoice)
    {
        return;
    }

    m_View.SetMarked(Selected, true);

    if (m_MarkedChoice != kNoChoice)
    {
        m_View.SetMarked(m_MarkedChoice, false);
        m_View.PlaySe(InfoWindowSound::Cursor);
    }

    m_MarkedChoice = Selected;
}

/** @brief 0x14045E8D0 (read), in the same frame as the button. */
void InfoWindow::Close(void)
{
    m_View.CloseWindow();
    m_View.PlaySe(InfoWindowSound::Close);
    m_State = State::Closing;
}
