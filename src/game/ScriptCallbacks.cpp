#include "game/ScriptCallbacks.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "capgras/Log.h"
#include "game/ActionTargets.h"
#include "game/GameProgress.h"
#include "game/MenuInput.h"
#include "game/ScriptActors.h"
#include "game/ScriptTable.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static float Dot(const CVector& Left, const CVector& Right) noexcept
{
    return Left.m_X * Right.m_X + Left.m_Y * Right.m_Y + Left.m_Z * Right.m_Z;
}

bool ScriptLevelArea::Contains(const CVector& Point) const noexcept
{
    static constexpr float kQuarterTurn = std::numbers::pi_v<float> / 2.0f;

    // A cylinder of the level editor lies along x, so it is turned back by a quarter.
    const float AngleZ = m_bIsCylinder ? m_Angles.m_Z - kQuarterTurn : m_Angles.m_Z;
    const CMatrix Rotation = tp::K_MATH::MakeRotationZ(AngleZ) * tp::K_MATH::MakeRotationX(m_Angles.m_X) *
                             tp::K_MATH::MakeRotationY(m_Angles.m_Y);
    const CVector Offset = Point - m_Center;
    const CVector Local = { Dot(Rotation.GetColumn(0), Offset), Dot(Rotation.GetColumn(1), Offset), Dot(Rotation.GetColumn(2), Offset) };

    if (m_bIsCylinder)
    {
        // Its position is the middle of one end.
        const bool IsAlong = Local.m_Y >= 0.0f && Local.m_Y <= 2.0f * m_HalfSize.m_Y;

        return Local.m_X * Local.m_X + Local.m_Z * Local.m_Z <= m_HalfSize.m_X * m_HalfSize.m_X && (!m_bHeightCounts || IsAlong);
    }

    return fabsf(Local.m_X) <= m_HalfSize.m_X && fabsf(Local.m_Z) <= m_HalfSize.m_Z &&
           (!m_bHeightCounts || fabsf(Local.m_Y) <= m_HalfSize.m_Y);
}

ScriptCallbacks& ScriptCallbacks::GetInstance(void)
{
    static ScriptCallbacks s_Instance;

    return s_Instance;
}

void ScriptCallbacks::Clear(void)
{
    ClearCallbacks();
    ActionTargets::GetInstance().Clear();
    m_Tables.clear();
    m_LevelAreas.clear();
}

void ScriptCallbacks::ClearCallbacks(void)
{
    m_Callbacks.clear();
    m_Requests.clear();
    m_Messages = {};
    m_Used.clear();
    m_KillCallbacks.clear();
    m_DisabledAreas.clear();
    m_bAreasCount = true;
    m_bHasOverflowed = false;
}

void ScriptCallbacks::DisableArea(int32_t Number)
{
    if (std::find(m_DisabledAreas.begin(), m_DisabledAreas.end(), Number) == m_DisabledAreas.end())
    {
        m_DisabledAreas.push_back(Number);
    }
}

void ScriptCallbacks::EnableArea(int32_t Number)
{
    std::erase(m_DisabledAreas, Number);
}

