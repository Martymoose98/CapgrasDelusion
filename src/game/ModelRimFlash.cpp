#include "game/ModelRimFlash.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "capgras/ByteRange.h"
#include "game/ActorActionBody.h"
#include "game/ActorWhiteBook.h"
#include "game/AssetManager.h"
#include "game/PlayableManager.h"
#include "game/WeaponMan.h"
#include "libtp/fnd/Hash.h"
#include "libtp/xon/ResXon.h"

namespace snow
{

static constexpr const char* kPack = "param/xon/model_param";  // 0x14110C748
static constexpr const char* kFile = "model_rim_flash.bxon"; // 0x14110C750

float FlashWave::Get(double Seconds, float Low, float High) const noexcept
{
    const double Length = m_Rise + m_High + m_Fall + m_Low;

    if (Length <= 0.0)
    {
        return Low;
    }

    const auto Bend = [this](double Share, float From, float To)
    { return std::pow(static_cast<float>(std::clamp(Share, 0.0, 1.0)), m_Power) * (To - From) + From; };

    double Time = std::fmod(Seconds, Length);

    if (m_Rise > 0.0f && Time < m_Rise)
    {
        return Bend(Time / m_Rise, Low, High);
    }

    Time -= m_Rise;

    if (m_High > 0.0f && Time < m_High)
    {
        return High;
    }

    Time -= m_High;

    return m_Fall > 0.0f && Time < m_Fall ? Bend(Time / m_Fall, High, Low) : Low;
}

const ModelRimFlashParam* ModelRimFlashPackage::Find(const char* Name) const noexcept
{
    const std::span<const Entry> Entries(m_Entries.Get(), m_Count);
    const uint32_t Hash = tp::fnd::HashText(Name);
    const auto Found = std::lower_bound(Entries.begin(), Entries.end(), Hash, [](const Entry& One, uint32_t Value) { return One.m_Hash < Value; });

    return Found != Entries.end() && Found->m_Hash == Hash ? &Found->m_Param : nullptr;
}

bool ModelRimFlashPackage::IsValid(std::span<const uint8_t> File) const noexcept
{
    const capgras::ByteRange Bytes(File.data(), File.size());

    if (!Bytes.ContainsArray(m_Entries.Get(), m_Count))
    {
        return false;
    }

    return std::ranges::all_of(std::span(m_Entries.Get(), m_Count),
                               [&Bytes](const Entry& One)
                               {
                                   const auto HasWave = [&Bytes](uint32_t IsThere, const FlashWave* Wave)
                                   { return IsThere == 0 || Bytes.ContainsArray(Wave, 1); };
                                   const ModelRimFlashParam& Param = One.m_Param;

                                   return HasWave(Param.m_bHasColorWave, Param.m_ColorWave.Get()) &&
                                          HasWave(Param.m_Narrowness.m_bHasWave, Param.m_Narrowness.m_Wave.Get()) &&
                                          HasWave(Param.m_Strength.m_bHasWave, Param.m_Strength.m_Wave.Get());
                               });
}

ModelRimFlashFile& ModelRimFlashFile::GetInstance(void)
{
    static ModelRimFlashFile s_Instance;

    return s_Instance;
}

void ModelRimFlashFile::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kPack);
    }
}

const ModelRimFlashParam* ModelRimFlashFile::Find(const char* Name) const noexcept
{
    if (Name == nullptr || *Name == '\0' || !m_Files || !m_Files->IsReady())
    {
        return nullptr;
    }

    const auto* const pFile = dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(kFile)));
    const auto* const pPackage = pFile != nullptr ? pFile->GetPayload<ModelRimFlashPackage>() : nullptr;

    return pPackage != nullptr && pPackage->IsValid(pFile->GetHeader()) ? pPackage->Find(Name) : nullptr;
}

void ModelRimFlashes::Play(const ModelRimFlashParam& Param, int32_t Id)
{
    std::erase_if(m_Flashes, [&Param](const Flash& One) { return One.m_pParam->m_Rank == Param.m_Rank; });

    const Flash New = { .m_pParam = &Param,
                        .m_Id = Id,
                        .m_Phase = Param.m_FadeIn > 0.0f ? Phase::FadesIn : Phase::Whole,
                        .m_Delay = Param.m_Delay };
    const auto Place =
        std::find_if(m_Flashes.begin(), m_Flashes.end(), [&Param](const Flash& One) { return One.m_pParam->m_Rank < Param.m_Rank; });
    m_Flashes.insert(Place, New);
}

