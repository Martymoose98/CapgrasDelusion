#include "game/NameInput.h"

#include <utility>

#include <Windows.h>

static constexpr char16_t kBackspace = u'\b';
static constexpr char16_t kFirstLetter = u' ';
static constexpr char16_t kDelete = u'\x7F';
static constexpr char16_t kFirstSecondHalf = 0xDC00; // of a letter that UTF-16 writes as two
static constexpr char16_t kLastSecondHalf = 0xDFFF;
static constexpr size_t kLongestInput = 20; // what the field takes, +0x5C: more than a name may have

/** @brief Ten letters for the languages of the west, six for the others. 0x14047CD30 and 0x14047E8A0 (read). */
static int32_t GetMostLetters(TextLanguage Language) noexcept
{
    static constexpr int32_t kWestern = 10;
    static constexpr int32_t kEastern = 6;

    return Language > TextLanguage::Japanese && Language <= TextLanguage::Spanish ? kWestern : kEastern;
}

static bool IsSecondHalf(char16_t Unit) noexcept
{
    return Unit >= kFirstSecondHalf && Unit <= kLastSecondHalf;
}

/** @brief A letter outside the first plane has two halves. */
static int32_t CountLetters(std::u16string_view Text) noexcept
{
    int32_t Count = 0;

    for (const char16_t Unit : Text)
    {
        Count += IsSecondHalf(Unit) ? 0 : 1;
    }

    return Count;
}

static std::string ToUtf8(std::u16string_view Text)
{
    const auto* const pText = reinterpret_cast<const wchar_t*>(Text.data());
    const auto Length = static_cast<int>(Text.size());
    std::string Result(static_cast<size_t>(WideCharToMultiByte(CP_UTF8, 0, pText, Length, nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, pText, Length, Result.data(), static_cast<int>(Result.size()), nullptr, nullptr);

    return Result;
}

/** @brief Puts the name where the text wants it. 0x14047DE90 (read). */
static std::string PutName(std::string Text, const std::string& Name)
{
    static constexpr std::string_view kTag = NameInputRootSequence::kNameTag;

    for (size_t Place = Text.find(kTag); Place != std::string::npos; Place = Text.find(kTag, Place + Name.size()))
    {
        Text.replace(Place, kTag.size(), Name);
    }

    return Text;
}

NameInputRootSequence::NameInputRootSequence(NameInputView& View, TextLanguage Language, std::string ForbiddenName)
    : m_View(View), m_ForbiddenName(std::move(ForbiddenName)), m_MostLetters(GetMostLetters(Language))
{
}

void NameInputRootSequence::Start(void)
{
    m_Letters.clear();
    m_State = State::Types;
    m_IdleSeconds = 0.0f;
    m_bIsCancelled = false;
    ShowName();
}

void NameInputRootSequence::ShowName(void)
{
    m_Name = ToUtf8(m_Letters);
    m_View.ShowName(m_Name, CountLetters(m_Letters), m_MostLetters);
}

void NameInputRootSequence::Type(std::u16string_view Letters)
{
    if (m_State != State::Types || Letters.empty())
    {
        return;
    }

    for (const char16_t Unit : Letters)
    {
        if (Unit == kBackspace && !m_Letters.empty())
        {
            const bool HasTwoHalves = IsSecondHalf(m_Letters.back()) && m_Letters.size() > 1;
            m_Letters.resize(m_Letters.size() - (HasTwoHalves ? 2 : 1));
        }
        else if (Unit >= kFirstLetter && Unit != kDelete && m_Letters.size() < kLongestInput)
        {
            m_Letters.push_back(Unit);
        }
    }

    ShowName();
}

void NameInputRootSequence::Decide(void)
{
    const int32_t Letters = CountLetters(m_Letters);
    NameText Message = NameText::Empty;

    if (Letters > m_MostLetters)
    {
        Message = NameText::TooLong;
    }
    else if (Letters > 0 && m_Name == m_ForbiddenName)
    {
        Message = NameText::CannotBeUsed;
    }
    else if (Letters > 0)
    {
        const NameText Question = m_View.HasLetters(m_Name) ? NameText::IsRight : NameText::IsRightButLacksLetters;
        m_View.OpenWindow(PutName(m_View.GetText(Question), m_Name), true);
        m_State = State::AsksName;
        return;
    }

    m_View.OpenWindow(m_View.GetText(Message), false);
    m_State = State::ReadsMessage;
}

void NameInputRootSequence::End(bool IsCancelled)
{
    m_bIsCancelled = IsCancelled;
    m_State = State::Ends;
    m_View.Close();
}

void NameInputRootSequence::Update(const MenuInput& Input, float DeltaSeconds)
{
    if (m_State == State::Ends)
    {
        return;
    }

    if (m_State == State::Types)
    {
        m_IdleSeconds += DeltaSeconds;

        if (m_IdleSeconds < kIdleSeconds)
        {
            return;
        }

        if (m_bIsJudged && (Input.IsDecidePressed() || Input.IsCancelPressed()))
        {
            End(!Input.IsDecidePressed());
        }
        else if (Input.IsDecidePressed())
        {
            Decide();
        }
        else if (Input.IsCancelPressed())
        {
            m_View.OpenWindow(m_View.GetText(NameText::Leave), true);
            m_State = State::AsksToLeave;
        }

        return;
    }

    const NameInputView::Answer Answer = m_View.GetAnswer();

    if (Answer == NameInputView::Answer::Pending)
    {
        return;
    }

    if (Answer == NameInputView::Answer::Yes && m_State != State::ReadsMessage)
    {
        End(m_State == State::AsksToLeave);
        return;
    }

    // Back to the field, which stays as it was.
    m_View.ShowField();
    m_State = State::Types;
    m_IdleSeconds = 0.0f;
}