void ScriptCallbacks::Add(const char* pFunction, int32_t Id, Kind What, Mode Repeat, const Values& Details, const Frame& Now)
{
    static constexpr size_t kLongestName = 63; // retail stops the program at a longer one

    // There is only one of these: the new one takes the place of the old.
    if (What == Kind::PlayerDead)
    {
        std::erase_if(m_Callbacks, [What](const Callback& Other) { return Other.m_Kind == What; });
    }

    if (m_Callbacks.size() >= kCapacity)
    {
        if (!std::exchange(m_bHasOverflowed, true))
        {
            capgras::Log("the scripts wait for too much: %s is the first that is left out", pFunction);
        }

        return;
    }

    Callback New;
    New.m_Id = Id;
    New.m_Kind = What;
    New.m_Mode = Repeat;
    New.m_Function = std::string(pFunction).substr(0, kLongestName);

    switch (What)
    {
    case Kind::Timer:
    case Kind::RealTimer:
        New.m_Seconds = Details[0];
        New.m_SecondsLeft = Details[0];
        break;

    case Kind::ActorsDead:
        New.m_Number = static_cast<int32_t>(Details[1]);
        New.m_LastNumber = New.m_Number;
        New.m_MostLeft = static_cast<int32_t>(Details[2]);
        break;

    case Kind::GroupsDead:
        New.m_Number = static_cast<int32_t>(Details[1]);
        New.m_LastNumber = static_cast<int32_t>(Details[2]);
        New.m_MostLeft = static_cast<int32_t>(Details[3]);
        break;

    case Kind::ActorLife:
        New.m_Number = static_cast<int32_t>(Details[1]);
        New.m_Comparison = static_cast<Comparison>(static_cast<int32_t>(Details[2]));
        New.m_Value = Details[3];
        break;

    case Kind::EnterArea:
        New.m_Number = static_cast<int32_t>(Details[0]);
        // Whoever is there already has to go out first, if the script says so.
        New.m_bWasInside = Details[1] != 0.0f && Now.m_bHasPlayer && IsInArea(New.m_Number, Now.m_Player, Now.m_PlayerBefore);
        break;

    case Kind::LeaveArea:
        New.m_Number = static_cast<int32_t>(Details[0]);
        New.m_bWasInside = Now.m_bHasPlayer && IsInArea(New.m_Number, Now.m_Player, Now.m_PlayerBefore);
        break;

    case Kind::CameraEntersArea:
    case Kind::CameraLeavesArea:
        New.m_Number = static_cast<int32_t>(Details[0]);
        New.m_bWasInside = What == Kind::CameraLeavesArea && IsInArea(New.m_Number, Now.m_Camera, Now.m_CameraBefore);
        break;

    case Kind::PlayerMoves:
        New.m_Number = static_cast<int32_t>(Details[0]);
        New.m_Seconds = Details[1];
        New.m_SecondsLeft = Details[1];
        break;

    case Kind::PadInput:
        New.m_Number = static_cast<int32_t>(Details[0]);
        New.m_bIsPress = Details[1] != 0.0f;
        break;

    case Kind::Message:
        New.m_Number = static_cast<int32_t>(Details[0]);
        break;

    case Kind::ItemCount:
        New.m_Number = static_cast<int32_t>(Details[0]);
        New.m_Value = Details[1];
        New.m_Comparison = static_cast<Comparison>(static_cast<int32_t>(Details[2]));
        break;

    default:
        break; // UpdateOne says that they are missing
    }

    m_Callbacks.push_back(std::move(New));
}

/** @brief What goes with a callback that the script takes back. */
void ScriptCallbacks::Forget(const Callback& Waiting)
{
    if (Waiting.m_Kind == Kind::Message && Waiting.m_Number >= 0 && Waiting.m_Number < kMessageCount)
    {
        m_Messages[Waiting.m_Number] = false;
    }
    else if (Waiting.m_Kind == Kind::ActionTarget)
    {
        ActionTargets::GetInstance().Remove(Waiting.m_Id);
    }
}

void ScriptCallbacks::Remove(int32_t Id)
{
    std::erase_if(m_Callbacks,
                  [this, Id](const Callback& Waiting)
                  {
                      if (Waiting.m_Id != Id)
                      {
                          return false;
                      }

                      Forget(Waiting);

                      return true;
                  });
}

void ScriptCallbacks::Remove(const char* pFunction)
{
    if (*pFunction == '\0')
    {
        ClearCallbacks();
        return;
    }

    std::erase_if(m_Callbacks,
                  [this, pFunction](const Callback& Waiting)
                  {
                      if (Waiting.m_Function != pFunction)
                      {
                          return false;
                      }

                      Forget(Waiting);

                      return true;
                  });
}

