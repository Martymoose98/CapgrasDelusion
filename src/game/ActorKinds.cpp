#include "game/ActorKinds.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <numbers>

const ActorKind* FindActorKind(std::string_view Model) noexcept
{
    static constexpr RunnerSpeeds kLeaderSpeeds = { 1.18f, 4.45f, std::numbers::pi_v<float> / 3.0f, 0.17453293f };
    static constexpr ActorKind kKinds[] = {
        { "CAT010", ActorMan::ClassNumber::Animal, {} },
        { "MML010", ActorMan::ClassNumber::MachomanLeader, kLeaderSpeeds },
        { "MML011", ActorMan::ClassNumber::MachomanLeader, kLeaderSpeeds },
        { "MML020", ActorMan::ClassNumber::MachomanLeader, kLeaderSpeeds },
    };

    const auto IsSame = [Model](const ActorKind& Known)
    {
        return std::equal(Model.begin(), Model.end(), Known.m_Model.begin(), Known.m_Model.end(),
                          [](unsigned char First, unsigned char Second) { return toupper(First) == toupper(Second); });
    };
    const auto Found = std::find_if(std::begin(kKinds), std::end(kKinds), IsSame);

    return Found != std::end(kKinds) ? &*Found : nullptr;
}
