#include "game/TandaScreen.h"

#include <algorithm>
#include <string_view>
#include <typeinfo>
#include <utility>

#include "capgras/Log.h"
#include "game/AreaPicture.h"
#include "game/MapInfoWindow.h"
#include "game/MenuParts.h"
#include "game/UIManager.h"
#include "game/WeaponPicture.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"
#include "libtp/tanda/ResFontSdf.h"

using tp::fwk::tanda::RenderProcessDefault;
using tp::gx::GxRenderSystem;
using tp::tanda::CompositionNode;

/** @brief Called every frame until the files are there. */
bool TandaScreen::OnInitialize(State)
{
    if (m_Packs.empty())
    {
        std::vector<const char*> Names = GetPackNames();
        Names.insert(Names.end(), { ButtonHelp::kPackName, RenderProcessDefault::kShaderPackName, GetFontPackName(m_Font.m_Language) });

        for (const char* const pName : Names)
        {
            m_Packs.push_back({ pName, tp::fwk::ResourceManager::GetInstance().Load(pName) });
        }

        if (const uint32_t Hash = GetPlaceHash())
        {
            m_Place = tp::fwk::ResourceManager::GetInstance().LoadByHash(Hash);
        }

        SetGameHeld(HoldsGame());
    }

    const auto IsLoading = [](const Pack& One) { return One.m_Handle && One.m_Handle->IsLoading(); };

    if (std::ranges::any_of(m_Packs, IsLoading) || (m_Place && m_Place->IsLoading()))
    {
        return false;
    }

    m_bHasFailed = !Create();
    m_bIsThere = true;

    if (m_bHasFailed)
    {
        capgras::Log("a menu cannot be shown: %s", typeid(*this).name());
        SetGameHeld(false);
    }

    return true;
}

bool TandaScreen::Create(void)
{
    static constexpr uint32_t kListMemorySize = 0x200000;

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    const tp::res::ResourcePack* const pShaders = FindPack(RenderProcessDefault::kShaderPackName);
    const tp::res::ResourcePack* const pFont = FindPack(GetFontPackName(m_Font.m_Language));

    if (pShaders == nullptr || pFont == nullptr || !m_Renderer.Initialize(Device, *pShaders))
    {
        return false;
    }

    m_Font.m_pFont = tp::tanda::FindFont(*pFont);
    m_Font.m_pTextures = pFont;

    m_Tools.m_pFont = &m_Font;
    m_Tools.m_pTexts = &CTextDataMan::GetInstance();
    m_Tools.m_pCheck = FindPack(menu_parts::kCheckPackName);
    m_Tools.m_pArrow = FindPack(menu_parts::kArrowPackName);
    m_Tools.m_pLine = FindPack(menu_parts::kLinePackName);
    m_Tools.m_pMark = FindPack(menu_parts::kMarkPackName);
    m_Tools.m_pNew = FindPack(menu_parts::kNewPackName);
    m_Tools.m_pIcon = FindPack(menu_parts::kIconPackName);
    m_Tools.m_pTitleIcon = FindPack(menu_parts::kTitleIconPackName);
    m_Tools.m_pWeapon = FindPack(WeaponPicture::kPart.m_PackName);
    m_Tools.m_pMapIcons = FindPack(AreaPicture::kIconPackName);
    m_Tools.m_pPlace = m_Place && m_Place->IsReady() ? &*m_Place : nullptr;

    if (const tp::res::ResourcePack* const pHelp = FindPack(ButtonHelp::kPackName))
    {
        m_Help.Create(*pHelp, m_Font, *m_Tools.m_pTexts);
    }

    if (!CreatePicture())
    {
        return false;
    }

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List = Device.CreateCommandList(kListMemorySize);
    }

    return true;
}

