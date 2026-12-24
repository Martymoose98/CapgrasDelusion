#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "game/ActorEffects.h"
#include "game/ActorMotion.h"
#include "game/ActorPhysics.h"
#include "game/CActor.h"
#include "game/DissolveBall.h"
#include "game/LerpParameter.h"
#include "game/ModelParts.h"
#include "game/ModelRimFlash.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/gx/SceneMesh.h"
#include "libtp/res/ResourcePack.h"

namespace snow
{
struct CameraDitherModel;
}

/**
 * @brief An actor with a model: mesh, motions and collision out of one PACK. Class name from RTTI (vtable 0x140AF4308, 294 functions).
 * Retail's actors are CActorModel<channels, players, collisions> below it, which only bring the room for that; here the two numbers go to
 * the constructor. Not built: the older engine's materials, lights and effects that hang on bones.
 */
class CActorModelBase : public CActor
{
public:
    /** @brief Three motions may blend into each other on one channel: CModelMotionManager's 0x140045A80 (read). */
    static constexpr int32_t kPlayersPerChannel = 3;

    explicit CActorModelBase(int32_t ChannelCount = 1) noexcept : m_ChannelCount(ChannelCount) {}
    ~CActorModelBase(void) override;

    /**
     * @brief Takes the model of a PACK that is ready. False when it has neither mesh nor skeleton. 0x140155BE0 and 0x140151910 (read).
     * Without a device, as in tests, there is no mesh to draw.
     */
    bool SetModel(tp::fnd::SharedHandle<tp::res::ResourcePack> Pack);
    bool HasModel(void) const noexcept { return static_cast<bool>(m_Pack); }

    /** @brief The model's name in small letters, without its folder; empty without one. */
    std::string GetModelName(void) const;

    /** @brief Plays a motion of the model on a channel. 0x140159860 (read), but for its table of blend times. */
    bool Play(int32_t Channel, const tp::mot::MotionOrder& Order);
    ActorMotion& GetMotion(void) noexcept { return m_Motion; }
    const ActorMotion& GetMotion(void) const noexcept { return m_Motion; }

    /** @brief Its hair, belts and cloth. */
    ActorPhysics& GetPhysics(void) noexcept { return m_Physics; }

    /** @brief The effects that go with it. */
    snow::ActorEffects& GetEffects(void) noexcept { return m_Effects; }
    void UpdateEffects(void) override { m_Effects.Update(); }

    /** @brief 283: how large its weapon makes the effects of its blows. 0x1400E9ED0 (read): 1 for all but players. */
    virtual float GetWeaponEffectSize(void) const noexcept { return 1.0f; }

    /** @brief A bone by its name in capitals or not, or -1. 196: 0x140154540 (read). */
    int32_t FindBone(const char* Name) const noexcept;

    /** @brief A bone in the world as the model stands now; the actor's own place for a bone that there is not. 198: 0x1401541F0 (read). */
    tp::K_MATH::CMatrix GetBonePlace(int32_t Bone) const noexcept;

    /** @brief In 87: 0x1401555D0 (read): the bone "Spine" of whoever has only one point to aim at. */
    tp::K_MATH::CVector GetAimMarkPlace(int32_t Point) const noexcept override;

    /** @brief The head with the axes of an actor: left, up, ahead. 280: 0x1401552B0 (read). Without one the actor's own place. */
    tp::K_MATH::CMatrix GetHeadPlace(void) const noexcept;

    /**
     * @brief 203 and 278: an eyeball with the axes of an actor. 0x140155120 and 0x1401551C0 (read). A model without a bone for it has the
     * other eye's, or the head.
     */
    tp::K_MATH::CMatrix GetEyePlace(bool IsRight) const noexcept;

    /**
     * @brief 243: whether the shaders of the eyes are told where each eyeball looks. 0x1400EA830 (read): if there are bones for them. For
     * people, players, companions and the actors of a scene always (measured in the vtables): without such bones they have the head's.
     */
    virtual bool HasTurningEyes(void) const noexcept { return m_LeftEye >= 0 || m_RightEye >= 0 || (GetKind() & Kind_Event) != 0; }

    /**
     * @brief 236: whether it can vanish little by little, along a noise that its materials have for that. 0x1400EA7F0 (read) says no.
     * Things that scripts place, people, enemies, animals and the player can (measured in the vtables), companions, weapons and the book not.
     */
    virtual bool CanDissolve(void) const noexcept { return (GetKind() & Kind_Event) != 0; }

    /** @brief How much of it is there, if it can dissolve: 0 to 1. +0x14F0, 0x1401591C0 (read). */
    void SetOpacity(float Value) noexcept { m_Opacity = Value; }

    /** @brief The same as the fourth number of its colour, which counts while the first is 1. +0x8E4C, 0x140158E20 (read). */
    void SetColorAlpha(float Value) noexcept { m_ColorAlpha = Value; }
    float GetColorAlpha(void) const noexcept { return m_ColorAlpha; }

