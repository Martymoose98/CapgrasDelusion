#pragma once

#include <map>
#include <optional>
#include <string>

#include "libtp/effect_lib/EmtPlayer.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/math/KMath.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief The animations of a scene that move its actors, effects and lights, each in a PACK of its own. Retail reads them where they are needed
 * (0x140396830 finds them by their names, read); the class is ours.
 */
class EventPaths
{
public:
    /** @brief Asks for one, once. @param Folder the scene's own, with a / at its end. @param File its name in the text, or nothing */
    void Load(const std::string& Folder, const std::string& File);

    /** @brief Once the files are there. */
    void Open(void);

    /** @brief Where it is after so many seconds; false for one that is not there. */
    bool GetMatrix(const std::string& File, float Seconds, tp::K_MATH::CMatrix& Result) const;

    /** @brief The light in it, or nothing. */
    std::optional<tp::effect_lib::CEmtLightPlayer::Light> GetLight(const std::string& File, float Seconds) const;
    void Clear(void) noexcept { m_Paths.clear(); }

private:
    struct Path
    {
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
        tp::effect_lib::CEmtPlayer m_Player;
        tp::effect_lib::CEmtLightPlayer m_Light;
    };

    const Path* Find(const std::string& File) const;

    std::map<std::string, Path> m_Paths; // by the name of the file, in small letters and without its ending
};
