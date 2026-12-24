#pragma once

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/ResTanda.h"
#include "libtp/tanda/TextLayout.h"

namespace tp::gx
{
class ResTexture;
}

namespace tp::tanda
{

class CompositionNode;

/**
 * @brief The PACK whose documents lend their sprites to all others, by names such as "loading_yona.anim_yo_run_01"; null for none. It has
 * to stay as long as nodes that were made meanwhile. In retail ui/system is always there; how it finds them was not read.
 */
void SetCommonPack(const res::ResourcePack* pPack) noexcept;

/** @brief A picture of that PACK, by the hash of its name; none if there is no such picture, or no PACK. */
TextPictures::Picture FindCommonPicture(uint32_t NameHash);

/** @brief Rotation, scale and movement in the plane: x' = m[0][0] x + m[0][1] y + m[0][2]. Retail uses 4 x 4 matrices. */
struct Affine
{
    float m_Rows[2][3] = { { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } };

    Vector2 Apply(const Vector2& Point) const noexcept;

    /** @brief First Inner, then this. */
    Affine operator*(const Affine& Inner) const noexcept;
};

/**
 * @brief A layer that is on the screen. Class name, vtable (0x140CE8A50) and the derived classes from RTTI; the order of a frame,
 * update, properties, visibility, positions, is that of 0x140838720 (read).
 */
class NodeBase
{
public:
    /** @param Source the layer, or null for the root composition. */
    NodeBase(const Layer* Source, CompositionNode* Owner) noexcept : m_pLayer(Source), m_pOwner(Owner) {}
    virtual ~NodeBase(void) = default;

    NodeBase(const NodeBase&) = delete;
    NodeBase& operator=(const NodeBase&) = delete;

    /** @brief Slot 1. */
    virtual void Update(float) {}

    /** @brief Slot 2. */
    virtual Vector2 GetSize(void) const noexcept { return {}; }

    /** @brief 0 for the root. */
    uint32_t GetNameHash(void) const noexcept { return m_pLayer != nullptr ? m_pLayer->m_Name.m_Hash : 0; }
    const Layer* GetLayer(void) const noexcept { return m_pLayer; }
    CompositionNode* GetOwner(void) const noexcept { return m_pOwner; }

    void SetVisible(bool Value) noexcept { m_bVisible = Value; }
    bool IsVisible(void) const noexcept { return m_bVisible; }

    /** @brief Whether anything of it shows this frame: visible, within its time, neither transparent nor flat. */
    bool IsDrawn(void) const noexcept { return m_bDrawn; }
    float GetOpacity(void) const noexcept { return m_WorldOpacity; }

    /** @brief What the program adds to the composition's own opacity, 1 for nothing. */
    void SetFade(float Opacity) noexcept { m_Fade = Opacity; }
    const Affine& GetWorld(void) const noexcept { return m_World; }

    /** @brief The properties at the owner's time, and whether the layer shows. 0x14083B140 and 0x14083AD20 (read). */
    void Evaluate(float OwnerTime, float OwnerOpacity, bool OwnerDrawn) noexcept;

    /** @brief A colour over a picture, at this moment. */
    struct Overlay
    {
        static constexpr uint8_t kMultiply = 4; // the only mode that is asked for (0x140060854); all others lie over the picture

        uint8_t m_BlendMode = 0;
        float m_Color[3] = {};
        float m_Strength = 0.0f;
    };

    /**
     * @brief The layer's own overlay, or that of the composition it is in; none further out. 0x14083A420 and slot 3, which is 0x14083A280
     * (read). That a composition of another file takes that of its place is inferred from the files.
     */
    virtual std::optional<Overlay> GetOverlay(void) const noexcept;

    /**
     * @brief The corners along which this layer is cut now, with all that is in it, in its own coordinates; empty for no mask. That a mask
     * goes for everything in a composition is inferred.
     */
    std::vector<Vector2> GetMask(void) const;

    /**
     * @brief What the program adds to the layer's own place and turn: the small map does it (0x140440160 and 0x140440390, read; retail
     * writes the sum).
     */
    void SetOffset(const Vector2& Offset) noexcept { m_Offset = Offset; }

    /** @brief Where the file has it at this moment, without what the program adds. */
    const Vector2& GetOwnPosition(void) const noexcept { return m_Position; }
    void SetTurn(float Radians) noexcept { m_Turn = Radians; }

    /** @brief The matrix from the one it moves with. 0x14083AE20 (read). */
    void ComputeWorld(const Affine& Parent) noexcept;

protected:
    /** @brief The time of the composition around it. 0x14083AB30 (read). */
    float GetOwnerTime(void) const noexcept { return m_OwnerTime; }

    /** @brief The first effect of a kind, or null. 0x14083A580, 0x14083AA80 and their neighbours (read). */
    template <typename Effect>
    const Effect* FindEffect(EffectType Kind) const noexcept;

private:
    std::optional<Overlay> GetOwnOverlay(void) const noexcept;

