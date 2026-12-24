#include "libtp/fwk/tanda/RenderProcessDefault.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <utility>

#include "capgras/Log.h"
#include "libtp/gx/ResShader.h"
#include "libtp/gx/ResTexture.h"
#include "libtp/tanda/TextLayout.h"
#include "libtp/tanda/Triangles.h"

namespace tp::fwk::tanda
{

using tp::tanda::Affine;
using tp::tanda::Vector2;

static constexpr uint32_t kCornersPerQuad = 4;
static constexpr uint32_t kIndicesPerQuad = 6;
static constexpr uint16_t kQuadIndices[kIndicesPerQuad] = { 0, 1, 2, 1, 2, 3 }; // the order of 0x140065680
static constexpr uint32_t kWhiteFormat = 28;                                    // R8G8B8A8_UNORM in libtp's list
static constexpr uint8_t kWhite = 0xFF;

/** @brief The vertex shader's input. The names are in the shader, the offsets in 0x140064050. */
static constexpr D3D11_INPUT_ELEMENT_DESC kInputElements[] = {
    { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(RenderProcessDefault::Vertex, m_Position), D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(RenderProcessDefault::Vertex, m_TexCoord), D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(RenderProcessDefault::Vertex, m_Color), D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "COLOR", 1, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(RenderProcessDefault::Vertex, m_Color1), D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "COLOR", 2, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(RenderProcessDefault::Vertex, m_Color2), D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "COLOR", 3, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(RenderProcessDefault::Vertex, m_HueSaturation), D3D11_INPUT_PER_VERTEX_DATA,
      0 },
    { "USERDEF", 0, DXGI_FORMAT_R32_UINT, 0, offsetof(RenderProcessDefault::Vertex, m_Flags), D3D11_INPUT_PER_VERTEX_DATA, 0 },
};

/** @brief An area needs so many corners. */
static constexpr size_t kFewestCorners = 3;

/**
 * @brief Two triangles of a fan as one quad, from the area's corner First on. The second and the third are common to both; where only one
 * triangle is left the last corner is there twice.
 */
static std::array<size_t, kCornersPerQuad> GetFanQuad(size_t First, size_t Count) noexcept
{
    return { First, 0, First + 1, std::min(First + 2, Count - 1) };
}

/** @brief Which of the four pipelines a layer's blend mode takes. 0x1400643E0 (read); the numbers' names are inferred from it. */
static uint32_t GetPipelineIndex(uint8_t BlendMode)
{
    static constexpr uint8_t kMultiply = 4;
    static constexpr uint8_t kAdditive[] = { 9, 12, 14 };
    static constexpr uint8_t kSubtract = 26;

    if (BlendMode == kMultiply)
    {
        return 1;
    }

    if (std::find(std::begin(kAdditive), std::end(kAdditive), BlendMode) != std::end(kAdditive))
    {
        return 2;
    }

    return BlendMode == kSubtract ? 3 : 0;
}

bool RenderProcessDefault::Initialize(rhi::Device& Device, const res::ResourcePack& Shaders)
{
    m_pDevice = &Device;

    const auto GetShader = [&Shaders](const char* Name)
    {
        auto* File = dynamic_cast<gx::ResShader*>(Shaders.Find(fnd::HashTextPtr(Name)));

        return File != nullptr ? File->GetShader() : rhi::RefPtr<rhi::Shader>();
    };

    rhi::PipelineDesc Desc;
    Desc.m_VertexShader = GetShader("tanda_2d_vv.shbin");
    Desc.m_InputElements = kInputElements;

    // The order of retail's table at 0x140D4D710.
    static constexpr rhi::BlendMode kBlendModes[kBlendModeCount] = { rhi::BlendMode::Alpha, rhi::BlendMode::Multiply, rhi::BlendMode::Add,
                                                                      rhi::BlendMode::Subtract };

    for (uint32_t Index = 0; Index < kBlendModeCount; ++Index)
    {
        Desc.m_Blend = kBlendModes[Index];
        Desc.m_PixelShader = GetShader("tanda_simple_2d_p.shbin");
        m_SimplePipelines[Index] = Device.CreatePipelineState(Desc);

        Desc.m_PixelShader = GetShader("tanda_2d_p.shbin");
        m_FullPipelines[Index] = Device.CreatePipelineState(Desc);

        if (!m_SimplePipelines[Index] || !m_FullPipelines[Index])
        {
            return false;
        }
    }

    // Retail writes the indices anew with every picture; they are always the same.
    std::vector<uint16_t> Indices;

    for (uint32_t QuadIndex = 0; QuadIndex < kMaxQuads; ++QuadIndex)
    {
        for (const uint16_t Corner : kQuadIndices)
        {
            Indices.push_back(static_cast<uint16_t>(QuadIndex * kCornersPerQuad + Corner));
        }
    }

    const uint32_t IndexBytes = static_cast<uint32_t>(Indices.size() * sizeof(uint16_t));
    const auto IndexBuffer = Device.CreateBuffer({ rhi::BufferFlag_Index, IndexBytes, 1, Indices.data() });
    m_Vertices = Device.CreateBuffer({ rhi::BufferFlag_Vertex, kMaxQuads * kCornersPerQuad * sizeof(Vertex), kFramesInFlight });
    m_Constants = Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(SceneConstants), kFramesInFlight });
    m_Sampler = Device.CreateSampler(rhi::SamplerDesc());

    if (!IndexBuffer || !m_Vertices || !m_Constants || !m_Sampler)
    {
        return false;
    }

    m_Indices = Device.CreateIndexBufferView(*IndexBuffer, 0, sizeof(uint16_t));

    for (uint32_t Slot = 0; Slot < kFramesInFlight; ++Slot)
    {
        m_VertexViews[Slot] = Device.CreateVertexBufferView(*m_Vertices, Slot, sizeof(Vertex));
        m_ConstantViews[Slot] = Device.CreateConstantBufferView(*m_Constants, Slot);
    }

    // One white pixel for plain colours.
    rhi::TextureDesc White;
    White.m_Format = static_cast<rhi::Format>(kWhiteFormat);
    m_White = Device.CreateTexture("tanda_white", White);
    White.m_Usage = rhi::TextureUsage::Upload;
    White.m_Flags = 0;
    m_WhiteUpload = Device.CreateTexture("tanda_white_upload", White);

    if (!m_White || !m_WhiteUpload)
    {
        return false;
    }

    memset(m_WhiteUpload->Map(), kWhite, sizeof(uint32_t));
    m_WhiteUpload->Unmap();
    m_WhiteView = Device.CreateTextureView(*m_White);

    return static_cast<bool>(m_WhiteView);
}

