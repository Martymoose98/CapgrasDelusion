#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "capgras/ByteRange.h"
#include "game/ActorPlayable.h"
#include "game/ActorWhiteBook.h"
#include "game/BattleStatus.h"
#include "game/MagicSpec.h"
#include "game/PlayerSpec.h"
#include "game/StatusSpec.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/xon/Bxon.h"

class CPlayerParam;
class WeaponMan;

namespace snow
{

/** @brief Who can be played, and as what. A row of player_seed_app.bxon in param/xon/player_param, read in 0x14063BD40 and 0x14063BEE0. */
struct PlayerSeed
{
    static constexpr uint32_t kClothes = 5;
    static constexpr uint8_t kBoy = 0; // m_Number of the first Nier: 0x1403B0C50 (read)
    static constexpr uint8_t kKaine = 4;

    tp::xon::hash_utf8_ptr m_Name;            // "nierB", "nierT", "nierY", "nierF" or "kaineE"
    uint32_t m_Unknown08[2];                  // 0
    tp::fnd::RelPtr<char> m_Models[kClothes]; // +0x10, "nier014"; empty: the first
    tp::fnd::RelPtr<char> m_Book;             // +0x24, the model of the book that flies along
    tp::fnd::RelPtr<char> m_Voice;            // +0x28, "nier011" or "kaine": the switch "chr" of the sound engine
    tp::fnd::RelPtr<char> m_Setup;            // +0x2C, its PlayerSetup in player_spec_app.bxon: "PlayerBoy"
    uint8_t m_Number;                         // +0x30, 0 to 4: the order in which the actions list the five
    uint8_t m_Filler[3];
    uint32_t m_ActionCount;                   // +0x34, and the files with its actions, in param/action. The last one wins.
    tp::fnd::RelPtr<tp::fnd::RelPtr<char>> m_ActionFiles;
};

static_assert(sizeof(PlayerSeed) == 60);

/** @brief The payload of player_seed_app.bxon. The type name and id are the file's. */
struct PlayerSeedPackage
{
    static constexpr uint32_t kTypeId = 0xBDA723B6;

    uint32_t m_Count;
    tp::fnd::RelPtr<PlayerSeed> m_Seeds; // by hash
};

/**
 * @brief Makes the player and takes it through every frame, apart from the other actors. Class name and singleton from RTTI (vtable
 * 0x140AC6588). Not built: the companions.
 */
class PlayableManager
{
public:
    /** @brief The files of somebody who can be played. Ours. */
    struct Packs
    {
        std::string m_Name;
        uint32_t m_Clothes = 0;
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Model;
        std::vector<tp::fnd::SharedHandle<tp::res::ResourcePack>> m_Actions;

        bool IsLoading(void) const noexcept;
    };

    /** @brief 0x140086870 (read). */
    static PlayableManager& GetInstance(void);

    /** @brief Who is to be played from the next map on. Retail asks the save (0x1403B0440 and 0x1403B04A0). */
    void Choose(std::string Name, uint32_t Clothes);

    /** @brief The table of the seeds. */
    void LoadFiles(void);
    bool AreFilesLoading(void) const noexcept { return m_Files && m_Files->IsLoading(); }

    /** @brief Asks for the model, once the files are there. False for a name that is not in them. Part of 0x14070F8A0 (read). */
    bool LoadPlayer(void);
    bool IsLoading(void) const noexcept;

    /** @brief Asks for the files of one of the five; without a model if there is nobody of that name. A part of LoadPlayer. */
    Packs LoadPacks(const char* Name, uint32_t Clothes) const;

    /** @brief An actor out of them, or null. The part of 0x14063BD40 (read) that is the same for everybody. */
    std::unique_ptr<ActorPlayable> MakeActor(const Packs& Files, WeaponMan& Weapons, CPlayerParam& Numbers) const;

    /** @brief Somebody else is played from now on, until this is called again with the one before. Ours. @return who was played */
    std::unique_ptr<ActorPlayable> Exchange(std::unique_ptr<ActorPlayable> pOther) noexcept;

    /** @brief 0x14063BD40 (read). */
    bool CreatePlayer(void);
    void RemovePlayer(void) noexcept;

    /** @brief 0x14063C440 (read). Null until a map has started. */
    ActorPlayable* GetPlayer(void) const noexcept { return m_Player.get(); }

    /** @brief Whether the player goes on while all others are held. +0x110C, for scripts (0x1406FF760, read). */
    void SetIgnoresPause(bool Value) noexcept { m_bIgnoresPause = Value; }
    bool IgnoresPause(void) const noexcept { return m_bIgnoresPause; }

    /** @brief 0x14063C560 (read): the book that flies along, also while it is not to be seen. Null if its model is not there. */
    ActorWhiteBook* GetBook(void) const noexcept { return m_Book.get(); }

    /** @brief The player is where the map begins, and the book beside it. Part of 0x14063CD50 (read). */
    void Begin(void);

    /** @brief The row for a name, or null. 0x14063C650 (read). */
    const PlayerSeed* FindSeed(const char* Name) const noexcept;

