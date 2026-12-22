#include "wwise/CAkBankMgr.h"

#include <algorithm>
#include <cstring>

#include "capgras/Log.h"

static constexpr const char* kPackageNames[] = { "info.pck", "media.pck", "stream.pck", "stream2.pck" };

/** @brief Takes values one after the other; past the end it gives zeros and remembers. */
class AkRecordReader
{
public:
    explicit AkRecordReader(std::span<const uint8_t> Bytes) noexcept : m_Bytes(Bytes) {}

    template <typename T>
    T Read(void) noexcept
    {
        T Value = {};

        if (Skip(sizeof(T)))
        {
            memcpy(&Value, m_Bytes.data() + m_Offset - sizeof(T), sizeof(T));
        }

        return Value;
    }

    bool Skip(uint64_t Size) noexcept
    {
        m_bIsDamaged = m_bIsDamaged || Size > m_Bytes.size() - m_Offset;
        m_Offset += m_bIsDamaged ? 0 : static_cast<size_t>(Size);

        return !m_bIsDamaged;
    }

    /** @brief A count that is not larger than what could follow. */
    template <typename T>
    uint32_t ReadCount(size_t ElementSize) noexcept
    {
        const uint32_t Count = Read<T>();
        m_bIsDamaged = m_bIsDamaged || uint64_t{ Count } * ElementSize > m_Bytes.size() - m_Offset;

        return m_bIsDamaged ? 0 : Count;
    }

    bool IsAtEnd(void) const noexcept { return !m_bIsDamaged && m_Offset == m_Bytes.size(); }
    bool IsFine(void) const noexcept { return !m_bIsDamaged; }

private:
    std::span<const uint8_t> m_Bytes;
    size_t m_Offset = 0;
    bool m_bIsDamaged = false;
};

// ---- The parts that records share. The order and the sizes are those of bank version 134, checked on all 29,000 nodes of the
// game's banks: every record ends exactly where its size says. -------------------------------------------------------------------

/** @brief The numbers of the properties that are used here. */
enum AkPropertyId : uint8_t
{
    AkPropertyId_Volume = 0,
    AkPropertyId_BusVolume = 5,
    AkPropertyId_MakeUpGain = 6,
};

/** @brief The properties that differ from their defaults: a count, the numbers, then the values. */
static float ReadVolume(AkRecordReader& Record)
{
    const uint32_t Count = Record.ReadCount<uint8_t>(sizeof(uint8_t) + sizeof(float));
    std::vector<uint8_t> Ids(Count);
    float VolumeDb = 0.0f;

    for (uint8_t& Id : Ids)
    {
        Id = Record.Read<uint8_t>();
    }

    for (const uint8_t Id : Ids)
    {
        const float Value = Record.Read<float>();
        VolumeDb += Id == AkPropertyId_Volume || Id == AkPropertyId_BusVolume || Id == AkPropertyId_MakeUpGain ? Value : 0.0f;
    }

    return VolumeDb;
}

static constexpr size_t kCurvePointSize = 2 * sizeof(float) + sizeof(uint32_t);

static void SkipEffects(AkRecordReader& Record)
{
    static constexpr size_t kEffectSize = sizeof(uint8_t) + sizeof(uint32_t) + 2 * sizeof(uint8_t);

    Record.Skip(sizeof(uint8_t)); // whether they replace the parent's
    const uint32_t Count = Record.ReadCount<uint8_t>(kEffectSize);
    Record.Skip(Count != 0 ? sizeof(uint8_t) + Count * kEffectSize : 0);
}

static void SkipPositioning(AkRecordReader& Record)
{
    static constexpr uint8_t kIsOwn = 1 << 0;
    static constexpr uint8_t kIsIn3d = 1 << 1;
    static constexpr uint32_t kPathShift = 5;
    static constexpr uint8_t kPathMask = 3;
    static constexpr size_t kVertexSize = 3 * sizeof(float) + sizeof(int32_t);
    static constexpr size_t kPathItemSize = 2 * sizeof(uint32_t);
    static constexpr size_t kPathRangeSize = 3 * sizeof(float);

    const uint8_t Bits = Record.Read<uint8_t>();

    if ((Bits & kIsOwn) == 0 || (Bits & kIsIn3d) == 0)
    {
        return;
    }

    Record.Skip(sizeof(uint8_t));

    if (((Bits >> kPathShift) & kPathMask) != 0)
    {
        Record.Skip(sizeof(uint8_t) + sizeof(int32_t));
        Record.Skip(Record.ReadCount<uint32_t>(kVertexSize) * kVertexSize);
        Record.Skip(Record.ReadCount<uint32_t>(kPathItemSize + kPathRangeSize) * (kPathItemSize + kPathRangeSize));
    }
}

