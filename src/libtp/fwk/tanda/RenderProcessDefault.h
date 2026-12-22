#pragma once

#include <array>
#include <map>
#include <string_view>
#include <vector>

#include "libtp/res/ResourcePack.h"
#include "libtp/rhi/Device.h"
#include "libtp/tanda/Node.h"
#include "libtp/tanda/ResFontSdf.h"

namespace tp::fwk::tanda
{

/**
 * @brief Draws compositions: every picture becomes four vertices, and neighbours with the same texture and blending one draw. Class
 * name from RTTI (vtable 0x140D4EBF0). The vertex, the shaders and the blend modes are retail's. Not here yet: effects, masks and
 * the depth that they use.
 */
class RenderProcessDefault
{
public:
    /** @brief The PACK with the four UI shaders. */
    static constexpr const char* kShaderPackName = "system/graphic/libtp/tanda_shader";

    /** @brief One corner. 72 bytes, as the vertex shader's input says and 0x140064050 writes them (read). */
    struct Vertex
    {
        float m_Position[3];
        float m_TexCoord[2];
        float m_Color[4];
        float m_Color1[3];        // of an outline or a gradient; what each of these is for depends on the flags
        float m_Color2[2];        // of a text: its value in the distance field, and the outline's width
        float m_HueSaturation[3]; // hue, saturation and lightness added to the colour
        uint32_t m_Flags;
    };

    static_assert(sizeof(Vertex) == 72);

    /** @brief What Vertex::m_Flags tells the pixel shader (read in its bytecode). The names are ours. */
    enum VertexFlag : uint32_t
    {
        VertexFlag_Tint = 2,                  // the vertex colour instead of the texture's
        VertexFlag_HueSaturation = 4,
        VertexFlag_SoftEdge = 0x10,              // coverage grows between two values of the distance field, which are in m_Color1
        VertexFlag_DistanceFieldRgb = 0x200000,  // the distance is the middle one of red, green and blue
        VertexFlag_DistanceField = 0x100000,     // the distance is one channel, chosen by the two bits from bit 22 on
    };

    static constexpr uint32_t kChannelShift = 22;

    /**
     * @brief A camera that looks at the canvas from the front and a little from above or below, so that a composition lies in space like
     * the page of an open book. Retail gives the renderer such a matrix by number (0x1407DA8D0, read), and the vertex shader applies it;
     * ours moves the corners of each picture, which is the same but for the inside of a letter.
     */
    struct PageCamera
    {
        tp::tanda::Vector2 m_Target; // the point in the middle of the picture
        float m_Pitch = 0.0f;        // radians; below 0 the lower edge is nearer

        tp::tanda::Vector2 Project(const tp::tanda::Vector2& Point) const noexcept;
    };

    /** @brief A picture to draw, for nodes that are not sprites: a letter of a text. */
    struct Quad
    {
        Vertex m_Corners[4]; // left top, right top, left bottom, right bottom
        const rhi::RefPtr<rhi::TextureView>* m_pTexture = nullptr;
        uint8_t m_BlendMode = 0;
    };

    /**
     * @brief What of a flat area is inside a mask, both given by the corners around. DELIBERATE DIFFERENCE: retail's shader leaves out the
     * points outside (its flags 0x20 and 0x40); with straight edges and no dents in the mask it is the same picture.
     */
    static std::vector<Vertex> Cut(const std::vector<Vertex>& Area, const std::vector<tp::tanda::Vector2>& Mask);

    /** @brief The pipelines and buffers. 0x140055C30 (read in part: the decompiler fails on it). */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& Shaders);
    void Finalize(void);

    /** @brief Forgets the last frame's pictures; Frame chooses the half of the buffers that the GPU is not reading. */
    void BeginFrame(uint64_t Frame);

    /** @brief Adds a composition, its lowest layer first. The order is that of 0x140057110 (read). */
    void Add(const tp::tanda::CompositionNode& Root);
    void Add(const tp::tanda::CompositionNode& Root, const PageCamera& Camera);
    void Add(const Quad& Picture);

    /** @brief With the colour that lies over its layer. 0x140060830 and 0x14005AA09 (read). */
    void AddWithOverlay(const Quad& Picture, const tp::tanda::NodeBase& Node);

