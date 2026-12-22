#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "wwise/CAkFilePackage.h"

/** @brief The kinds of objects in a bank's HIRC part. The names are those of Wwise's own classes. */
enum class AkHircType : uint8_t
{
    State = 1,
    Sound = 2,
    Action = 3,
    Event = 4,
    RanSeqCntr = 5,
    SwitchCntr = 6,
    ActorMixer = 7,
    Bus = 8,
    LayerCntr = 9,
    MusicSegment = 10,
    MusicTrack = 11,
    MusicSwitchCntr = 12,
    MusicRanSeqCntr = 13,
    AuxBus = 20,
};

/** @brief What the objects of a hierarchy have in common, as far as it is heard here. */
struct AkNodeParams
{
    uint32_t m_BusId = 0;    // 0: the parent's
    uint32_t m_ParentId = 0; // 0: none
    float m_VolumeDb = 0.0f; // volume and make-up gain together
};

/** @brief Where the samples of a sound are. */
struct AkBankSource
{
    uint32_t m_PluginId = 0; // the codec; 0x00040001 is Vorbis
    uint32_t m_SourceId = 0;
    bool m_bStreamed = false;
};

struct AkSoundInfo
{
    AkBankSource m_Source;
    AkNodeParams m_Params;
};

struct AkActionInfo
{
    static constexpr uint16_t kPlay = 0x04; // the upper half of the type; the lower half says on what
    static constexpr uint16_t kSetState = 0x12;
    static constexpr uint16_t kPostEvent = 0x21; // the target is another event

    uint16_t m_Type = 0;
    uint32_t m_TargetId = 0;
    uint32_t m_StateGroup = 0;
    uint32_t m_State = 0;

    uint16_t GetKind(void) const noexcept { return m_Type >> 8; }
};

/** @brief A piece of a file on a music track; milliseconds. */
struct AkTrackClip
{
    uint32_t m_SourceId = 0;
    double m_PlayAt = 0.0;    // where the file's own start would lie in the segment
    double m_BeginTrim = 0.0; // cut off its start
    double m_EndTrim = 0.0;   // cut off its end, as a negative number
    double m_SourceDuration = 0.0;
};

struct AkMusicTrackInfo
{
    std::vector<AkBankSource> m_Sources;
    std::vector<AkTrackClip> m_Clips;
    AkNodeParams m_Params;
};

struct AkMusicSegmentInfo
{
    std::vector<uint32_t> m_Children; // tracks
    AkNodeParams m_Params;
    double m_EntryCue = 0.0; // the next segment's entry lies on this one's exit
    double m_ExitCue = 0.0;
};

/** @brief One line of a playlist, in the order of the tree: a group's children follow it. */
struct AkPlaylistItem
{
    uint32_t m_SegmentId = 0; // 0 for a group
    uint32_t m_ChildCount = 0;
    uint32_t m_Order = 0;     // 0: one after the other
    uint16_t m_LoopCount = 1; // 0: forever
};

struct AkMusicPlaylistInfo
{
    AkNodeParams m_Params;
    std::vector<AkPlaylistItem> m_Items;
};

struct AkMusicSwitchInfo
{
    /** @brief A branch: its children, or at the lowest level the music to play. */
    struct Node
    {
        uint32_t m_Key; // a state; 0 for any
        uint32_t m_Target;
        uint16_t m_Weight;
        uint16_t m_Probability;
    };

    AkNodeParams m_Params;
    std::vector<uint32_t> m_StateGroups; // one per level
    std::vector<Node> m_Nodes;
};

/** @brief Reads the banks out of the packages and finds objects and media by number. After Wwise's class of that name. */
class CAkBankMgr
{
public:
    /** @brief The bank format this knows: that of Wwise 2019.2. */
    static constexpr uint32_t kBankVersion = 134;

    /**
     * @param Folder with info.pck, media.pck, stream.pck and stream2.pck, ending in a slash
     * @param Language of the voices, as the packages name it
     */
    bool Load(const std::string& Folder, const std::string& Language);

    /** @brief The bytes of an embedded or streamed file; empty when there is none. */
    std::vector<uint8_t> ReadMedia(const AkBankSource& Source);

    // Each is empty when there is no such object, when it is of another kind or when its record does not end where it should.
    std::vector<uint32_t> FindEvent(uint32_t Id) const;
    std::optional<AkActionInfo> FindAction(uint32_t Id) const;
    std::optional<AkSoundInfo> FindSound(uint32_t Id) const;
    std::optional<AkMusicTrackInfo> FindTrack(uint32_t Id) const;
    std::optional<AkMusicSegmentInfo> FindSegment(uint32_t Id) const;
    std::optional<AkMusicPlaylistInfo> FindPlaylist(uint32_t Id) const;
    std::optional<AkMusicSwitchInfo> FindMusicSwitch(uint32_t Id) const;

    /** @brief The volumes of a node, of all above it and of its buses, added up. Settings that change them (RTPCs) are not built. */
    float GetVolumeDb(const AkNodeParams& Params) const;

    bool IsOfType(uint32_t Id, AkHircType Type) const;
    size_t GetObjectCount(void) const noexcept { return m_Objects.size(); }

private:
    struct Object
    {
        AkHircType m_Type;
        std::span<const uint8_t> m_Bytes;
    };

    struct Media
    {
        CAkFilePackage* m_pPackage;
        uint64_t m_Offset;
        uint32_t m_Size;
    };

    void LoadBank(CAkFilePackage& Package, const AkFileEntry& Entry);
    void IndexObjects(std::span<const uint8_t> Bytes);
    std::optional<AkNodeParams> FindNodeParams(uint32_t Id) const;
    std::span<const uint8_t> FindBytes(uint32_t Id, AkHircType Type) const;

    std::string m_Language;
    std::vector<std::unique_ptr<CAkFilePackage>> m_Packages;
    std::vector<std::vector<uint8_t>> m_BankBytes; // what m_Objects points into
    std::unordered_map<uint32_t, Object> m_Objects;
    std::unordered_map<uint32_t, Media> m_Media;
};
