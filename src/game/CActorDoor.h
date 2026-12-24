#pragma once

#include <cstdint>
#include <string_view>

#include "game/CActorModelBase.h"

namespace snow
{

class ActorPlayable;

} // namespace snow

/**
 * @brief A door of a map: opens by the player's hand or when somebody comes near, and tells the script about it. Class name from RTTI
 * (vtable 0x140B08C50). Not built: its sounds; and that a door which is told to open while it closes goes on from where it is.
 */
class CActorDoor final : public CActorModelBase
{
public:
    /** @brief What scripts tell it, by _ControlDoor and _SetLockDoor. */
    enum Message : int32_t
    {
        Message_Guard = 0x17,      // stays shut while an enemy of a group is in an area
        Message_Lock = 0x2A,       // 0 unlocks it
        Message_ClosesItself = 0x2B,
        Message_Show = 0x2C,
        Message_Open = 0x2D,       // any value but 0: at once, without its motion
        Message_Close = 0x2E,
    };

    /** @param Number by which the script knows it */
    explicit CActorDoor(int32_t Number = 0) noexcept : CActorModelBase(kChannels), m_Number(Number) {}

    void SetNumber(int32_t Number) noexcept { m_Number = Number; }

    /** @brief How it opens and from where, by the name of its model, which has to be there. 0x14010C9D0 (read). */
    void Prepare(std::string_view ModelName);

    bool IsOpen(void) const noexcept { return m_bIsOpen; }
    bool IsLocked(void) const noexcept { return m_bIsLocked; }

    /** @brief One leaf or two (+0x14D80), and on which side of it the player was at last: 1 in front of it, 0 behind. */
    bool HasTwoLeaves(void) const noexcept { return m_bHasTwoLeaves; }
    int32_t GetSide(void) const noexcept { return m_Side; }

    /** @brief Where the player has to stand on that side to lay the hand on it. 0x14010C0E0 (read). */
    tp::K_MATH::CMatrix GetStandPlace(int32_t Side) const noexcept;

    /** @brief The camera comes nearer for the next door that is opened by hand. _ReserveDoorCamera, 0x1406F1BA0 (read). */
    static void ReserveCamera(void) noexcept { s_bIsCameraReserved = true; }

    /** @brief The leaves move. 0x14010D700 (read). @param ByHand the player's motion goes along with it, and past its walls */
    void StartOpening(bool ByHand);

    /** @brief 47: 0x14005E910 (read). Its leaves are part of the level. */
    bool KeepsOthersOut(void) const noexcept override { return false; }

    /** @brief 0x14010D250 (read). */
    int32_t HandleMessage(const ActorMessage& Message) override;

protected:
    /** @brief 156: 0x14010C2D0 (read), without the enemies that keep it shut. */
    bool ExecuteThird(float Seconds) override;
    void OnRemove(void) override;

private:
    static constexpr int32_t kChannels = 1;

    /** @brief +0x44 of its row in the table at 0x1411010D0. */
    enum class Way : uint8_t
    {
        Near = 0,        // opens and closes by the player's distance
        Hand = 1,        // the player opens it, and it closes by itself
        HandAndNear = 2, // the player opens it, and it closes when the player is far away
    };

    /** @brief By a script, or by itself. 0x14010D530 (read). */
    void Open(bool AtOnce);

    /** @brief The player's hand is asked for. The rest of the same function. @return whether it comes */
    bool OpenByHand(snow::ActorPlayable& Player);
    void Close(bool AtOnce);

    /** @param Motion its place in the list of a door's motions */
    void PlayNumber(int32_t Motion, bool Loops, float BlendSeconds, float StartFrame = 0.0f);
    bool HasMotionEnded(void) noexcept;
    void OfferUse(void);

    /** @brief Whether somebody of its group stands in its area. The first part of 0x14010C2D0 (read). */
    bool IsKeptShut(void) const noexcept;
    void TellScript(const char* pFunction) const;

    /** @brief What the camera does while the player goes through. */
    enum class CameraStep : int32_t
    {
        None = 0,
        Waits = 1, // for the player's motion to come so far
        Turns = 2,
        IsNear = 3, // until the player has gone on, or looks back
    };

    /** @brief 0x14010DBE0 (read). */
    void UpdateCamera(const snow::ActorPlayable& Player, float Seconds);
    void EndCamera(void) noexcept;

    /** @brief 1 for somebody in front of it, 0 behind. 0x1400E0A10 (read), the other way round. */
    int32_t GetSideOf(const CActor& Other) const noexcept;

    int32_t m_Number;
    Way m_Way = Way::Hand;          // +0x14D84
    bool m_bHasTwoLeaves = false;   // +0x14D80
    bool m_bIsOpenByHand = false;   // ours
    bool m_bIsOpen = false;         // +0x14D8C
    int32_t m_Side = 0;             // +0x14D90
    bool m_bIsLocked = false;       // +0x14D94
    bool m_bIsKeptShut = false;     // +0x14D95
    int32_t m_GuardArea = kNoGuard; // +0x14DB8
    int32_t m_GuardGroup = 0;       // +0x14DC0, the script's number of those who keep it shut: enemies, and blocks that stand before it
    bool m_bClosesItself = true;    // +0x14D96
    bool m_bIsJustOpened = false;   // +0x14DD4, by hand
    bool m_bHasNoWalls = false;     // +0x14DCD, for the camera
    CameraStep m_CameraStep = CameraStep::None; // +0x14DD8
    float m_CameraSeconds = 0.0f;               // +0x14DDC
    tp::K_MATH::CVector m_CameraAhead;          // of +0x14DE0: where the player looked when it came near
    static bool s_bIsCameraReserved;            // 0x14512A530
    float m_Reach = 0.0f;           // +0x14D98, the same for both sides but for two doors
    float m_ShowDistance = 0.0f;    // +0x14DA0
    float m_CloseDistance = 0.0f;   // +0x14DA8
    float m_LeastPlayerFacing = 0.0f; // of the row: +0x64
    float m_LeastFacing = 0.0f;       // +0x68
    int32_t m_FramesToTell = kNothingToTell; // +0x14DC8, counts down when it has closed

    static constexpr int32_t kNothingToTell = -1;
    static constexpr int32_t kNoGuard = -1;
};