void ModelRimFlashes::Stop(int32_t Id, bool AtOnce) noexcept
{
    std::erase_if(m_Flashes, [&](const Flash& One) { return One.m_Id == Id && (AtOnce || One.m_pParam->m_FadeOutWhenStopped <= 0.0f); });

    for (Flash& One : m_Flashes)
    {
        if (One.m_Id != Id)
        {
            continue;
        }

        // Who has not so much time left is some way on already.
        const ModelRimFlashParam& Param = *One.m_pParam;
        const float Longest = Param.m_FadeOutWhenStopped;
        const float Left = Param.m_Seconds >= 0.0f ? Param.m_Seconds - static_cast<float>(One.m_Time) : Longest;
        One.m_Phase = Phase::IsStopped;
        One.m_PhaseTime = Left < Longest ? Longest - Left : 0.0f;
    }
}

void ModelRimFlashes::Update(float Seconds) noexcept
{
    const auto GoOn = [Seconds](Flash& One)
    {
        const ModelRimFlashParam& Param = *One.m_pParam;
        const float Rest = One.m_Delay - Seconds;
        One.m_Time += One.m_Delay <= 0.0f ? Seconds : std::max(0.0f, -Rest);
        One.m_Delay = std::max(0.0f, Rest);
        One.m_PhaseTime += Seconds;

        switch (One.m_Phase)
        {
        case Phase::FadesIn:
            if (One.m_PhaseTime >= Param.m_FadeIn)
            {
                One.m_Phase = Phase::Whole;
            }

            return true;

        case Phase::FadesOut:
            return One.m_PhaseTime < Param.m_FadeOut;

        case Phase::IsStopped:
            return One.m_PhaseTime < Param.m_FadeOutWhenStopped;

        default:
            break;
        }

        if (Param.m_Seconds < 0.0f)
        {
            return true;
        }

        const float Left = Param.m_Seconds - static_cast<float>(One.m_Time);

        if (Left > 0.0f && Left <= Param.m_FadeOut)
        {
            One.m_Phase = Phase::FadesOut;
            One.m_PhaseTime = Param.m_FadeOut - Left;
        }

        return Left > 0.0f;
    };

    std::erase_if(m_Flashes, [&GoOn](Flash& One) { return !GoOn(One); });
}

float ModelRimFlashes::Flash::GetShareBelow(void) const noexcept
{
    const float Longest = m_Phase == Phase::FadesIn     ? m_pParam->m_FadeIn
                          : m_Phase == Phase::FadesOut  ? m_pParam->m_FadeOut
                          : m_Phase == Phase::IsStopped ? m_pParam->m_FadeOutWhenStopped
                                                        : 0.0f;
    const float Share = Longest > 0.0f ? std::clamp(m_PhaseTime / Longest, 0.0f, 1.0f) : 0.0f;

    return m_Phase == Phase::FadesIn ? 1.0f - Share : Share;
}

ModelRimFlashes::Values ModelRimFlashes::Evaluate(const Flash& Which) noexcept
{
    const ModelRimFlashParam& Param = *Which.m_pParam;
    const FlashWave& ColorWave = Param.m_bHasColorWave != 0 ? *Param.m_ColorWave.Get() : Param.m_Wave;
    const auto GetNumber = [&](const FlashNumber& Number)
    { return (Number.m_bHasWave != 0 ? *Number.m_Wave.Get() : Param.m_Wave).Get(Which.m_Time, Number.m_Low, Number.m_High); };

    Values Result;

    for (size_t Color = 0; Color < std::size(Result.m_Color); ++Color)
    {
        Result.m_Color[Color] = std::clamp(ColorWave.Get(Which.m_Time, Param.m_LowColor[Color], Param.m_HighColor[Color]), 0.0f, 1.0f);
    }

    Result.m_Strength = GetNumber(Param.m_Strength);
    Result.m_Narrowness = GetNumber(Param.m_Narrowness);

    return Result;
}

