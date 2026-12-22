#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "game/CActorModelBase.h"
#include "game/EventCurves.h"
#include "game/EventPast.h"
#include "game/EventPaths.h"
#include "game/EventSceneText.h"
#include "libtp/fnd/RelPtr.h"

/**
 * @brief A number of an actor's material for a cut: EventCutMaterial. Its places in the file are from 2,197 of them, compared with the XML
 * beside each list (measured).
 */
struct EventCutMaterial
{
    static constexpr uint32_t kType = 234;

    enum class Target : uint8_t
    {
        RimLight = 1,  // TARGET_MATERIAL_RIMLIGHT_SCALE
        Reflector = 2, // TARGET_MATERIAL_REFLECTOR_SCALE
        Named = 3,     // TARGET_MATERIAL_NAME
    };

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Model;
    int32_t m_ModelNumber;
    tp::fnd::RelPtr<char> m_Material;
    float m_StartFrame;
    float m_EndFrame;
    tp::fnd::RelPtr<char> m_Name; // of the number, for Named
    float m_Values[4];
    tp::fnd::RelPtr<char> m_Curve;
    Target m_Target;
    uint8_t m_bHasCurve;
    uint8_t m_Padding32[2];
};

static_assert(offsetof(EventCutMaterial, m_Values) == 28);
static_assert(sizeof(EventCutMaterial) == 52);

/** @brief Whether something begins now: at the start of a block what stands at its beginning, later what lies between the two times. */
bool IsEventDue(float Start, float Now, float Before, bool IsFirst) noexcept;

/**
 * @brief The actors of a scene of the story: their files, who is there in a cut, what they play and where they stand. A part of retail's
 * CEventMan, which makes them in 0x140378370 and moves them in 0x140397930; the name is ours.
 *
 * Whoever stands in the map with the model of a line acts in the scene, and gets their old life back afterwards; only for the others the
 * scene makes actors of its own. Not built: Emil, who goes with the player.
 */
class EventActors
{
public:
    /** @brief Asks for models and motions. Folder is the scene's own, with a / at its end. A part of 0x140380470 (read). */
    void Load(const std::string& Folder, const EventSceneText& Text);

    /** @brief Whether a scene would find a model, its own or one that others have too. Ours, for who wants to know before. */
    static bool IsModelThere(const std::string& Folder, const std::string& Name);

    /** @brief A command of the lists beside the text, which have to stay, as the curves do. The cuts are numbered from 1 on. */
    void Add(const EventCutMaterial& Command, int32_t Cut, const EventCurves& Curves);

    /** @brief Finds them in the map or makes them, once their files are there; nobody sees those yet. As the scene starts. */
    void Create(const EventSceneText& Text);

    /**
     * @brief The scene is over: whoever is played goes on where somebody has played them, and everybody can be seen. 0x14039BB10 and a part
     * of 0x14039D4B0 (read).
     */
    void Finish(const EventSceneText& Text, bool IsSkipped);

    /**
     * @brief They come and go with a cut, those of the first block with the scene. Parts of 0x14039C2E0 and 0x14039D030 (read).
     */
    void BeginBlock(const EventBlock& Block);
    void EndBlock(const EventBlock& Block);

    /** @brief A moment of a block: what is due between two times, in seconds since it began. */
    struct Moment
    {
        int32_t m_Cut = 0; // from 1 on, or 0 for the first block
        float m_Now = 0.0f;
        float m_Before = 0.0f;
        bool m_bIsFirst = false;   // what stands at the beginning is due, too
        float m_TimeInCut = 0.0f;  // +0x2718E0 of CEventMan: some things go by that in the first block as well
        float m_ShaderTime = 0.0f; // the clock of all shaders
    };

    /** @brief What a block asks of them at a moment. */
    void Run(const EventBlock& Block, const Moment& At);

    /**
     * @brief Everybody is as the cuts before one leave them, whatever has been: which parts of them are seen, what they do and where they
     * stand, and who has the weapon. Ours; between two cuts.
     */
    void CatchUp(const EventSceneText& Text, int32_t Cut, const EventPast& Past);

    /** @brief The scene's own ones leave the map, the others do what they did before. 0x140396140 and a part of 0x140396FA0 (read). */
    void Remove(bool IsSkipped);