void RenderProcessDefault::Finalize(void)
{
    for (uint32_t Index = 0; Index < kBlendModeCount; ++Index)
    {
        m_SimplePipelines[Index].Reset();
        m_FullPipelines[Index].Reset();
    }

    for (uint32_t Slot = 0; Slot < kFramesInFlight; ++Slot)
    {
        m_VertexViews[Slot].Reset();
        m_ConstantViews[Slot].Reset();
        m_Descriptors[Slot].clear();
    }

    m_bWhiteCopied = false;
    m_Batches.clear();
    m_Vertices.Reset();
    m_Indices.Reset();
    m_Constants.Reset();
    m_Sampler.Reset();
    m_WhiteView.Reset();
    m_WhiteUpload.Reset();
    m_White.Reset();
    m_pDevice = nullptr;
}

void RenderProcessDefault::BeginFrame(uint64_t Frame)
{
    m_FrameSlot = static_cast<uint32_t>(Frame % kFramesInFlight);
    m_QuadCount = 0;
    m_Batches.clear();
}

void RenderProcessDefault::Add(const tp::tanda::CompositionNode& Root)
{
    if (!Root.IsDrawn())
    {
        return;
    }

    for (auto Child = Root.GetChildren().rbegin(); Child != Root.GetChildren().rend(); ++Child)
    {
        if (!(*Child)->IsDrawn())
        {
            continue;
        }

        std::vector<Vector2> Mask = (*Child)->GetMask();
        const bool HasMask = Mask.size() >= kFewestCorners;

        if (HasMask)
        {
            std::ranges::transform(Mask, Mask.begin(), [&Child](const Vector2& Corner) { return (*Child)->GetWorld().Apply(Corner); });
            m_Masks.push_back(std::move(Mask));
        }

        if (const auto* Inner = dynamic_cast<const tp::tanda::CompositionNode*>(Child->get()))
        {
            Add(*Inner);
        }
        else if (const auto* Part = dynamic_cast<const tp::tanda::SpriteShapeNode*>(Child->get()))
        {
            AddSpriteShape(*Part);
        }
        else if (const auto* Picture = dynamic_cast<const tp::tanda::SpriteNode*>(Child->get()))
        {
            AddSprite(*Picture);
        }
        else if (const auto* Area = dynamic_cast<const tp::tanda::ShapeNode*>(Child->get()))
        {
            AddShape(*Area);
        }
        else if (const auto* Text = dynamic_cast<const tp::tanda::TextNode*>(Child->get()))
        {
            AddText(*Text);
        }

        if (HasMask)
        {
            m_Masks.pop_back();
        }
    }
}

