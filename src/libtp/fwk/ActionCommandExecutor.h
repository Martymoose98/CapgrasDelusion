#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "libtp/fnd/Hash.h"
#include "libtp/fwk/ResActionCommand.h"

namespace tp::fwk
{

/**
 * @brief Carries out an action: a list of commands, which may call further lists and may wait. Class name from RTTI (vtable in
 * snow::ActionCommandExecutor, 0x140C883C8, with one function of its own beside the destructor). What a command does comes from a table by
 * its type, which the game gives it. 2,808 bytes in retail.
 */
class ActionCommandExecutorBase
{
public:
    using Handler = void (*)(ActionCommandExecutorBase&, const ActionCommand&);

    explicit ActionCommandExecutorBase(std::span<const Handler> Handlers) noexcept : m_Handlers(Handlers) {}
    virtual ~ActionCommandExecutorBase(void) = default;

    ActionCommandExecutorBase(const ActionCommandExecutorBase&) = delete;
    ActionCommandExecutorBase& operator=(const ActionCommandExecutorBase&) = delete;

    /** @brief A file with lists. A list of a file that came later wins over one of the same name. 0x14004D4C0 (read). */
    void AddFile(const ResActionCommand& File) { m_Files.insert(m_Files.begin(), &File); }
    void RemoveFiles(void) noexcept;

    /**
     * @brief Ends what goes on and begins a list; what does not have to wait in it is done at once. False without such a list, and then
     * the old one goes on. 0x14004D840 and 0x14004D5A0 (read).
     */
    virtual bool Play(const char* Name);

    /** @brief Whether the files have a list of that name. */
    bool Has(const char* Name) const noexcept { return Find(fnd::HashText(Name)) != nullptr; }

    /** @brief 0x14004D870 (inferred from its callers). */
    void Stop(void) noexcept;

    /** @brief One step of time. True when the last list is at its end. 0x14004D8D0 (read). */
    bool Update(float Seconds);

    /** @brief 0x14004D880, asked the other way round (read at its callers). */
    bool IsPlaying(void) const noexcept { return !m_Stack.empty(); }

    /** @brief The list that goes on at the moment, not the one that called it; null for none. 0x140677110 (read). */
    const char* GetListName(void) const noexcept;

    /** @brief For a handler: carries out another list, then goes on behind the command. 0x14004DDF0 (read). */
    void Call(uint32_t Hash);
    void Call(const char* Name);

    /** @brief For a handler: the same command once more in the next step. */
    void Wait(void) noexcept;

    /** @brief For a handler: waits at its command for so long, from the first time on that it is carried out. 0x14067F3F0 (read). */
    void WaitFor(float Seconds) noexcept;

    /** @brief For a handler: the list begins once more, at once. 0x14004DF40 (read). */
    void Restart(void) noexcept;

    /** @brief For a handler: how long the list goes on. */
    float GetListTime(void) const noexcept { return m_Stack.empty() ? 0.0f : m_Stack.back().m_Time; }

private:
    /** @brief 104 bytes in retail. */
    struct Entry
    {
        const ActionCommandList* m_pList; // +0x58
        int32_t m_Next = kNotBegun;       // +0x60
        float m_Time = 0.0f;              // +0x20
        bool m_bWaits = false;            // +0x2C
        bool m_bHasWaited = false;        // the same, in the step before
        float m_WaitEnd = 0.0f;           // +0x44
    };

    static constexpr int32_t kNotBegun = -1;
    static constexpr size_t kMaxDepth = 16; // slot 6 of retail's pool says how many: not read

    const ActionCommandList* Find(uint32_t Hash) const noexcept;
    void CarryOut(const ActionCommand& Command);

    std::span<const Handler> m_Handlers;          // +0x08
    std::vector<const ResActionCommand*> m_Files; // +0x2A8
    std::vector<Entry> m_Stack;                   // +0x3D8
    bool m_bHasCalled = false;                    // +0xAE4
};

} // namespace tp::fwk
