#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "game/ActorMovement.h"
#include "game/CActor.h"

/**
 * @brief Makes the actors of a map, takes them through every frame and lets go of them. The name is that of the original's markers
 * ("ActorMan.Execute"); there is one, at 0x142CA6E00. The player and the player's book are not among its actors: they belong to
 * snow::PlayableManager.
 */
class ActorMan
{
public:
    /** @brief The classes that 0x14018E750 (read) makes, by number. Enemies and people of the maps have numbers of their own elsewhere. */
    enum class ClassNumber : int32_t
    {
        Kaine = 2,      // CActorKaine; 3 to 5 are Emil and one more
        MachomanLeader = 12, // CActorMachomanLeader
        SmallmanSword = 17,  // CActorSmallmanSword
        SmallmanGrapple = 18, // CActorSmallmanGrapple
        SmallmanArcher = 19, // CActorSmallmanArcher
        SmallmanMagic = 20,  // CActorSmallmanMagic
        SmallmanSwordOther = 21, // the same as 17, with other models: LMM010 to LMM013
        GiantCycrops = 22,   // CActorGiantCycrops
        Priest = 26,         // CActorPriest
        Hansel = 41,         // CActorHansel, which are two
        HanselOther = 42,
        Gretel = 43,         // CActorGretel
        Eagle = 137,         // CActorEagle
        Animal = 142,        // CActorAnimal
        AnimalHasTwoSequencer = 143, // sheep
        Door = 146,     // CActorDoor
        CrateOfRobots = 153, // CActorCasketBox, all four
        CrateOfCastle = 154,
        CrateTall = 155,
        CrateSmall = 156,
        Event = 161,    // CActorEvent: a model that a script or an event places
        CADummy = 164,   // CActorCADummy: 0x14036F580 asks for it
        BlackHand = 183, // ActorBlackHand: 0x1405716F0 asks for it
        Box = 171,       // CActorBox
        BoxOfDesert = 172, // CActorBox2, which is the same but for one answer that nobody asks for here
        HumanNpc = 170, // CActorHumanNpc: what a person is whose model asks for nothing else (0x14014AE40)
    };

    static ActorMan& GetInstance(void);

    /**
     * @brief A new actor at a place; null for a class that is not built. 0x1401495E0 (read). It stays where it is put: who wants it on the
     * floor calls PlaceAt.
     */
    CActor* Create(ClassNumber Number, const tp::K_MATH::CMatrix& Place);

    /** @brief The actor is gone for everybody at once, and deleted some frames later, or now. 0x1400E2870 and 0x14014D780 (read). */
    void Remove(CActor& Actor, bool Now = false);

    /** @brief The actors that were removed a while ago. 0x14014D590 (read), at the start of a frame. */
    void DeleteRemoved(void);

    /** @brief At the end of a map. 0x14014C2A0 for each (read). */
    void DeleteAll(void) noexcept;

    /**
     * @brief The motions go on. 0x14014BB70, 0x14014BC30 and 0x14014BD90 (read), which spread it over the job threads and sort the actors
     * by their distance from the camera first.
     */
    void PrepareExecute(float Seconds);

    /** @brief The actors decide what to do; one that is done with everything is removed. 0x14014B490 (read). */
    void Execute(float Seconds);

    /**
     * @brief The models follow, then the actors go their way, round each other and against the level. 0x14014D890 (read). Not built: who is
     * near is remembered for the steering of those that keep a distance (0x140148C50, +0x14BC).
     */
    void Update(float Seconds);

    /** @brief The name is the marker's in CGameTask::Draw (0x14070CBD0). */
    void Draw(void);

    ActorMovement& GetMovement(void) noexcept { return m_Movement; }

    /** @brief Those that are there, the oldest first. */
    const std::vector<std::unique_ptr<CActor>>& GetActors(void) const noexcept { return m_Actors; }

    /** @brief Counts the frames, for what is not done in each of them. */
    uint32_t GetFrame(void) const noexcept { return m_Frame; }

private:
    static bool TakesPart(const CActor& Actor) noexcept;

    std::vector<std::unique_ptr<CActor>> m_Actors;  // +0x00
    ActorMovement m_Movement;                       // +0x66090 and its numbers
    uint32_t m_Frame = 0;                           // retail asks the game's clock: 0x144B1D358
    std::vector<std::unique_ptr<CActor>> m_Removed; // +0x66078
    uint32_t m_NextNumber = 0;                      // +0x67BA4
};
