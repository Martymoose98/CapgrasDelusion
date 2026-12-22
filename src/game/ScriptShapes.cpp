#include "game/ScriptShapes.h"

#include <utility>

using cgl::collision::CollisionManager;

ScriptShapes& ScriptShapes::GetInstance(void)
{
    static ScriptShapes s_Instance;

    return s_Instance;
}

void ScriptShapes::Add(int32_t Group, CollisionGroup What, cgl::collision::ShapeSet Shape)
{
    if (Group < 0 || Group >= kGroupCount)
    {
        return;
    }

    CollisionManager& Manager = CollisionWorld::GetInstance().GetManager();
    const Id Shapes = Manager.AddShapes(std::move(Shape));

    if (Shapes != CollisionManager::kNone)
    {
        m_Groups[static_cast<size_t>(Group)].push_back({ Shapes, Manager.Place(Shapes, ToMask(What)) });
    }
}

void ScriptShapes::RemoveGroup(int32_t Group) noexcept
{
    if (Group < 0 || Group >= kGroupCount)
    {
        return;
    }

    CollisionManager& Manager = CollisionWorld::GetInstance().GetManager();
    std::vector<Item>& Items = m_Groups[static_cast<size_t>(Group)];

    for (const Item& Old : Items)
    {
        Manager.Remove(Old.m_Placed);
        Manager.RemoveShapes(Old.m_Shapes);
    }

    Items.clear();
}

void ScriptShapes::Clear(void) noexcept
{
    for (int32_t Group = 0; Group < kGroupCount; ++Group)
    {
        RemoveGroup(Group);
    }
}