std::optional<ModelRimFlashes::Light> ModelRimFlashes::Get(void) const noexcept
{
    static constexpr float kGamma = 2.2f; // 0x140D4F09C

    if (m_Flashes.empty())
    {
        return std::nullopt;
    }

    // The highest that is there as a whole hides all under it.
    auto Next = std::find_if(m_Flashes.begin(), m_Flashes.end(), [](const Flash& One) { return One.m_Phase == Phase::Whole; });
    Values Sum = Next != m_Flashes.end() ? Evaluate(*Next) : Values();

    while (Next != m_Flashes.begin())
    {
        --Next;
        const Values Above = Evaluate(*Next);
        const float Below = Next->GetShareBelow();
        const auto Mix = [Below](float& Value, float New) { Value = (Value - New) * Below + New; };

        for (size_t Color = 0; Color < std::size(Sum.m_Color); ++Color)
        {
            Mix(Sum.m_Color[Color], Above.m_Color[Color]);
        }

        Mix(Sum.m_Strength, Above.m_Strength);
        Mix(Sum.m_Narrowness, Above.m_Narrowness);
    }

    const auto GetLight = [&Sum](float Color) { return std::pow(Color, kGamma) * Sum.m_Strength; };

    return Light{ { GetLight(Sum.m_Color[0]), GetLight(Sum.m_Color[1]), GetLight(Sum.m_Color[2]) }, Sum.m_Narrowness };
}

/** @brief The player, the weapon that is chosen, and the book, as far as they are there. */
template <typename Function>
static void ForEachTarget(uint32_t Targets, Function Do)
{
    using enum command::ModelRimFlash::Target;

    const PlayableManager& Players = PlayableManager::GetInstance();
    const std::pair<uint32_t, CActorModelBase*> All[] = {
        { Target_Player, Players.GetPlayer() },
        { Target_Weapon, WeaponMan::GetInstance().GetCurrent() },
        { Target_Book, Players.GetBook() },
    };

    for (const auto& [Bit, pModel] : All)
    {
        if ((Targets & Bit) != 0 && pModel != nullptr)
        {
            Do(*pModel);
        }
    }
}

void RimFlashWork::Play(const command::ModelRimFlash& Command)
{
    ForEachTarget(Command.m_Targets, [&Command](CActorModelBase& Model) { Model.PlayRimFlash(Command.m_Name.Get(), Command.m_Id); });
    m_Commands.push_back(&Command);
}

void RimFlashWork::StopAll(void) noexcept
{
    for (const command::ModelRimFlash* const pCommand : m_Commands)
    {
        ForEachTarget(pCommand->m_Targets, [pCommand](CActorModelBase& Model) { Model.GetRimFlashes().Stop(pCommand->m_Id, false); });
    }

    m_Commands.clear();
}

static void PlayRimFlash(tp::fwk::ActionCommandExecutorBase& Executor, const tp::fwk::ActionCommand& Command)
{
    using Scope = command::ModelRimFlash::Scope;

    const auto& Flash = Command.As<command::ModelRimFlash>();

    if (Flash.m_Scope == Scope::ForGood)
    {
        RimFlashWork().Play(Flash);
    }
    else if (Flash.m_Scope <= Scope::State)
    {
        static_cast<ActionCommandExecutor&>(Executor).GetActor().GetRimFlashWork(Flash.m_Scope == Scope::State).Play(Flash);
    }
}

static void EndRimFlash(tp::fwk::ActionCommandExecutorBase&, const tp::fwk::ActionCommand& Command)
{
    const auto& End = Command.As<command::EndModelRimFlash>();
    ForEachTarget(End.m_Targets, [&End](CActorModelBase& Model) { Model.GetRimFlashes().Stop(End.m_Id, End.m_bAtOnce != 0); });
}

void AddRimFlashCommands(std::span<tp::fwk::ActionCommandExecutorBase::Handler> Handlers) noexcept
{
    Handlers[command::ModelRimFlash::kType] = &PlayRimFlash;
    Handlers[command::EndModelRimFlash::kType] = &EndRimFlash;
}

} // namespace snow
