#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "wwise/AkPropBundle.h"
#include "wwise/AkRecordReader.h"
#include "wwise/AkTypes.h"
#include "wwise/CAkIndexable.h"
#include "wwise/CAkNodeModifiers.h"
#include "wwise/CAkRegistryMgr.h"
#include "wwise/CAkTransition.h"

class CAkAction;
class CAkAudioMgr;

/** @brief What an action does: the upper half of its type (0x1409EB9B0, read). The names are Wwise's. */
enum class AkActionKind : uint8_t
{
    Stop = 0x01,
    Pause = 0x02,
    Resume = 0x03,
    Play = 0x04,
    PlayAndContinue = 0x05, // made by the engine itself
    Mute = 0x06,
    Unmute = 0x07,
    SetPitch = 0x08,
    ResetPitch = 0x09,
    SetVolume = 0x0A,
    ResetVolume = 0x0B,
    SetBusVolume = 0x0C,
    ResetBusVolume = 0x0D,
    SetLowPass = 0x0E,
    ResetLowPass = 0x0F,
    UseState = 0x10,
    UnuseState = 0x11,
    SetState = 0x12,
    SetGameParameter = 0x13,
    ResetGameParameter = 0x14,
    SetSwitch = 0x19,
    BypassEffects = 0x1A,
    ResetBypassEffects = 0x1B,
    Break = 0x1C,
    Trigger = 0x1D,
    Seek = 0x1E,
    Release = 0x1F,
    SetHighPass = 0x20,
    PlayEvent = 0x21,
    ResetPlaylist = 0x22,
    ResetHighPass = 0x30,
};

/** @brief On what: the lower half of its type. An odd number means only the sounds of the object the event was posted on. */
enum class AkActionScope : uint8_t
{
    Element = 2,
    ElementOfObject = 3,
    All = 4,
    AllOfObject = 5,
};

/** @brief An action that is carried out, or waits to be. After Wwise's class of that name (72 bytes, 0x1409914B0 and 0x14098F6D0, read). */
struct AkPendingAction
{
    CAkAction* m_pAction = nullptr;
    uint32_t m_LaunchTick = 0;  // +0x10
    uint32_t m_LaunchFrame = 0; // +0x14: within the tick
    uint32_t m_PauseTick = 0;   // +0x18: when it was put aside
    AkPlayingId m_PlayingId = kAkInvalidPlayingId;
    uint32_t m_PauseCount = 0;                   // +0x34
    std::shared_ptr<CAkRegisteredObj> m_pObject; // +0x40; null for an action on everything
    std::shared_ptr<CAkAction> m_pOwnAction;     // m_pAction, when the engine has made it itself

    AkGameObjectId GetObjectId(void) const noexcept { return m_pObject ? m_pObject->GetId() : kAkInvalidGameObject; }
};

/** @brief One thing an event does. After Wwise's class of that name, with a class below it for every kind. */
class CAkAction : public CAkIndexable
{
public:
    CAkAction(uint32_t Id, uint16_t Type) noexcept : CAkIndexable(Id), m_Type(Type) {}

    /** @brief The action of that type, or null for a type that is not known. 0x1409EB9B0 (read). */
    static std::unique_ptr<CAkAction> Create(uint32_t Id, uint16_t Type);

    /** @brief The type is in front of it in the record. 0x1409EC090 (read), then slot 8 of the kind's class. */
    bool SetInitialValues(AkRecordReader& Record);

    /** @brief Slot 7. */
    virtual void Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending) = 0;

    uint16_t GetType(void) const noexcept { return m_Type; }
    AkActionKind GetKind(void) const noexcept { return static_cast<AkActionKind>(m_Type >> 8); }
    AkActionScope GetScope(void) const noexcept { return static_cast<AkActionScope>(m_Type & 0xFF); }
    bool IsForObject(void) const noexcept { return (m_Type & 1) != 0; }
    const AkNodeRef& GetTarget(void) const noexcept { return m_Target; }

    /** @brief How long it waits, in frames; by chance within bounds if the bank says so. 0x1409EBB90 (inferred from its caller). */
    uint32_t GetDelayFrames(void) const noexcept;

    /** @brief 0x1409EBC50 (read), in milliseconds. */
    uint32_t GetTransitionTime(void) const noexcept;
    AkCurveInterpolation GetCurve(void) const noexcept { return m_Curve; }