    const Layer* m_pLayer;
    CompositionNode* m_pOwner;
    float m_OwnerTime = 0.0f;
    Vector2 m_Anchor;
    Vector2 m_Position;
    Vector2 m_Scale = { 1.0f, 1.0f };
    float m_Rotation = 0.0f;
    float m_Opacity = 1.0f;
    float m_Fade = 1.0f;
    Vector2 m_Offset;
    float m_Turn = 0.0f;
    float m_WorldOpacity = 1.0f;
    Affine m_World;
    bool m_bVisible = true;
    bool m_bDrawn = false;
};

/** @brief A picture. Class name from RTTI (vtable 0x140CE8868). */
class SpriteNode : public NodeBase
{
public:
    SpriteNode(const Layer* Source, CompositionNode* Owner, const Sprite* Picture, const gx::ResTexture* Texture) noexcept
        : NodeBase(Source, Owner), m_pSprite(Picture), m_pTexture(Texture)
    {
    }

    /** @brief 0x140838D20 (read). */
    Vector2 GetSize(void) const noexcept override;

    /** @brief Null when the file has no such sprite or texture. */
    const Sprite* GetSprite(void) const noexcept { return m_pSprite; }
    const gx::ResTexture* GetTexture(void) const noexcept { return m_pTexture; }

    /** @brief Another picture than that of the file. 0x140088FE0 with 0x140838E20 (read). */
    void SetPicture(const TextPictures::Picture& New) noexcept
    {
        m_pSprite = New.m_pSprite;
        m_pTexture = New.m_pTexture;
    }

    /** @brief How much brighter than in the file: 1 for as it is. Ours. */
    void SetLight(float Value) noexcept { m_Light = Value; }
    float GetLight(void) const noexcept { return m_Light; }

private:
    const Sprite* m_pSprite;
    const gx::ResTexture* m_pTexture;
    float m_Light = 1.0f;
};

/** @brief A picture of which only what lies inside an outline is seen. Class name from RTTI (vtable 0x140CF0EE0). */
class SpriteShapeNode final : public SpriteNode
{
public:
    using SpriteNode::SpriteNode;

    /** @brief The corners round it now, in the layer's own coordinates. That they go straight from key to key is inferred. */
    std::vector<Vector2> GetCorners(void) const;
};

/** @brief A filled area. Class name from RTTI (vtable 0x140CF0F40). */
class ShapeNode final : public NodeBase
{
public:
    static constexpr size_t kCornerCount = 4;

    using NodeBase::NodeBase;

    /** @brief The corners around the area, now. Only shapes with four are built: all that the files have. */
    std::vector<Vector2> GetCorners(void) const;

    /** @brief 0x140876F30 (read). */
    void GetFillColor(float (&Color)[3]) const noexcept;
};

/** @brief A text. Class name from RTTI (vtable 0x140CE8AA0). It shows nothing until it has a font. */
class TextNode final : public NodeBase
{
public:
    using NodeBase::NodeBase;

    /**
     * @brief The text and its font, whose textures are in FontPack; both must outlive the node. Retail looks the font up when it draws and
     * takes the text from the widget (0x14083CA30, 0x1408390C0, read).
     */
    void SetText(const std::string& Text, const ResFontSdf& Font, const res::ResourcePack& FontPack);

    /** @brief Pictures inside the text may be others than before: a button of the pad or a key. */
    void Update(float DeltaSeconds) override;

    /** @brief The lines that a text would have in this node's box. */
    std::vector<std::string_view> BreakText(std::string_view Text, const ResFontSdf& Font, LineBreak Kind) const;

    const std::vector<Letter>& GetLetters(void) const noexcept { return m_Letters; }

    /** @brief Colours in place of the layer's own for the letters and for their shadow, or those again. 0x14048B110 (read). */
    void SetColor(const std::optional<std::array<float, 3>>& Color, const std::optional<std::array<float, 3>>& Shadow = {}) noexcept
    {
        m_Color = Color;
        m_ShadowColor = Shadow;
    }
    std::array<float, 3> GetColor(void) const noexcept;

    /** @brief With a colour from the program, the overlay has that one too. 0x14083C640 with 0x140091250 (read). */
    std::optional<Overlay> GetOverlay(void) const noexcept override;

    /** @brief Null when the PACK does not have it. 0x140839410 (read). */
    const gx::ResTexture* GetTexture(const FontGlyph& Glyph) const { return m_Textures.at(Glyph.m_TextureIndex); }

    /** @brief The width of the outline as the pixel shader wants it: 0 to 0.4 of the distance field. 0x1400669C0 (read). */
    float GetOutlineWidth(void) const noexcept { return m_OutlineWidth; }

