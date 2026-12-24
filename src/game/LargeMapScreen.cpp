#include "game/LargeMapScreen.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "capgras/Log.h"
#include "game/GameProgress.h"
#include "game/MiniMap.h"
#include "game/TaskSound.h"
#include "game/TextTags.h"
#include "game/UIManager.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::fwk::tanda::RenderProcessDefault;
using tp::gx::GxRenderSystem;
using tp::tanda::CompositionNode;

static constexpr tp::tanda::Vector2 kCanvasSize = { 1920.0f, 1080.0f };
static constexpr uint32_t kOpenSound = 13;
static constexpr uint32_t kCloseSound = 14;

/** @brief Called every frame until the files are there. */
bool LargeMapScreen::OnInitialize(State)
{
    if (!m_Packs[Pack_Frame])
    {
        static constexpr int32_t kPlaceWithoutPicture = 40; // 0x14046D2A0

        const char* const Names[Pack_Place] = { kPackName, AreaPicture::kIconPackName, RenderProcessDefault::kShaderPackName,
                                                GetFontPackName(m_Font.m_Language), CTextDataMan::kCommonPackName };

        std::transform(std::begin(Names), std::end(Names), m_Packs.begin(),
                       [](const char* pName) { return tp::fwk::ResourceManager::GetInstance().Load(pName); });

        const int32_t Number = MiniMap::GetInstance().GetMap();
        const AreaMap* const pMap = AreaMap::Get(Number);
        const bool HasMap = pMap != nullptr && Number != kPlaceWithoutPicture && GameProgress::GetInstance().GetItemCount(pMap->m_Item) > 0;
        m_Number = HasMap ? Number : AreaMap::kNone;

        if (HasMap)
        {
            m_Packs[Pack_Place] = tp::fwk::ResourceManager::GetInstance().LoadByHash(pMap->m_PictureHash);
        }

        HoldGame(true);
    }

    if (std::ranges::any_of(m_Packs, [](const auto& Pack) { return Pack && Pack->IsLoading(); }))
    {
        return false;
    }

    m_bHasFailed = !CreatePicture();

    if (m_bHasFailed)
    {
        capgras::Log("the large map cannot be shown");
        HoldGame(false);

        return true;
    }

    m_Root->PlayMarker("open");
    TaskSound::GetInstance().PlaySe(kOpenSound);

    return true;
}

bool LargeMapScreen::CreatePicture(void)
{
    static constexpr uint32_t kListMemorySize = 0x100000;
    static constexpr int32_t kNoMapText = 1900100;

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    const AreaMap* const pMap = AreaMap::Get(m_Number);
    const auto IsThere = [](const auto& Pack) { return Pack && Pack->IsReady(); };
    const bool HasAll = std::all_of(m_Packs.begin(), m_Packs.begin() + Pack_Place, IsThere);

    if (!HasAll || !m_Renderer.Initialize(Device, *m_Packs[Pack_Shaders]) ||
        !m_Texts.Load(*m_Packs[Pack_Texts], CTextDataMan::kCommonFileName, m_Font.m_Language))
    {
        return false;
    }

    m_Font.m_pFont = tp::tanda::FindFont(*m_Packs[Pack_Font]);
    m_Font.m_pTextures = &*m_Packs[Pack_Font];
    m_Root = CompositionNode::Create(*m_Packs[Pack_Frame], "current_map.tanda", "current_map");
    const CompositionNode* const pName = m_Root ? m_Root->FindComposition("area_name") : nullptr;
    CompositionNode* const pPlace = m_Root ? m_Root->FindComposition("mini_map") : nullptr;

    if (pName == nullptr || pPlace == nullptr)
    {
        m_Root.reset();
        return false;
    }

    const std::string& Name = m_Texts.Get(pMap != nullptr ? pMap->m_NameText : kNoMapText);
    m_Font.SetText(*pName, "erea_txt", ExpandTextTags(Name)); // spelled so in the file

    if (pMap != nullptr && (!IsThere(m_Packs[Pack_Place]) || !m_Picture.Create(*pMap, m_Number, AreaPicture::Use::Large, *pPlace,
                                                                               *m_Packs[Pack_Place], *m_Packs[Pack_Icons], m_Font)))
    {
        capgras::Log("the picture of the map number %d is missing", m_Number);
    }

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List = Device.CreateCommandList(kListMemorySize);
    }

    return true;
}

bool LargeMapScreen::OnFinalize(void)
{
    HoldGame(false);
    GxRenderSystem::GetInstance().GetDevice().WaitIdle(); // the last picture may still be drawn on the other thread

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List.Reset();
    }

    m_Picture.Clear();
    m_Root.reset();
    m_Renderer.Finalize();
    m_Packs = {};
    m_Number = AreaMap::kNone;
    m_bCloses = false;
    m_bHasFailed = false;

    return true;
}

void LargeMapScreen::HoldGame(bool IsHeld)
{
    if (std::exchange(m_bHoldsGame, IsHeld) != IsHeld)
    {
        UIManager::GetInstance().HoldGame(IsHeld);
    }
}

void LargeMapScreen::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed || !m_Root)
    {
        return;
    }

    // Retail takes ten buttons one by one: all of the pad but its cross, and the mouse's two.
    const MenuInput& Input = m_Input.GetMenuInput();
    const bool IsAsked = Input.IsMapPressed() || Input.IsDecidePressed() || Input.IsCancelPressed() || Input.IsClicked() ||
                         (Input.m_bIsActive && Input.m_bHasAnyPadButton);

    if (IsListening() && IsAsked)
    {
        m_bCloses = true;
        m_Root->PlayMarker("close");
        HoldGame(false);
        TaskSound::GetInstance().PlaySe(kCloseSound);
    }

    if (const AreaMap* const pMap = AreaMap::Get(m_Number))
    {
        m_Picture.Update(*pMap, m_Number, nullptr);
    }

    m_Root->UpdateTree(Frame.m_DeltaSeconds);
}

void LargeMapScreen::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed || !m_Root)
    {
        return;
    }

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    const tp::rhi::SwapchainDesc& Window = Graphics.GetSwapchain().GetDesc();
    const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, static_cast<float>(Window.m_Width), static_cast<float>(Window.m_Height), 0.0f, 1.0f };
    tp::rhi::CommandList& List = *m_Lists[Frame.m_Index % kFramesInFlight];

    m_Renderer.BeginFrame(Frame.m_Index);
    m_Renderer.Add(*m_Root);

    List.Reset();
    tp::gx::GxCentral::GetInstance().RecordInitCommands(List);
    m_Renderer.RecordUploads(List);
    List.BeginRenderPass(Graphics.GetLinearBackBufferTargets());
    List.SetViewports({ &Viewport, 1 });
    m_Renderer.Record(List, kCanvasSize);
    List.EndRenderPass();

    Graphics.GetDevice().ExecuteCommandList(List);
}