static void SkipStatesAndCurves(AkRecordReader& Record)
{
    static constexpr size_t kStatePropertySize = 3;
    static constexpr size_t kStateSize = 2 * sizeof(uint32_t);

    Record.Skip(Record.ReadCount<uint8_t>(kStatePropertySize) * kStatePropertySize);

    for (uint32_t Left = Record.ReadCount<uint8_t>(1); Left > 0; --Left)
    {
        Record.Skip(sizeof(uint32_t) + sizeof(uint8_t));
        Record.Skip(Record.ReadCount<uint8_t>(kStateSize) * kStateSize);
    }

    for (uint32_t Left = Record.ReadCount<uint16_t>(1); Left > 0; --Left)
    {
        Record.Skip(sizeof(uint32_t) + 3 * sizeof(uint8_t) + sizeof(uint32_t) + sizeof(uint8_t));
        Record.Skip(Record.ReadCount<uint16_t>(kCurvePointSize) * kCurvePointSize);
    }
}

static AkNodeParams ReadNodeParams(AkRecordReader& Record)
{
    static constexpr uint8_t kHasAuxSends = 1 << 3;
    static constexpr size_t kAuxSendsSize = 4 * sizeof(uint32_t);
    static constexpr size_t kLimitsSize = 6;

    AkNodeParams Params;
    SkipEffects(Record);
    Record.Skip(sizeof(uint8_t));
    Params.m_BusId = Record.Read<uint32_t>();
    Params.m_ParentId = Record.Read<uint32_t>();
    Record.Skip(sizeof(uint8_t));
    Params.m_VolumeDb = ReadVolume(Record);
    Record.Skip(Record.ReadCount<uint8_t>(sizeof(uint8_t) + 2 * sizeof(float)) * (sizeof(uint8_t) + 2 * sizeof(float))); // random ranges
    SkipPositioning(Record);
    Record.Skip((Record.Read<uint8_t>() & kHasAuxSends) != 0 ? kAuxSendsSize : 0);
    Record.Skip(kLimitsSize);
    SkipStatesAndCurves(Record);

    return Params;
}

static AkBankSource ReadSource(AkRecordReader& Record)
{
    AkBankSource Source;
    Source.m_PluginId = Record.Read<uint32_t>();
    Source.m_bStreamed = Record.Read<uint8_t>() != 0;
    Source.m_SourceId = Record.Read<uint32_t>();
    Record.Skip(sizeof(uint32_t) + sizeof(uint8_t)); // the size of the part in memory, flags

    return Source;
}

/** @brief A music node: the common part, its children, its beat and the short pieces that may play over it. */
static AkNodeParams ReadMusicNode(AkRecordReader& Record, std::vector<uint32_t>& Children)
{
    static constexpr size_t kMeterSize = 2 * sizeof(double) + sizeof(float) + 3 * sizeof(uint8_t);
    static constexpr size_t kStingerSize = 6 * sizeof(uint32_t);

    Record.Skip(sizeof(uint8_t));
    const AkNodeParams Params = ReadNodeParams(Record);
    Children.resize(Record.ReadCount<uint32_t>(sizeof(uint32_t)));

    for (uint32_t& Child : Children)
    {
        Child = Record.Read<uint32_t>();
    }

    Record.Skip(kMeterSize);
    Record.Skip(uint64_t{ Record.ReadCount<uint32_t>(kStingerSize) } * kStingerSize);

    return Params;
}