    /**
     * @brief A text without a composition, for programs that write lines of their own. Ours.
     * @param Style of which the text itself, the font's name and the box do not count
     * @param Place where the line stands: the left end of its baseline, or the right one or the middle, as Style says
     * @param Opacity 0 to 1
     */
    void AddText(std::string_view Text, const tp::tanda::TextSource& Style, const tp::tanda::ResFontSdf& Font,
                 const res::ResourcePack& FontPack, const tp::tanda::Vector2& Place, float Opacity = 1.0f);

    /** @brief A flat area. Ours, for the same programs. @param Color red, green, blue and opacity */
    void AddRectangle(const tp::tanda::Vector2& LeftTop, const tp::tanda::Vector2& RightBottom, const std::array<float, 4>& Color);

    /** @brief Copies that must happen outside a pass, before Record. */
    void RecordUploads(rhi::CommandList& Commands);

    /** @brief The draws, inside the caller's pass. The canvas fills the target. */
    void Record(rhi::CommandList& Commands, const tp::tanda::Vector2& CanvasSize);

private:
    static constexpr uint32_t kFramesInFlight = 2;
    static constexpr uint32_t kMaxQuads = 4096; // ours; the letters of many texts are drawn two or three times, and 900 were the most seen
    static constexpr uint32_t kBlendModeCount = 4;

    /** @brief What the vertex shader reads: a row-major matrix at b0. */
    struct SceneConstants
    {
        float m_ViewProjection[4][4];
    };

    struct Batch
    {
        const rhi::RefPtr<rhi::TextureView>* m_pTexture;
        uint32_t m_Blend;
        bool m_bSimple; // no flags set: the short pixel shader will do
        uint32_t m_FirstQuad;
        uint32_t m_QuadCount;
    };

    /** @brief Into the buffer, as it is. */
    void Write(const Quad& Picture);
    void AddSprite(const tp::tanda::SpriteNode& Node);
    void AddSpriteShape(const tp::tanda::SpriteShapeNode& Node);
    void AddShape(const tp::tanda::ShapeNode& Node);
    void AddText(const tp::tanda::TextNode& Node);

    /** @brief How all letters of a text are drawn, of which there can be several one above the other. */
    struct LetterPass
    {
        uint8_t m_BlendMode = 0;
        float m_Color[4] = {};
        float m_Color1[3] = {};
        uint32_t m_Flags = 0;
        tp::tanda::Vector2 m_Offset;
        bool m_bHasPictures = false; // those between the letters come with the letters themselves
    };

    void AddLetters(const tp::tanda::TextNode& Node, const LetterPass& Pass);
    void AddSoftLetters(const tp::tanda::TextNode& Node, const std::optional<tp::tanda::TextNode::SoftLetters>& Soft);

    /** @brief A picture inside a text, white, with the text's opacity. 0x140059690 (read). */
    void AddTextPicture(const tp::tanda::Letter& Part, const tp::tanda::TextNode& Node);
    rhi::DescriptorSet& GetDescriptors(const rhi::RefPtr<rhi::TextureView>& Texture);

    rhi::Device* m_pDevice = nullptr;
    rhi::RefPtr<rhi::PipelineState> m_SimplePipelines[kBlendModeCount];
    rhi::RefPtr<rhi::PipelineState> m_FullPipelines[kBlendModeCount];
    rhi::RefPtr<rhi::Buffer> m_Vertices;
    rhi::RefPtr<rhi::VertexBufferView> m_VertexViews[kFramesInFlight];
    rhi::RefPtr<rhi::IndexBufferView> m_Indices;
    rhi::RefPtr<rhi::Buffer> m_Constants;
    rhi::RefPtr<rhi::ConstantBufferView> m_ConstantViews[kFramesInFlight];
    rhi::RefPtr<rhi::Sampler> m_Sampler;
    rhi::RefPtr<rhi::Texture> m_White;
    rhi::RefPtr<rhi::Texture> m_WhiteUpload;
    rhi::RefPtr<rhi::TextureView> m_WhiteView;
    std::map<const rhi::TextureView*, rhi::RefPtr<rhi::DescriptorSet>> m_Descriptors[kFramesInFlight];
    std::vector<std::vector<tp::tanda::Vector2>> m_Masks; // of the layers around what is added now, in the picture's coordinates
    std::vector<Batch> m_Batches;
    const PageCamera* m_pCamera = nullptr; // only while a composition is added with one
    uint32_t m_FrameSlot = 0;
    uint32_t m_QuadCount = 0;
    bool m_bWhiteCopied = false;
    bool m_bWasFull = false; // for one line in the log
};

} // namespace tp::fwk::tanda