void ScriptCallbacks::SetArguments(int32_t Id, const ScriptValues& Arguments)
{
    for (Callback& Waiting : m_Callbacks)
    {
        if (Waiting.m_Id == Id)
        {
            Waiting.m_Arguments = Arguments;
        }
    }
}

void ScriptCallbacks::AddKillCallback(int32_t ClassNumber, const char* pFunction) { m_KillCallbacks.emplace_back(ClassNumber, pFunction); }

void ScriptCallbacks::RemoveKillCallback(int32_t ClassNumber)
{
    std::erase_if(m_KillCallbacks, [ClassNumber](const auto& Waiting) { return Waiting.first == ClassNumber; });
}

void ScriptCallbacks::AnnounceKill(int32_t ClassNumber)
{
    for (const auto& [Wanted, Function] : m_KillCallbacks)
    {
        if (Wanted == ClassNumber)
        {
            Request(Function.c_str());
        }
    }
}

void ScriptCallbacks::AnnounceMessage(int32_t Number) noexcept
{
    const auto IsFor = [Number](const Callback& Waiting)
    {
        return Waiting.m_Kind == Kind::Message && Waiting.m_Number == Number &&
               (!Waiting.m_bHasHappened || Waiting.m_Mode == Mode::Always);
    };

    if (Number >= 0 && Number < kMessageCount && std::any_of(m_Callbacks.begin(), m_Callbacks.end(), IsFor))
    {
        m_Messages[Number] = true;
    }
}

bool ScriptCallbacks::Request(const char* pFunction, const ScriptValues* pArguments)
{
    if (m_Requests.size() >= kRequestCapacity)
    {
        return false;
    }

    m_Requests.push_back({ pFunction, pArguments != nullptr ? *pArguments : ScriptValues() });

    return true;
}

std::function<void(void)> ScriptCallbacks::MakeRequest(std::string Function)
{
    if (Function.empty())
    {
        return {};
    }

    return [Function = std::move(Function)](void) { GetInstance().Request(Function.c_str()); };
}

bool ScriptCallbacks::Compare(Comparison How, float Left, float Right) noexcept
{
    switch (How)
    {
    case Comparison::Equal:
        return Left == Right;
    case Comparison::Other:
        return Left != Right;
    case Comparison::AtLeast:
        return Left >= Right;
    case Comparison::Above:
        return Left > Right;
    case Comparison::AtMost:
        return Left <= Right;
    case Comparison::Below:
        return Left < Right;
    }

    return false;
}

const ScriptArea* ScriptCallbacks::FindArea(int32_t Number) const noexcept
{
    for (const ScriptTable* const pTable : m_Tables)
    {
        for (const ScriptArea& Area : pTable->GetAreas())
        {
            if (Area.m_Number == Number)
            {
                return &Area;
            }
        }
    }

    return nullptr;
}

CVector ScriptCallbacks::FindWayOut(int32_t Number, const CVector& From, const CVector& Direction, float Distance) const noexcept
{
    CVector Center;
    float ToEdge = 0.0f;

    if (const ScriptArea* const pArea = FindArea(Number); pArea != nullptr)
    {
        Center = pArea->m_Center;
        ToEdge = pArea->GetWayToEdge(Direction);
    }
    else
    {
        const auto Found = std::find_if(m_LevelAreas.begin(), m_LevelAreas.end(),
                                        [Number](const ScriptLevelArea& Area) { return Area.m_Number == Number; });

        if (Found == m_LevelAreas.end())
        {
            return From;
        }

        // Ours: by its longer side, whichever way it is turned.
        Center = Found->m_Center;
        ToEdge = std::max(Found->m_HalfSize.m_X, Found->m_HalfSize.m_Z);
    }

    const CVector Way = Center + Direction * ToEdge - From;
    const float Left = Way.m_X * Direction.m_X + Way.m_Z * Direction.m_Z;

    return From + Direction * (std::max(Left, 0.0f) + Distance);
}

