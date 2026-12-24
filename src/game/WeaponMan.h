#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include <optional>

#include "game/CItemDatabase.h"
#include "game/CActorWeapon.h"
#include "game/WeaponSpec.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief The weapons that the player carries, one of each kind, of which the chosen one is seen. In retail four CActorWeapon in a row at
 * 0x1443CF100 without type information; the name is ours. Which they are is in the save: GameSaveData::m_Weapon and m_WeaponsOfKinds.
 */
class WeaponMan
{
public:
    /** @brief The numbers of items from here on are weapons, with a hundred for each level. 0x1403B6830 and 0x1403B6880 (read). */
    static constexpr int32_t kFirstItem = 1000;
    static constexpr int32_t kItemsPerLevel = 100;

    /** @param Only a weapon that whoever carries it always has, whatever the save says; ours, for who is played instead of the player */
    explicit WeaponMan(std::optional<int32_t> Only = std::nullopt) noexcept : m_Only(Only) {}

    static WeaponMan& GetInstance(void);

    /** @brief The table of the weapons, which stays for good. */
    void LoadFiles(void);
    bool AreFilesLoading(void) const { return m_Files && m_Files->IsLoading(); }

    /** @brief The row of a weapon by its number, or null. 0x140408640 (read). */
    const snow::WeaponSpec* FindSpec(int32_t Weapon) const noexcept;

    /** @brief What the weapon that is chosen can do at the level that the save has for it; null for none. */
    const snow::WeaponStrength* FindChosenStrength(void) const noexcept;

    /** @brief How easily somebody with this power swings a weapon of this weight, 0 to 9. 0x1406B4A70 (read). */
    size_t GetSwingLevel(int32_t Power, int32_t Weight) const noexcept;

    /** @brief The number of the weapon that an item is, or -1; and the level that goes with it. */
    static int32_t GetWeaponOfItem(int32_t Item) noexcept;
    static int32_t GetLevelOfItem(int32_t Item) noexcept;

    /** @brief How often the smith has made it better, 0 also for one that nobody has. 0x140407590 (read). */
    static int32_t GetLevel(int32_t Weapon) noexcept;

    /**
     * @brief Any thing that can be had, also a weapon at one of its levels, whose record is made of its spec. 0x1403B5C20 and 0x1403B6C22
     * (read).
     */
    std::optional<ItemRecord> FindThing(int32_t Item) const;

    /** @brief The weapon that is chosen: Kaine has none but her own. 0x1403BBF60 (read). */
    static int32_t GetChosen(void) noexcept;

    /** @brief The one that these are about: the chosen one, or the only one. */
    int32_t GetCarried(void) const noexcept { return m_Only.value_or(GetChosen()); }

    /** @brief The number of Kaine's own. */
    static constexpr int32_t kKaineWeapon = 14;

    /** @brief The player takes another weapon; its model is asked for if need be. 0x1403AFAD0 and 0x1403AF9E0 (read). */
    void Choose(int32_t Weapon);

    /** @brief The models of the weapons that the save has. 0x1403C0AA0 (read). */
    void Load(void);
    bool IsLoading(void) const noexcept;

    /** @brief The one that is chosen, or null as long as its model is not there. 0x1403C08D0 (read). */
    CActorWeapon* GetCurrent(void) noexcept;

    /**
     * @brief All of them to where the player has them. Of those only the chosen one is seen, and that too only if IsShown. 0x1403C11B0 and
     * 0x1403C1160 (read).
     */
    void Place(const tp::K_MATH::CMatrix& Matrix, bool IsShown) noexcept;

    /** @brief Its straps are hung up anew, and put to where they rest. +0x53694 and +0x53695, which 0x1403C11B0 hands on (read). */
    void RequestReset(bool AtRest) noexcept;

    void PrepareExecute(float Seconds);
    void Execute(float Seconds);

    /** @param Dither how much is seen of whom they belong to: 0x1403C0F30 (read) */
    void UpdateModel(float Seconds, float Dither);
    void Draw(void);

    /** @brief Without the models, for the end of a map. 0x1403C0630 (read). */
    void Unload(void) noexcept;

    /** @brief Lets go of everything, before the PACKs themselves go. Ours. */
    void Finalize(void) noexcept;

private:
    static constexpr size_t kKinds = 3; // and a fourth place in retail, for the one weapon of the first Nier: the same model once more

    struct Slot
    {
        int32_t m_Weapon = -1;
        int32_t m_Level = -1;
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack; // +0x14D80
        bool m_bIsNew = false;                               // the actor does not have this model yet
        std::unique_ptr<CActorWeapon> m_Actor;
    };

    void Ask(int32_t Weapon);
    void SetModels(void);

    std::optional<int32_t> m_Only;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
    std::array<Slot, kKinds> m_Slots;
};