/** @brief How one piece of music gives way to another. Not used yet: ours fades. */
static void SkipTransitions(AkRecordReader& Record)
{
    static constexpr size_t kSourceRuleSize = 21;
    static constexpr size_t kTargetRuleSize = 26;
    static constexpr size_t kTransitionSize = 30;

    for (uint32_t Left = Record.ReadCount<uint32_t>(1); Left > 0; --Left)
    {
        Record.Skip(uint64_t{ Record.ReadCount<uint32_t>(sizeof(int32_t)) } * sizeof(int32_t));
        Record.Skip(uint64_t{ Record.ReadCount<uint32_t>(sizeof(int32_t)) } * sizeof(int32_t));
        Record.Skip(kSourceRuleSize + kTargetRuleSize);
        Record.Skip(Record.Read<uint8_t>() != 0 ? kTransitionSize : 0);
    }
}

// ---- Loading -------------------------------------------------------------------------------------------------------------------

bool CAkBankMgr::Load(const std::string& Folder, const std::string& Language)
{
    m_Language = Language;

    for (const char* Name : kPackageNames)
    {
        auto Package = std::make_unique<CAkFilePackage>();

        if (!Package->Open(Folder + Name))
        {
            return false;
        }

        m_Packages.push_back(std::move(Package));
    }

    for (const std::unique_ptr<CAkFilePackage>& Package : m_Packages)
    {
        for (const AkFileEntry& Entry : Package->GetBanks())
        {
            if (Package->IsForLanguage(Entry, Language))
            {
                LoadBank(*Package, Entry);
            }
        }
    }

    return !m_Objects.empty();
}

/** @brief Keeps the objects in memory and only notes where the media are: they are the greater part by far. */
void CAkBankMgr::LoadBank(CAkFilePackage& Package, const AkFileEntry& Entry)
{
    struct Chunk
    {
        char m_Name[4];
        uint32_t m_Size;
    };

    struct MediaHeader
    {
        uint32_t m_Id;
        uint32_t m_Offset;
        uint32_t m_Size;
    };

    std::vector<MediaHeader> Index;
    const uint64_t End = Entry.m_Offset + Entry.m_Size;

    for (uint64_t Offset = Entry.m_Offset; Offset + sizeof(Chunk) <= End;)
    {
        Chunk Head = {};
        const std::vector<uint8_t> HeadBytes = Package.Read(Offset, sizeof(Head));

        if (HeadBytes.size() != sizeof(Head))
        {
            return;
        }

        memcpy(&Head, HeadBytes.data(), sizeof(Head));
        Offset += sizeof(Head);
        const auto IsNamed = [&Head](const char (&Name)[5]) { return memcmp(Head.m_Name, Name, sizeof(Head.m_Name)) == 0; };

        if (IsNamed("BKHD"))
        {
            uint32_t Version = 0;
            const std::vector<uint8_t> Bytes = Package.Read(Offset, sizeof(Version));
            memcpy(&Version, Bytes.data(), Bytes.size());

            if (Version != kBankVersion)
            {
                capgras::Log("a sound bank of version %u is left out: %u is known", Version, kBankVersion);
                return;
            }
        }
        else if (IsNamed("DIDX"))
        {
            const std::vector<uint8_t> Bytes = Package.Read(Offset, Head.m_Size);
            Index.resize(Bytes.size() / sizeof(MediaHeader));
            memcpy(Index.data(), Bytes.data(), Index.size() * sizeof(MediaHeader));
        }
        else if (IsNamed("DATA"))
        {
            for (const MediaHeader& File : Index)
            {
                m_Media[File.m_Id] = { &Package, Offset + File.m_Offset, File.m_Size };
            }
        }
        else if (IsNamed("HIRC"))
        {
            m_BankBytes.push_back(Package.Read(Offset, Head.m_Size));
            IndexObjects(m_BankBytes.back());
        }

        Offset += Head.m_Size;
    }
}

