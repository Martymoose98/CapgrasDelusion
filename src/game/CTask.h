#pragma once

#include <cstdint>
#include <vector>

/**
 * @brief A part of the Cavia game that runs every frame: the game itself, the title. Class name and the nine virtual functions are
 * retail's (RTTI, vtable 0x140BAAFB8 for CTitleTask); the names of the functions are ours, from what CTaskManager does with them.
 */
class CTask
{
public:
    /** @brief What the task was asked for and has not done yet. */
    enum class Request : int32_t
    {
        None = 0,
        Start = 1,
        End = 2,
    };

    static constexpr int32_t kNotHeld_maybe = -1;

    CTask(void) = default;
    virtual ~CTask(void) = default;

    CTask(const CTask&) = delete;
    CTask& operator=(const CTask&) = delete;

    /** @brief Slot 1, once, when the manager gets the task. */
    virtual void OnRegister(void) {}

    /** @brief Slot 2. Nobody was seen calling it; CTitleTask lets go of its effect in it. */
    virtual void OnReset_maybe(void) {}

    /** @brief Slots 3 and 4, with the number the request came with. */
    virtual void OnStart(int32_t) {}
    virtual void OnEnd(int32_t) {}

    /** @brief Slot 5: asks for the end if the task is active. 0x1403F2280 (read). */
    virtual void RequestEnd(void);

    /** @brief Slots 6 and 7: every task's Update comes before the first LateUpdate. */
    virtual void Update(float) {}
    virtual void LateUpdate(float) {}

    /** @brief Slot 8. */
    virtual void Draw(void) {}

    int32_t GetId(void) const noexcept { return m_Id; }
    bool IsActive(void) const noexcept { return m_bActive; }

    /** @brief 0x1403F2260 and 0x1403F2240 (read). A task that was asked to end does neither. */
    bool IsUpdated(void) const noexcept { return m_bActive && m_bUpdateOn && m_UpdateWait <= 0 && m_Request != Request::End; }
    bool IsDrawn(void) const noexcept { return m_bActive && m_bDrawOn && m_DrawWait <= 0 && m_Request != Request::End; }

private:
    friend class CTaskManager;

    int32_t m_Id = 0;                    // +0x08
    bool m_bActive = false;              // +0x0C
    bool m_bUpdateOn = true;             // +0x0D
    bool m_bDrawOn = true;               // +0x0E
    int32_t m_UpdatePriority = 0;        // +0x10
    int32_t m_DrawPriority = 0;          // +0x14
    Request m_Request = Request::None;   // +0x18
    int32_t m_Argument = 0;              // +0x1C
    int32_t m_UpdateWait = 0;            // +0x20, in frames
    int32_t m_DrawWait = 0;              // +0x24
    int32_t m_Held_maybe = kNotHeld_maybe; // +0x2C: the task is left out while this is not negative; who sets it was not seen
};

/**
 * @brief The list of the Cavia tasks. No task of libtp runs it: GameApplication::RunFrame calls the Cavia part of the frame itself, in
 * front of OnUpdate (0x140406210) and after OnDrawUpdate (0x140405A80), and those call this (read). The object is at 0x14122B110; it has no
 * type information, so the name is ours. Retail's two lists are in fixed memory; ours are vectors.
 */
class CTaskManager
{
public:
    /** @brief 0x14122B110. */
    static CTaskManager& GetInstance(void);

    /**
     * @brief Takes a task in, behind those of the same priority. 0x1403F22B0 (read).
     * @param UpdatePriority lower ones come first, the other way round than in tp::fwk::GameLoopTaskManager.
     * @param DrawPriority negative: the same as for updating.
     * @return false for a task it has already.
     */
    bool Register(CTask& Task, int32_t Id, bool StartsNow, int32_t UpdatePriority, int32_t DrawPriority = -1);

    /** @brief Forgets a task. Ours: retail's tasks are static objects and stay. */
    void Unregister(CTask& Task) noexcept;

    /**
     * @brief Asks a task to start or to end. 0x1403F26A0 (read). An opposite request that is still waiting is done first.
     * @param AtOnce does it inside this call; else the next ApplyRequests does.
     */
    void RequestChange(CTask& Task, bool Starts, int32_t Argument, bool AtOnce);

    /** @brief Counts the waits down and does what was asked for, in the order of drawing. 0x1403F2610 (read): twice a frame. */
    void ApplyRequests(void);

    /** @brief 0x1403F25A0, 0x1403F2870 and 0x1403F2540 (read). */
    void Update(float DeltaSeconds);
    void LateUpdate(float DeltaSeconds);
    void Draw(void);

private:
    using TaskList = std::vector<CTask*>;

    static void InsertByPriority(TaskList& List, CTask& Task, int32_t CTask::*Priority);
    static void SetActive(CTask& Task, bool IsActive, int32_t Argument);

    TaskList m_UpdateList; // +0x00
    TaskList m_DrawList;   // +0x1038
};