    /** @brief The letters once more, below themselves, with an edge that fades. */
    struct SoftLetters
    {
        uint8_t m_BlendMode = 0;
        float m_Color[3] = {};
        float m_Strength = 0.0f;
        float m_Outside = 0.0f; // where in the distance field nothing is left,
        float m_Inside = 0.0f;  // and from where on it is whole
        Vector2 m_Offset;       // before the node's matrix
    };

    /** @brief The glow and the shadow at this moment, for a text that has one. 0x140065C10 and 0x1400669C0 (read). */
    std::optional<SoftLetters> GetGlow(void) const noexcept;
    std::optional<SoftLetters> GetShadow(void) const noexcept;

private:
    /** @brief How far out in the distance field an edge of so many pixels around the outline ends. */
    float GetEdge(float Pixels) const noexcept;

    std::string m_Text;
    const ResFontSdf* m_pFont = nullptr;
    const res::ResourcePack* m_pFontPack = nullptr;
    uint32_t m_PictureRevision = 0;
    std::vector<Letter> m_Letters;
    std::vector<const gx::ResTexture*> m_Textures;
    std::optional<std::array<float, 3>> m_Color;
    std::optional<std::array<float, 3>> m_ShadowColor;
    float m_OutlineWidth = 0.0f;
};

/** @brief An instance of a composition with a time of its own. Class name from RTTI (vtable 0x140CE56D0). */
class CompositionNode final : public NodeBase
{
public:
    /**
     * @brief Makes a node of every layer, and of the layers of the compositions they show.
     * @param Pack holds the document and its textures, and must outlive the node.
     */
    CompositionNode(const Layer* Source, CompositionNode* Owner, const Composition& Scene, const ResTanda& Document,
                    const res::ResourcePack& Pack);

    /** @brief Null and a line in the log when the PACK has no such file or the file no such composition. */
    static std::unique_ptr<CompositionNode> Create(const res::ResourcePack& Pack, const char* FileName, const char* CompositionName);

    /** @brief The first composition of that size in any file of the PACK, for files whose names are not known; null when there is none. */
    static std::unique_ptr<CompositionNode> Create(const res::ResourcePack& Pack, const Vector2& Size);

    /**
     * @brief Moves the time on. At the end of a marker's stretch the marker that follows it takes over, or it starts again; without a
     * marker the whole composition repeats. 0x1407F2030 (read).
     */
    void Update(float DeltaSeconds) override;

    /** @brief 0x1407F1E60 (read). */
    Vector2 GetSize(void) const noexcept override;

    /**
     * @brief Goes to a marker. Asking for the current one changes nothing unless Restart is set. 0x1407F1BE0 and 0x1407F1D50 (read).
     * @return false when there is none of that name.
     */
    bool PlayMarker(const char* Name, bool Restart = false);
    bool IsAtMarker(const char* Name) const noexcept;

    /** @brief The layer of that name in this composition; null when there is none. */
    NodeBase* Find(const char* LayerName) const noexcept;
    CompositionNode* FindComposition(const char* LayerName) const noexcept;

    /**
     * @brief Puts a composition of another file into this one, above its own layers. The game's files leave empty compositions for this,
     * which its widgets fill (inferred).
     */
    void Attach(std::unique_ptr<CompositionNode> Child);

    /** @brief The composition into which this one was put, or null. */
    const CompositionNode* GetPlace(void) const noexcept { return m_pPlace; }

    /** @brief Whether a point of the root's picture is in the area of this composition. */
    bool Contains(const Vector2& Point) const noexcept;

    /** @brief Everything a frame needs, for the root: time, properties, positions. 0x140838720 (read). */
    void UpdateTree(float DeltaSeconds);

    float GetTime(void) const noexcept { return m_Time; }

    /**
     * @brief Takes its time from outside instead of from the clock: 0 for its beginning, 1 for its end, as the bars of gauges do. Nothing
     * gives it back to the clock. 0x140437720 (read), where a layer gets an object that is asked for its time.
     */
    void SetTimeShare(const std::optional<float>& Share) noexcept { m_TimeShare = Share; }
    const std::vector<std::unique_ptr<NodeBase>>& GetChildren(void) const noexcept { return m_Children; }

private:
    const Marker* FindMarker(uint32_t NameHash) const noexcept;
    void SetMarker(const Marker& Target, bool Restart) noexcept;
    void UpdateChildren(float DeltaSeconds);
    void EvaluateChildren(void) noexcept;
    void ComputeChildWorlds(void) noexcept;

    const Composition& m_Composition;
    const CompositionNode* m_pPlace = nullptr;
    const Marker* m_pMarker = nullptr;
    float m_Time = 0.0f;
    std::optional<float> m_TimeShare;
    std::vector<std::unique_ptr<NodeBase>> m_Children; // the topmost first
    std::vector<const NodeBase*> m_ChildParents;       // the node each child moves with
};

} // namespace tp::tanda
