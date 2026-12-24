#include "game/ActorRanges.h"

#include <utility>

#include "game/BattleSense.h"
#include "game/ScriptCallbacks.h"

ActorRanges& ActorRanges::GetInstance(void)
{
    static ActorRanges s_Instance;

    return s_Instance;
}

bool ActorRanges::Add(const CActor& Whose, const CActor& Other, const Limits& New)
{
    if (m_Pairs.size() >= kPairs)
    {
        return false;
    }

    m_Pairs.push_back({ Whose.GetHandle(), Other.GetHandle(), New });

    return true;
}

void ActorRanges::Remove(const CActor& Whose) noexcept
{
    std::erase_if(m_Pairs, [&Whose](const Pair& Known) { return Known.m_Whose == Whose.GetHandle(); });
}

bool ActorRanges::Look(Pair& Which)
{
    const CActor* const pWhose = CActor::Find(Which.m_Whose);
    const CActor* const pOther = CActor::Find(Which.m_Other);

    if (pWhose == nullptr || pOther == nullptr || !pWhose->IsAlive() || !pOther->IsAlive())
    {
        return false;
    }

    const float Distance = BattleSense::GetDistance(*pWhose, *pOther);

    for (size_t Index = 0; Index < Which.m_Limits.size(); ++Index)
    {
        const Limit& Next = Which.m_Limits[Index];

        if (Next.m_Distance < 0.0f)
        {
            continue;
        }

        const Side Now = Next.m_Distance < Distance ? Side::Outside : Side::Inside;
        const Side Before = std::exchange(Which.m_Sides[Index], Now);

        if (Before != Side::Unknown && Before != Now)
        {
            ScriptValues Arguments;
            Arguments.Add(static_cast<int32_t>(Now));
            ScriptCallbacks::GetInstance().Request(Next.m_Function.c_str(), &Arguments);
        }
    }

    return true;
}

void ActorRanges::Update(void)
{
    std::erase_if(m_Pairs, [](Pair& Next) { return !Look(Next); });
}