void CAkBankMgr::IndexObjects(std::span<const uint8_t> Bytes)
{
    static constexpr size_t kHeadSize = sizeof(uint8_t) + sizeof(uint32_t);

    AkRecordReader Count(Bytes);
    size_t Offset = sizeof(uint32_t);

    for (uint32_t Left = Count.Read<uint32_t>(); Left > 0 && Offset + kHeadSize + sizeof(uint32_t) <= Bytes.size(); --Left)
    {
        AkRecordReader Head(Bytes.subspan(Offset));
        const AkHircType Type = Head.Read<AkHircType>();
        const uint32_t Size = Head.Read<uint32_t>(); // of the number and what follows it
        const uint32_t Id = Head.Read<uint32_t>();
        Offset += kHeadSize;

        if (Size < sizeof(Id) || Size > Bytes.size() - Offset)
        {
            return;
        }

        m_Objects.insert_or_assign(Id, Object{ Type, Bytes.subspan(Offset + sizeof(Id), Size - sizeof(Id)) });
        Offset += Size;
    }
}

std::vector<uint8_t> CAkBankMgr::ReadMedia(const AkBankSource& Source)
{
    // A stream's start may be in memory as well; the whole of it is in the stream packages.
    if (Source.m_bStreamed)
    {
        for (const std::unique_ptr<CAkFilePackage>& Package : m_Packages)
        {
            if (const AkFileEntry* Entry = Package->FindStream(Source.m_SourceId, m_Language))
            {
                return Package->Read(Entry->m_Offset, Entry->m_Size);
            }
        }
    }

    const auto Found = m_Media.find(Source.m_SourceId);

    return Found != m_Media.end() ? Found->second.m_pPackage->Read(Found->second.m_Offset, Found->second.m_Size) : std::vector<uint8_t>();
}

// ---- Finding ---------------------------------------------------------------------------------------------------------------------

bool CAkBankMgr::IsOfType(uint32_t Id, AkHircType Type) const
{
    const auto Found = m_Objects.find(Id);

    return Found != m_Objects.end() && Found->second.m_Type == Type;
}

std::span<const uint8_t> CAkBankMgr::FindBytes(uint32_t Id, AkHircType Type) const
{
    return IsOfType(Id, Type) ? m_Objects.find(Id)->second.m_Bytes : std::span<const uint8_t>();
}

std::vector<uint32_t> CAkBankMgr::FindEvent(uint32_t Id) const
{
    AkRecordReader Record(FindBytes(Id, AkHircType::Event));
    std::vector<uint32_t> Actions(Record.ReadCount<uint8_t>(sizeof(uint32_t)));

    for (uint32_t& Action : Actions)
    {
        Action = Record.Read<uint32_t>();
    }

    return Actions;
}

std::optional<AkActionInfo> CAkBankMgr::FindAction(uint32_t Id) const
{
    AkRecordReader Record(FindBytes(Id, AkHircType::Action));
    AkActionInfo Action;
    Action.m_Type = Record.Read<uint16_t>();
    Action.m_TargetId = Record.Read<uint32_t>();
    Record.Skip(sizeof(uint8_t));
    ReadVolume(Record); // delays and fades, none in what is used here
    Record.Skip(Record.ReadCount<uint8_t>(sizeof(uint8_t) + 2 * sizeof(float)) * (sizeof(uint8_t) + 2 * sizeof(float)));

    if (Action.GetKind() == AkActionInfo::kSetState)
    {
        Action.m_StateGroup = Record.Read<uint32_t>();
        Action.m_State = Record.Read<uint32_t>();
    }

    return Record.IsFine() ? std::optional(Action) : std::nullopt;
}

std::optional<AkSoundInfo> CAkBankMgr::FindSound(uint32_t Id) const
{
    static constexpr uint32_t kPluginKindMask = 0xF;
    static constexpr uint32_t kSourcePlugin = 2; // makes its sound itself and has settings here

    AkRecordReader Record(FindBytes(Id, AkHircType::Sound));
    AkSoundInfo Sound;
    Sound.m_Source = ReadSource(Record);

    if ((Sound.m_Source.m_PluginId & kPluginKindMask) == kSourcePlugin)
    {
        Record.Skip(Record.ReadCount<uint32_t>(1));
    }

    Sound.m_Params = ReadNodeParams(Record);

    return Record.IsAtEnd() ? std::optional(Sound) : std::nullopt;
}

