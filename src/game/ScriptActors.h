#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "game/ActorMan.h"
#include "game/CStateLive.h"
#include "game/CActor.h"
#include "game/ViewCone.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

class CActorHumanNpc;
class CActorModelBase;
class CActorPartner;

/**
 * @brief The people, animals and enemies that scripts bring into a map: loads their models and puts them where the script says. In retail
 * this is a part of CScriptMan and of a few functions beside it (0x140424FB0 to 0x140426990); the name is ours.
 *
 * Built so far: they stand there with their model and their motion, and people can be spoken to. Animals and enemies are CActorEvent here,
 * where retail has a class for each kind; what anybody does by themselves is not built.
 */
class ScriptActors
{
public:
    /** @brief The four sheets that name somebody: two of the map, by row or number, and the two of all maps behind them. */
    enum class Kind : uint8_t
    {
        Unique, // people with a number of their own, "unique_npc_base"
        Common, // "npc" and "common_npc_base": animals mostly
        Enemy,  // "enemy" and "enemy_base"
    };

    static constexpr int32_t kPlayer = -1; // of the numbers by which scripts ask for somebody
    static constexpr int32_t kNone = -1;   // of both kinds of numbers, for an actor without one

    static ScriptActors& GetInstance(void);

    /** @brief Asks for a model by its name, once. 0x140418060 and 0x1403F8060 (read). */
    void LoadModel(std::string_view Name);

    /** @brief Asks for the models of all that the map's table names. 0x14041B8D0 (read). */
    void LoadModelsOfTable(void);
    bool IsLoading(void) const noexcept;

    /**
     * @brief Somebody new at a place. 0x1404264A0, 0x140426050 and 0x140425A00 (read).
     * @param Number of a person: their own; else the number in the first column of the map's sheet
     * @param Id by which the script speaks of them from then on; several may have the same
     * @return null if the tables do not know the number, or the model is not there.
     */
    CActorModelBase* Put(Kind What, int32_t Number, int32_t Id, const tp::K_MATH::CMatrix& Place);

    /**
     * @brief A group of enemies out of the map's table. Its number is also the one by which the script speaks of all of them.
     * 0x140425BA0 (read).
     * @param Fades each takes shape little by little
     * @param Seconds so long it takes until the last one of a line of the table has come
     */
    void PutGroup(int32_t Group, bool Fades, float Seconds);

    /** @brief A thing with this model. 0x1406F0DD0 with 0x140147640 (read). */
    CActorModelBase* PutThing(std::string_view Name, int32_t Id, const tp::K_MATH::CMatrix& Place);

    /** @brief An actor with a model that was asked for; null if it is not there. 0x14041F1F0 (read). The scripts cannot find it yet. */
    CActorModelBase* Make(std::string_view Name, ActorMan::ClassNumber Class, const tp::K_MATH::CMatrix& Place) const;

    /** @brief From now on the script knows them by this number, too. 0x140148A80 (read). */
    void Add(const CActor& Actor, int32_t Id, int32_t Unique = kNone);

    /** @brief Another number for somebody, whether they had one or not. 0x1400E3880 (read). */
    void SetId(const CActor& Actor, int32_t Id);

    /** @brief A person by their number, or the player. 0x140419730 (read). Null if they are not there. */
    CActor* FindUnique(int32_t Number) const noexcept;

    /** @brief The same, but only somebody who can be spoken to. */
    CActorHumanNpc* FindPerson(int32_t Number) const noexcept;

    /** @brief One who goes along with the player: CompanionMan::Who. */
    CActorPartner* FindPartner(int32_t Number) const noexcept;

    /** @brief What the two who go along carry as such a number: 0x1401426C0 and 0x14017C000 (read). Only she is built. */
    static constexpr int32_t kIdOfKaine = 1022;

    /** @brief The number by which the script speaks of somebody, or kNone, also for who has died. +0x13E0 of the actor. */
    int32_t GetId(const CActor& Actor) const noexcept;

    /** @brief One of those with this number of the script's. 0x14014B660 (read). */
    CActor* Find(int32_t Id, size_t Index = 0) const noexcept;

    /**
     * @brief A person does something for the script. 0x140705350 (read), for people; the player and others are not built.
     * @param Motion its name, or only what stands behind the model in it
     * @param Count how often; 0 for without an end, less for once, and then the last pose stays (inferred from the scripts)
     * @param pFunction of the script, called when it is over; may be empty
     * @return whether there is such a person.
     */
    bool PlayMotion(int32_t Number, std::string_view Motion, int32_t Count, const char* pFunction);

    /**
     * @brief Those with this number of the script's get the numbers of another row of the map's sheet. What life they have stays, but it is
     * no more than the new one. 0x140424DC0 (read).
     */
    void ChangeNumbers(int32_t Id, int32_t Number);

    /**
     * @brief How many with this number of the script's are left: 0x1406E9C30 (read) and the scripts that wait for the end of a group. Who
     * has died does not count any more, though they may still lie there.
     */
    int32_t Count(int32_t Id) const noexcept;

    /**
     * @brief Somebody does not count any more, and the script does not find them. 0x14014C9F0 (read), which retail's enemies call when
     * they have lost their last life (0x1401990B0).
     */
    void Forget(const CActor& Actor) noexcept;

    /** @brief A motion for all with this number of the script's. */
    void PlayThingMotion(int32_t Id, std::string_view Motion, bool Loops);

    /** @brief All of them go. 0x14014C1C0 (read). */
    void Remove(int32_t Id);

    void Clear(void) noexcept;

private:
    struct Model
    {
        std::string m_Name;                                  // as the tables have it
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack; // null if there is no such file
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Program; // only animals have one
    };

    struct Placed
    {
        CActor::Handle m_Actor;
        int32_t m_Unique = kNone;
        int32_t m_Id = kNone;
    };

    /** @brief What the tables say about somebody. */
    struct Entry
    {
        std::string_view m_Name;   // of the model
        std::string_view m_Motion; // in which they stand
        std::string_view m_TalkMotion;
        ViewCone m_InnerView;
        ViewCone m_OuterView;
        float m_TalkDistance = 0.0f;
        bool m_bTurnsToTalk = true;
        int32_t m_Parts = 0; // which of several parts of a kind their model shows
        LifePlan m_Plan;
    };

    Entry FindEntry(Kind What, int32_t Number) const noexcept;
    const Model* FindModel(std::string_view Name) const noexcept;

    std::vector<Model> m_Models;
    std::vector<Placed> m_Placed;
};
