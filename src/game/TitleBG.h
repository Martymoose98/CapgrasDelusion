#pragma once

#include <cstdint>

namespace snow
{

/**
 * @brief The level behind the title menu, from loading to letting go. Class name and singleton are retail's (RTTI, vtable 0x140C76988); the
 * names of the states and functions are ours.
 */
class TitleBG
{
public:
    enum class State : int32_t
    {
        None = 0,
        Loading = 1,  // the level's PACK
        Building = 2, // the PACKs of its meshes
        Ready = 3,    // there, but not updated and not drawn
        Shown = 4,
        Releasing = 5,
    };

    /** @brief 0x140406170 (read). */
    static TitleBG& GetInstance(void);

    virtual ~TitleBG(void) = default;

    /** @brief 0x14061FEE0 (read). */
    void Load(void);

    /** @brief Does nothing unless the level is ready. 0x14061FF30 (read). */
    void Show(void);

    /** @brief 0x14061FF10 (read). */
    void Release(void);

    /** @brief One step a frame, in front of the tasks' OnUpdate. 0x14061FF90 (read). */
    void Update(void);

    /** @brief 0x14061FED0, 0x14061FEC0 and 0x14061FEB0 (read). */
    bool IsIdle(void) const noexcept { return m_State == State::None; }
    bool IsReady(void) const noexcept { return m_State == State::Ready || m_State == State::Shown; }
    bool IsShown(void) const noexcept { return m_State == State::Shown; }

    State GetState(void) const noexcept { return m_State; }

private:
    State m_State = State::None; // +0x08
};

} // namespace snow
