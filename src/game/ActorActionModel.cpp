#include "game/ActorActionModel.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <span>
#include <utility>

#include "game/ScreenEffects.h"
#include "libtp/fnd/Hash.h"

namespace snow
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

bool ActorActionModel::IsActionPlaying(const char* Name) const noexcept
{
    if (!m_Commands.IsPlaying() || Name == nullptr || *Name == '\0')
    {
        return m_Commands.IsPlaying();
    }

    const char* const pList = m_Commands.GetListName();

    return pList != nullptr && strcmp(pList, Name) == 0;
}

void ActorActionModel::SetSoundSwitch(const char* Group, const char* Value)
{
    if (Group == nullptr || Value == nullptr || *Group == '\0' || *Value == '\0')
    {
        return;
    }

    CActorBodyBase::SetSoundSwitch(Group, Value);
    m_SoundSources.SetSwitch(Group, Value);
}

void ActorActionModel::OnActionStart(const char* Name) noexcept
{
    m_pBlend = nullptr;

    if (m_pNextBlends != nullptr)
    {
        static constexpr uint32_t kHashOfNoName = 0x811C9DC5;

        const uint32_t Hash = tp::fnd::HashText(Name);
        const command::SetBlends::Entry* pForOthers = nullptr;

        for (const command::SetBlends::Entry& Entry : std::span(m_pNextBlends->m_Entries.Get(), m_pNextBlends->m_Count))
        {
            if (Entry.m_Action.m_Hash == Hash)
            {
                m_pBlend = &Entry;
            }
            else if (Entry.m_Action.m_Hash == kHashOfNoName)
            {
                pForOthers = &Entry;
            }
        }

        m_pBlend = m_pBlend != nullptr ? m_pBlend : pForOthers;
        m_pNextBlends = nullptr;
    }

    m_Flags.fill(nullptr);
    m_ActionMessages.clear();
    m_ReservedMotions[static_cast<size_t>(Scope::Action)].clear();
    m_ActionEffects.StopAll();
    m_ActionSounds.StopAll();
    m_ActionFlashes.StopAll();
    EndCameraBlur(Scope::Action);
    m_ActionSteps.Clear();
    m_Face.Forget(ActorFace::Asker::Action);
    m_RootWayRate = 0.0f;
    m_RootTurnRate = 0.0f;
    m_RootWayScale = { 1.0f, 1.0f, 1.0f };
    m_bRootAlongStick = false;
    EndMotionShares(Scope::Action);
}

void ActorActionModel::SetMotionShare(const char* Joint, float Share, float Seconds, Scope Until)
{
    std::vector<int32_t>& Joints = m_SharedJoints[static_cast<size_t>(Until)];
    const int32_t Bone = Joint != nullptr ? FindBone(Joint) : tp::mot::Cjf::kNoBone;

    if (Bone >= 0 && std::find(Joints.begin(), Joints.end(), Bone) == Joints.end())
    {
        Joints.push_back(Bone);
        GetPhysics().SetMotionShare(Bone, Share, Seconds);
    }
}

/** @brief 0x140557330 (read). */
void ActorActionModel::EndMotionShares(Scope Until) noexcept
{
    std::vector<int32_t>& Joints = m_SharedJoints[static_cast<size_t>(Until)];

    for (const int32_t Bone : Joints)
    {
        GetPhysics().EndMotionShare(Bone);
    }

    Joints.clear();
}

void ActorActionModel::EndCameraBlur(Scope Until) noexcept
{
    if (std::exchange(m_KeepsCameraBlur[static_cast<size_t>(Until)], false))
    {
        ScreenEffects::GetInstance().SetCameraBlur(0.0f, 0.0f, 1.0f);
    }
}

void ActorActionModel::UpdateActions(float Seconds)
{
    m_Commands.Update(Seconds);

    // 0x14069E4F0.
    m_ActionSteps.Update(m_Commands.GetActor());
    m_StateSteps.Update(m_Commands.GetActor());
}

void ActorActionModel::UpdateEffects(void)
{
    if (!m_Commands.IsPlaying())
    {
        m_ActionEffects.StopAll();
        m_ActionSounds.StopAll();
        m_ActionFlashes.StopAll();
        EndCameraBlur(Scope::Action);
        m_ActionSteps.Clear();
        m_Face.Forget(ActorFace::Asker::Action);
    }

    CActorModelBase::UpdateEffects();
    m_SoundSources.Update(*this);
}

