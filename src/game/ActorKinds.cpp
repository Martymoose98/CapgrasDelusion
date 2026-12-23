#include "game/ActorKinds.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <numbers>

const ActorKind* FindActorKind(std::string_view Model) noexcept
{
    static constexpr RunnerSpeeds kLeaderSpeeds = { 1.18f, 4.45f, std::numbers::pi_v<float> / 3.0f, 0.17453293f };
    static constexpr RunnerSpeeds kSmallSpeeds = { 2.5f, 10.0f, std::numbers::pi_v<float> * 235.0f / 180.0f, 0.17453293f };
    static constexpr RunnerSpeeds kPriestSpeeds = { 2.5f, 5.0f, std::numbers::pi_v<float>, 0.17453293f };
    static constexpr RunnerSpeeds kEagleSpeeds = { 5.0f, 13.5f, std::numbers::pi_v<float> / 6.0f, std::numbers::pi_v<float> / 3.0f };
    static constexpr RunnerSpeeds kGiantSpeeds = { 0.49f, 0.49f, std::numbers::pi_v<float> / 6.0f, 0.17453293f };
    static constexpr ActorKind kKinds[] = {
        { "EAGLE010", ActorMan::ClassNumber::Eagle, kEagleSpeeds },
        { "CAT010", ActorMan::ClassNumber::Animal, {} },
        { "MML010", ActorMan::ClassNumber::MachomanLeader, kLeaderSpeeds },
        { "MML011", ActorMan::ClassNumber::MachomanLeader, kLeaderSpeeds },
        { "MML020", ActorMan::ClassNumber::MachomanLeader, kLeaderSpeeds },
        { "SMS010", ActorMan::ClassNumber::SmallmanSword, kSmallSpeeds },
        { "SMS020", ActorMan::ClassNumber::SmallmanSword, kSmallSpeeds },
        { "SMG010", ActorMan::ClassNumber::SmallmanGrapple, kSmallSpeeds },
        { "SMG020", ActorMan::ClassNumber::SmallmanGrapple, kSmallSpeeds },
        { "SMA010", ActorMan::ClassNumber::SmallmanArcher, kSmallSpeeds },
        { "SMA020", ActorMan::ClassNumber::SmallmanArcher, kSmallSpeeds },
        { "SMM010", ActorMan::ClassNumber::SmallmanMagic, kSmallSpeeds },
        { "SMM020", ActorMan::ClassNumber::SmallmanMagic, kSmallSpeeds },
        { "GMC010", ActorMan::ClassNumber::GiantCycrops, kGiantSpeeds },
        { "FMP010", ActorMan::ClassNumber::Priest, kPriestSpeeds },
    };

    const auto IsSame = [Model](const ActorKind& Known)
    {
        return std::equal(Model.begin(), Model.end(), Known.m_Model.begin(), Known.m_Model.end(),
                          [](unsigned char First, unsigned char Second) { return toupper(First) == toupper(Second); });
    };
    const auto Found = std::find_if(std::begin(kKinds), std::end(kKinds), IsSame);

    return Found != std::end(kKinds) ? &*Found : nullptr;
}