    /** @brief The numbers it moves by, or null. Part of 0x1406CCE20 (read). */
    const RunnerSpec* FindRunnerSpec(const PlayerSeed& Seed) const noexcept;

    /** @brief How it takes hits, or null. The same part of it. */
    const TargetSpec* FindTargetSpec(const PlayerSeed& Seed) const noexcept;
    const DamageSpec* FindDamageSpec(const PlayerSeed& Seed) const noexcept;

    /** @brief The numbers of its levels, or null. 0x14063C8E0 (read). */
    const StatusSpec* FindStatusSpec(const PlayerSeed& Seed) const noexcept;

    /** @brief The places on a player for weapons and more, those of its clothes first; null for none. Part of 0x1406CCE20 (read). */
    std::array<const PlayerParts*, 2> FindParts(const PlayerSeed& Seed, uint32_t Clothes) const noexcept;

    /** @brief What its face can do, or null. In 0x1406D06F0 (read). */
    const FaceSpec* FindFace(const PlayerSeed& Seed) const noexcept;

    /** @brief What the sound engine calls the clothes, or null. Part of 0x1406CCE20 (read). */
    const char* FindSoundOfClothes(const PlayerSeed& Seed, uint32_t Clothes) const noexcept;

    /** @brief What is the same for all players, and when there is a fight; null without the files. 0x14063D160 (read). */
    const PlayerCommonSpec* FindCommonSpec(void) const noexcept;
    const BattleStatusSetting* FindBattleSetting(void) const noexcept;

    /** @brief The numbers of the magics; null without the file. +0x1138. */
    const MagicSpecPackage* FindMagicSpec(void) const noexcept;

    /** @brief A hand of the book; retail has the files among those of every map (inferred). In 0x1405716F0. */
    const tp::fnd::SharedHandle<tp::res::ResourcePack>& GetHandModel(bool IsRight) const noexcept { return m_HandModels[IsRight ? 1 : 0]; }

    /** @brief The option that makes a long run a dash, for whoever is played. */
    void SetDashesByItself(bool Value) noexcept;

    /**
     * @brief Ours, and off by itself: the player also strikes people, and the animals that count as such. The one is the setting of the
     * options, the other for a whole run, whatever they say.
     */
    void SetStrikesAll(bool Value) noexcept { m_bStrikesAll = Value; }
    void SetAlwaysStrikesAll(bool Value) noexcept { m_bAlwaysStrikesAll = Value; }
    bool DoesStrikeAll(void) const noexcept { return m_bStrikesAll || m_bAlwaysStrikesAll; }

    /** @brief What the hands ask of whoever is played, from now on. */
    void SetInput(const PlayerInput& Input, float Seconds) noexcept;

    /** @brief 0x14063C120 (read), "PlayableManager::Update": the motion goes on, and the player decides. */
    void Update(float Seconds);

    /** @brief 0x14063D500 (read), "PlayerMan.Update": the model follows. */
    void UpdateModel(float Seconds);

    void Draw(void);

    /**
     * @brief Somebody carries the player's weapon who plays them in a scene of the story; null: the player does. +0x115C, 0x14063D130
     * (read).
     * @param GoesOver in the last cut
     */
    void SetWeaponCarrier(const CActorModelBase* pActor, bool GoesOver) noexcept;

    /** @brief Whether the scene shows the weapon. 0x1403C1130 (read), on the weapons themselves. */
    void SetWeaponShownByScene(bool Value) noexcept { m_bShowsWeaponInScene = Value; }

    /** @brief _SetWeaponPositionInEvent: in the hand, or on the back. +0x14D89 of the weapons in retail. */
    void SetWeaponInHandInScenes(bool Value) noexcept { m_bHasWeaponInHandInScenes = Value; }

    /** @brief Lets go of everything, before the PACKs themselves go. Ours. */
    void Finalize(void) noexcept;

private:
    void CreateBook(void); // 0x14063BEE0 (read)
    void PlaceWeapon(void); // 0x14063D700 (read)

    /** @brief The rows that belong together. */
    const PlayerSetup* FindSetup(const PlayerSeed& Seed, const PlayerSpecPackage*& pPackage, capgras::ByteRange& Bytes) const noexcept;

    /** @brief The payload of a file of the param PACK, with the bytes that it has to lie in. */
    template <typename T>
    const T* FindPayload(const char* File, capgras::ByteRange& Bytes) const noexcept;

    Packs m_Packs = { .m_Name = "nierB" }; // whom the first village knows
    bool m_bDashesByItself = false; // until SystemSettings has the save's
    bool m_bStrikesAll = false;
    bool m_bAlwaysStrikesAll = false;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_BookModel;
    std::array<tp::fnd::SharedHandle<tp::res::ResourcePack>, 2> m_HandModels; // a left one and a right one
    std::unique_ptr<ActorPlayable> m_Player; // +0x10B0
    std::unique_ptr<ActorWhiteBook> m_Book;  // +0x10B8
    bool m_bIgnoresPause = false;
    CActor::Handle m_WeaponCarrier;          // +0x115C
    bool m_bWeaponGoesOver = false;
    bool m_bShowsWeaponInScene = true;
    bool m_bHasWeaponInHandInScenes = false;
};

} // namespace snow