void RenderProcessDefault::AddWithOverlay(const Quad& Picture, const tp::tanda::NodeBase& Node)
{
    using Overlay = tp::tanda::NodeBase::Overlay;

    const std::optional<Overlay> Cover = Node.GetOverlay();

    if (!Cover)
    {
        Add(Picture);
        return;
    }

    // Only at its full strength it is multiplied; else, whatever the mode, it lies over the picture.
    if (Cover->m_BlendMode == Overlay::kMultiply && Cover->m_Strength >= 1.0f)
    {
        Quad Colored = Picture;

        for (Vertex& Corner : Colored.m_Corners)
        {
            std::transform(std::begin(Cover->m_Color), std::end(Cover->m_Color), Corner.m_Color, Corner.m_Color, std::multiplies<float>());
        }

        Add(Colored);
        return;
    }

    Quad Layer = Picture;

    for (Vertex& Corner : Layer.m_Corners)
    {
        std::copy(std::begin(Cover->m_Color), std::end(Cover->m_Color), Corner.m_Color);
        Corner.m_Color[3] *= Cover->m_Strength;
        Corner.m_Flags |= VertexFlag_Tint;
    }

    Add(Picture);
    Add(Layer);
}

/** @brief 0x140059860 with 0x140065680 (read): the sprite's rectangle through the node's matrix, white, with its opacity. */
void RenderProcessDefault::AddSprite(const tp::tanda::SpriteNode& Node)
{
    if (Node.GetSprite() == nullptr || Node.GetTexture() == nullptr || !Node.GetTexture()->GetTextureView())
    {
        return;
    }

    const tp::tanda::Sprite& Source = *Node.GetSprite();
    const Vector2 Size = Node.GetSize();

    Quad Picture = {};
    Picture.m_pTexture = &Node.GetTexture()->GetTextureView();
    Picture.m_BlendMode = Node.GetLayer()->m_BlendMode;

    for (uint32_t Index = 0; Index < kCornersPerQuad; ++Index)
    {
        const bool IsRight = (Index & 1) != 0;
        const bool IsBottom = (Index & 2) != 0;
        const Vector2 Position = Node.GetWorld().Apply({ IsRight ? Size.m_X : 0.0f, IsBottom ? Size.m_Y : 0.0f });

        Vertex& Corner = Picture.m_Corners[Index];
        Corner.m_Position[0] = Position.m_X;
        Corner.m_Position[1] = Position.m_Y;
        Corner.m_TexCoord[0] = IsRight ? Source.m_Right : Source.m_Left;
        Corner.m_TexCoord[1] = IsBottom ? Source.m_Bottom : Source.m_Top;
        std::fill_n(Corner.m_Color, 3, Node.GetLight());
        Corner.m_Color[3] = Node.GetOpacity();
    }

    AddWithOverlay(Picture, Node);
}

/**
 * @brief A picture cut out along its corners, a triangle to a quad: many of the outlines have corners that point inwards. Some reach beyond
 * the picture, where the texture has another one (measured), so they end at its edges.
 */
