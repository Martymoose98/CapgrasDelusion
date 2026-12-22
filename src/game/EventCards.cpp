#include "game/EventCards.h"

#include <algorithm>
#include <cctype>
#include <span>

#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/xon/ResXon.h"

using tp::tanda::CompositionNode;

static std::string MakeLower(std::string Text)
{
    std::transform(Text.begin(), Text.end(), Text.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    return Text;
}

EventCards& EventCards::GetInstance(void)
{
    static EventCards s_Instance;

    return s_Instance;
}

void EventCards::Load(const std::string& Scene)
{
    Release();
    m_Scene = MakeLower(Scene);

    const std::string Pictures = "ui/tanda/rich/rich_" + m_Scene;
    tp::res::AssetArchiveContainer& Archives = tp::fwk::ResourceManager::GetInstance().GetLoader().GetArchives();

    if (Archives.Find(tp::fnd::HashTextPtr(Pictures.c_str())).m_pFile != nullptr)
    {
        m_Pictures = AssetManager::GetInstance().Load(AssetManager::Owner::EventScene, Pictures.c_str());
        m_Names = AssetManager::GetInstance().Load(AssetManager::Owner::EventScene, "ui/widget_param");
    }
}

void EventCards::Create(void)
{
    if (!m_Pictures || !m_Pictures->IsReady() || !m_Names || !m_Names->IsReady())
    {
        return;
    }

    const std::string File = "rich_" + m_Scene + "_widget.bxon";
    const auto* const pFile = dynamic_cast<const tp::xon::ResXon*>(m_Names->Find(tp::fnd::HashTextPtr(File.c_str())));
    m_pNames = pFile != nullptr ? pFile->GetPayload<WidgetParam>() : nullptr;

    if (m_pNames == nullptr)
    {
        capgras::Log("%s: no names for its cards", m_Scene.c_str());
        return;
    }

    const std::string Composition = m_pNames->m_Composition.m_Text.Get();
    m_Root = CompositionNode::Create(*m_Pictures, (Composition + ".tanda").c_str(), Composition.c_str());

    for (const WidgetParam::Layer& Card : std::span(m_pNames->m_Layers.Get(), m_pNames->m_LayerCount))
    {
        if (CompositionNode* const pCard = FindCard(Card.m_Name.m_Text.Get()))
        {
            pCard->PlayMarker("hide");
            pCard->SetVisible(false);
        }
    }
}

void EventCards::Release(void)
{
    m_Root.reset();
    m_pNames = nullptr;
    m_Pictures = {};
    m_Names = {};
}

CompositionNode* EventCards::FindCard(const std::string& Name) const
{
    if (!m_Root || m_pNames == nullptr)
    {
        return nullptr;
    }

    const std::span Layers(m_pNames->m_Layers.Get(), m_pNames->m_LayerCount);
    const uint32_t Hash = tp::fnd::HashText(MakeLower(Name).c_str());
    const auto Found = std::ranges::find_if(Layers, [Hash](const WidgetParam::Layer& Card) { return Card.m_Name.m_Hash == Hash; });

    return Found != Layers.end() && Found->m_PathLength == 1 ? m_Root->FindComposition(Found->m_Path.Get()->m_Text.Get()) : nullptr;
}

void EventCards::Show(const std::string& Name)
{
    if (CompositionNode* const pCard = FindCard(Name))
    {
        pCard->SetVisible(true);
        pCard->PlayMarker("open", true);
        return;
    }

    capgras::Log("there is no card %s", Name.c_str());
}

void EventCards::Hide(const std::string& Name)
{
    CompositionNode* const pCard = FindCard(Name);

    if (pCard != nullptr && pCard->IsVisible() && !pCard->IsAtMarker("hide"))
    {
        pCard->PlayMarker("close");
    }
}

void EventCards::Update(float DeltaSeconds)
{
    if (m_Root)
    {
        m_Root->UpdateTree(DeltaSeconds);
    }
}
