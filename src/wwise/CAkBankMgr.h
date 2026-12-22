#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

#include "wwise/CAkAudioLibIndex.h"
#include "wwise/CAkFilePackage.h"
#include "wwise/CAkRTPCMgr.h"

/** @brief A loaded bank: how often it was asked for, and what it brought. After Wwise's class of that name (0x1409BA9C0, read). */
struct CAkUsageSlot
{
    using LoadedItem =
        std::variant<CAkState*, CAkFxBase*, CAkModulator*, CAkAttenuation*, CAkBus*, CAkParameterNodeBase*, CAkEvent*, CAkAction*>;

    uint32_t m_BankId = 0;
    uint32_t m_RefCount = 1;
    std::vector<LoadedItem> m_LoadedItems; // each held once
    std::vector<uint32_t> m_MediaIds;
};

/**
 * @brief Loads banks and keeps them, the objects in the index and the media in a table. After Wwise's class of that name, whose one
 * object is at 0x145227E90 (read).
 *
 * Differs from retail on purpose: retail loads a bank's media into memory. Ours notes where they are in the package and reads a sound
 * when it is played first, which saves 78 MB for one language.
 */
class CAkBankMgr
{
public:
    /** @brief The version that retail takes; from 0x76 on it still takes the media of older banks, which the game has none of. */
    static constexpr uint32_t kBankVersion = 0x86;

    CAkBankMgr(CAkAudioLibIndex& Index, CAkStateMgr& StateMgr, CAkRTPCMgr& RTPCMgr) noexcept
        : m_Index(Index), m_StateMgr(StateMgr), m_RTPCMgr(RTPCMgr)
    {
    }
    ~CAkBankMgr(void) { UnloadAll(); }

    /**
     * @param Folder with info.pck, media.pck, stream.pck and stream2.pck, ending in a slash
     * @param Language of the voices, as the packages name it
     */
    bool OpenPackages(const std::string& Folder, const std::string& Language);

    /** @brief The bank "Init", whose buses the others need, then every other one of the language. False when the first fails. */
    bool LoadAllBanks(void);

    /** @brief A bank that is there already is only held once more. 0x1409BA9C0 (read). */
    bool LoadBank(uint32_t BankId);

    /** @brief Lets go of what the bank brought when nobody asks for it any more, the last first. */
    void UnloadBank(uint32_t BankId);
    void UnloadAll(void);

    /** @brief The bytes of an embedded or streamed file; empty when there is none. */
    std::vector<uint8_t> ReadMedia(const AkBankSourceData& Source);

    size_t GetBankCount(void) const noexcept { return m_Slots.size(); }

private:
    struct Media
    {
        CAkFilePackage* m_pPackage;
        uint64_t m_Offset;
        uint32_t m_Size;
        uint32_t m_RefCount;
    };

    struct MediaHeader // a line of a bank's DIDX part
    {
        uint32_t m_Id;
        uint32_t m_Offset;
        uint32_t m_Size;
    };

    /** @brief The parts of one file. A bank's objects and its media are two files here, in info.pck and media.pck. */
    bool ReadBankFile(CAkFilePackage& Package, const AkFileEntry& Entry, CAkUsageSlot& Slot);
    bool ProcessHircChunk(std::span<const uint8_t> Bytes, CAkUsageSlot& Slot);

    /** @brief The bank "Init" says how states change and what the game's values are at first. 0x1409BC690 (read). */
    bool ProcessGlobalSettingsChunk(std::span<const uint8_t> Bytes);
    bool ProcessObject(AkHircType Type, uint32_t Id, std::span<const uint8_t> Bytes, CAkUsageSlot& Slot);
    void AddMedia(CAkFilePackage& Package, const std::vector<MediaHeader>& Headers, uint64_t DataOffset, CAkUsageSlot& Slot);
    void ReleaseItems(CAkUsageSlot& Slot);

    CAkAudioLibIndex& m_Index;
    CAkStateMgr& m_StateMgr;
    CAkRTPCMgr& m_RTPCMgr;
    std::string m_Language;
    std::vector<std::unique_ptr<CAkFilePackage>> m_Packages;
    std::unordered_map<uint32_t, std::unique_ptr<CAkUsageSlot>> m_Slots; // +0x88 of retail's
    std::unordered_map<uint32_t, Media> m_Media;                        // +0x70
    std::mutex m_MediaMutex;
};