void RenderProcessDefault::AddSpriteShape(const tp::tanda::SpriteShapeNode& Node)
{
    const std::vector<Vector2> Corners = Node.GetCorners();
    const Vector2 Size = Node.GetSize();

    if (Node.GetSprite() == nullptr || Node.GetTexture() == nullptr || !Node.GetTexture()->GetTextureView() ||
        Corners.size() < kFewestCorners || Size.m_X <= 0.0f || Size.m_Y <= 0.0f)
    {
        return;
    }

    const tp::tanda::Sprite& Source = *Node.GetSprite();
    const tp::tanda::Affine& World = Node.GetWorld();
    m_Masks.push_back({ World.Apply({ 0.0f, 0.0f }), World.Apply({ Size.m_X, 0.0f }), World.Apply(Size), World.Apply({ 0.0f, Size.m_Y }) });

    for (const std::array<size_t, 3>& Triangle : tp::tanda::CutIntoTriangles(Corners))
    {
        const std::array<size_t, kCornersPerQuad> Around = { Triangle[0], Triangle[1], Triangle[2], Triangle[2] };

        Quad Picture = {};
        Picture.m_pTexture = &Node.GetTexture()->GetTextureView();
        Picture.m_BlendMode = Node.GetLayer()->m_BlendMode;

        for (uint32_t Index = 0; Index < kCornersPerQuad; ++Index)
        {
            const Vector2& Corner = Corners[Around[Index]];
            const Vector2 Position = Node.GetWorld().Apply(Corner);

            Vertex& New = Picture.m_Corners[Index];
            New.m_Position[0] = Position.m_X;
            New.m_Position[1] = Position.m_Y;
            New.m_TexCoord[0] = Source.m_Left + (Source.m_Right - Source.m_Left) * Corner.m_X / Size.m_X;
            New.m_TexCoord[1] = Source.m_Top + (Source.m_Bottom - Source.m_Top) * Corner.m_Y / Size.m_Y;
            std::fill_n(New.m_Color, 3, 1.0f);
            New.m_Color[3] = Node.GetOpacity();
        }

        AddWithOverlay(Picture, Node);
    }

    m_Masks.pop_back();
}

/** @brief In place of 0x14005F860, which cuts any outline into triangles: a white texture in the shape's colour. */
void RenderProcessDefault::AddShape(const tp::tanda::ShapeNode& Node)
{
    // From around the area to the order of two triangles that share their second and third corner.
    static constexpr size_t kAroundToQuad[kCornersPerQuad] = { 0, 1, 3, 2 };

    const std::vector<Vector2> Corners = Node.GetCorners();
    float Color[3] = {};

    if (Corners.empty())
    {
        return;
    }

    Node.GetFillColor(Color);

    Quad Picture = {};
    Picture.m_pTexture = &m_WhiteView;
    Picture.m_BlendMode = Node.GetLayer()->m_BlendMode;

    for (uint32_t Index = 0; Index < kCornersPerQuad; ++Index)
    {
        const Vector2 Position = Node.GetWorld().Apply(Corners[kAroundToQuad[Index]]);

        Vertex& Corner = Picture.m_Corners[Index];
        Corner.m_Position[0] = Position.m_X;
        Corner.m_Position[1] = Position.m_Y;
        std::copy(std::begin(Color), std::end(Color), Corner.m_Color);
        Corner.m_Color[3] = Node.GetOpacity();
    }

    Add(Picture);
}

/** @brief The plain letters of 0x140058FC0, as 0x1400669C0 writes them (read). Not here yet: glow, shadow and the second outline. */
void RenderProcessDefault::AddTextPicture(const tp::tanda::Letter& Part, const tp::tanda::TextNode& Node)
{
    if (Part.m_Picture.m_pSprite == nullptr || Part.m_Picture.m_pTexture == nullptr || !Part.m_Picture.m_pTexture->GetTextureView())
    {
        return;
    }

    const tp::tanda::Sprite& Source = *Part.m_Picture.m_pSprite;
    Quad Picture = {};
    Picture.m_pTexture = &Part.m_Picture.m_pTexture->GetTextureView();
    Picture.m_BlendMode = Node.GetLayer()->m_BlendMode;

    for (uint32_t Index = 0; Index < kCornersPerQuad; ++Index)
    {
        const bool IsRight = (Index & 1) != 0;
        const bool IsBottom = (Index & 2) != 0;
        const Vector2 Position = Node.GetWorld().Apply({ IsRight ? Part.m_Right : Part.m_Left, IsBottom ? Part.m_Bottom : Part.m_Top });

        Vertex& Corner = Picture.m_Corners[Index];
        Corner.m_Position[0] = Position.m_X;
        Corner.m_Position[1] = Position.m_Y;
        Corner.m_TexCoord[0] = IsRight ? Source.m_Right : Source.m_Left;
        Corner.m_TexCoord[1] = IsBottom ? Source.m_Bottom : Source.m_Top;
        std::fill_n(Corner.m_Color, 3, 1.0f);
        Corner.m_Color[3] = Node.GetOpacity();
    }

    Add(Picture);
}