bool ScriptCallbacks::IsInArea(int32_t Number, const CVector& Now, const CVector& Before) const noexcept
{
    if (std::find(m_DisabledAreas.begin(), m_DisabledAreas.end(), Number) != m_DisabledAreas.end())
    {
        return false;
    }

    for (const ScriptTable* const pTable : m_Tables)
    {
        for (const ScriptArea& Area : pTable->GetAreas())
        {
            if (Area.m_Number == Number && Area.IsReached(Now, Before))
            {
                return true;
            }
        }
    }

    return std::any_of(m_LevelAreas.begin(), m_LevelAreas.end(),
                       [Number, &Now](const ScriptLevelArea& Area) { return Area.m_Number == Number && Area.Contains(Now); });
}

void ScriptCallbacks::UpdateArea(Callback& Waiting, const Frame& Now) const noexcept
{
    // Not read: a second switch, which stops them too (0x1438E2E05).
    if (!m_bAreasCount)
    {
        return;
    }

    const bool IsOfCamera = Waiting.m_Kind == Kind::CameraEntersArea || Waiting.m_Kind == Kind::CameraLeavesArea;
    const bool IsEntering = Waiting.m_Kind == Kind::EnterArea || Waiting.m_Kind == Kind::CameraEntersArea;
    const bool IsInside = IsOfCamera ? IsInArea(Waiting.m_Number, Now.m_Camera, Now.m_CameraBefore)
                                     : Now.m_bHasPlayer && IsInArea(Waiting.m_Number, Now.m_Player, Now.m_PlayerBefore);

    Waiting.m_bHasHappened = IsInside != Waiting.m_bWasInside && IsInside == IsEntering;
    Waiting.m_bWasInside = IsInside;
}

bool ScriptCallbacks::IsButton(const Callback& Waiting, const Frame& Now)
{
    const uint8_t Bit = Waiting.m_bIsPress ? BUTTON_PRESSED : BUTTON_HELD; // retail's modes 2 and 0; that 0 is "held" is inferred

    switch (static_cast<Button>(Waiting.m_Number))
    {
    case Button::Any:
        return Now.m_bHasAnyButton;
    case Button::Decide:
        return (Now.m_Decide & Bit) != 0;
    case Button::Cancel:
        return (Now.m_Cancel & Bit) != 0;
    default:
        capgras::NotBuilt(0x140412690, "scripts that wait for a button that no script was seen to ask for");
        return false;
    }
}

/** @brief Whether the player does what a script waits for: 0 to stand, 1 to move in any way, 2 to walk, 3 to run. In 0x140412690 (read). */
static bool IsMoving(int32_t Number, ScriptCallbacks::Walk Now) noexcept
{
    using Walk = ScriptCallbacks::Walk;

    static constexpr int32_t kAnyWay = 1;
    static constexpr Walk kWays[] = { Walk::Stands, Walk::Other, Walk::Walks, Walk::Runs };

    if (Number == kAnyWay)
    {
        return Now == Walk::Walks || Now == Walk::Runs || Now == Walk::Dashes;
    }

    return Number >= 0 && static_cast<size_t>(Number) < std::size(kWays) && Now == kWays[Number];
}