    /** @brief From now on what of it lies in a ball is gone, if it can dissolve. 0x14039BFA0 (read). */
    void SetDissolveBall(const DissolveBall& Ball) noexcept { m_DissolveBall = Ball; }

    /** @brief 232: it is fainter in this frame, by a pattern that leaves out some of its pixels. 0x140156EE0 (read). */
    void AddDither(float Share) noexcept { m_NextDither *= Share; }

    /** @brief A script lets it fade, or come back: it goes to this share in the time of the option, and stays there. */
    void FadeByScript(float Share, const LerpOption& Option) noexcept { m_ScriptDither.Start(m_ScriptDither.Get(), Share, Option); }

    /** @brief Out of nothing. Slot 3 of the companions: 0x140171240 (read). */
    void AppearByScript(void) noexcept;
    float GetDither(void) const noexcept { return m_Dither; }

    /** @brief 241: whether its edges can light up. 0x1400EA7F0 (read) says no; everybody with a life, weapons and the book can (measured). */
    virtual bool HasRimLight(void) const noexcept { return false; }

    /** @brief Lets them, by a name of the game's list. False for one that there is not. 0x140156FE0 (read). @param Id for the end */
    bool PlayRimFlash(const char* Name, int32_t Id);
    snow::ModelRimFlashes& GetRimFlashes(void) noexcept { return m_RimFlashes; }

    /**
     * @brief 195 and 194: whether the model has a place with a number, and where it is, or else the actor. 0x140156B80 and 0x140154630
     * (read), but for the numbers below 0.
     */
    virtual bool HasPart(int32_t Number) const noexcept { return m_Parts.Find(Number) != ModelParts::kNone; }
    virtual tp::K_MATH::CMatrix GetPartPlace(int32_t Number) const noexcept;

    /** @brief For AdjustPose(): turns the head down about its bone's z axis, then to the left about its x axis; not in a scene.
     * 0x1401599E0 (read). */
    void TurnHead(float Yaw, float Pitch) noexcept;

    /** @brief 203: 0x140155120 (read): the head, if it has one. */
    tp::K_MATH::CVector GetLookPlace(void) const noexcept override;

    /** @brief Parts of its mesh are seen, or not any more: those with the group's number in their names. 0x14015A050 (read). */
    void ShowParts(uint32_t Group, bool Shows);

    /** @brief 181: 0x1400FCB80 (read): 204 and 205 show and hide the parts of a group. */
    int32_t HandleScriptMessage(int32_t Number, int32_t Value) override;

    /** @brief All groups that were ever switched, and how; to give them back later. Ours. */
    /**
     * @brief Whether the lamps that throw shadows let this one throw one. 0x1403D0E70 (read). +0xC811, at first by the class: those who are
     * played, their companions and the bosses do, for everybody else a script or a scene has to say so.
     */
    void SetThrowsLampShadow(bool Value);

    /** @brief 250: what it begins with. A person of class 0x70 does, too (0x1401EE4E0, read); who that is was not seen. */
    virtual bool ThrowsLampShadowAtFirst(void) const noexcept { return false; }
    bool ThrowsLampShadow(void) const noexcept { return m_bThrowsLampShadow; }

    const std::map<uint32_t, bool>& GetShownParts(void) const noexcept { return m_ShownParts; }
    void SetShownParts(const std::map<uint32_t, bool>& Parts);

    /** @brief What is drawn of it, or null. */
    tp::gx::SceneMesh* GetMesh(void) const noexcept { return m_Mesh.get(); }

    /** @brief 150: 0x1401571C0, 0x140157350 and 0x140157A50 (read), here one after the other and not on other threads. */
    void PrepareExecute(float Seconds) override;

    /** @brief 158: 0x14015A4A0 (read). */
    void UpdateModel(float Seconds) override;

    /** @brief 159: 0x1400E2590 (read), with 233, 0x140159290. */
    void LastUpdate(float Seconds) override;

    /** @brief The model of an actor that a scene of the story moves: nothing else has a say in it. Ours. */
    void AdvanceInScene(float Seconds) { CActorModelBase::PrepareExecute(Seconds); }
    void UpdateInScene(float Seconds) { CActorModelBase::UpdateModel(Seconds); }

    /** @brief 160: 0x140156C60 (read). */
    void Draw(void) override;

    /** @brief 9 and 19: its own collision is not in the way. 0x140152610 and 0x140151BE0 (read). */
    bool CollideWithLevel(float Seconds, uint32_t Frame) override;
    bool PutOnFloor(float Depth, bool Always, float Above) override;

    /**
     * @brief Takes the collision of its model away, for who is dead. 0x140158F50 (read). It stays away; retail brings it back with the next
     * step on the ground, by the two functions above, which looks like an oversight.
     */
    void SetHasCollision(bool Value) noexcept;
    bool HasCollision(void) const noexcept { return m_bHasCollision; }

