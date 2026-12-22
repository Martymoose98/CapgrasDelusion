#include "game/CSaveDataMan.h"

#include "game/CScriptMan.h"
#include "game/GameMenus.h"
#include "game/SaveMenu.h"

CSaveDataMan& CSaveDataMan::GetInstance(void)
{
    static CSaveDataMan s_Instance;

    return s_Instance;
}

void CSaveDataMan::Begin(Work Kind, int32_t SavePoint)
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
                                          SavePoint);
}

void CSaveDataMan::BeginSave(int32_t SavePoint)
{
    Begin(Work::Save, SavePoint);
}

void CSaveDataMan::BeginLoad(void)
{
    Begin(Work::Load, 0);
}

void CSaveDataMan::Update(void)
{
    GameMenus& Menus = GameMenus::GetInstance();

    if (!IsBusy())
    {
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
