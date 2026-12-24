#pragma once

#include <optional>
#include <string>

#include "game/ActorSnowModel.h"
#include "game/BookSpec.h"
#include "libtp/mot/Damping.h"

namespace snow
{

/**
 * @brief The book that flies along: Grimoire Weiss, or the black one in the prologue. Class name from RTTI (vtable 0x140C7EA48, 304
 * functions; made by 0x140636F40). It keeps to a place beside the player, on whichever side there is room, and turns where the player
 * turns. Not built: spells that put it somewhere else, and the flight of a book that cannot any more (0x14063B600).
 */
class ActorWhiteBook : public ActorSnowModel
{
public:
    /** @brief What it does. +0x15040. */
    enum class Mode : int32_t
    {
        New = 0,
        Placed = 1, // from the next frame on it follows, from where it has to be
        Follows = 2,
        Magic = 3,
        Open = 4,
        Acts = 5, // an action of the player's leads it: BookForceChaseParam
        Totters = 6,
        Away = 7,
    };

    /** @brief Where it is to the player. +0x15344. */
    enum class Side : uint8_t
    {
        Left = 0,
        Right = 1,
        Above = 2,
        Nearer = 0xFF, // left or right, whichever is nearer
    };

    /** @brief 0x140636F40 (read). */
    ActorWhiteBook(void);

    /** @brief The numbers, which have to stay. In retail the manager has them, at +0x1130. */
    void SetSpec(const WhiteBookSpecPackage* pSpec) noexcept { m_pSpec = pSpec; }

    /** @brief 261, when its model is there: 0x140639270 (read). */
    void OnModelSet(void);

    /** @brief Whom it goes with, from the start of a map on. Part of 0x14063CD50 (read). */
    void Follow(const CActor& Owner);

    /**
     * @brief Whether it is here at all: the player has it, and is seen. In a scene of the story it is not, for that brings a book of its
     * own, unless a cut asks for this one. 36: 0x140639000 (read).
     */
    bool IsPresent(void) const noexcept;

    /** @brief A script decides that, whatever the player has; or no longer. WithEffect: it comes and goes with light. +0x1523C, +0x15240.
     */
    void ForcePresence(std::optional<bool> Value, bool WithEffect) noexcept;

    /**
     * @brief It flies beside somebody of a scene, from now on and at once, as long as the cut goes on. 0x14063B040 (read).
     * @param pWho null: beside whoever is played
     */
    void ShowInScene(const CActor* pWho, Side Where, bool WithEffect);

    /** @brief Whether it is there while a scene runs. 0x14063B1A0, and 0x140638080 when a cut begins (read). */
    void SetInScene(bool Value) noexcept;

    /** @brief 0x1406378B0 (read). With an effect: of coming, of going, or of the full spell. */
    void SetMode(Mode Next, bool WithEffect);
    Mode GetMode(void) const noexcept { return m_Mode; }

    /** @brief Closed, and after the player again. 0x14063B460 (read). */
    void ReturnToPlayer(void);

    /** @brief 0x14063B4D0 (read). It may still change it for a wall. */
    void SetSide(Side Value) noexcept { m_Side = Value; }

    /** @brief The side of now, which an action of the player's may have chosen. 0x140638E20 (read). */
    Side GetSide(void) const noexcept { return m_SideOfAction.value_or(m_Side); }
    void SetSideOfAction(std::optional<Side> Value) noexcept { m_SideOfAction = Value; }

    /** @brief Whether it stays on its side. +0x15201. */
    void SetKeepsSide(bool Value) noexcept { m_bKeepsSide = Value; }

    /** @brief Another set of places, by its name; none for the usual one. 0x14063B4E0 (read). */
    void ChooseSet(const char* Name) noexcept;

    /**
     * @brief While a magic goes on, the book has other places, and they go by where that aims instead of where the body looks. 0x14063B3C0
     * and 0x14063B2F0 (read); until ReturnToPlayer.
     * @param Direction how the places lie, up and down too; none: where the body looks
     * @param Look where the book looks up or down to, on its place; none: level
     * @param Offset along the axes of the player
     */
    void SetPlaceOfMagic(const char* SetName,
                         const tp::K_MATH::CVector& Direction,
                         const tp::K_MATH::CVector& Look = {},
                         const tp::K_MATH::CVector& Offset = {}) noexcept;

    /** @brief 0x1406BBF10 (read): one of BookLocationSet::m_ByShooting. */
    void SetShootingMode(uint8_t Mode) noexcept { m_ShootingMode = Mode; }

    /** @brief What an action asks for: a place, and a turn to go with it. Null for no longer. 0x140678700 and 0x140678AB0 (read). */
    void Lead(const BookLocation* pPlace, const tp::K_MATH::CVector& Angles);

    /**
     * @brief Along these axes, and not along others, it goes with its place; a factor for each. 0x140678480 (read).
     * @param Axes how the three lie
     */
    void LimitWay(const tp::K_MATH::CMatrix& Axes, const tp::K_MATH::CVector& Rates) noexcept;
    void EndLimit(void) noexcept { m_WayRates = { 1.0f, 1.0f, 1.0f }; }

    /**
     * @brief The next time it comes it is there, and glides to the player from there. _SetWhiteBookNextVisibleParam, 0x140706930 (read).
     * +0x15204 and +0x15208. Forgotten when it goes away once more.
     */
    void AppearFrom(const tp::K_MATH::CMatrix& Place) noexcept { m_AppearsFrom = Place; }

    /** @brief Where it should be. +0x15244. */
    const tp::K_MATH::CMatrix& GetPlace(void) const noexcept { return m_Place; }

    /** @brief The height at which it would be without the offset of a magic. In +0x15274. */
    float GetHeightOfPlace(void) const noexcept { return m_HeightOfPlace; }