tp::K_MATH::CVector ActorActionModel::GetSoundPlace(command::SoundSource Source) const noexcept
{
    switch (Source)
    {
    case command::SoundSource::Actor:
        return GetPosition();
    case command::SoundSource::Head:
        return GetLookPlace();
    default:
        return GetWaist();
    }
}

void ActorActionModel::OnStateChange(void) noexcept
{
    m_Flags.fill(nullptr);
    m_ActionMessages.clear();
    m_ActionEffects.StopAll();
    m_ActionSounds.StopAll();
    m_ActionFlashes.StopAll();
    EndCameraBlur(Scope::Action);
    m_ActionSteps.Clear();
    m_Face.Forget(ActorFace::Asker::Action);
    m_StateMessages.clear();
    m_ReservedMotions.fill({});
    m_StateEffects.StopAll();
    m_StateSounds.StopAll();
    m_StateFlashes.StopAll();
    EndCameraBlur(Scope::State);
    m_StateSteps.Clear();
    m_StateNumber = (m_StateNumber + 1) % m_NextStateMessages.size();
    m_NextStateMessages[m_StateNumber].clear();
    EndMotionShares(Scope::State);
}

void ActorActionModel::PlayActionMotion(const char* Name, float StartFrame, float BlendFrames, float BlendCurve)
{
    if (Name == nullptr || *Name == '\0')
    {
        return;
    }

    if (m_pBlend != nullptr)
    {
        const char* const pOnly = m_pBlend->m_Motion.Get();
        const bool IsNamed = pOnly != nullptr && *pOnly != '\0';

        if (!IsNamed || (m_MotionWork.Find(Name) == m_MotionWork.Find(pOnly)) == (m_pBlend->m_bNotThatMotion == 0))
        {
            BlendFrames = m_pBlend->m_BlendFrames;
            BlendCurve = m_pBlend->m_BlendCurve;
        }

        m_pBlend = nullptr;
    }

    if (m_NextStart)
    {
        StartFrame = *m_NextStart;
        BlendFrames = 0.0f;
        m_NextStart.reset();
    }

    m_Face.OnBodyMotion();
    m_MotionWork.Play(Name, BlendFrames, BlendCurve, StartFrame);
}

static uint32_t HashOf(const char* Text) noexcept { return tp::fnd::HashText(Text != nullptr ? Text : ""); }

void ActorActionModel::PlayReservedMotion(const command::PlayReservedMotion& Command)
{
    const uint32_t Name = HashOf(Command.m_Name.Get());
    const command::MotionChoice* pChoice = &Command.m_Otherwise;

    for (auto& Reserved : m_ReservedMotions)
    {
        if (const auto Found = Reserved.find(Name); Found != Reserved.end())
        {
            pChoice = Found->second;

            if (Command.m_bForgets != 0)
            {
                Reserved.erase(Found);
            }

            break;
        }
    }

    PlayActionMotion(pChoice->m_Motion.Get(), pChoice->m_StartFrame, pChoice->m_BlendFrames, pChoice->m_BlendCurve);
    m_MotionWork.SetSpeed(pChoice->m_Speed);
}

void ActorActionModel::ReserveMotion(const command::ReserveMotion& Command)
{
    if (Command.m_Scope > static_cast<uint8_t>(Scope::State))
    {
        return;
    }

    auto& Reserved = m_ReservedMotions[Command.m_Scope];
    const char* const pMotion = Command.m_Choice.m_Motion.Get();
    const char* const pName = Command.m_Name.Get();
    const uint32_t Name = HashOf(pName != nullptr && *pName != '\0' ? pName : pMotion);
    const bool HasMotion = pMotion != nullptr && *pMotion != '\0';

    if (!HasMotion || Command.m_bReplaces != 0)
    {
        Reserved.erase(Name);
    }

    if (HasMotion)
    {
        Reserved.try_emplace(Name, &Command.m_Choice);
    }
}

