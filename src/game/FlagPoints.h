#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "game/TextDataMan.h"
#include "libtp/effect_lib/CEffectMan.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/math/KMath.h"
#include "libtp/res/ResourcePack.h"

/** @brief A record of point_table.ctf: a mail box where the game is saved, or a place from which the player can travel. */
struct FlagPoint
{
    static constexpr uint32_t kSavePoint = 0;
    static constexpr uint32_t kPort = 2;
    static constexpr uint32_t kWell = 3;

    int32_t m_Number;       // 13001 to 13018 for the mail boxes; a save file remembers it
    uint32_t m_Kind;        // kSavePoint, 1 to 3 for the menu of the boats, the others for a list
    uint32_t m_Unread08;    // 1 for the mail boxes
    int32_t m_NameText;     // of the texts that all maps share
    char m_Map[64];         // in small letters
    float m_Place[4];       // +0x50: of the box
    float m_PlayerPlace[4]; // +0x60: where the player stands when the game goes on
    float m_AngleDegrees;   // +0x70: how the player and the box are turned about the vertical axis
    uint8_t m_Unread74[44];
};

static_assert(sizeof(FlagPoint) == 0xA0);

/**
 * @brief The mail boxes and the places for travelling: param/struct2bin/point_table. The object is at 0x144360D70, without type
 * information; the name is from the scripts' commands. Only the mail boxes are built.
 */
class FlagPoints
{
public:
    /** @brief What the scripts call the first of the mail boxes' numbers divided by: 13001 and so on (0x140414AE0, read). */
    static constexpr int32_t kSavePointThousand = 13;

    static FlagPoints& GetInstance(void);

    /** @brief Asks for the table. 0x1403B0D60 (read). It stays until Finalize. */
    void LoadFiles(void);
    bool IsLoading(void) const noexcept { return m_Files && m_Files->IsLoading(); }

    /** @brief Reads the table once its file is there; before that no place is known. */
    void TakeFiles(void);

    /** @brief For a program without the game's files. */
    void SetPoints(std::span<const FlagPoint> Points);

    /** @brief A new map: none of them counts until its script says so. 0x1403B8290 and 0x1403B9780 (read). */
    void BeginMap(const std::string& MapName);

    /** @brief The map is over, and with it all that can be used there. 0x1403B91B0 (read). */
    void EndMap(void) noexcept;

    /** @brief What the scripts do with _SetActiveWarpPoint, also for the mail boxes. 0x1403B93E0 (read). */
    void SetActive(int32_t Number, bool IsActive);

    /** @brief The record of a number, or null. 0x1403B8F10 (read). */
    const FlagPoint* Find(int32_t Number) const noexcept;

    /** @brief Where the player stands when a game goes on from there. In 0x140414AE0 (read). */
    std::optional<tp::K_MATH::CMatrix> FindPlayerPlace(int32_t Number) const noexcept;

    /** @brief The place's name with the player's in it; empty if there is none. 0x1403B8F50 (read). */
    std::string GetName(int32_t Number, const CTextDataMan& Texts, const std::string& PlayerName) const;

    /** @brief The other places of the same kind that count now: where one can go to from there. 0x1403B8E60 and 0x1403B8ED0 (read). */
    std::vector<const FlagPoint*> FindOthers(int32_t Number) const;

    /**
     * @brief Whether one of this kind is on the map where the player is, whatever the scripts say. Retail compares with the names of all
     * maps that share a picture (0x1403B7E70 and 0x1403B8040, read); ours takes a map for the same one if only its part of the story is
     * another.
     */
    bool HasPlaceHere(uint32_t Kind) const noexcept;

    /** @brief The mail box that the player would use now, if there is one. */
    std::optional<int32_t> FindUsable(void) const noexcept;

    /** @brief For a moment none can be used: after one was. +0x6B960 of the player (0x1406CC420, read). */
    void Rest(void) noexcept;
    void Update(float DeltaSeconds) noexcept;

    void Finalize(void) noexcept;

private:
    struct Place
    {
        FlagPoint m_Point;
        bool m_bIsActive = false; // +0x08 of the pair
        bool m_bIsHere = false;   // +0x0C: on this map
        bool m_bIsNear = false;   // the same place, now or in another part of the story
        tp::effect_lib::CEffectHandle m_Glow;
    };

    void Show(Place& Shown);
    void Hide(Place& Hidden);

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
    std::vector<Place> m_Places;
    float m_RestSeconds = 0.0f;
};
