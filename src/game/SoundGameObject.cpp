#include "game/SoundGameObject.h"

#include "game/TaskSound.h"

namespace tp::sound
{

GameObject::GameObject(const char* Name) : m_Id(TaskSound::GetInstance().CreateObject(Name)) {}

GameObject::~GameObject(void)
{
    TaskSound::GetInstance().RemoveObject(m_Id);
}

void GameObject::SetPosition(const K_MATH::CVector& Position, const K_MATH::CVector& Front, const K_MATH::CVector& Up)
{
    TaskSound::GetInstance().PlaceObject(m_Id, Position, Front, Up);
}

void GameObject::SetVolume(float Volume, float Seconds)
{
    SetValue("Volume", Volume, Seconds);
}

void GameObject::SetValue(const char* Name, float Value, float Seconds)
{
    if (m_Id != kAkInvalidGameObject)
    {
        TaskSound::GetInstance().SetValue(Name, Value, Seconds, m_Id);
    }
}

void GameObject::SetSwitch(const char* Group, const char* Value)
{
    TaskSound::GetInstance().SetSwitch(Group, Value, m_Id);
}

void SwitchList::GiveTo(GameObject& Object) const
{
    for (const auto& [Group, Value] : m_Values)
    {
        Object.SetSwitch(Group.c_str(), Value.c_str());
    }
}

AkPlayingId GameObject::PostEvent(uint32_t EventId, bool KeepsPosition)
{
    return m_Id != kAkInvalidGameObject ? TaskSound::GetInstance().PostEvent(EventId, m_Id, KeepsPosition) : kAkInvalidPlayingId;
}

} // namespace tp::sound