/**
 * @brief The letters as they are, then once more in the colour of the overlay, if there is one: 0x140058FC0 (read) does it in passes, of
 * which these are the numbers 0 and 1.
 */
void RenderProcessDefault::AddText(const tp::tanda::TextNode& Node)
{
    static constexpr float kLeastStrength = 0.01f;

    AddSoftLetters(Node, Node.GetShadow());
    AddSoftLetters(Node, Node.GetGlow());

    LetterPass Letters = { .m_BlendMode = Node.GetLayer()->m_BlendMode, .m_bHasPictures = true };
    std::ranges::copy(Node.GetColor(), Letters.m_Color);
    std::ranges::copy(Node.GetLayer()->GetSource<tp::tanda::TextSource>().m_OutlineColor, Letters.m_Color1);
    Letters.m_Color[3] = Node.GetOpacity();
    AddLetters(Node, Letters);

    const std::optional<tp::tanda::NodeBase::Overlay> Cover = Node.GetOverlay();

    if (Cover && Cover->m_Strength > kLeastStrength)
    {
        LetterPass Over = Letters;
        Over.m_BlendMode = Cover->m_BlendMode;
        Over.m_Flags = VertexFlag_Tint;
        Over.m_bHasPictures = false;
        std::ranges::copy(Cover->m_Color, Over.m_Color);
        Over.m_Color[3] = Cover->m_Strength * Node.GetOpacity();
        AddLetters(Node, Over);
    }
}

/**
 * @brief One pass of 0x140065C10 (read): without a cover the letters as they are, with one all in its colour. Pictures between the letters
 * are only in the first.
 */
void RenderProcessDefault::AddLetters(const tp::tanda::TextNode& Node, const LetterPass& Pass)
{
    for (const tp::tanda::Letter& Part : Node.GetLetters())
    {
        if (Part.m_pGlyph == nullptr)
        {
            if (Pass.m_bHasPictures)
            {
                AddTextPicture(Part, Node);
            }

            continue;
        }

        const tp::tanda::FontGlyph& Glyph = *Part.m_pGlyph;
        const gx::ResTexture* Texture = Node.GetTexture(Glyph);

        if (Texture == nullptr || !Texture->GetTextureView())
        {
            continue;
        }

        Quad Picture = {};
        Picture.m_pTexture = &Texture->GetTextureView();
        Picture.m_BlendMode = Pass.m_BlendMode;

        for (uint32_t Index = 0; Index < kCornersPerQuad; ++Index)
        {
            const bool IsRight = (Index & 1) != 0;
            const bool IsBottom = (Index & 2) != 0;
            const Vector2 Place = { (IsRight ? Part.m_Right : Part.m_Left) + Pass.m_Offset.m_X,
                                    (IsBottom ? Part.m_Bottom : Part.m_Top) + Pass.m_Offset.m_Y };
            const Vector2 Position = Node.GetWorld().Apply(Place);

            Vertex& Corner = Picture.m_Corners[Index];
            Corner.m_Position[0] = Position.m_X;
            Corner.m_Position[1] = Position.m_Y;
            Corner.m_TexCoord[0] = IsRight ? Glyph.m_Right : Glyph.m_Left;
            Corner.m_TexCoord[1] = IsBottom ? Glyph.m_Bottom : Glyph.m_Top;
            std::ranges::copy(Pass.m_Color, Corner.m_Color);
            std::ranges::copy(Pass.m_Color1, Corner.m_Color1);
            Corner.m_Color2[1] = Node.GetOutlineWidth();
            Corner.m_Flags = Pass.m_Flags | VertexFlag_DistanceField | (uint32_t{ Glyph.m_Channel } << kChannelShift) |
                             (Glyph.m_UsesMedian != 0 ? VertexFlag_DistanceFieldRgb : 0u);
        }

        Add(Picture);
    }
}

void RenderProcessDefault::AddSoftLetters(const tp::tanda::TextNode& Node, const std::optional<tp::tanda::TextNode::SoftLetters>& Soft)
{
    if (!Soft || Soft->m_Strength <= 0.0f)
    {
        return;
    }

    LetterPass Pass = { .m_BlendMode = Soft->m_BlendMode,
                        .m_Color1 = { Soft->m_Outside, Soft->m_Inside },
                        .m_Flags = VertexFlag_SoftEdge,
                        .m_Offset = Soft->m_Offset };
    std::ranges::copy(Soft->m_Color, Pass.m_Color);
    Pass.m_Color[3] = Soft->m_Strength * Node.GetOpacity();
    AddLetters(Node, Pass);
}

