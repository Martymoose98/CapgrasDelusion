#include "game/StateMessages.h"

#include <algorithm>
#include <iterator>

#include "game/CActorVehicle.h"

StateMessages& StateMessages::GetInstance(void)
{
    static StateMessages s_Instance;

    return s_Instance;
}

void StateMessages::Bring(const StateMessage& Message)
{
    auto* const pActor = dynamic_cast<CActorVehicle*>(CActor::Find(Message.m_To));

    if (pActor != nullptr && !pActor->IsDead())
    {
        pActor->HandleStateMessage(Message);
    }
}

void StateMessages::Send(int32_t Number, const CActor& From, const CActor& To, const void* pDetails, float Delay)
{
    if (Delay <= 0.0f)
    {
        Bring({ From.GetHandle(), To.GetHandle(), Number, Delay, pDetails });
    }
    else
    {
        m_Waiting.push_back({ From.GetHandle(), To.GetHandle(), Number, Delay, nullptr });
    }
}

void StateMessages::Update(float Seconds)
{
    for (StateMessage& Message : m_Waiting)
    {
        Message.m_Delay -= Seconds;
    }

    // One that is brought may send others, so they leave the list first.
    const auto IsDue = [](const StateMessage& Message) { return Message.m_Delay <= 0.0f; };
    std::vector<StateMessage> Due;
    std::copy_if(m_Waiting.begin(), m_Waiting.end(), std::back_inserter(Due), IsDue);
    std::erase_if(m_Waiting, IsDue);

    for (const StateMessage& Message : Due)
    {
        Bring(Message);
    }
}
