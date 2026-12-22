#include "game/ScriptEventItem.h"

#include <utility>

#include "capgras/Log.h"
#include "game/ScreenFade.h"
#include "game/ScriptCallbacks.h"

ScriptEventItem& ScriptEventItem::GetInstance(void)
{
    static ScriptEventItem s_Instance;

    return s_Instance;
}

bool ScriptEventItem::Begin(int32_t FirstCut, const char* pFunction, const CEventMan::StartValues& Values)
{
    if (IsWaiting())
    {
        return false;
    }

    m_Step = Step::Start;
    m_Function = pFunction;
    m_Values = Values;
    m_FirstCut = FirstCut;
    m_bIsSkipped = false;

    return true;
}

/** @brief 0x140429C60 (read). */
void ScriptEventItem::CallFunction(bool IsSkipped)
{
    m_Step = Step::Nothing;

    if (!m_Function.empty())
    {
        ScriptValues Arguments;
        Arguments.Add(IsSkipped ? 1 : 0);
        ScriptCallbacks::GetInstance().Request(std::exchange(m_Function, {}).c_str(), &Arguments);
    }
}

void ScriptEventItem::Update(void)
{
    static constexpr int32_t kFramesToRelease = 3; // 0x1404299C0

    CEventMan& Scenes = CEventMan::GetInstance();

    switch (m_Step)
    {
    case Step::Nothing:
        break;

    case Step::Start:
        if (Scenes.IsLoading())
        {
            break;
        }

        // A scene that is not there is over at once, in retail too; the picture that was faded out for it comes back.
        if (!Scenes.Start(m_Values))
        {
            capgras::Log("the scene %s cannot be played, so it is over", Scenes.GetName().c_str());
            CallFunction(false);
            ScreenFade::GetSceneInstance().ShowPicture(ScreenFade::Colour::Black, 0.0f);
            break;
        }

        if (m_FirstCut > 0)
        {
            Scenes.JumpTo(m_FirstCut);
        }

        m_Step = Step::SceneRuns;
        break;

    case Step::SceneRuns:
        if (!Scenes.IsRunning())
        {
            m_bIsSkipped = Scenes.HasBeenSkipped();
            Scenes.Release(kFramesToRelease);
            m_Step = Step::FirstFrameAfter;
        }

        break;

    case Step::FirstFrameAfter:
        m_Step = Step::SecondFrameAfter;
        break;

    case Step::SecondFrameAfter:
        m_Step = Step::CallsFunction;
        break;

    case Step::CallsFunction:
        CallFunction(m_bIsSkipped);
        break;
    }
}