void RenderProcessDefault::AddText(std::string_view Text, const tp::tanda::TextSource& Style, const tp::tanda::ResFontSdf& Font,
                                   const res::ResourcePack& FontPack, const Vector2& Place, float Opacity)
{
    if (Font.GetParam() == nullptr)
    {
        return;
    }

    std::vector<const gx::ResTexture*> Textures;

    for (const tp::tanda::FontTexture& Texture : Font.GetParam()->m_Textures.Get())
    {
        const std::string FileName = std::string(Texture.m_Name.m_Text.Get()) + ".rtex";
        Textures.push_back(dynamic_cast<const gx::ResTexture*>(FontPack.Find(fnd::HashTextPtr(FileName.c_str()))));
    }

    for (const tp::tanda::Letter& Part : tp::tanda::LayOutText(Text, Style, Font))
    {
        const tp::tanda::FontGlyph* const pGlyph = Part.m_pGlyph;
        const gx::ResTexture* const pTexture =
            pGlyph != nullptr && pGlyph->m_TextureIndex < Textures.size() ? Textures[pGlyph->m_TextureIndex] : nullptr;

        if (pTexture == nullptr || !pTexture->GetTextureView())
        {
            continue;
        }

        Quad Picture = {};
        Picture.m_pTexture = &pTexture->GetTextureView();

        for (uint32_t Index = 0; Index < kCornersPerQuad; ++Index)
        {
            const bool IsRight = (Index & 1) != 0;
            const bool IsBottom = (Index & 2) != 0;

            Vertex& Corner = Picture.m_Corners[Index];
            Corner.m_Position[0] = Place.m_X + (IsRight ? Part.m_Right : Part.m_Left);
            Corner.m_Position[1] = Place.m_Y + (IsBottom ? Part.m_Bottom : Part.m_Top);
            Corner.m_TexCoord[0] = IsRight ? pGlyph->m_Right : pGlyph->m_Left;
            Corner.m_TexCoord[1] = IsBottom ? pGlyph->m_Bottom : pGlyph->m_Top;
            std::copy(std::begin(Style.m_Color), std::end(Style.m_Color), Corner.m_Color);
            Corner.m_Color[3] = Opacity;
            Corner.m_Flags = VertexFlag_DistanceField | (uint32_t{ pGlyph->m_Channel } << kChannelShift) |
                             (pGlyph->m_UsesMedian != 0 ? VertexFlag_DistanceFieldRgb : 0u);
        }

        Add(Picture);
    }
}

void RenderProcessDefault::AddRectangle(const Vector2& LeftTop, const Vector2& RightBottom, const std::array<float, 4>& Color)
{
    Quad Picture = {};
    Picture.m_pTexture = &m_WhiteView;

    for (uint32_t Index = 0; Index < kCornersPerQuad; ++Index)
    {
        Vertex& Corner = Picture.m_Corners[Index];
        Corner.m_Position[0] = (Index & 1) != 0 ? RightBottom.m_X : LeftTop.m_X;
        Corner.m_Position[1] = (Index & 2) != 0 ? RightBottom.m_Y : LeftTop.m_Y;
        std::copy(Color.begin(), Color.end(), Corner.m_Color);
    }

    Add(Picture);
}

/**
 * @brief The matrices of 0x140473A30 with 0x140471C70 (read), multiplied out for a point of the canvas: the camera is 1000 pixels away from
 * its target, sees one radian from top to bottom and shows the target in the middle.
 */
Vector2 RenderProcessDefault::PageCamera::Project(const Vector2& Point) const noexcept
{
    static constexpr float kDistance = 1000.0f;
    static constexpr float kHalfView = 0.5f; // radians
    static constexpr Vector2 kMiddle = { 960.0f, 540.0f };

    const Vector2 Way = { Point.m_X - m_Target.m_X, Point.m_Y - m_Target.m_Y };
    const float Depth = kDistance + sinf(m_Pitch) * Way.m_Y;
    const float Scale = kMiddle.m_Y / tanf(kHalfView) / Depth;

    return { kMiddle.m_X + Scale * Way.m_X, kMiddle.m_Y + Scale * cosf(m_Pitch) * Way.m_Y };
}

