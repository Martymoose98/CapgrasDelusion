#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "game/CAudioMan.h"
#include "game/PathSounds.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/math/KMath.h"

namespace tp::res
{
class ResourcePack;
}

/**
 * @brief The sounds that a map's script plays: what the script commands of that kind do. In retail a part of CScriptMan. The commands take
 * their numbers off the script and call this.
 */
class ScriptSounds
{
public:
    static constexpr size_t kSlots = 8; // 0x140428C20 (read)

    static ScriptSounds& GetInstance(void);

    /** @brief The lines that sounds lie along, of all levels. */
    void LoadFiles(void);
    bool IsLoading(void) const noexcept;
    void Finalize(void) noexcept;

    /** @brief A level begins: its own lines are looked up. */
    void BeginMap(std::string Level);

    /** @brief Forgets everything; CAudioMan lets it fade. */
    void EndMap(void);

    /** @brief Sounds along lines go where the listener is. Once a frame. 0x1404211E0 (read). */
    void Update(const tp::K_MATH::CVector& Listener);

    /** @brief _PlaySe (0x1406EF280) and _PlaySe3D (0x1406EF120). @param pPosition nullptr: it is nowhere in particular, as in retail */
    void PlaySe(uint32_t Number, size_t Slot, float Volume, float Seconds, const tp::K_MATH::CVector* pPosition = nullptr);

    /** @brief _StopSe: all of a slot. */
    void StopSe(size_t Slot, float Seconds);
    size_t GetPlayingCount(void) const noexcept;

    /** @brief _StartPathSound. False when the level has no such line. 0x140421710 (read). */
    bool StartPathSound(int32_t Line, uint32_t FirstNumber, int32_t Count);

    /** @brief _StopPathSound: at once. @param Line 0 for any @param FirstNumber -1 for any. 0x1404218D0 (read). */
    void StopPathSound(int32_t Line, int32_t FirstNumber);

    /** @brief _PlayBgm (0x1406EE840). The number is remembered for _GetPlayBgm. */
    void PlayBgm(uint32_t Number);
    void StopBgm(float Seconds);
    uint32_t GetBgm(void) const noexcept { return m_Music; }

    /** @brief How loud a layer of the music shall be, and in how many seconds. */
    struct Layer
    {
        float m_Volume = 0.0f;
        float m_Seconds = 0.0f;
    };

    /** @brief _PlayBgmSetVolume (0x1406EE980). @param Whole the volume of all layers together */
    void PlayBgm(uint32_t Number, const Layer& Whole, const std::array<Layer, CAudioMan::kMusicLayers>& Layers);

private:
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_PathFiles;
    PathGraph m_Paths;
    std::vector<PathSound> m_PathSounds;
    std::array<std::vector<SoundHandle>, kSlots> m_Slots; // CScriptMan +0x1D8000
    uint32_t m_Music = 0;
};
