#include "game/TitleBG.h"

#include "capgras/Log.h"
#include "game/BgManager.h"
#include "game/CollisionWorld.h"

namespace snow
{

static constexpr const char* kLevelName = "title_01"; // 0x1412FDB30

TitleBG& TitleBG::GetInstance(void)
{
    static TitleBG s_Instance;

    return s_Instance;
}

void TitleBG::Load(void)
{
    BgManager::GetInstance().Load(kLevelName);
    m_State = State::Loading;
}

void TitleBG::Show(void)
{
    if (m_State != State::Ready)
    {
        return;
    }

    m_State = State::Shown;
    BgManager::GetInstance().PlaceCollision();
    capgras::NotBuilt(0x1400F0BB0, "BgManager's older model of the level, its local sky lights and gimmicks; the title has none");
}

void TitleBG::Release(void)
{
    m_State = State::Releasing;
    CollisionWorld::GetInstance().RemoveAll(); // what is placed points to the meshes that go now
    BgManager::GetInstance().Unload();
}

void TitleBG::Update(void)
{
    BgManager& Background = BgManager::GetInstance();

    switch (m_State)
    {
    case State::Loading:
        if (Background.IsLevelReady())
        {
            Background.CreateFromLevel();
            m_State = State::Building;
        }

        break;

    case State::Building:
        if (Background.AreMeshesReady())
        {
            m_State = State::Ready;
        }

        break;

    case State::Shown:
        capgras::NotBuilt(0x1400F34A0, "BGManager.Update");
        break;

    case State::Releasing:
        if (!Background.HasLevel())
        {
            m_State = State::None;
        }

        break;

    default:
        break;
    }
}

} // namespace snow
