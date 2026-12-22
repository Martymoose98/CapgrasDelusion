#include "game/CActorHasScript.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <numbers>
#include <utility>

#include "capgras/Log.h"
#include "game/PlayableManager.h"

using tagscript::Program;
using tagscript::Value;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::mot::MotionOrder;
using tp::mot::MotionPackages;

std::string CActorHasScript::GetProgramFile(std::string_view Name)
{
    std::string Path = "conv_resource/bullet/actor_script/" + std::string(Name) + "_binl";
    std::transform(Path.begin(), Path.end(), Path.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    return Path;
}

CActorHasScript::CActorHasScript(int32_t ChannelCount, size_t StackSize, int32_t StackStart)
    : CActorBodyBase(ChannelCount), TagScriptMachine(StackSize, StackStart)
{
    m_Events.fill(Program::kNotFound);
}

void CActorHasScript::SetSight(float Distance, float Angle) noexcept
{
    m_SightDistance = Distance;
    m_SightAngle = Angle;
}

// ---- its program ---------------------------------------------------------------------------------------------------------------

bool CActorHasScript::OpenScript(tp::fnd::SharedHandle<tp::res::ResourcePack> File, std::string_view Name)
{
    static constexpr std::array<const char*, static_cast<size_t>(Event::Count)> kEventNames = {
        "Draw",      "OnMessage",   "OnPreReceiveDamage",    "OnReceiveDamage",   "OnHitGround",
        "OnHitWall", "OnHitObject", "OnHitObjectCheckRange", "OnScriptEventMode",
    };

    m_File = std::move(File);
    m_ProgramName = Name;

    if (!m_File || !m_File->IsReady() || m_File->GetFiles().empty())
    {
        capgras::Log("there is no program for %s", m_ProgramName.c_str());
        return false;
    }

    const tp::res::PackHeader::File& Content = m_File->GetFiles().front();
    const Program New = Program::Find({ Content.m_Document.Get(), Content.m_DocumentSize }, Name);

    if (!New.IsValid())
    {
        capgras::Log("the file of %s has no program of that name", m_ProgramName.c_str());
        return false;
    }

    for (size_t Index = 0; Index < m_Events.size(); ++Index)
    {
        m_Events[Index] = New.FindFunction(kEventNames[Index]);
    }

    Open(New);

    return true;
}

std::string_view CActorHasScript::GetText(const Value& Offset) const noexcept
{
    return GetProgram().GetText(static_cast<uint32_t>(Offset.GetFloat()));
}

void CActorHasScript::Tell(Event Which, std::span<const Value> Values)
{
    const int32_t Function = m_Events[static_cast<size_t>(Which)];

    Call(Function, Values.first(std::min(Values.size(), GetProgram().GetArgumentCount(Function))));
}

int32_t CActorHasScript::HandleScriptMessage(int32_t Number, int32_t Details)
{
    const Value Values[] = { Value(static_cast<float>(Number)), Value(static_cast<float>(Details)) };
    Tell(Event::Message, Values);

    return CActorBodyBase::HandleScriptMessage(Number, Details);
}

void CActorHasScript::DoForScript(const snow::ScriptAction& Action)
{
    using Kind = snow::ScriptAction::Kind;

    static constexpr float kDegreesPerRadian = 180.0f / std::numbers::pi_v<float>;

    // The number of the motion by which the programs know it.
    int32_t Motion = 0;

    if (Action.m_Kind == Kind::PlayMotion && GetMotion().IsCreated())
    {
        const int32_t Named = GetMotion().Find(Action.m_Motion);

        while (Named != MotionPackages::kNoMotion && !GetMotionName(Motion).empty() && FindMotion(Motion) != Named)
        {
            ++Motion;
        }
    }

    m_OnScriptDone = Action.m_OnDone;

    const int32_t Count = Action.m_Kind == Kind::PlayMotion ? Action.m_Count : static_cast<int32_t>(Action.m_bRuns);
    const Value Values[] = {
        Value(static_cast<float>(Action.m_Kind)),
        Value(static_cast<float>(Count)),
        Value(Action.m_Kind == Kind::Look ? Action.m_Yaw * kDegreesPerRadian : Action.m_StartFrame),
        Value(Action.m_Goal.m_X),
        Value(Action.m_Goal.m_Y),
        Value(Action.m_Goal.m_Z),
        Value(static_cast<float>(Motion)),
    };
    Tell(Event::ScriptMode, Values);
}

// ---- a frame -------------------------------------------------------------------------------------------------------------------

/** @brief Retail looks for the player, or whom a script names (+0x1EC); ours knows only the player. */
const CActor* CActorHasScript::GetTarget(void) const noexcept { return snow::PlayableManager::GetInstance().GetPlayer(); }

/** @brief 156: 0x140110760 and 0x140130CD0 (read), but for the look out for its target, lying on the ground, and functions of motions. */
bool CActorHasScript::ExecuteThird(float Seconds)
{
    static constexpr int32_t kUpright = 0;

    Step(Seconds);
    Move(Seconds);

    if (m_Stance != kUpright)
    {
        capgras::NotBuilt(0x140130CD0, "how animals lie along the ground: they stand upright");
    }

    for (float& Timer : m_Timers)
    {
        Timer += Seconds;
    }

    return CActorBodyBase::ExecuteThird(Seconds);
}

/** @brief The motion takes it along, and turns it. 0x140132310 (read). */
void CActorHasScript::Move(float Seconds)
{
    m_Movement.m_Seconds += Seconds;

    if (m_Movement.m_Kind == Movement::Kind::None || !GetMotion().IsCreated())
    {
        return;
    }

    const CMatrix Went = GetMotion().GetRootStep(0);
    const CVector Ahead = Went.GetColumn(tp::K_MATH::kForwardColumn);
    const CVector Position = GetPosition();
    CMatrix Place = tp::K_MATH::MakeRotationY(std::atan2(Ahead.m_X, Ahead.m_Z)) * GetMatrix();
    Place.SetColumn(tp::K_MATH::kTranslationColumn, Position);
    SetMatrix(Place);

    if (m_Movement.m_bGoesAhead)
    {
        AddWay(Went.GetColumn(tp::K_MATH::kTranslationColumn) * GetModelScale().m_Z);
    }
}

/** @brief 160: 0x140110640 (read). */
void CActorHasScript::Draw(void)
{
    Tell(Event::Draw, {});
    CActorBodyBase::Draw();
}

/** @brief 255: 0x140111070 (read). */
void CActorHasScript::AdjustPose(float Seconds)
{
    static constexpr int32_t kAboutY = 1; // else about x

    if (m_NeckBone < 0)
    {
        return;
    }

    m_Neck.Update(Seconds);

    if (CMatrix* const pNeck = GetMotion().ChangeLocalMatrix(m_NeckBone))
    {
        const CMatrix Down = *pNeck * tp::K_MATH::MakeRotationZ(m_Neck.GetPitch());
        *pNeck = m_NeckAxis == kAboutY ? Down * tp::K_MATH::MakeRotationY(-m_Neck.GetYaw())
                                       : Down * tp::K_MATH::MakeRotationX(m_Neck.GetYaw());
    }
}

// ---- motions -------------------------------------------------------------------------------------------------------------------

/** @brief 0x140127110 (read). */
int32_t CActorHasScript::FindMotion(int32_t Number) const
{
    const std::string_view Name = GetMotionName(Number);

    return Name.empty() || !GetMotion().IsCreated() ? MotionPackages::kNoMotion : GetMotion().Find(Name);
}

int32_t CActorHasScript::GetFrameCount(int32_t Motion) const
{
    const tp::mot::Cmf Data = GetMotion().GetMotions().Get(Motion);

    return Data.IsValid() ? Data.GetFrameCount() : 0;
}

float CActorHasScript::GetFrame(void) const noexcept
{
    const tp::mot::MotionChannel* const pChannel = GetMotion().IsCreated() ? GetMotion().GetChannel(0) : nullptr;
    const tp::mot::MotionPlayer* const pPlayer = pChannel != nullptr ? pChannel->GetCurrent() : nullptr;

    return pPlayer != nullptr ? pPlayer->GetFrame() : 0.0f;
}

/** @brief A frame below 0 is one before the end if the motion goes backwards, else the same part of the motion as in the last one. */
float CActorHasScript::GetStartFrame(int32_t Motion, float Wanted, float Speed) const
{
    if (Wanted >= 0.0f)
    {
        return Wanted;
    }

    const auto Count = static_cast<float>(GetFrameCount(Motion));

    if (Speed < 0.0f)
    {
        return Count + Wanted;
    }

    const tp::mot::MotionChannel* const pChannel = GetMotion().GetChannel(0);
    const int32_t Last = pChannel != nullptr && pChannel->GetCurrent() != nullptr ? pChannel->GetCurrentData().GetFrameCount() : 0;

    return Last > 0 ? GetFrame() / static_cast<float>(Last) * Count : 0.0f;
}

/** @brief 0x1401592F0 with 0x1400FAE90 (read). */
bool CActorHasScript::Play(int32_t Motion, bool Loops, MotionOrder::Start Start, float BlendSeconds, float Speed, float Frame)
{
    if (Motion == MotionPackages::kNoMotion)
    {
        return false;
    }

    MotionOrder Order;
    Order.m_Motion = Motion;
    Order.m_bLoops = Loops;
    Order.m_Start = Start;
    Order.m_BlendTime = BlendSeconds;
    Order.m_Speed = Speed;
    Order.m_Frame = GetStartFrame(Motion, Frame, Speed);

    return CActorBodyBase::Play(0, Order);
}
