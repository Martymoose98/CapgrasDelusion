#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/** @brief A name in a parameter file, with its hash in front. */
struct WidgetName
{
    uint32_t m_Hash;
    tp::fnd::RelPtr<char> m_Text;
};

static_assert(sizeof(WidgetName) == 8);

/**
 * @brief A card in the lists of a scene: EventCutScreen, the same as a line SCREEN. Its places in the file are from all 8 of them, compared
 * with the XML beside each list (measured).
 */
struct EventCutScreen
{
    static constexpr uint32_t kType = 218;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Name;
    int32_t m_StartFrame;
    int32_t m_EndFrame;
};

static_assert(sizeof(EventCutScreen) == 16);

/**
 * @brief The payload of the files in ui/widget_param: a widget's composition, and the layers behind the names that the program has for
 * them. The type's name and number are in the files.
 */
struct WidgetParam
{
    static constexpr uint32_t kTypeId = 0x07F8DEB3;

    struct Layer
    {
        WidgetName m_Name;
        uint32_t m_PathLength;
        tp::fnd::RelPtr<WidgetName> m_Path; // layer by layer
    };

    WidgetName m_Pack;
    WidgetName m_Composition;
    uint8_t m_Layer; // among all pictures of the user interface: GameWindows::Side
    uint8_t m_Unread11[3];
    uint32_t m_LayerCount;
    tp::fnd::RelPtr<Layer> m_Layers;
    uint8_t m_Unread1C[0x18]; // 0 in the files of the cards
};

static_assert(sizeof(WidgetParam::Layer) == 16);
static_assert(sizeof(WidgetParam) == 0x34);

/**
 * @brief The written cards that lie over the picture of a scene of the story: ten scenes have some, in a PACK of their own. The object at
 * 0x14277D080, whose name is not known; this one is ours.
 */
class EventCards
{
public:
    static EventCards& GetInstance(void);

    /** @brief Asks for the cards of a scene, if it has any. 0x1400857D0 (read). */
    void Load(const std::string& Scene);

    /** @brief When all files of the scene are there. */
    void Create(void);
    void Release(void);

    /** @brief By the name in the scene's text: 0x140450750 and 0x140450120 (read). */
    void Show(const std::string& Name);
    void Hide(const std::string& Name);

    void Update(float DeltaSeconds);

    /** @brief Null while there are none. */
    tp::tanda::CompositionNode* GetRoot(void) const noexcept { return m_Root.get(); }

private:
    tp::tanda::CompositionNode* FindCard(const std::string& Name) const;

    std::string m_Scene;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pictures;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Names;
    const WidgetParam* m_pNames = nullptr;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
};
