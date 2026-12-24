#include "game/SaveMenu.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <tuple>

/** @brief Each message stays for this long at least. 0x1404BA850 and 0x1404BA2C0 (read). */
static constexpr float kLeastMessageSeconds = 0.75f;

SystemMessageText GetSystemMessageText(SystemMessage Message) noexcept
{
    switch (Message)
    {
    case SystemMessage::Loading:
        return { 2130, false };
    case SystemMessage::MakeNewFile:
        return { 2131, true };
    case SystemMessage::Overwrite:
        return { 2132, true };
    case SystemMessage::Done:
        return { 2134, true };
    case SystemMessage::SaveFailed:
        return { 2136, true };
    case SystemMessage::Saving:
        return { 2179, false };
    case SystemMessage::LoadThis:
        return { 2133, true };
    case SystemMessage::CannotBeLoaded:
        return { 2173, true };
    case SystemMessage::HasOtherFiles:
        return { 2663, true };
    case SystemMessage::ChooseLostFile:
        return { 2672, true };
    }

    return { 0, true };
}

std::string MakeDateText(const GameSaveDate& Date, TextLanguage Language)
{
    static constexpr size_t kMostLetters = 64;

    const int32_t Year = Date.m_Year;
    const int32_t Month = Date.m_Month;
    const int32_t Day = Date.m_Day;
    char Text[kMostLetters] = {};
    char Time[kMostLetters] = {};

    sprintf_s(Time, "%02d:%02d:%02d", Date.m_Hour, Date.m_Minute, Date.m_Second);

    switch (Language)
    {
    case TextLanguage::English:
        sprintf_s(Text, "%02d/%02d/%4d %s", Month, Day, Year, Time);
        break;
    case TextLanguage::French:
    case TextLanguage::Italian:
    case TextLanguage::German:
    case TextLanguage::Spanish:
        sprintf_s(Text, "%02d/%02d/%4d %s", Day, Month, Year, Time);
        break;
    default:
        sprintf_s(Text, "%4d/%02d/%02d %s", Year, Month, Day, Time);
        break;
    }

    return Text;
}

std::string MakePlayTimeText(double Seconds)
{
    static constexpr int32_t kMinuteSeconds = 60;
    static constexpr int32_t kHourSeconds = 60 * kMinuteSeconds;
    static constexpr int32_t kMostSeconds = 100 * kHourSeconds - 1;
    static constexpr size_t kMostLetters = 16;

    const int32_t Shown = static_cast<int32_t>(std::clamp(Seconds, 0.0, static_cast<double>(kMostSeconds)));
    char Text[kMostLetters] = {};
    sprintf_s(Text, "%02d:%02d:%02d", Shown / kHourSeconds, Shown / kMinuteSeconds % kMinuteSeconds, Shown % kMinuteSeconds);

    return Text;
}

void SaveloadMenuRootSequence::Start(void)
{
    const auto GetOrder = [](const GameSaveDate& Date)
    { return std::tuple(Date.m_Year, Date.m_Month, Date.m_Day, Date.m_Hour, Date.m_Minute, Date.m_Second); };

    int32_t Newest = 0;
    uint32_t UsableRows = 0;
    const GameSaveData* pNewest = nullptr;

    for (int32_t Row = 0; Row < kRowCount; ++Row)
    {
        const GameSaveData* const pFile = m_View.GetFile(m_Files.m_FirstSlot + Row);

        if (pFile != nullptr && (pNewest == nullptr || GetOrder(pFile->m_Date) > GetOrder(pNewest->m_Date)))
        {
            Newest = Row;
            pNewest = pFile;
        }

        UsableRows |= IsUsable(Row) ? 1u << Row : 0u;
        m_View.ShowRow(Row, pFile);
    }

    m_Selection.Reset(kRowCount, ButtonSelectionController::Orientation::Vertical, Newest);
    m_Selection.SetLimits(UsableRows, false);
    m_DoneSlot = kNoSlot;
    m_WaitSeconds = 0.0f;
    m_State = State::Chooses;
    ShowSelection();

    if (m_Files.m_bAreNewToPlayer)
    {
        m_View.OpenMessage(SystemMessage::HasOtherFiles);
    }
    else if (m_Files.m_bIsAfterEndingD)
    {
        m_View.OpenMessage(SystemMessage::ChooseLostFile); // 0x1404BA850 (read)
    }

    m_View.PlaySe(SaveMenuSound::Open);
}

