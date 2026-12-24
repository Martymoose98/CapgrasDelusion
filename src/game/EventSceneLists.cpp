#include "game/EventSceneLists.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <iterator>
#include <memory>
#include <numbers>
#include <span>
#include <string>
#include <utility>

#include "libtp/fnd/Hash.h"
#include "libtp/fwk/ResActionCommand.h"

static constexpr float kSecondsPerFrame = 1.0f / 60.0f;
static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

static std::string ToText(const tp::fnd::RelPtr<char>& Source)
{
    return Source.Get() != nullptr ? Source.Get() : "";
}

std::string GetEventModelName(const tp::fnd::RelPtr<char>& Source)
{
    std::string Name = ToText(Source);
    std::ranges::transform(Name, Name.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    return Name;
}

static tp::K_MATH::CVector ToVector(const float (&Source)[3]) noexcept
{
    return { Source[0], Source[1], Source[2] };
}

void AddEventModel(const EventCutModel& Source, EventBlock& Block)
{
    EventModel Model;
    Model.m_Name = GetEventModelName(Source.m_Model);
    Model.m_Number = static_cast<int32_t>(std::ranges::count(Block.m_Models, Model.m_Name, &EventModel::m_Name));
    Model.m_PathFile = ToText(Source.m_PathFile);
    Model.m_Group = Source.m_Group;
    Model.m_bSwings = Source.m_bSwings != 0;
    Model.m_bThrowsLampShadow = Source.m_bThrowsSpotShadow != 0;
    Model.m_Place = { ToVector(Source.m_Offset), ToVector(Source.m_Rotation) * kRadiansPerDegree, ToVector(Source.m_Scale) };

    const EventActorLine Who = { Model.m_Name, Model.m_Number };

    const auto AddMotions = [&Block, &Who](std::span<const EventCutModel::Motion> Motions, bool IsAdded)
    {
        for (const EventCutModel::Motion& Entry : Motions)
        {
            EventMotion& New = Block.m_Motions.emplace_back(EventMotion{ Who });
            New.m_Motion = ToText(Entry.m_Name);
            New.m_bIsAdded = IsAdded;
            New.m_bLoops = Entry.m_bLoops != 0;
            New.m_Start = static_cast<float>(Entry.m_StartFrame) * kSecondsPerFrame;
            New.m_Speed = Entry.m_Speed_maybe;
            New.m_Frame = Entry.m_OffsetFrame;
            New.m_Root = static_cast<EventMotion::Root>(Entry.m_Root);
        }
    };

    if (Source.m_MotionCount > 0)
    {
        Model.m_Motion = ToText(Source.m_Motions.Get()[0].m_Name);
    }

    AddMotions({ Source.m_Motions.Get(), static_cast<size_t>(Source.m_MotionCount) }, false);
    AddMotions({ Source.m_AddedMotions.Get(), static_cast<size_t>(Source.m_AddedMotionCount) }, true);

    // That an actor is only there between its two frames is inferred: a few come later than their cut.
    if (Source.m_StartFrame > 0)
    {
        Block.m_Shows.push_back({ Who, EventShow::kWhole, false, 0.0f });
        Block.m_Shows.push_back({ Who, EventShow::kWhole, true, static_cast<float>(Source.m_StartFrame) });
    }

    if (Source.m_EndFrame > 0)
    {
        Block.m_Shows.push_back({ Who, EventShow::kWhole, false, static_cast<float>(Source.m_EndFrame) + 1.0f });
    }

    for (const EventCutModel::Parts& Parts : std::span(Source.m_Parts.Get(), static_cast<size_t>(Source.m_PartsCount)))
    {
        Block.m_Shows.push_back({ Who, Parts.m_Number, Parts.m_bIsVisible != 0, static_cast<float>(Parts.m_StartFrame_maybe) });
    }

    for (const EventCutModel::Dissolve& Entry : std::span(Source.m_Dissolves.Get(), static_cast<size_t>(Source.m_DissolveCount)))
    {
        EventDissolve& New = Block.m_Dissolves.emplace_back(EventDissolve{ Who });
        New.m_Curve = Entry.m_Curve;
        New.m_bIsAbsolute = Entry.m_bIsAbsolute != 0;
        std::ranges::copy(Entry.m_Center, New.m_Ball.m_Center);
        New.m_Ball.m_Look = Entry.m_Look;
    }

    Block.m_Models.push_back(std::move(Model));
}

/** @brief The first command of a type, or null. */
template <typename T>
static const T* FindCommand(const tp::fwk::ActionCommandList& List)
{
    for (uint32_t Index = 0; Index < List.m_Count; ++Index)
    {
        if (const tp::fwk::ActionCommand* const pCommand = List.m_Commands.Get()[Index].Get(); pCommand->m_Type == T::kType)
        {
            return &pCommand->As<T>();
        }
    }

    return nullptr;
}

EventSceneText ReadEventSceneLists(const tp::res::ResourcePack& Pack)
{
    static constexpr int32_t kMostCuts = 99; // two digits in the name
    static constexpr const char* kPathEnding = ".emt";

    EventSceneText Scene;

    const auto FindInAll = [&Pack]<typename T>(uint32_t Name, const T*& pResult)
    {
        for (const std::unique_ptr<tp::res::Resource>& File : Pack.GetResources())
        {
            const auto* const pLists = dynamic_cast<const tp::fwk::ResActionCommand*>(File.get());
            const tp::fwk::ActionCommandList* const pList = pLists != nullptr ? pLists->Find(Name) : nullptr;
            pResult = pResult == nullptr && pList != nullptr ? FindCommand<T>(*pList) : pResult;
        }
    };

    for (int32_t Number = 1; Number <= kMostCuts; ++Number)
    {
        char Name[16];
        snprintf(Name, std::size(Name), "cut_%02d", Number);

        const EventCutCamera* pCamera = nullptr;
        const EventCutBase* pBase = nullptr;
        FindInAll(tp::fnd::HashText(Name), pCamera);
        FindInAll(tp::fnd::HashText(Name), pBase);

        if (pCamera == nullptr)
        {
            break;
        }

        EventBlock& Cut = Scene.m_Cuts.emplace_back();
        const std::string File = ToText(pCamera->m_File);
        Cut.m_Camera.m_File = File.substr(0, File.find(kPathEnding));
        Cut.m_Camera.m_Start = static_cast<float>(pCamera->m_StartFrame) * kSecondsPerFrame;
        Cut.m_Camera.m_Length = static_cast<float>(pCamera->m_EndFrame - pCamera->m_StartFrame) * kSecondsPerFrame;
        Cut.m_NearClip = pBase != nullptr ? pBase->m_NearClip : 0.0f;
        Cut.m_Beginning = Scene.m_Length;
        Scene.m_Length = static_cast<float>(Scene.m_Length + Cut.m_Camera.m_Length);
    }

    return Scene;
}
