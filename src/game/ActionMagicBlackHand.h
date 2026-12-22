#pragma once

#include <vector>

#include "game/ActionMagic.h"
#include "game/ActorBlackHand.h"

namespace snow
{

/**
 * @brief The dark hand: one comes out of the book when it is held, and one more with each step. Let go, they join, and what has become of
 * them strikes where the action of the player says. Class name from RTTI (vtable 0x140C1A118).
 */
class ActionMagicBlackHand final : public ActionMagicBase
{
public:
    static constexpr Wish kWish = static_cast<Wish>(static_cast<int32_t>(Wish::FirstMagic) + 2);

    explicit ActionMagicBlackHand(ActorPlayable& Player) noexcept : ActionMagicBase(Player, kWish) {}

    bool Begin(void) override;                             // 0x140572280 (read)
    void End(void) override;                               // 0x1405716B0 (read)
    void LastUpdate(void) override;                        // 0x140571D40 (read)
    void Update(float Seconds) override;                   // 0x140571950 with 0x140571AA0 and 0x140572390 (read)
    void SetState(State Next) override;                    // 0x1405713F0 (read)
    void OnStep(bool IsLast) override;                     // 0x1405719A0 (read)
    void OnMessage(uint8_t Message, float Value) override; // 0x1405719F0 (read)
    void OnInterrupt(void) override;                       // 0x140571310 (read)
    void OnJoin(const command::JoinHands& How) override;   // 0x1405719F0 (read), message 142
    void OnStrike(const command::StrikeWithHand& How) override; // and 143

    /** @brief How far the book has to rise so that a hand does not go into the floor. In 0x1405724A0 (read). */
    static float GetRise(const BlackHandSpec::Size& Size, float BookHeight, float FloorHeight) noexcept;

private:
    enum class Order : int32_t
    {
        None = 0,
        Join = 1,
        Strike = 2,
    };

    static ActorBlackHand* Find(const CActor::Handle& Which) noexcept { return dynamic_cast<ActorBlackHand*>(CActor::Find(Which)); }

    void AddHand(void);     // 0x1405716F0 (read)
    void CancelHands(void); // 0x140571390 (read)
    void DropHands(void);   // 0x140571880 (read)
    void LeaveHands(void);  // 0x140572300 (read): from now on they go on by themselves
    void FollowBook(void);  // in 0x140571AA0
    void PlaceBook(void);   // 0x140572100 (read)
    void ChooseRise(void);  // 0x1405724A0 (read)
    void JoinNext(void);    // in 0x140571D40
    void StrikeNow(void);   // in 0x140571D40

    const BlackHandSpec* m_pSpec = nullptr;                  // +0xB0
    const BlackHandSpec::Size* m_pSize = nullptr;            // +0x108
    const command::JoinHands* m_pJoin = nullptr;             // +0xF0
    const command::StrikeWithHand* m_pStrike = nullptr;      // +0xF8
    Order m_Order = Order::None;                             // +0xE8
    int32_t m_JoinedCount = 0;                               // +0x100
    bool m_bIsRight = false;                                 // +0x20
    bool m_bHasJoined = false;                               // +0x104
    bool m_bHasStruck = false;                               // +0x105
    tp::mot::CDampNo<float> m_Rise{ 0.3f };                  // +0x110
    std::vector<CActor::Handle> m_Hands;                     // +0x138, the first one first
};

} // namespace snow