    /** @brief One of a block by the model and its number there, or null. 0x140392880 (read). */
    CActorModelBase* Find(const EventBlock& Block, const std::string& Model, int32_t Number) const;

private:
    /** @brief One line of a block that names a model: 368 bytes in retail. */
    struct Role
    {
        const EventModel* m_pLine = nullptr;
        CActor::Handle m_Actor;         // +0x80
        bool m_bIsOfMap = false;        // +0x93
        tp::K_MATH::CMatrix m_Kept;     // +0xA0: where its motion begins, and how far it has come since
        bool m_bRootMoves = false;      // +0xE0
        int32_t m_LastMotion = tp::mot::MotionPackages::kNoMotion; // +0xE4: how it is at the end of the block,
        tp::K_MATH::CMatrix m_End;                                 // +0xF0: and where
        bool m_bHasAddedMotion = false; // +0x150
        bool m_bGoesOver = false;       // somebody plays the player, and afterwards the game goes on
    };

    /** @brief Somebody of the map, and what they get back. 184 bytes in retail, in a list at +0xDA40. */
    struct Guest
    {
        CActor::Handle m_Actor;
        int32_t m_LastMotion = tp::mot::MotionPackages::kNoMotion; // +0x08: what they do after a scene that was skipped,
        tp::K_MATH::CMatrix m_End;                                 // +0x10: and where
        tp::K_MATH::CMatrix m_Before;                              // +0x50
        float m_FrameBefore = 0.0f;                                // of their motion; +0x14C of the line in retail
        bool m_bHadPhysics = true;                                 // +0x90
        bool m_bIsKaine = false;                                   // ours, and
        bool m_bWasPresent = false;                                // +0x92: only she can be away
        int32_t m_Packages = 0;                                    // ours: how many of the PACKs with motions are their own
    };

    /** @brief What a MOTION line comes to. */
    struct MotionStart
    {
        int32_t m_Motion = tp::mot::MotionPackages::kNoMotion;
        float m_Frame = 0.0f;
        EventMotion::Root m_Root = EventMotion::Root::Stays;
    };

    struct ModelFiles
    {
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Model;
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Motions;     // slot 1 of 0x1403F8BE0
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_FaceMotions; // slot 3
    };

    ModelFiles LoadModel(const std::string& Folder, const std::string& Name) const;
    CActorModelBase* CreateActor(const std::string& Model) const;
    void AddMotions(CActorModelBase& Actor, const std::string& Model) const;
    CActorModelBase* FindInMap(const EventModel& Line) const;
    Guest* FindGuest(const CActor::Handle& Which) noexcept;
    void Invite(CActorModelBase& Actor, const std::string& Model);
    void FindEnd(Role& Part, const EventBlock& Block);
    MotionStart GetMotionStart(const Role& Part, const EventMotion& Line);
    static CActorModelBase* GetActor(const Role& Part) noexcept;
    Role* FindRole(const EventBlock& Block, const std::string& Model, int32_t Number);

    /** @brief The last one that somebody had in the cuts before one, or in the block for the whole scene. */
    Role* FindRoleBefore(const EventSceneText& Text, int32_t Cut, const EventActorLine& Who);

    /** @brief DRAW and DRAW_PARTS, whose group 0 is the weapon of whoever plays the player. */
    static void Show(CActorModelBase& Actor, const EventShow& Line);
    void CatchUpMotions(const EventSceneText& Text, int32_t Cut, const EventPast& Past);
    void CatchUpGuests(const EventSceneText& Text, int32_t Cut);
    void CatchUpOpacity(const EventSceneText& Text, int32_t Cut) const;

    void SetMaterials(const EventBlock& Block, const Moment& At);
    void RunShaders(const EventBlock& Block, const Moment& At) const;
    void Dissolve(const EventBlock& Block, const Moment& At) const;
    void HandWeapon(const EventBlock& Block);
    void Place(Role& Part, float Now, float Seconds) const;
    void Play(Role& Part, const EventMotion& Line, float BlockLength);

    struct MaterialEntry
    {
        const EventCutMaterial* m_pCommand = nullptr;
        const EventMaterialCurves* m_pCurves = nullptr; // +0x88, null without
        int32_t m_Cut = 0;
        bool m_bIsSet = false;
    };

    std::vector<MaterialEntry> m_Materials;
    std::map<std::string, ModelFiles> m_Files;
    EventPaths m_Paths;
    std::map<std::pair<std::string, int32_t>, CActor::Handle> m_Actors; // +0x18: its own, by model and number, for all cuts
    std::vector<Guest> m_Guests;
    std::map<const EventBlock*, std::vector<Role>> m_Roles;

    /** @brief Ours, for CatchUp: which of their parts were switched when the scene began. */
    std::vector<std::pair<CActor::Handle, std::map<uint32_t, bool>>> m_PartsBefore;
};
