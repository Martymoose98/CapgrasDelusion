#include "libtp/tanda/Node.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "capgras/Log.h"
#include "libtp/gx/ResTexture.h"

namespace tp::tanda
{

static constexpr float kLetterEdge = 0.5f; // where a letter ends in a distance field
static constexpr uint32_t kMaxDepth = 16; // ours: a composition that shows itself would never end

Vector2 Affine::Apply(const Vector2& Point) const noexcept
{
    return { m_Rows[0][0] * Point.m_X + m_Rows[0][1] * Point.m_Y + m_Rows[0][2],
             m_Rows[1][0] * Point.m_X + m_Rows[1][1] * Point.m_Y + m_Rows[1][2] };
}

Affine Affine::operator*(const Affine& Inner) const noexcept
{
    Affine Result;

    for (size_t Row = 0; Row < std::size(m_Rows); ++Row)
    {
        const float(&Outer)[3] = m_Rows[Row];

        for (size_t Column = 0; Column < std::size(Outer); ++Column)
        {
            Result.m_Rows[Row][Column] = Outer[0] * Inner.m_Rows[0][Column] + Outer[1] * Inner.m_Rows[1][Column];
        }

        Result.m_Rows[Row][2] += Outer[2];
    }

    return Result;
}

// ---- NodeBase ------------------------------------------------------------------------------------------------------

void NodeBase::Evaluate(float OwnerTime, float OwnerOpacity, bool OwnerDrawn) noexcept
{
    m_OwnerTime = OwnerTime;

    if (m_pLayer != nullptr)
    {
        const Transform& Properties = *m_pLayer->m_Transform.Get();
        m_Anchor = tanda::Evaluate(Properties.m_Anchor, OwnerTime);
        m_Scale = tanda::Evaluate(Properties.m_Scale, OwnerTime);
        m_Rotation = tanda::Evaluate(Properties.m_Rotation, OwnerTime);
        m_Opacity = tanda::Evaluate(Properties.m_Opacity, OwnerTime);
        m_Position = Properties.m_Position.m_Count > 0 ? tanda::Evaluate(Properties.m_Position, OwnerTime)
                                                       : Vector2{ tanda::Evaluate(Properties.m_PositionX, OwnerTime),
                                                                  tanda::Evaluate(Properties.m_PositionY, OwnerTime) };
    }

    const bool IsInTime = m_pLayer == nullptr || (OwnerTime >= m_pLayer->m_Start && OwnerTime <= m_pLayer->m_End);
    m_WorldOpacity = OwnerOpacity * m_Opacity * m_Fade;
    m_bDrawn = OwnerDrawn && m_bVisible && IsInTime && m_WorldOpacity > 0.0f && m_Scale.m_X != 0.0f && m_Scale.m_Y != 0.0f;
}

template <typename Effect>
const Effect* NodeBase::FindEffect(EffectType Kind) const noexcept
{
    if (m_pLayer == nullptr)
    {
        return nullptr;
    }

    for (const fnd::RelPtr<uint32_t>& Entry : m_pLayer->m_Effects.Get())
    {
        if (static_cast<EffectType>(*Entry.Get()) == Kind)
        {
            return reinterpret_cast<const Effect*>(Entry.Get());
        }
    }

    return nullptr;
}

std::optional<NodeBase::Overlay> NodeBase::GetOwnOverlay(void) const noexcept
{
    const auto* const pSource = FindEffect<ColorOverlay>(EffectType::ColorOverlay);

    if (pSource == nullptr)
    {
        return std::nullopt;
    }

    Overlay Found;
    Found.m_BlendMode = tanda::Evaluate(pSource->m_BlendMode, m_OwnerTime);
    Found.m_Strength = tanda::Evaluate(pSource->m_Strength, m_OwnerTime);
    tanda::Evaluate(pSource->m_Color, m_OwnerTime, Found.m_Color);

    return Found;
}

std::optional<NodeBase::Overlay> NodeBase::GetOverlay(void) const noexcept
{
    if (const std::optional<Overlay> Own = GetOwnOverlay(); Own || m_pOwner == nullptr)
    {
        return Own;
    }

    if (const std::optional<Overlay> Around = static_cast<const NodeBase*>(m_pOwner)->GetOwnOverlay())
    {
        return Around;
    }

    // In a composition of another file, that of the place where it was put: for the white arrows on light paper the files have a dark one.
    for (const CompositionNode* pRoot = m_pOwner; pRoot != nullptr; pRoot = pRoot->GetOwner())
    {
        if (const NodeBase* const pPlace = pRoot->GetPlace())
        {
            return pPlace->GetOwnOverlay();
        }
    }

    return std::nullopt;
}

/** @brief The corners of an outline at a time. That they go straight from key to key is inferred. */
static std::vector<Vector2> EvaluateOutline(const std::span<const SpriteShapeKey> Keys, float Time)
{
    std::vector<Vector2> Corners;

    if (Keys.empty())
    {
        return Corners;
    }

    const auto IsLater = [Time](const SpriteShapeKey& Key) { return Key.m_Time > Time; };
    const auto Next = std::find_if(Keys.begin(), Keys.end(), IsLater);
    const SpriteShapeKey& To = Next != Keys.end() ? *Next : Keys.back();
    const SpriteShapeKey& From = Next != Keys.begin() && Next != Keys.end() ? *(Next - 1) : To;
    const float Share = To.m_Time > From.m_Time ? (Time - From.m_Time) / (To.m_Time - From.m_Time) : 1.0f;
    const size_t Count = std::min(From.m_Points.m_Count, To.m_Points.m_Count);

    for (size_t Index = 0; Index < Count; ++Index)
    {
        const float(&Old)[2] = From.m_Points.Get()[Index];
        const float(&New)[2] = To.m_Points.Get()[Index];
        Corners.push_back({ Old[0] + (New[0] - Old[0]) * Share, Old[1] + (New[1] - Old[1]) * Share });
    }

    return Corners;
}

std::vector<Vector2> NodeBase::GetMask(void) const
{
    if (m_pLayer != nullptr)
    {
        for (const fnd::RelPtr<uint32_t>& Effect : m_pLayer->m_Effects.Get())
        {
            if (static_cast<EffectType>(*Effect.Get()) == EffectType::Mask)
            {
                return EvaluateOutline(reinterpret_cast<const LayerMask*>(Effect.Get())->m_Path.Get(), m_OwnerTime);
            }
        }
    }

    return {};
}

void NodeBase::ComputeWorld(const Affine& Parent) noexcept
{
    const float Cosine = std::cos(m_Rotation + m_Turn);
    const float Sine = std::sin(m_Rotation + m_Turn);

    Affine Local;
    Local.m_Rows[0][0] = m_Scale.m_X * Cosine;
    Local.m_Rows[0][1] = -m_Scale.m_Y * Sine;
    Local.m_Rows[1][0] = m_Scale.m_X * Sine;
    Local.m_Rows[1][1] = m_Scale.m_Y * Cosine;

    // The anchor is the point of the layer that lies at the position.
    const Vector2 Offset = Local.Apply(m_Anchor);
    Local.m_Rows[0][2] = m_Position.m_X + m_Offset.m_X - Offset.m_X;
    Local.m_Rows[1][2] = m_Position.m_Y + m_Offset.m_Y - Offset.m_Y;

    m_World = Parent * Local;
}

// ---- SpriteNode ----------------------------------------------------------------------------------------------------

Vector2 SpriteNode::GetSize(void) const noexcept
{
    return m_pSprite != nullptr ? Vector2{ static_cast<float>(m_pSprite->m_Width), static_cast<float>(m_pSprite->m_Height) } : Vector2();
}

std::vector<Vector2> SpriteShapeNode::GetCorners(void) const
{
    return EvaluateOutline(GetLayer()->GetSource<SpriteShapeSource>().m_Path.Get(), GetOwner()->GetTime());
}

// ---- ShapeNode -----------------------------------------------------------------------------------------------------

std::vector<Vector2> ShapeNode::GetCorners(void) const
{
    const ShapeSource& Source = GetLayer()->GetSource<ShapeSource>();
    std::vector<Vector2> Corners = EvaluateOutline(Source.m_Path.Get(), GetOwner()->GetTime());

    if (Source.m_FillColor.m_Count == 0 || Corners.size() != kCornerCount)
    {
        capgras::NotBuilt(0x14005F860, "UI shapes that are not filled quadrilaterals");
        Corners.clear();
    }

    return Corners;
}

void ShapeNode::GetFillColor(float (&Color)[3]) const noexcept
{
    tanda::Evaluate(GetLayer()->GetSource<ShapeSource>().m_FillColor, GetOwner()->GetTime(), Color);
}

// ---- TextNode ------------------------------------------------------------------------------------------------------

void TextNode::SetText(const std::string& Text, const ResFontSdf& Font, const res::ResourcePack& FontPack)
{
    static constexpr float kWidestOutline = 0.8f;

    const TextSource& Source = GetLayer()->GetSource<TextSource>();
    m_Text = Text;
    m_pFont = &Font;
    m_pFontPack = &FontPack;
    m_PictureRevision = GetTextPictures() != nullptr ? GetTextPictures()->GetRevision() : 0;
    m_Letters = LayOutText(m_Text, Source, Font);
    m_Textures.clear();

    if (Font.GetParam() == nullptr)
    {
        return;
    }

    const tpTandaFontSdfParam& Param = *Font.GetParam();

    for (const FontTexture& Texture : Param.m_Textures.Get())
    {
        const std::string FileName = std::string(Texture.m_Name.m_Text.Get()) + ".rtex";
        m_Textures.push_back(dynamic_cast<const gx::ResTexture*>(FontPack.Find(fnd::HashTextPtr(FileName.c_str()))));
    }

    // From pixels of the text's size to the distance field, which reaches half its size to either side of the letter's edge.
    const float Pixels = static_cast<float>(Source.m_OutlineWidth) * 0.5f * static_cast<float>(Param.m_Size);
    const float Width = Pixels / (static_cast<float>(Source.m_Size) * Param.m_DistanceSize);
    m_OutlineWidth = std::clamp(Width, 0.0f, kWidestOutline) * 0.5f;
}

void TextNode::Update(float /*DeltaSeconds*/)
{
    const auto IsPicture = [](const Letter& Part) { return Part.m_pGlyph == nullptr; };

    if (GetTextPictures() == nullptr || GetTextPictures()->GetRevision() == m_PictureRevision ||
        std::none_of(m_Letters.begin(), m_Letters.end(), IsPicture))
    {
        return;
    }

    SetText(std::string(m_Text), *m_pFont, *m_pFontPack);
}

float TextNode::GetEdge(float Pixels) const noexcept
{
    const float Reach = m_pFont != nullptr && m_pFont->GetParam() != nullptr ? m_pFont->GetParam()->m_DistanceSize : 0.0f;
    const float Outline = GetLayer()->GetSource<TextSource>().m_OutlineWidth;
    const float Share = Reach != 0.0f ? (Outline + Pixels) / Reach : 0.0f;

    return (1.0f - std::clamp(Share, 0.0f, 1.0f)) * kLetterEdge;
}

/** @brief What a glow and a shadow have in common, but for where they are whole. */
template <typename Effect>
static TextNode::SoftLetters EvaluateSoftLetters(const Effect& Source, float Time)
{
    TextNode::SoftLetters Found;
    Found.m_BlendMode = tanda::Evaluate(Source.m_BlendMode, Time);
    Found.m_Strength = tanda::Evaluate(Source.m_Strength, Time);
    tanda::Evaluate(Source.m_Color, Time, Found.m_Color);

    return Found;
}

std::optional<TextNode::SoftLetters> TextNode::GetGlow(void) const noexcept
{
    const auto* const pSource = FindEffect<OuterGlow>(EffectType::OuterGlow);

    if (pSource == nullptr)
    {
        return std::nullopt;
    }

    // Whole at the edge of the letters with their outline, or further out by its spread.
    const float Letters = kLetterEdge - m_OutlineWidth;
    SoftLetters Found = EvaluateSoftLetters(*pSource, GetOwnerTime());
    Found.m_Outside = GetEdge(tanda::Evaluate(pSource->m_Size, GetOwnerTime()));
    Found.m_Inside = Letters + (Found.m_Outside - Letters) * tanda::Evaluate(pSource->m_Spread, GetOwnerTime());

    return Found;
}

std::optional<TextNode::SoftLetters> TextNode::GetShadow(void) const noexcept
{
    static constexpr float kWhole = 0.7f; // inside the letters: the shadow is thinner than they are
    static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

    const auto* const pSource = FindEffect<DropShadow>(EffectType::DropShadow);

    if (pSource == nullptr)
    {
        return std::nullopt;
    }

    // It falls to the other side of the light; an angle goes against the clock, while y goes down.
    const float Angle = tanda::Evaluate(pSource->m_Angle, GetOwnerTime()) * kRadiansPerDegree + std::numbers::pi_v<float>;
    const float Distance = tanda::Evaluate(pSource->m_Distance, GetOwnerTime());

    SoftLetters Found = EvaluateSoftLetters(*pSource, GetOwnerTime());
    Found.m_Outside = GetEdge(tanda::Evaluate(pSource->m_Size, GetOwnerTime()));
    Found.m_Inside = kWhole - (kWhole - Found.m_Outside) * tanda::Evaluate(pSource->m_Spread, GetOwnerTime());
    Found.m_Offset = { std::cos(Angle) * Distance, -std::sin(Angle) * Distance };

    if (m_ShadowColor)
    {
        std::ranges::copy(*m_ShadowColor, Found.m_Color);
    }

    return Found;
}

std::array<float, 3> TextNode::GetColor(void) const noexcept
{
    return m_Color.value_or(std::to_array(GetLayer()->GetSource<TextSource>().m_Color));
}

std::optional<NodeBase::Overlay> TextNode::GetOverlay(void) const noexcept
{
    std::optional<Overlay> Cover = NodeBase::GetOverlay();

    if (Cover && m_Color)
    {
        std::ranges::copy(*m_Color, Cover->m_Color);
    }

    return Cover;
}

std::vector<std::string_view> TextNode::BreakText(std::string_view Text, const ResFontSdf& Font, LineBreak Kind) const
{
    return tanda::BreakText(Text, GetLayer()->GetSource<TextSource>(), Font, Kind);
}

// ---- CompositionNode -----------------------------------------------------------------------------------------------

static uint32_t GetDepth(const CompositionNode* Node) noexcept
{
    uint32_t Depth = 0;

    for (; Node != nullptr; Node = Node->GetOwner())
    {
        ++Depth;
    }

    return Depth;
}

static const res::ResourcePack* s_pCommonPack = nullptr;

static const TextPictures* s_pTextPictures = nullptr;

void SetTextPictures(const TextPictures* pPictures) noexcept
{
    s_pTextPictures = pPictures;
}

const TextPictures* GetTextPictures(void) noexcept
{
    return s_pTextPictures;
}

void SetCommonPack(const res::ResourcePack* pPack) noexcept
{
    s_pCommonPack = pPack;
}

TextPictures::Picture FindCommonPicture(uint32_t NameHash)
{
    TextPictures::Picture Found;

    if (s_pCommonPack == nullptr)
    {
        return Found;
    }

    for (const auto& File : s_pCommonPack->GetResources())
    {
        const auto* const pDocument = dynamic_cast<const ResTanda*>(File.get());
        Found.m_pSprite = pDocument != nullptr && Found.m_pSprite == nullptr ? pDocument->FindSprite(NameHash) : Found.m_pSprite;
    }

    if (Found.m_pSprite != nullptr)
    {
        Found.m_pTexture = dynamic_cast<const gx::ResTexture*>(s_pCommonPack->Find(Found.m_pSprite->m_TextureName.Get()));
    }

    return Found;
}

/** @brief A sprite of this document, or of one that lends them to all. */
template <typename Node>
static std::unique_ptr<NodeBase> CreateSpriteNode(uint32_t Name, const Layer& Source, CompositionNode& Owner, const ResTanda& Document,
                                                  const res::ResourcePack& Pack)
{
    const res::ResourcePack* pHolder = &Pack;
    const Sprite* Picture = Document.FindSprite(Name);

    if (Picture == nullptr && s_pCommonPack != nullptr)
    {
        pHolder = s_pCommonPack;

        for (const auto& File : s_pCommonPack->GetResources())
        {
            const auto* const pDocument = dynamic_cast<const ResTanda*>(File.get());
            Picture = pDocument != nullptr && Picture == nullptr ? pDocument->FindSprite(Name) : Picture;
        }
    }

    const res::Resource* const pFile = Picture != nullptr ? pHolder->Find(Picture->m_TextureName.Get()) : nullptr;

    return std::make_unique<Node>(&Source, &Owner, Picture, dynamic_cast<const gx::ResTexture*>(pFile));
}

/** @brief The node for a layer; for a kind or a source that is not known, a plain one that draws nothing. */
static std::unique_ptr<NodeBase> CreateNode(const Layer& Source, CompositionNode& Owner, const ResTanda& Document,
                                            const res::ResourcePack& Pack)
{
    for (const fnd::RelPtr<uint32_t>& Effect : Source.m_Effects.Get())
    {
        const EffectType Kind = static_cast<EffectType>(*Effect.Get());

        const bool IsOfText = Kind == EffectType::OuterGlow || Kind == EffectType::DropShadow;

        // No file has any of these (measured), so this never comes with the game's own.
        if (Kind != EffectType::Mask && Kind != EffectType::ColorOverlay && (!IsOfText || Source.m_Type != LayerType::Text))
        {
            capgras::NotBuilt(0x14083A630, "gradients, hue and saturation of UI layers, and glows and shadows of pictures");
        }
    }

    switch (Source.m_Type)
    {
    case LayerType::Sprite:
        return CreateSpriteNode<SpriteNode>(Source.GetSource<NamedSource>().m_Hash, Source, Owner, Document, Pack);
    case LayerType::SpriteShape:
        return CreateSpriteNode<SpriteShapeNode>(Source.GetSource<SpriteShapeSource>().m_SpriteName.m_Hash, Source, Owner, Document, Pack);
    case LayerType::Composition:
    {
        const Composition* Shown = Document.FindComposition(Source.GetSource<NamedSource>().m_Hash);

        if (Shown != nullptr && GetDepth(&Owner) < kMaxDepth)
        {
            return std::make_unique<CompositionNode>(&Source, &Owner, *Shown, Document, Pack);
        }

        break;
    }
    case LayerType::Text:
        return std::make_unique<TextNode>(&Source, &Owner);
    case LayerType::Shape:
        return std::make_unique<ShapeNode>(&Source, &Owner);
    default:
        capgras::Log("%s: a layer of kind %u", Source.m_Name.m_Text.Get(), static_cast<uint32_t>(Source.m_Type));
        break;
    }

    return std::make_unique<NodeBase>(&Source, &Owner);
}

CompositionNode::CompositionNode(const Layer* Source, CompositionNode* Owner, const Composition& Scene, const ResTanda& Document,
                                 const res::ResourcePack& Pack)
    : NodeBase(Source, Owner), m_Composition(Scene)
{
    for (const fnd::RelPtr<Layer>& Entry : Scene.m_Layers.Get())
    {
        m_Children.push_back(CreateNode(*Entry.Get(), *this, Document, Pack));
    }

    for (const std::unique_ptr<NodeBase>& Child : m_Children)
    {
        const uint32_t ParentHash = Child->GetLayer()->m_ParentName.m_Hash;
        const NodeBase* Parent = this;

        for (const std::unique_ptr<NodeBase>& Other : m_Children)
        {
            Parent = ParentHash != 0 && Other != Child && Other->GetNameHash() == ParentHash ? Other.get() : Parent;
        }

        m_ChildParents.push_back(Parent);
    }
}

std::unique_ptr<CompositionNode> CompositionNode::Create(const res::ResourcePack& Pack, const char* FileName, const char* CompositionName)
{
    const auto* Document = dynamic_cast<const ResTanda*>(Pack.Find(fnd::HashTextPtr(FileName)));
    const Composition* Scene = Document != nullptr ? Document->FindComposition(fnd::HashText(CompositionName)) : nullptr;

    if (Scene == nullptr)
    {
        capgras::Log("%s: no %s with a composition %s", Pack.GetName().GetText(), FileName, CompositionName);
        return nullptr;
    }

    return std::make_unique<CompositionNode>(nullptr, nullptr, *Scene, *Document, Pack);
}

std::unique_ptr<CompositionNode> CompositionNode::Create(const res::ResourcePack& Pack, const Vector2& Size)
{
    for (const auto& File : Pack.GetResources())
    {
        const auto* const pDocument = dynamic_cast<const ResTanda*>(File.get());

        if (pDocument == nullptr || pDocument->GetParam() == nullptr)
        {
            continue;
        }

        for (const Composition& Scene : pDocument->GetParam()->m_Compositions.Get())
        {
            if (static_cast<float>(Scene.m_Width) == Size.m_X && static_cast<float>(Scene.m_Height) == Size.m_Y)
            {
                return std::make_unique<CompositionNode>(nullptr, nullptr, Scene, *pDocument, Pack);
            }
        }
    }

    return nullptr;
}

Vector2 CompositionNode::GetSize(void) const noexcept
{
    return { static_cast<float>(m_Composition.m_Width), static_cast<float>(m_Composition.m_Height) };
}

const Marker* CompositionNode::FindMarker(uint32_t NameHash) const noexcept
{
    for (const Marker& Candidate : m_Composition.m_Markers.Get())
    {
        if (Candidate.m_Name.m_Hash == NameHash)
        {
            return &Candidate;
        }
    }

    return nullptr;
}

void CompositionNode::SetMarker(const Marker& Target, bool Restart) noexcept
{
    if (m_pMarker != &Target || Restart)
    {
        m_Time = Target.m_Time;
    }

    m_pMarker = &Target;
}

bool CompositionNode::PlayMarker(const char* Name, bool Restart)
{
    const Marker* Target = FindMarker(fnd::HashText(Name));

    if (Target == nullptr)
    {
        return false;
    }

    SetMarker(*Target, Restart);

    return true;
}

bool CompositionNode::IsAtMarker(const char* Name) const noexcept
{
    return m_pMarker != nullptr && m_pMarker->m_Name.m_Hash == fnd::HashText(Name);
}

void CompositionNode::Update(float DeltaSeconds)
{
    if (m_TimeShare)
    {
        static constexpr float kBeforeEnd = 1.0f / 65536.0f; // 0x140AC0710: the end itself is the beginning again

        m_Time = m_Composition.m_Start + (m_Composition.m_End - kBeforeEnd - m_Composition.m_Start) * *m_TimeShare;
        return;
    }

    const float Time = m_Time + DeltaSeconds;

    if (m_pMarker == nullptr)
    {
        m_Time = Time > m_Composition.m_End ? m_Composition.m_Start : Time;
        return;
    }

    // The stretch ends at the first marker that is still to come. Two markers may stand at the same place or out of order, so
    // retail looks at the times and not at the next entry (0x1407F2030); when it finds another stretch there, that one's start counts.
    float End = m_Composition.m_End;

    for (const Marker& Other : m_Composition.m_Markers.Get())
    {
        if (Other.m_Time > m_pMarker->m_Time)
        {
            End = Other.m_Time;
            break;
        }
    }

    if (Time < End)
    {
        m_Time = Time;
        return;
    }

    const bool HasFollower = m_pMarker->m_NextName.m_Hash != m_pMarker->m_Name.m_Hash && m_pMarker->m_NextName.m_Hash != 0;
    const Marker* Follower = HasFollower ? FindMarker(m_pMarker->m_NextName.m_Hash) : nullptr;

    if (Follower != nullptr)
    {
        SetMarker(*Follower, true);
    }
    else
    {
        m_Time = HasFollower ? End : m_pMarker->m_Time;
    }
}

NodeBase* CompositionNode::Find(const char* LayerName) const noexcept
{
    const uint32_t Hash = fnd::HashText(LayerName);

    for (const std::unique_ptr<NodeBase>& Child : m_Children)
    {
        if (Child->GetNameHash() == Hash)
        {
            return Child.get();
        }
    }

    return nullptr;
}

CompositionNode* CompositionNode::FindComposition(const char* LayerName) const noexcept
{
    return dynamic_cast<CompositionNode*>(Find(LayerName));
}

void CompositionNode::Attach(std::unique_ptr<CompositionNode> Child)
{
    Child->m_pPlace = this;
    m_Children.insert(m_Children.begin(), std::move(Child));
    m_ChildParents.insert(m_ChildParents.begin(), this);
}

bool CompositionNode::Contains(const Vector2& Point) const noexcept
{
    const Vector2 LeftTop = GetWorld().Apply({});
    const Vector2 RightBottom = GetWorld().Apply(GetSize());

    return Point.m_X >= LeftTop.m_X && Point.m_X < RightBottom.m_X && Point.m_Y >= LeftTop.m_Y && Point.m_Y < RightBottom.m_Y;
}

void CompositionNode::UpdateTree(float DeltaSeconds)
{
    Update(DeltaSeconds);
    UpdateChildren(DeltaSeconds);

    Evaluate(m_Time, 1.0f, true);
    EvaluateChildren();

    ComputeWorld(Affine());
    ComputeChildWorlds();
}

/** @brief 0x140838A40 (read). */
void CompositionNode::UpdateChildren(float DeltaSeconds)
{
    for (const std::unique_ptr<NodeBase>& Child : m_Children)
    {
        Child->Update(DeltaSeconds);

        if (auto* Inner = dynamic_cast<CompositionNode*>(Child.get()))
        {
            Inner->UpdateChildren(DeltaSeconds);
        }
    }
}

/** @brief 0x140838840 (read): the opacity comes from the composition around, not from the layer a layer moves with. */
void CompositionNode::EvaluateChildren(void) noexcept
{
    for (const std::unique_ptr<NodeBase>& Child : m_Children)
    {
        Child->Evaluate(m_Time, GetOpacity(), IsDrawn());

        if (auto* Inner = dynamic_cast<CompositionNode*>(Child.get()))
        {
            Inner->EvaluateChildren();
        }
    }
}

/** @brief 0x1408388E0 (read). A layer may stand before the one it moves with, so those that follow no other come first. */
void CompositionNode::ComputeChildWorlds(void) noexcept
{
    std::vector<bool> IsDone(m_Children.size(), false);
    bool HasProgress = true;

    const auto IsKnown = [this, &IsDone](const NodeBase* Parent)
    {
        for (size_t Index = 0; Index < m_Children.size(); ++Index)
        {
            if (m_Children[Index].get() == Parent)
            {
                return static_cast<bool>(IsDone[Index]);
            }
        }

        return true; // the composition itself
    };

    while (HasProgress)
    {
        HasProgress = false;

        for (size_t Index = 0; Index < m_Children.size(); ++Index)
        {
            if (!IsDone[Index] && IsKnown(m_ChildParents[Index]))
            {
                m_Children[Index]->ComputeWorld(m_ChildParents[Index]->GetWorld());
                IsDone[Index] = true;
                HasProgress = true;
            }
        }
    }

    for (const std::unique_ptr<NodeBase>& Child : m_Children)
    {
        if (auto* Inner = dynamic_cast<CompositionNode*>(Child.get()))
        {
            Inner->ComputeChildWorlds();
        }
    }
}

} // namespace tp::tanda
