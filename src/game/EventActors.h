#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "game/CActorModelBase.h"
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
 * Not built: actors of the map that a scene takes for its own, the player among them. Here every scene brings all of its actors itself.
 */
class EventActors
{
public:
    /** @brief Asks for models and motions. Folder is the scene's own, with a / at its end. A part of 0x140380470 (read). */
    void Load(const std::string& Folder, const EventSceneText& Text);

    /** @brief A command of the lists beside the text, which have to stay. The cuts are numbered from 1 on. */
    void Add(const EventCutMaterial& Command, int32_t Cut) { m_Materials.push_back({ &Command, Cut }); }

    /** @brief Makes them, once their files are there; nobody sees them yet. */
    void Create(const EventSceneText& Text);

    /**
     * @brief They come and go with a cut, those of the first block with the scene. Parts of 0x14039C2E0 and 0x14039D030 (read).
     * @param Cut from 1 on, or 0 for the first block
     */
    void BeginBlock(const EventBlock& Block, int32_t Cut);
    void EndBlock(const EventBlock& Block);

    /**
     * @brief What a block asks of them between two times; the first time what stands at its beginning, too.
     * @param Now and Before in seconds since the block began
     */
    void Run(const EventBlock& Block, float Now, float Before, bool IsFirst);

    /** @brief They leave the map. */
    void Remove(void);

    /** @brief One of a block by the model and its number there, or null. 0x140392880 (read). */
    CActorModelBase* Find(const EventBlock& Block, const std::string& Model, int32_t Number) const;

private:
    /** @brief One line of a block that names a model: 368 bytes in retail. */
    struct Role
    {
        const EventModel* m_pLine = nullptr;
        CActor::Handle m_Actor;         // +0x80
        tp::K_MATH::CMatrix m_Kept;     // +0xA0: where its motion begins, and how far it has come since
        bool m_bRootMoves = false;      // +0xE0
        bool m_bHasAddedMotion = false; // +0x150
    };

    struct ModelFiles
    {
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Model;
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Motions;     // slot 1 of 0x1403F8BE0
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_FaceMotions; // slot 3
    };

    ModelFiles LoadModel(const std::string& Folder, const std::string& Name) const;
    CActorModelBase* CreateActor(const std::string& Model) const;
    static CActorModelBase* GetActor(const Role& Part) noexcept;
    Role* FindRole(const EventBlock& Block, const std::string& Model, int32_t Number);

    void SetMaterials(const EventBlock& Block, int32_t Cut) const;
    void Place(Role& Part, float Seconds) const;
    void Play(Role& Part, const EventMotion& Line, float BlockLength) const;

    struct MaterialEntry
    {
        const EventCutMaterial* m_pCommand = nullptr;
        int32_t m_Cut = 0;
    };

    std::vector<MaterialEntry> m_Materials;
    std::map<std::string, ModelFiles> m_Files;
    std::map<std::pair<std::string, int32_t>, CActor::Handle> m_Actors; // +0x18: by model and number, for all cuts
    std::map<const EventBlock*, std::vector<Role>> m_Roles;
};