    /** @brief Whether the player stands about, so that it may do something by itself. 0x140639120 (read), but for what is not built. */
    void SetMayIdle(bool Value) noexcept { m_bMayIdle = Value; }

    /** @brief 203: its middle; 0x140622280 asks for that of the book. */
    tp::K_MATH::CVector GetLookPlace(void) const noexcept override;

    /** @brief 241: always. */
    bool HasRimLight(void) const noexcept override { return true; }

    /** @brief 150: 0x14018FC00 with 0x14063ACA0 (read). */
    void PrepareExecute(float Seconds) override;

    /** @brief 158: 0x14063B720 (read). */
    void UpdateModel(float Seconds) override;

    bool CollidesWithLevel(void) const noexcept override { return false; }

protected:
    /** @brief 156: 0x140639220 with 0x14063AD30 (read). */
    bool ExecuteSecond(float Seconds) override;

    /** @brief Whether there is room at Place, and nothing on the way from Waist. 0x1406377C0 (read). */
    virtual bool IsFree(const tp::K_MATH::CVector& Waist, const tp::K_MATH::CVector& Place) const;

    /** @brief Whether it would be between the camera and the player there, in the middle of the picture. 0x140637CE0 (read). */
    virtual bool IsInTheWay(const tp::K_MATH::CVector& Waist, const tp::K_MATH::CVector& Place) const noexcept;

private:
    /** @brief The middle of a frame: 303, 0x140639450 (read). */
    void Fly(float Seconds);

    /** @brief The player's waist with the player's axes. 0x140638EA0 (read). */
    tp::K_MATH::CMatrix GetBase(const CActor& Owner) const noexcept;

    /** @brief Whom it goes with in this frame: whoever the scene says while one runs. */
    const CActor* FindOwner(void) const noexcept;

    /** @brief 0x140637680 (read): from there to a side. Not built: a player who pushes a box, or carries something. */
    tp::K_MATH::CVector GetWayTo(const BookLocation& Location, Side Where) const noexcept;
    const BookLocationSet* FindSet(const char* Name) const noexcept;
    const BookLocation* FindLocation(void) const noexcept;

    /** @brief The inner part of 0x140639450: which side to change to. */
    Side ChooseSide(const tp::K_MATH::CMatrix& Base, const BookLocation& Location, Side Now) const;

    /** @brief 0x140638750 (read). SwingingPlace: where it should be on its way round the player. */
    void GoAfterPlace(const BookLocation& Location, const tp::K_MATH::CVector& SwingingPlace, float Seconds) noexcept;

    void Turn(const BookLocation& Location, float Seconds) noexcept; // 0x1406380D0 (read)
    void Appear(void);                                               // 0x140638B20 (read)
    void IdleAbout(float Seconds);                                   // 0x14063B780 (read)
    void PlaceAtGoal(void) noexcept;

    const WhiteBookSpecPackage* m_pSpec = nullptr;
    CActor::Handle m_Owner;                    // +0x1509C
    CActor::Handle m_SceneOwner;               // +0x150A4
    bool m_bIsInScene = false;                 // +0x15200
    bool m_bIsPlacedAnew = false;              // +0x151B8: the next time it is where it should be, without a way
    Mode m_Mode = Mode::New;                   // +0x15040
    float m_IdleTime = 0.0f;                   // +0x15048
    std::string m_IdleMotion;                  // +0x15050, the last one
    Side m_Side = Side::Left;                  // +0x15344
    std::optional<Side> m_SideOfAction;        // of the work of a BookLocationType
    bool m_bKeepsSide = false;                 // +0x15201
    bool m_bMayIdle = false;                   // of the player
    uint8_t m_ShootingMode = 0;                // +0x6B775 of the player
    std::optional<bool> m_ForcedPresence;      // +0x1523C
    bool m_bWithEffect = false;                // +0x15240, the next time it comes or goes
    const BookEffect* m_pEffect = nullptr;     // +0x153E8, bits for those that begin in this frame
    const BookLocationSet* m_pSet = nullptr;   // +0x15350
    const BookLocationSet* m_pSetOfMagic = nullptr; // +0x15358
    tp::K_MATH::CVector m_WayOfMagic;          // +0x15360
    tp::K_MATH::CVector m_LookOfMagic;         // +0x15390
    tp::K_MATH::CVector m_OffsetOfMagic;       // +0x153B8
    const BookLocation* m_pLedPlace = nullptr; // of the work of a BookForceChaseParam
    tp::K_MATH::CMatrix m_LedTurn;
    tp::K_MATH::CMatrix m_LimitAxes;                          // +0x15320, of the work of a BookDeltaLimitAxis
    tp::K_MATH::CVector m_WayRates = { 1.0f, 1.0f, 1.0f };    // and there, too
    tp::K_MATH::CMatrix m_Place;                              // +0x15244, where it should be
    float m_HeightOfPlace = 0.0f;                             // +0x15290
    std::optional<tp::K_MATH::CMatrix> m_AppearsFrom;         // +0x15204
    tp::mot::CDampNo<tp::K_MATH::CVector> m_Way{ 0.1f };      // +0x152E0, from the waist: so it goes round the player to the other side
    tp::mot::CDampNo<tp::K_MATH::CVector> m_Goal{ 0.1f };     // +0x150C0, after that
    tp::mot::CDampNo<tp::K_MATH::CVector> m_Position{ 0.1f }; // +0x15100, after the goal
    tp::mot::CDampRad m_Yaw;                                  // +0x15140
    tp::mot::CDampNo<float> m_Eagerness;                      // +0x15190, a factor for the rates
    tp::mot::CLinearNo m_RigidRate;                           // +0x153C8
};

} // namespace snow