bool TandaScreen::OnFinalize(void)
{
    SetGameHeld(false);
    GxRenderSystem::GetInstance().GetDevice().WaitIdle(); // the last picture may still be drawn on the other thread

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List.Reset();
    }

    Release();
    m_Tools = {};
    m_Roots.clear();
    m_Help.Clear();
    m_Renderer.Finalize();
    m_Packs.clear();
    m_Place = {};
    m_bIsThere = false;
    m_bCloses = false; // or the next time would be over before its files are there
    m_bHasFailed = false;

    return true;
}

void TandaScreen::SetGameHeld(bool IsHeld)
{
    if (std::exchange(m_bHoldsGame, IsHeld) != IsHeld)
    {
        UIManager::GetInstance().HoldGame(IsHeld);
    }
}

const tp::res::ResourcePack* TandaScreen::FindPack(const char* PackName) const noexcept
{
    const auto Found = std::ranges::find(m_Packs, std::string_view(PackName), &Pack::m_Name);

    return Found != m_Packs.end() && Found->m_Handle && Found->m_Handle->IsReady() ? &*Found->m_Handle : nullptr;
}

CompositionNode* TandaScreen::AddRoot(const char* PackName, const char* FileName, const char* Composition)
{
    const tp::res::ResourcePack* const pPack = FindPack(PackName);
    std::unique_ptr<CompositionNode> New = pPack != nullptr ? CompositionNode::Create(*pPack, FileName, Composition) : nullptr;

    if (!New)
    {
        capgras::Log("a menu has no picture %s in %s", Composition, PackName);
        return nullptr;
    }

    New->PlayMarker("open", true);
    m_Roots.push_back(std::move(New));

    return m_Roots.back().get();
}

void TandaScreen::Close(void)
{
    if (std::exchange(m_bCloses, true))
    {
        return;
    }

    for (const std::unique_ptr<CompositionNode>& Root : m_Roots)
    {
        Root->PlayMarker("close");
    }

    m_Help.Hide();
}

bool TandaScreen::HasGone(void) const noexcept
{
    const auto HasEnded = [](const std::unique_ptr<CompositionNode>& Root) { return !Root->IsAtMarker("close"); };

    return std::ranges::all_of(m_Roots, HasEnded);
}

void TandaScreen::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed || !m_bIsThere)
    {
        return;
    }

    UpdateMenu(IsListening() ? m_Input.GetMenuInput() : MenuInput(), Frame.m_DeltaSeconds);

    for (const std::unique_ptr<CompositionNode>& Root : m_Roots)
    {
        Root->UpdateTree(Frame.m_DeltaSeconds);
    }

    if (CompositionNode* const pWindow = GetWindow())
    {
        pWindow->UpdateTree(Frame.m_DeltaSeconds);
    }

    m_Help.Update(Frame.m_DeltaSeconds);
}

void TandaScreen::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed || !m_bIsThere)
    {
        return;
    }

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    const tp::rhi::SwapchainDesc& Window = Graphics.GetSwapchain().GetDesc();
    const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, static_cast<float>(Window.m_Width), static_cast<float>(Window.m_Height), 0.0f, 1.0f };
    tp::rhi::CommandList& List = *m_Lists[Frame.m_Index % kFramesInFlight];

    m_Renderer.BeginFrame(Frame.m_Index);

    for (const std::unique_ptr<CompositionNode>& Root : m_Roots)
    {
        if (Root->IsVisible())
        {
            m_Renderer.Add(*Root);
        }
    }

    if (const CompositionNode* const pHelp = m_Help.GetRoot())
    {
        m_Renderer.Add(*pHelp);
    }

    if (const CompositionNode* const pWindow = GetWindow())
    {
        m_Renderer.Add(*pWindow);
    }

    List.Reset();
    tp::gx::GxCentral::GetInstance().RecordInitCommands(List);
    m_Renderer.RecordUploads(List);
    List.BeginRenderPass(Graphics.GetLinearBackBufferTargets());
    List.SetViewports({ &Viewport, 1 });
    m_Renderer.Record(List, kCanvasSize);
    List.EndRenderPass();

    Graphics.GetDevice().ExecuteCommandList(List);
}
