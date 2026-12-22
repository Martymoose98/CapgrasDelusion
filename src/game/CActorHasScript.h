#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <set>
#include <span>
#include <string>
#include <string_view>

#include "game/CActorBodyBase.h"
#include "game/HeadLook.h"
#include "game/ScriptAction.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"
#include "tagscript/TagScriptMachine.h"

/**
 * @brief Who lives by a program of their own: animals and bosses. The program says what they do, and calls the game's functions by numbers
 * to do it (CActorHasScriptNatives.cpp). Class name from RTTI (its functions at 0x140AE1E28), as is that of the machine below it.
 *
 * Built so far is what the cat needs. A number that is missing is logged, does nothing and answers 0.
 */
class CActorHasScript : public CActorBodyBase, private TagScriptMachine
{
public:
    /** @brief The name of the file with the program of a model, in lower case. */
    static std::string GetProgramFile(std::string_view Name);

    /**
     * @param StackSize how many values the program's stack holds
     * @param StackStart where those of its main function begin
     * 0x14010EC60 (read)
     */
    CActorHasScript(int32_t ChannelCount, size_t StackSize, int32_t StackStart);

    /** @brief Its program begins, and with that its life. 0x140116730 and 0x140115280 (read). @param Name which one of the file */
    bool OpenScript(tp::fnd::SharedHandle<tp::res::ResourcePack> File, std::string_view Name);

    /** @brief How far it sees and how far round, in metres and degrees, out of its row in the tables. +0x14858 and +0x1485C. */
    void SetSight(float Distance, float Angle) noexcept;

    /** @brief 0x140114980 (read): the program hears of it, and does it if it can. */
    void DoForScript(const snow::ScriptAction& Action);

    /** @brief 181: 0x140113F30 (read), but for the three numbers that it knows itself. */
    int32_t HandleScriptMessage(int32_t Number, int32_t Details) override;

    /** @brief 236: always. */
    bool CanDissolve(void) const noexcept override { return true; }

    // For the frame.
    bool ExecuteThird(float Seconds) override;
    void Draw(void) override;

protected:
    /** @brief The name of a motion by its number, as the programs know them; empty for none. It begins with what follows the model. */
    virtual std::string_view GetMotionName(int32_t /*Number*/) const noexcept { return {}; }

    void AdjustPose(float Seconds) override;

private:
    /** @brief The functions of the program that hear of something. It may exchange them. +0x15658 and +0x16310 to +0x16330. */
    enum class Event : size_t
    {
        Draw,              // each frame
        Message,           // OnMessage
        PreReceiveDamage,  // OnPreReceiveDamage
        ReceiveDamage,     // OnReceiveDamage
        HitGround,         // OnHitGround
        HitWall,           // OnHitWall
        HitObject,         // OnHitObject
        HitObjectInRange,  // OnHitObjectCheckRange
        ScriptMode,        // OnScriptEventMode
        Count,
    };

    /**
     * @brief How it moves at the moment: retail has a class for each, in the namespace actor_state, and makes the new one over the old one
     * (+0x143E0). The numbers are those of native function -2.
     */
    struct Movement
    {
        enum class Kind : int32_t
        {
            None = 1,         // StateNone
            Reaction = 2,     // StateReaction: a motion, once
            ReactionLoop = 3, // StateReactionLoop: again and again
        };

        Kind m_Kind = Kind::None;
        float m_Seconds = 0.0f;     // +0x18, "time"
        bool m_bFlies = false;      // +0x1C, "ifly"
        bool m_bGoesAhead = true;   // +0x1D, "iudp": the way of the motion counts as its own
        int32_t m_Motion = -1;      // +0x20
        float m_EndFrame = -1.0f;   // +0x30, below 0 so many before the last
        float m_BlendSeconds = 0.25f;
        float m_StartFrame = 0.0f; // the same, and with a speed forwards the place at which the last motion is
        float m_Speed = 1.0f;
    };

    /** @brief The machine calls a function of the game. 0x1401277A0 for -102 to 153, 0x14011A440 for 154 to 483 (read). */
    bool CallNative(uint32_t Number, std::span<const tagscript::Value> Arguments) override;

    /** @return false if it is not one of these */
    bool CallProgramNative(int32_t Number, std::span<const tagscript::Value> Arguments, bool& LetsGo);
    bool CallActorNative(int32_t Number, std::span<const tagscript::Value> Arguments);
    bool CallNeckNative(int32_t Number, std::span<const tagscript::Value> Arguments);

    // What the native functions do.
    void SetEvent(Event Which, const tagscript::Value& Name);
    void ChangeState(std::span<const tagscript::Value> Arguments);
    void ChangeMovement(std::span<const tagscript::Value> Arguments);
    void PlayMotion(std::span<const tagscript::Value> Arguments);
    void SetMovementValue(std::string_view Name, float New) noexcept;
    float GetMovementValue(std::string_view Name) const;

    /** @brief A function of the program hears of something; no more values than it asks for. */
    void Tell(Event Which, std::span<const tagscript::Value> Values);

    int32_t FindMotion(int32_t Number) const;
    int32_t GetFrameCount(int32_t Motion) const;
    float GetFrame(void) const noexcept;
    float GetStartFrame(int32_t Motion, float Wanted, float Speed) const;
    bool Play(int32_t Motion, bool Loops, tp::mot::MotionOrder::Start Start, float BlendSeconds, float Speed, float Frame);
    void Move(float Seconds);
    std::string_view GetText(const tagscript::Value& Offset) const noexcept;
    const CActor* GetTarget(void) const noexcept;

    static constexpr size_t kTimers = 16;

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_File;
    std::string m_ProgramName;
    std::array<int32_t, static_cast<size_t>(Event::Count)> m_Events;
    Movement m_Movement;                    // +0x143E0
    std::array<float, kTimers> m_Timers = {}; // +0x162BC, seconds
    float m_SightDistance = 0.0f;
    float m_SightAngle = 0.0f;
    int32_t m_Stance = 0;      // +0x15520: how it lies on the ground
    HeadLook m_Neck;           // +0x156A0
    int32_t m_NeckBone = -1;   // +0x157B0
    int32_t m_NeckAxis = 0;    // +0x157B4
    std::function<void(void)> m_OnScriptDone; // +0x167E8
    std::set<int32_t> m_MissingNatives;
};