void ScriptCallbacks::UpdateOne(Callback& Waiting, const Frame& Now)
{
    switch (Waiting.m_Kind)
    {
    case Kind::Timer:
    case Kind::RealTimer:
        if (Waiting.m_Kind == Kind::Timer && Now.m_bTimersPaused)
        {
            break;
        }

        Waiting.m_SecondsLeft -= Now.m_DeltaSeconds;
        Waiting.m_bHasHappened = Waiting.m_SecondsLeft <= 0.0f;
        break;

    case Kind::ActorsDead:
    case Kind::GroupsDead:
    {
        // Retail waits a little longer while something of the player's goes on (0x14053BC00 with 8, not known what), and it takes a
        // group below 0 for the first one; no script asks for one.
        int32_t Left = 0;

        for (int32_t Group = Waiting.m_Number; Group <= Waiting.m_LastNumber; ++Group)
        {
            Left += ScriptActors::GetInstance().Count(Group);
        }

        Waiting.m_bHasHappened = Left <= Waiting.m_MostLeft;
        break;
    }

    case Kind::ActorLife:
        if (Waiting.m_Number < 0)
        {
            Waiting.m_bHasHappened = Now.m_bHasPlayer && Compare(Waiting.m_Comparison, Now.m_PlayerLifeShare, Waiting.m_Value);
        }
        else if (const CActor* const pActor = ScriptActors::GetInstance().Find(Waiting.m_Number))
        {
            Waiting.m_bHasHappened = Compare(Waiting.m_Comparison, pActor->GetLifeShare(), Waiting.m_Value);
        }

        break;

    case Kind::EnterArea:
    case Kind::LeaveArea:
    case Kind::CameraEntersArea:
    case Kind::CameraLeavesArea:
        UpdateArea(Waiting, Now);
        break;

    case Kind::PlayerMoves:
        if (Now.m_bHasPlayer)
        {
            Waiting.m_bHasHappened = Waiting.m_SecondsLeft <= 0.0f;
            Waiting.m_SecondsLeft = IsMoving(Waiting.m_Number, Now.m_PlayerWalk) ? Waiting.m_SecondsLeft - Now.m_DeltaSeconds
                                                                                 : Waiting.m_Seconds;
        }

        break;

    case Kind::PadInput:
        Waiting.m_bHasHappened = IsButton(Waiting, Now);
        break;

    case Kind::Message:
        if (Waiting.m_Number >= 0 && Waiting.m_Number < kMessageCount)
        {
            Waiting.m_bHasHappened = m_Messages[Waiting.m_Number];
            m_Messages[Waiting.m_Number] = false;
        }

        break;

    case Kind::ItemCount: // retail looks first whether there is such a thing at all (0x1403B5C20)
        Waiting.m_bHasHappened =
            Compare(Waiting.m_Comparison, static_cast<float>(GameProgress::GetInstance().GetItemCount(Waiting.m_Number)), Waiting.m_Value);
        break;

    case Kind::ActionTarget:
        Waiting.m_bHasHappened = std::erase(m_Used, Waiting.m_Id) != 0;
        break;

    default:
        capgras::NotBuilt(0x140412690 + static_cast<uint64_t>(Waiting.m_Kind),
                          ("scripts that wait for something of kind " + std::to_string(static_cast<int32_t>(Waiting.m_Kind))).c_str());
        break;
    }
}

void ScriptCallbacks::Update(const Frame& Now)
{
    std::stable_sort(m_Callbacks.begin(), m_Callbacks.end(),
                     [](const Callback& Left, const Callback& Right) { return Left.m_Kind > Right.m_Kind; });

    for (Callback& Waiting : m_Callbacks)
    {
        if (!Waiting.m_bHasHappened)
        {
            UpdateOne(Waiting, Now);
        }
    }
}

std::optional<ScriptCallbacks::Call> ScriptCallbacks::TakeNext(bool TimersPaused)
{
    const auto Found = std::find_if(m_Callbacks.begin(), m_Callbacks.end(),
                                    [TimersPaused](const Callback& Waiting)
                                    { return Waiting.m_bHasHappened && !(Waiting.m_Kind == Kind::Timer && TimersPaused); });

    if (Found != m_Callbacks.end())
    {
        Call Next = { Found->m_Function, Found->m_Arguments };

        if (Found->m_Mode == Mode::Always)
        {
            Found->m_bHasHappened = false;
            Found->m_SecondsLeft = Found->m_Seconds;
        }
        else
        {
            m_Callbacks.erase(Found);
        }

        return Next;
    }

    if (!m_Requests.empty())
    {
        Call Next = std::move(m_Requests.front());
        m_Requests.erase(m_Requests.begin());

        return Next;
    }

    return {};
}

size_t ScriptCallbacks::GetCount(void) const noexcept
{
    return m_Callbacks.size();
}