void RenderProcessDefault::Add(const tp::tanda::CompositionNode& Root, const PageCamera& Camera)
{
    m_pCamera = &Camera;
    Add(Root);
    m_pCamera = nullptr;
}

/** @brief On which side of a line a point is: 0 on it, above 0 where the inside of an outline is that goes round to the right. */
static float GetSide(const Vector2& From, const Vector2& To, const RenderProcessDefault::Vertex& Corner) noexcept
{
    return (To.m_X - From.m_X) * (Corner.m_Position[1] - From.m_Y) - (To.m_Y - From.m_Y) * (Corner.m_Position[0] - From.m_X);
}

/** @brief A corner on the way from one to the other; the flags are the same everywhere. */
static RenderProcessDefault::Vertex Mix(const RenderProcessDefault::Vertex& From, const RenderProcessDefault::Vertex& To,
                                        float Share) noexcept
{
    RenderProcessDefault::Vertex Mixed = From;

    const auto MixAll = [Share](auto& Values, const auto& Others)
    {
        for (size_t Index = 0; Index < std::size(Values); ++Index)
        {
            Values[Index] += (Others[Index] - Values[Index]) * Share;
        }
    };

    MixAll(Mixed.m_Position, To.m_Position);
    MixAll(Mixed.m_TexCoord, To.m_TexCoord);
    MixAll(Mixed.m_Color, To.m_Color);
    MixAll(Mixed.m_Color1, To.m_Color1);
    MixAll(Mixed.m_Color2, To.m_Color2);
    MixAll(Mixed.m_HueSaturation, To.m_HueSaturation);

    return Mixed;
}

std::vector<RenderProcessDefault::Vertex> RenderProcessDefault::Cut(const std::vector<Vertex>& Area, const std::vector<Vector2>& Mask)
{
    float TwiceTheArea = 0.0f;

    for (size_t Index = 0; Index < Mask.size(); ++Index)
    {
        const Vector2& Next = Mask[(Index + 1) % Mask.size()];
        TwiceTheArea += Mask[Index].m_X * Next.m_Y - Next.m_X * Mask[Index].m_Y;
    }

    // One edge of the mask after the other takes away what is beyond it.
    const float Inside = TwiceTheArea < 0.0f ? -1.0f : 1.0f;
    std::vector<Vertex> Left = Area;

    for (size_t Edge = 0; Edge < Mask.size(); ++Edge)
    {
        const Vector2& From = Mask[Edge];
        const Vector2& To = Mask[(Edge + 1) % Mask.size()];
        const std::vector<Vertex> Before = std::exchange(Left, {});

        for (size_t Index = 0; Index < Before.size(); ++Index)
        {
            const Vertex& Corner = Before[Index];
            const Vertex& Next = Before[(Index + 1) % Before.size()];
            const float Side = GetSide(From, To, Corner) * Inside;
            const float NextSide = GetSide(From, To, Next) * Inside;

            if (Side >= 0.0f)
            {
                Left.push_back(Corner);
            }

            if ((Side >= 0.0f) != (NextSide >= 0.0f))
            {
                Left.push_back(Mix(Corner, Next, Side / (Side - NextSide)));
            }
        }
    }

    return Left;
}

void RenderProcessDefault::Add(const Quad& Picture)
{
    if (m_Masks.empty())
    {
        Write(Picture);
        return;
    }

    const auto& Corners = Picture.m_Corners;
    std::vector<Vertex> Area = { Corners[0], Corners[1], Corners[3], Corners[2] };

    for (const std::vector<Vector2>& Mask : m_Masks)
    {
        Area = Cut(Area, Mask);
    }

    for (size_t First = 1; First + 1 < Area.size(); First += 2)
    {
        const std::array<size_t, kCornersPerQuad> Around = GetFanQuad(First, Area.size());
        Quad Part = Picture;

        for (size_t Index = 0; Index < Around.size(); ++Index)
        {
            Part.m_Corners[Index] = Area[Around[Index]];
        }

        Write(Part);
    }
}