std::optional<AkMusicTrackInfo> CAkBankMgr::FindTrack(uint32_t Id) const
{
    static constexpr size_t kSourceSize = 14;
    static constexpr size_t kClipSize = 3 * sizeof(uint32_t) + 4 * sizeof(double);
    static constexpr uint8_t kSwitchTrack = 3;
    static constexpr size_t kSwitchTransitionSize = 28;

    AkRecordReader Record(FindBytes(Id, AkHircType::MusicTrack));
    AkMusicTrackInfo Track;
    Record.Skip(sizeof(uint8_t));

    for (uint32_t Left = Record.ReadCount<uint32_t>(kSourceSize); Left > 0; --Left)
    {
        Track.m_Sources.push_back(ReadSource(Record));
    }

    for (uint32_t Left = Record.ReadCount<uint32_t>(kClipSize); Left > 0; --Left)
    {
        AkTrackClip Clip;
        Record.Skip(sizeof(uint32_t)); // which of the track's takes
        Clip.m_SourceId = Record.Read<uint32_t>();
        Record.Skip(sizeof(uint32_t));
        Clip.m_PlayAt = Record.Read<double>();
        Clip.m_BeginTrim = Record.Read<double>();
        Clip.m_EndTrim = Record.Read<double>();
        Clip.m_SourceDuration = Record.Read<double>();
        Track.m_Clips.push_back(Clip);
    }

    Record.Skip(!Track.m_Clips.empty() ? sizeof(uint32_t) : 0); // how many takes

    for (uint32_t Left = Record.ReadCount<uint32_t>(3 * sizeof(uint32_t)); Left > 0; --Left) // curves over a clip
    {
        Record.Skip(2 * sizeof(uint32_t));
        Record.Skip(uint64_t{ Record.ReadCount<uint32_t>(kCurvePointSize) } * kCurvePointSize);
    }

    Track.m_Params = ReadNodeParams(Record);

    if (Record.Read<uint8_t>() == kSwitchTrack)
    {
        Record.Skip(sizeof(uint8_t) + 2 * sizeof(uint32_t));
        Record.Skip(uint64_t{ Record.ReadCount<uint32_t>(sizeof(uint32_t)) } * sizeof(uint32_t));
        Record.Skip(kSwitchTransitionSize);
    }

    Record.Skip(sizeof(int32_t)); // how far ahead it is read

    return Record.IsAtEnd() ? std::optional(std::move(Track)) : std::nullopt;
}

std::optional<AkMusicSegmentInfo> CAkBankMgr::FindSegment(uint32_t Id) const
{
    static constexpr uint32_t kEntryCueId = 0x0298DF12;
    static constexpr uint32_t kExitCueId = 0x5BBBD648;
    static constexpr size_t kMinMarkerSize = 2 * sizeof(uint32_t) + sizeof(double);

    AkRecordReader Record(FindBytes(Id, AkHircType::MusicSegment));
    AkMusicSegmentInfo Segment;
    Segment.m_Params = ReadMusicNode(Record, Segment.m_Children);
    Segment.m_ExitCue = Record.Read<double>(); // the duration, for a segment without a cue

    for (uint32_t Left = Record.ReadCount<uint32_t>(kMinMarkerSize); Left > 0; --Left)
    {
        const uint32_t MarkerId = Record.Read<uint32_t>();
        const double Position = Record.Read<double>();
        Record.Skip(Record.ReadCount<uint32_t>(1)); // its name

        Segment.m_EntryCue = MarkerId == kEntryCueId ? Position : Segment.m_EntryCue;
        Segment.m_ExitCue = MarkerId == kExitCueId ? Position : Segment.m_ExitCue;
    }

    return Record.IsAtEnd() ? std::optional(std::move(Segment)) : std::nullopt;
}

std::optional<AkMusicPlaylistInfo> CAkBankMgr::FindPlaylist(uint32_t Id) const
{
    static constexpr size_t kItemSize = 30;
    static constexpr size_t kItemRestSize = 12; // random loops, weights

    AkRecordReader Record(FindBytes(Id, AkHircType::MusicRanSeqCntr));
    AkMusicPlaylistInfo Playlist;
    std::vector<uint32_t> Children;
    Playlist.m_Params = ReadMusicNode(Record, Children);
    SkipTransitions(Record);

    for (uint32_t Left = Record.ReadCount<uint32_t>(kItemSize); Left > 0; --Left)
    {
        AkPlaylistItem Item;
        Item.m_SegmentId = Record.Read<uint32_t>();
        Record.Skip(sizeof(uint32_t));
        Item.m_ChildCount = Record.Read<uint32_t>();
        Item.m_Order = Record.Read<uint32_t>();
        Item.m_LoopCount = Record.Read<uint16_t>();
        Record.Skip(kItemRestSize);
        Playlist.m_Items.push_back(Item);
    }

    return Record.IsAtEnd() ? std::optional(std::move(Playlist)) : std::nullopt;
}