void ActorActionModel::SetRootWayRate(float Rate, bool AlongStick) noexcept
{
    m_RootWayRate = Rate;
    m_bRootAlongStick = AlongStick;
}

void ActorActionModel::AddRootWay(const CVector& Stick) noexcept
{
    if (m_RootWayRate == 0.0f && m_RootTurnRate == 0.0f)
    {
        return;
    }

    const CMatrix Step = GetMotion().GetRootStep(MotionWork::Layer_WholeBody);
    CVector Way = Step.GetColumn(tp::K_MATH::kTranslationColumn);

    // Of two motions at once each takes the body along by its share: 0x140667270 (read in parts).
    if (m_MotionWork.HasSecondTrack())
    {
        const float Share = m_MotionWork.GetShareOf(MotionWork::Layer_SecondTrack);
        const CVector OfSecond = GetMotion().GetRootStep(MotionWork::Layer_SecondTrack).GetColumn(tp::K_MATH::kTranslationColumn);
        Way = Way * (1.0f - Share) + OfSecond * Share;
    }

    const float StickLength = tp::K_MATH::GetLength(Stick);

    if (m_bRootAlongStick && StickLength > 0.0f)
    {
        Way = Stick * (1.0f / StickLength) * tp::K_MATH::GetLength(Way);
    }

    Way = { Way.m_X * m_RootWayScale.m_X, Way.m_Y * m_RootWayScale.m_Y, Way.m_Z * m_RootWayScale.m_Z };

    if (m_RootTurnRate != 0.0f)
    {
        // Retail turns the whole matrix by the step, or by a part of it, and keeps of that only the way it then looks.
        const CVector Forward = Step.GetColumn(tp::K_MATH::kForwardColumn);
        const CMatrix Turned = tp::K_MATH::MakeRotationY(std::atan2(Forward.m_X, Forward.m_Z) * m_RootTurnRate) * m_Matrix;
        const CVector Ahead = Turned.GetColumn(tp::K_MATH::kForwardColumn);
        CMatrix Upright = tp::K_MATH::MakeRotationY(std::atan2(Ahead.m_X, Ahead.m_Z));
        Upright.SetColumn(tp::K_MATH::kTranslationColumn, GetPosition());
        SetMatrix(Upright);
    }

    AddWay(Way * m_RootWayRate);
}

const command::ReserveCallCommandList* ActorActionModel::Take(MessageMap& Messages, uint32_t Hash, bool Forget)
{
    const auto Found = Messages.find(Hash);

    if (Found == Messages.end())
    {
        return nullptr;
    }

    const command::ReserveCallCommandList* const pCommand = Found->second;

    if (Forget)
    {
        Messages.erase(Found);
    }

    return pCommand;
}

const command::ReserveCallCommandList* ActorActionModel::FindMessage(const char* Name, bool Forget)
{
    const uint32_t Hash = tp::fnd::HashText(Name);
    const command::ReserveCallCommandList* const pOfAction = Take(m_ActionMessages, Hash, Forget);

    return pOfAction != nullptr ? pOfAction : Take(m_StateMessages, Hash, Forget);
}

const command::ReserveCallCommandList* ActorActionModel::FindMessageOfStateBefore(const char* Name, bool Forget)
{
    return Take(m_NextStateMessages[(m_StateNumber + 1) % m_NextStateMessages.size()], tp::fnd::HashText(Name), Forget);
}

void ActorActionModel::LeaveMessage(const command::ReserveCallCommandList& Command, bool ForNextState)
{
    MessageMap& Messages = ForNextState                                                       ? m_NextStateMessages[m_StateNumber]
                           : Command.m_Scope == command::ReserveCallCommandList::Scope::State ? m_StateMessages
                                                                                              : m_ActionMessages;
    const char* const pList = Command.m_List.Get();
    const bool HasList = pList != nullptr && *pList != '\0';
    const char* const pName = Command.m_Message.Get() != nullptr && *Command.m_Message.Get() != '\0' ? Command.m_Message.Get() : pList;

    if (pName == nullptr)
    {
        return;
    }

    if (HasList)
    {
        Messages[tp::fnd::HashText(pName)] = &Command;
    }
    else
    {
        Messages.erase(tp::fnd::HashText(pName));
    }
}

} // namespace snow
