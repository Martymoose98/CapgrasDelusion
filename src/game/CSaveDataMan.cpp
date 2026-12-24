#include "game/CSaveDataMan.h"

#include "capgras/Log.h"
#include "game/CScriptMan.h"
#include "game/GameMenus.h"
#include "game/GameSaveDataManager.h"
#include "game/MapInfoWindow.h"
#include "game/SaveMenu.h"

CSaveDataMan& CSaveDataMan::GetInstance(void)
{
    static CSaveDataMan s_Instance;

    return s_Instance;
}

void CSaveDataMan::Begin(Work Kind, int32_t SavePoint, bool IsAfterCredits)
{
    static constexpr uint32_t kHeldBits = 0x53F; // 0x1403D61A0: the scripts and their timers are among them

    if (IsBusy())
    {
        return;
    }

    m_Work = Kind;
    m_bIsClosing = false;
    m_bHasSucceeded = false;

    if (Kind == Work::Save)
    {
        CScriptMan::GetInstance().SetMenuPause(kHeldBits);
    }

    GameMenus::GetInstance().OpenSaveMenu(Kind == Work::Save ? SaveloadMenuRootSequence::Mode::Save : SaveloadMenuRootSequence::Mode::Load,
                                          SavePoint, IsAfterCredits);
}

void CSaveDataMan::BeginSave(int32_t SavePoint)
{
    Begin(Work::Save, SavePoint);
}

void CSaveDataMan::BeginSaveAfterCredits(void)
{
    Begin(Work::Save, 0, true);
}

void CSaveDataMan::BeginLoad(void)
{
    Begin(Work::Load, 0);
}

void CSaveDataMan::BeginSaveSystem(bool Speaks)
{
    static constexpr int32_t kSavingText = 2179;
    static constexpr float kSavingSeconds = 0.75f;

    if (IsBusy())
    {
        return;
    }

    m_Work = Work::SaveSystem;
    m_bIsClosing = false;
    m_bHasSucceeded = false;
    m_SavingSeconds = 0.0f;

    if (Speaks && MapInfoWindow::GetInstance().Open(kSavingText))
    {
        m_SavingSeconds = kSavingSeconds;
    }
    else
    {
        UpdateSaveSystem(0.0f);
    }
}

void CSaveDataMan::UpdateSaveSystem(float DeltaSeconds)
{
    static constexpr int32_t kSavedText = 2149;
    static constexpr int32_t kFailedText = 2182;

    MapInfoWindow& Message = MapInfoWindow::GetInstance();

    if (!m_bIsClosing)
    {
        const bool HasSpoken = m_SavingSeconds > 0.0f;
        m_SavingSeconds -= DeltaSeconds;

        if (m_SavingSeconds > 0.0f)
        {
            return;
        }

        m_bHasSucceeded = GameSaveDataManager::GetInstance().Write() == GameSaveDataManager::WriteResult::Written;
        m_bIsClosing = true;
        capgras::Log(m_bHasSucceeded ? "the settings are saved" : "the settings are not saved");

        if (HasSpoken)
        {
            Message.Close();
            Message.Open(m_bHasSucceeded ? kSavedText : kFailedText);
        }
    }

    if (!Message.IsOpen())
    {
        m_Work = Work::None;
    }
}

void CSaveDataMan::Update(float DeltaSeconds)
{
    GameMenus& Menus = GameMenus::GetInstance();

    if (!IsBusy())
    {
        return;
    }

    if (m_Work == Work::SaveSystem)
    {
        UpdateSaveSystem(DeltaSeconds);

        return;
    }

    if (!m_bIsClosing && Menus.IsSaveMenuDone())
    {
        m_bHasSucceeded = Menus.GetSaveSlot() != SaveloadMenuRootSequence::kNoSlot;
        Menus.CloseSaveMenu();
        m_bIsClosing = true;
    }

    if (m_bIsClosing && Menus.IsSaveMenuClosed())
    {
        CScriptMan::GetInstance().SetMenuPause(0);
        m_Work = Work::None;
    }
}