protected:
    /** @brief The part of the record that only this kind has. Slot 8. */
    virtual void SetActionParams(AkRecordReader&) {}

    void SetTarget(const AkNodeRef& Target) noexcept { m_Target = Target; }

    /** @brief The five lowest bits of a byte. */
    void ReadCurve(AkRecordReader& Record);

    AkPropBundle m_Props;

private:
    int32_t GetRanged(AkPropId Id) const noexcept;

    uint16_t m_Type; // +0x34
    AkNodeRef m_Target; // +0x30
    AkCurveInterpolation m_Curve = AkCurveInterpolation::Linear; // +0x36, 5 bits
    std::vector<AkRangedProp> m_RangedProps;
};

/** @brief 0x140A15020 (read). */
class CAkActionPlay final : public CAkAction
{
public:
    using CAkAction::CAkAction;

    void Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending) override;

private:
    void SetActionParams(AkRecordReader& Record) override; // 0x140A152F0 (read)

    uint32_t m_BankId = 0; // +0x38: the bank that has to be there
};

/** @brief What acts on running sounds. 0x140A18050 and 0x140A18250 (read). */
class CAkActionActive : public CAkAction
{
public:
    using CAkAction::CAkAction;

protected:
    void SetActionParams(AkRecordReader& Record) final;

    /** @brief Slot 9: what only this kind has, between the curve and the exceptions. */
    virtual void SetActionSpecificParams(AkRecordReader&) {}

    std::vector<AkNodeRef> m_Exceptions; // +0x38
};

/** @brief 0x1409EF4E0, 0x140A153F0 and 0x140A155F0 (read). */
class CAkActionStopPauseResume final : public CAkActionActive
{
public:
    using CAkActionActive::CAkActionActive;

    void Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending) override;

private:
    void SetActionSpecificParams(AkRecordReader& Record) override { m_Flags = Record.Read<uint8_t>(); }

    static constexpr uint8_t kIsMaster = 1 << 0;

    uint8_t m_Flags = 0; // bit 0: waiting actions too, or for "resume" all pauses at once; 1: state changes; 2: dynamic sequences
};

/** @brief 0x140A20070 with 0x140A15B50 and 0x140A15B00 (read). */
class CAkActionMute final : public CAkActionActive
{
public:
    using CAkActionActive::CAkActionActive;

    void Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending) override;
};

/** @brief A property of a node or a bus, changed while the game runs. 0x140A15ED0, 0x140A15D40 and 0x140A15F20 (read). */
class CAkActionSetAkProp final : public CAkActionActive
{
public:
    CAkActionSetAkProp(uint32_t Id, uint16_t Type, AkPropId Prop) noexcept : CAkActionActive(Id, Type), m_Prop(Prop) {}

    void Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending) override;

private:
    void SetActionSpecificParams(AkRecordReader& Record) override; // 0x140A15FA0 (read)

    AkPropId m_Prop; // +0x55
    AkRandomValue m_Value;
    AkValueMeaning m_Meaning = AkValueMeaning::Offset; // +0x54
};

/** @brief 0x140A164A0 and 0x140A16550 (read). */
class CAkActionSetGameParameter final : public CAkActionActive
{
public:
    using CAkActionActive::CAkActionActive;

    void Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending) override;

private:
    void SetActionSpecificParams(AkRecordReader& Record) override;

    bool m_bBypassesTransition = false; // +0x58
    AkRandomValue m_Value;
    AkValueMeaning m_Meaning = AkValueMeaning::Offset;
};

/** @brief 0x140A160A0 for states and 0x140A161C0 for an object's switches (read). */
class CAkActionSetGroup final : public CAkAction
{
public:
    using CAkAction::CAkAction;

    void Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending) override;

private:
    void SetActionParams(AkRecordReader& Record) override; // 0x140A160D0 (read)

    uint32_t m_GroupId = 0; // +0x38
    uint32_t m_ValueId = 0; // +0x3C
};

/** @brief 0x140A16650 (read). */
class CAkActionUseState final : public CAkAction
{
public:
    using CAkAction::CAkAction;

    void Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending) override;
};

/** @brief 0x140A16FC0 (read). */
class CAkActionPlayEvent final : public CAkAction
{
public:
    using CAkAction::CAkAction;

    void Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending) override;
};
