#pragma once

#include <memory>
#include <vector>

#include "wwise/AkMedia.h"
#include "wwise/AkRecordReader.h"
#include "wwise/CAkEffect.h"
#include "wwise/CAkIndexable.h"

/** @brief The plug-ins that make a sound themselves; the lowest four bits of the number are the kind, 2 for a source. */
enum AkSourcePlugin : uint32_t
{
    AkSourcePlugin_Sine = 0x00640002,
    AkSourcePlugin_Silence = 0x00650002,
    AkSourcePlugin_Tone = 0x00660002,
};

/** @brief A plug-in with its settings: an effect, or a source. After Wwise's class of that name (0x1409F0940, read). */
class CAkFxBase final : public CAkIndexable
{
public:
    using CAkIndexable::CAkIndexable;

    /** @brief Plug-in, settings, files; then RTPCs and states, which are not used yet. */
    bool SetInitialValues(AkRecordReader& Record);

    uint32_t GetPluginId(void) const noexcept { return m_PluginId; }
    const std::vector<uint8_t>& GetSettings(void) const noexcept { return m_Settings; }

    /** @brief The samples of a source plug-in, chosen anew where chance has a part in them; null for others. */
    std::shared_ptr<const AkMedia> CreateSource(void) const;

    /** @brief An effect plug-in with these settings; null for others, and for those that are not built. */
    std::unique_ptr<CAkEffect> CreateEffect(void) const;

private:
    uint32_t m_PluginId = 0;
    std::vector<uint8_t> m_Settings;
};