    /** @brief Its model alone, for a script: everything else of it goes on. +0x13E6. */
    void SetModelShown(bool Value) noexcept { m_bIsModelShown = Value; }

    /** @brief Whether its own walls and floors are in the way of a question. 0x140353150 for each (read). */
    void SetCollisionEnabled(bool IsEnabled) noexcept;

    /** @brief 200: 0x14015C010 (read). */
    void PlaceAt(const tp::K_MATH::CMatrix& Matrix, bool OnFloor) override;

    /** @brief 201: where the model stands, if not where the actor is. 0x1400EA2E0 (read), but for actors that ride on others. */
    virtual tp::K_MATH::CMatrix GetModelPlace(void) const noexcept { return GetMatrix(); }

    /** @brief How large the model is, and how far from the actor's place. +0x8E20 and +0x8E30. */
    void SetModelScale(const tp::K_MATH::CVector& Scale) noexcept { m_ModelScale = Scale; }
    const tp::K_MATH::CVector& GetModelScale(void) const noexcept { return m_ModelScale; }
    void SetModelOffset(const tp::K_MATH::CVector& Offset) noexcept { m_ModelOffset = Offset; }

protected:
    /**
     * @brief 255: what a class does to the pose of the motions before it is seen. Swinging bones feel it in the next step. Not while a
     * scene of the story moves the actor (inferred: retail leaves such an actor out of everything else, +0x13E4).
     */
    virtual void AdjustPose(float /*Seconds*/) {}

    /**
     * @brief 217: who gets into the camera's way fades away. 0x140152310 (read), for companions, enemies and people. Not built: people of
     * a crowd fade away when they are small in the picture.
     */
    virtual void FadeNearCamera(float Seconds);

    /** @brief How much is seen of who is so far from the camera. The same in 0x140152310 and 0x1406B57C0 (read). */
    static float GetShareSeen(float Distance, bool IsPlayer) noexcept;

private:
    /** @brief The same for a model with balls of its own for it. 0x14015CC90 (read). @return false for one without */
    bool FadeByShapes(float Seconds);

    /** @brief Whether the camera is in one of them, or so many metres next to it. */
    bool HasCameraInShapes(const snow::CameraDitherModel& Model, float More) const noexcept;

    static constexpr int32_t kPlacedCount = 8; // by group; 6 is not used

    void PlaceCollision(void);
    void RemoveCollision(void) noexcept;
    void MoveCollision(const tp::K_MATH::CMatrix& Place);
    tp::K_MATH::CMatrix GetScaledPlace(void) const noexcept;
    void ApplyShownParts(void);

    /** @brief 282: 0x14015BA60 (read). */
    void TurnEyes(void) noexcept;

    void ApplyFading(void) noexcept;
    void ApplyDissolveBall(void) noexcept;
    void ApplyRimLight(void) noexcept;

    int32_t m_ChannelCount;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack; // +0x8C70
    ActorMotion m_Motion;                                // +0x8B50
    int32_t m_Head = tp::mot::Cjf::kNoBone;              // +0x8E04
    int32_t m_LeftEye = tp::mot::Cjf::kNoBone;           // +0x8E08
    int32_t m_RightEye = tp::mot::Cjf::kNoBone;          // +0x8E0C
    ModelParts m_Parts;
    ActorPhysics m_Physics;                              // +0x8C98, needs the two above
    std::unique_ptr<tp::gx::SceneMesh> m_Mesh;           // +0x1590
    bool m_bThrowsLampShadow = false;
    std::map<uint32_t, bool> m_ShownParts;               // by group, those that were switched
    std::array<CollisionMeshes, CollisionWorld::kPlaces> m_CollisionMeshes;
    std::array<PlacedCollision, kPlacedCount> m_PlacedCollision; // +0x8DC0
    bool m_bHasCollision = true;                                 // +0x8E00
    tp::K_MATH::CVector m_ModelScale = { 1.0f, 1.0f, 1.0f };     // +0x8E20
    tp::K_MATH::CVector m_ModelOffset;                           // +0x8E30
    float m_Opacity = 1.0f;                                      // +0x14F0
    float m_ColorAlpha = 1.0f;                                   // +0x8E4C
    std::optional<DissolveBall> m_DissolveBall;                  // +0x8E60
    const snow::CameraDitherModel* m_pNearShapes = nullptr;      // +0x14298, in a file that stays
    bool m_bIsModelShown = true;                                 // +0x13E6
    bool m_bHasLookedForShapes = false;                          //
    lerp_parameter<float> m_NearShare;                           // +0x142A0
    lerp_parameter<float> m_ScriptDither = { 1.0f, 0.1f, 0.001f, 0.001f }; // +0x6BB50 of the player
    float m_NextDither = 1.0f;                                   // the product of the numbers at +0x14FC, up to 32
    float m_Dither = 1.0f;                                       // +0x1580
    snow::ModelRimFlashes m_RimFlashes;                          // +0x13D48
    snow::ActorEffects m_Effects{ *this };                       // +0x288 and +0xC820
};
