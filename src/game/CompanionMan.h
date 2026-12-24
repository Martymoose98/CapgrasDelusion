#pragma once

#include <cstdint>

#include "game/CActorPartner.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief Who can go along with the player, and whether they do. The class is ours: in retail they are two objects that are there from the
 * start of the program to its end (CActorKaine at 0x142C90E40, CActorSnow at 0x142D17930), and CGameTask looks after them. Not built: Emil.
 */
class CompanionMan
{
public:
    /** @brief The numbers by which scripts ask for them. 0x140419730 (read). */
    enum class Who : int32_t
    {
        Kaine = -2,
        Emil = -3,
    };

    static CompanionMan& GetInstance(void);

    /** @brief Asks for their models. A part of 0x140711270 (read), but for the clothes of her that a player can choose. */
    void Load(void);
    bool IsLoading(void) const noexcept { return m_Model && m_Model->IsLoading(); }

    /** @brief They are in the map, if they were there before, with the player. Parts of 0x14070F310 and 0x14070FDE0 (read). */
    void BeginMap(const CActor& Player);

    /** @brief Remembers who was there, before the map lets go of its actors. */
    void EndMap(void) noexcept;

    /** @brief Null outside of a map, and for one who is not built. */
    CActorPartner* Find(Who Which) const noexcept;

    /** @brief 35: 0x1401432A0 (read). Who is not present is not to be seen and does nothing. */
    void SetPresent(Who Which, bool Value) noexcept;
    bool IsPresent(Who Which) const noexcept { return Which == Who::Kaine && m_bIsKainePresent; }

    /** @brief While the hands move her, the one who goes along by herself is not to be seen. Ours. */
    void SetKainePlayed(bool Value) noexcept;

    void Finalize(void) noexcept;

private:
    void Show(void) noexcept;

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Model;
    CActor::Handle m_Kaine;
    bool m_bIsKainePresent = false; // +0x15120 of her
    bool m_bIsKainePlayed = false;
};
