#pragma once

#include <cstddef>
#include <cstdint>

#include "libtp/fnd/RelPtr.h"
#include "libtp/xon/Bxon.h"

namespace snow
{

/** @brief A place for the book, and how it gets there. 56 bytes, read in 0x140637680 and 0x140638750. The names of the fields are ours. */
struct BookLocation
{
    float m_LeastRate;    // the share of the way in 1/60 s: this one
    float m_GreatestRate; // up to this one
    float m_Near;         // when the way is so long
    float m_Far;          // or so long
    float m_Beside[3];    // from the player's waist: to the left, up, ahead. On the right side the other way round
    float m_Above[3];     // the same for the place over the player, when there is no room beside
    float m_Yaw;          // radians, how far it turns away from where the player looks
    float m_YawAbove;
    float m_LeastRigidRate; // with m_bIsRigid
    uint8_t m_bChecks;      // whether it changes sides for a wall, or for the picture
    uint8_t m_bIsRigid;     // goes to the place itself instead of after it
    uint8_t m_Filler[2];
};

static_assert(sizeof(BookLocation) == 56);

/** @brief The places for all that the player may be doing: a row of 308 bytes. Read in 0x140638D50 and 0x140639450. */
struct BookLocationSet
{
    static constexpr size_t kShootingModes = 4;

    tp::xon::hash_utf8_ptr m_Name;             // "default"
    uint8_t m_Unknown00[8];                    // 0 in all
    BookLocation m_ByShooting[kShootingModes]; // by the way the map is seen and played, which its script says: _SetShootingMode
    BookLocation m_Riding;
    uint8_t m_Unknown120[12]; // 0 in all
};

static_assert(sizeof(BookLocationSet) == 308);

/** @brief An effect at an actor. 160 bytes. Read in part in 0x1400DDE30: all of the book's stand at its own place, as large as they are. */
struct BookEffect
{
    uint32_t m_Unknown00;
    tp::fnd::RelPtr<char> m_Name;
    uint8_t m_Unknown08[152];
};

static_assert(sizeof(BookEffect) == 160);

/** @brief The payload of book_spec_app.bxon in param/xon/player_param. The type name and id are the file's. */
struct WhiteBookSpecPackage
{
    static constexpr uint32_t kTypeId = 0x81933FF4;

    float m_Radius;                          // of the room that it needs, metres
    tp::fnd::RelPtr<char> m_DefaultSet;      // "default"
    float m_IdleSeconds;                     // after which it does something by itself
    BookEffect m_Appears;                    // +0x00C
    BookEffect m_Vanishes;                   // +0x0AC
    BookEffect m_MagicBegins;                // +0x14C, none
    BookEffect m_MagicGoesOn;                // +0x1EC
    BookEffect m_FullSpellBegins;            // +0x28C, none
    BookEffect m_FullSpellGoesOn;            // +0x32C
    float m_ViewAngle;                       // +0x3CC, radians: is it in front of the player, seen from the camera?
    float m_Width;                           // +0x3D0, metres, and that
    float m_WidthInPicture;                  // +0x3D4, is at least so much of the picture's half width
    float m_MiddleOfPicture;                 // +0x3D8, and it is in so much of it round the player,
    float m_PlayerShare;                     // +0x3DC, who counts as so much nearer to the middle
    uint32_t m_SetCount;                     // +0x3E0
    tp::fnd::RelPtr<BookLocationSet> m_Sets; // by hash
    uint32_t m_IdleCount;                    // +0x3E8
    tp::fnd::RelPtr<tp::fnd::RelPtr<char>> m_IdleMotions;
};

static_assert(offsetof(WhiteBookSpecPackage, m_ViewAngle) == 0x3CC && offsetof(WhiteBookSpecPackage, m_IdleMotions) == 0x3EC);

} // namespace snow