/** @brief A mask lies on the canvas, so the camera comes after the cut. */
void RenderProcessDefault::Write(const Quad& Picture)
{
    if (m_pDevice == nullptr)
    {
        return;
    }

    if (m_QuadCount == kMaxQuads)
    {
        if (!std::exchange(m_bWasFull, true))
        {
            capgras::Log("the UI has more than %u pictures, and the last ones are missing", kMaxQuads);
        }

        return;
    }

    Vertex Corners[kCornersPerQuad];
    std::copy(std::begin(Picture.m_Corners), std::end(Picture.m_Corners), Corners);

    if (m_pCamera != nullptr)
    {
        for (Vertex& Corner : Corners)
        {
            const Vector2 Seen = m_pCamera->Project({ Corner.m_Position[0], Corner.m_Position[1] });
            Corner.m_Position[0] = Seen.m_X;
            Corner.m_Position[1] = Seen.m_Y;
        }
    }

    memcpy(m_Vertices->GetMemory(m_FrameSlot) + size_t{ m_QuadCount } * sizeof(Corners), Corners, sizeof(Corners));

    const uint32_t Blend = GetPipelineIndex(Picture.m_BlendMode);
    const bool IsSimple = Picture.m_Corners[0].m_Flags == 0;
    Batch* Last = !m_Batches.empty() ? &m_Batches.back() : nullptr;

    if (Last != nullptr && Last->m_pTexture->Get() == Picture.m_pTexture->Get() && Last->m_Blend == Blend && Last->m_bSimple == IsSimple)
    {
        ++Last->m_QuadCount;
    }
    else
    {
        m_Batches.push_back({ Picture.m_pTexture, Blend, IsSimple, m_QuadCount, 1 });
    }

    ++m_QuadCount;
}

rhi::DescriptorSet& RenderProcessDefault::GetDescriptors(const rhi::RefPtr<rhi::TextureView>& Texture)
{
    rhi::RefPtr<rhi::DescriptorSet>& Set = m_Descriptors[m_FrameSlot][Texture.Get()];

    if (!Set)
    {
        Set = rhi::RefPtr<rhi::DescriptorSet>::Adopt(new rhi::DescriptorSet());
        Set->SetConstants(0, rhi::StageMask_Vertex, m_ConstantViews[m_FrameSlot]);
        Set->SetTexture(0, rhi::StageMask_Pixel, Texture);
        Set->SetSampler(0, rhi::StageMask_Pixel, m_Sampler);
        Set->SetSampler(1, rhi::StageMask_Pixel, m_Sampler); // for a mask, which no picture has yet
    }

    return *Set;
}

void RenderProcessDefault::RecordUploads(rhi::CommandList& Commands)
{
    if (m_White && !m_bWhiteCopied)
    {
        Commands.CopyTextureRegion(*m_White, 0, *m_WhiteUpload, 0);
        m_bWhiteCopied = true;
    }
}

void RenderProcessDefault::Record(rhi::CommandList& Commands, const Vector2& CanvasSize)
{
    if (m_pDevice == nullptr || m_Batches.empty())
    {
        return;
    }

    // From the canvas, which starts at the left top, to Direct3D's -1 to 1.
    SceneConstants Constants = {};
    Constants.m_ViewProjection[0][0] = 2.0f / CanvasSize.m_X;
    Constants.m_ViewProjection[0][3] = -1.0f;
    Constants.m_ViewProjection[1][1] = -2.0f / CanvasSize.m_Y;
    Constants.m_ViewProjection[1][3] = 1.0f;
    Constants.m_ViewProjection[2][2] = 1.0f;
    Constants.m_ViewProjection[3][3] = 1.0f;
    memcpy(m_Constants->GetMemory(m_FrameSlot), &Constants, sizeof(Constants));

    Commands.BeginEvent(L"Tanda");
    Commands.SetVertexBuffer(*m_VertexViews[m_FrameSlot]);
    Commands.SetIndexBuffer(*m_Indices);

    for (const Batch& Part : m_Batches)
    {
        Commands.SetPipelineState(Part.m_bSimple ? *m_SimplePipelines[Part.m_Blend] : *m_FullPipelines[Part.m_Blend]);
        Commands.SetDescriptorSet(GetDescriptors(*Part.m_pTexture));
        Commands.DrawIndexed(Part.m_QuadCount * kIndicesPerQuad, Part.m_FirstQuad * kIndicesPerQuad);
    }

    Commands.EndEvent();
}

} // namespace tp::fwk::tanda