void SaveloadMenuRootSequence::ShowSelection(void)
{
    for (int32_t Row = 0; Row < kRowCount; ++Row)
    {
        m_View.SetRowLook(Row, Row == m_Selection.GetSelection(), IsUsable(Row));
    }
}

void SaveloadMenuRootSequence::Close(void)
{
    m_View.PlaySe(SaveMenuSound::Close);
    m_View.Close();
    m_State = State::Closes;
}

void SaveloadMenuRootSequence::Decide(void)
{
    if (!IsUsable(m_Selection.GetSelection()))
    {
        m_View.PlaySe(SaveMenuSound::Refused);
        return;
    }

    if (m_Mode == Mode::Load)
    {
        m_View.OpenMessage(SystemMessage::LoadThis);
    }
    else
    {
        m_View.OpenMessage(m_View.GetFile(GetChosenSlot()) != nullptr ? SystemMessage::Overwrite : SystemMessage::MakeNewFile);
    }

    m_State = State::Asks;
}

void SaveloadMenuRootSequence::Choose(const MenuInput& Input, float DeltaSeconds)
{
    if (m_View.IsMessageOpen())
    {
        return;
    }

    const int32_t Before = m_Selection.GetSelection();
    const int32_t Hovered = Input.m_bHasMouseMoved ? m_View.FindRowAt(Input.m_MouseX, Input.m_MouseY) : kNoSlot;
    m_Selection.Update(Input, Hovered, DeltaSeconds);

    if (m_Selection.GetSelection() != Before)
    {
        m_View.PlaySe(SaveMenuSound::Decide);
        ShowSelection();
    }

    const bool IsClicked = Input.IsClicked() && m_View.FindRowAt(Input.m_MouseX, Input.m_MouseY) == m_Selection.GetSelection();

    if (Input.IsDecidePressed() || Input.IsStartPressed() || IsClicked)
    {
        Decide();
    }
    else if (Input.IsCancelPressed())
    {
        Close();
    }
}

void SaveloadMenuRootSequence::Update(const MenuInput& Input, float DeltaSeconds)
{
    if (m_WaitSeconds > 0.0f)
    {
        m_WaitSeconds -= DeltaSeconds;
        return;
    }

    const int32_t Slot = GetChosenSlot();

    switch (m_State)
    {
    case State::Chooses:
        Choose(Input, DeltaSeconds);
        break;

    case State::Asks:
        if (!m_View.IsMessageOpen())
        {
            const State Next = m_Mode == Mode::Save ? State::Saves : State::Loads;
            m_State = m_View.HasSaidYes() ? Next : State::Chooses;
        }

        break;

    case State::Saves:
        m_View.OpenMessage(SystemMessage::Saving);
        m_WaitSeconds = kLeastMessageSeconds;
        m_State = State::IsSaving;
        break;

    case State::IsSaving:
        if (m_View.Save(Slot))
        {
            m_DoneSlot = Slot;
            m_View.OpenMessage(SystemMessage::Done);
        }
        else
        {
            m_View.OpenMessage(SystemMessage::SaveFailed);
        }

        m_View.ShowRow(m_Selection.GetSelection(), m_View.GetFile(Slot));
        m_State = State::Chooses;
        break;

    case State::Loads:
        m_View.OpenMessage(SystemMessage::Loading);
        m_WaitSeconds = kLeastMessageSeconds;
        m_State = State::IsLoading;
        break;

    case State::IsLoading:
        if (m_View.IsFileValid(Slot))
        {
            m_View.Load(Slot);
            m_View.OpenMessage(SystemMessage::Done);
            m_State = State::HasLoaded;
        }
        else
        {
            m_View.OpenMessage(SystemMessage::CannotBeLoaded);
            m_State = State::Chooses;
        }

        break;

    case State::HasLoaded:
        if (!m_View.IsMessageOpen())
        {
            m_DoneSlot = Slot;
            m_View.Close();
            m_State = State::Closes;
        }

        break;

    case State::Closes:
        if (m_View.IsGone())
        {
            m_State = State::Done;
        }

        break;

    case State::Done:
        break;
    }
}