std::optional<AkMusicSwitchInfo> CAkBankMgr::FindMusicSwitch(uint32_t Id) const
{
    AkRecordReader Record(FindBytes(Id, AkHircType::MusicSwitchCntr));
    AkMusicSwitchInfo Switch;
    std::vector<uint32_t> Children;
    Switch.m_Params = ReadMusicNode(Record, Children);
    SkipTransitions(Record);
    Record.Skip(sizeof(uint8_t));
    Switch.m_StateGroups.resize(Record.ReadCount<uint32_t>(sizeof(uint32_t) + sizeof(uint8_t)));

    for (uint32_t& Group : Switch.m_StateGroups)
    {
        Group = Record.Read<uint32_t>();
    }

    Record.Skip(Switch.m_StateGroups.size()); // switches or states; the game's are all states
    const uint32_t TreeSize = Record.ReadCount<uint32_t>(1);
    Record.Skip(sizeof(uint8_t));

    for (uint32_t Left = TreeSize / sizeof(AkMusicSwitchInfo::Node); Left > 0; --Left)
    {
        Switch.m_Nodes.push_back(Record.Read<AkMusicSwitchInfo::Node>());
    }

    return Record.IsAtEnd() ? std::optional(std::move(Switch)) : std::nullopt;
}

/** @brief The common part of any node above a sound. */
std::optional<AkNodeParams> CAkBankMgr::FindNodeParams(uint32_t Id) const
{
    const auto Found = m_Objects.find(Id);

    if (Found == m_Objects.end())
    {
        return std::nullopt;
    }

    AkRecordReader Record(Found->second.m_Bytes);

    switch (Found->second.m_Type)
    {
    case AkHircType::MusicSegment:
    case AkHircType::MusicSwitchCntr:
    case AkHircType::MusicRanSeqCntr:
        Record.Skip(sizeof(uint8_t));
        break;
    case AkHircType::RanSeqCntr:
    case AkHircType::SwitchCntr:
    case AkHircType::ActorMixer:
    case AkHircType::LayerCntr:
        break;
    default:
        return std::nullopt;
    }

    const AkNodeParams Params = ReadNodeParams(Record);

    return Record.IsFine() ? std::optional(Params) : std::nullopt;
}

float CAkBankMgr::GetVolumeDb(const AkNodeParams& Params) const
{
    static constexpr uint32_t kMaxDepth = 64; // ours: a damaged bank could go round in a circle

    float VolumeDb = Params.m_VolumeDb;
    uint32_t BusId = Params.m_BusId;
    uint32_t ParentId = Params.m_ParentId;

    for (uint32_t Depth = 0; ParentId != 0 && Depth < kMaxDepth; ++Depth)
    {
        const std::optional<AkNodeParams> Parent = FindNodeParams(ParentId);

        if (!Parent)
        {
            break;
        }

        VolumeDb += Parent->m_VolumeDb;
        BusId = BusId != 0 ? BusId : Parent->m_BusId;
        ParentId = Parent->m_ParentId;
    }

    for (uint32_t Depth = 0; BusId != 0 && Depth < kMaxDepth; ++Depth)
    {
        const auto Found = m_Objects.find(BusId);

        if (Found == m_Objects.end() || (Found->second.m_Type != AkHircType::Bus && Found->second.m_Type != AkHircType::AuxBus))
        {
            break;
        }

        AkRecordReader Record(Found->second.m_Bytes);
        BusId = Record.Read<uint32_t>();
        Record.Skip(BusId == 0 ? sizeof(uint32_t) : 0); // the highest one names its output device
        VolumeDb += ReadVolume(Record);
    }

    return VolumeDb;
}
