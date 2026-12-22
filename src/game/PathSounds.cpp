#include "game/PathSounds.h"

#include <algorithm>

using tp::K_MATH::CVector;

void PathSound::Update(const PathGraph& Graph, const CVector& Listener)
{
    std::vector<PathGraph::Stretch> Nearest = Graph.FindNearest(m_Line, Listener, m_Emitters.size());

    const auto Place = [](Emitter& Target, const PathGraph::Stretch& Where)
    {
        Target.m_Stretch = Where.m_Points;

        if (Target.m_Sound)
        {
            CAudioMan::GetInstance().SetPosition(Target.m_Sound, Where.m_Nearest);
        }
        else
        {
            Target.m_Sound = CAudioMan::GetInstance().PlaySe(Target.m_Number, &Where.m_Nearest);
        }
    };

    // Whoever is on one of them already stays there; the others take what is left.
    std::vector<Emitter*> Free;

    for (Emitter& Entry : m_Emitters)
    {
        const auto IsHere = [&Entry](const PathGraph::Stretch& Where) { return Entry.m_Stretch == Where.m_Points; };
        const auto Found = std::find_if(Nearest.begin(), Nearest.end(), IsHere);

        if (Found != Nearest.end())
        {
            Place(Entry, *Found);
            Nearest.erase(Found);
        }
        else
        {
            Free.push_back(&Entry);
        }
    }

    for (size_t Index = 0; Index < std::min(Free.size(), Nearest.size()); ++Index)
    {
        Place(*Free[Index], Nearest[Index]);
    }
}

void PathSound::Stop(void)
{
    for (Emitter& Entry : m_Emitters)
    {
        CAudioMan::GetInstance().Stop(Entry.m_Sound, 0.0f);
        Entry = { Entry.m_Number, {}, {} };
    }
}
