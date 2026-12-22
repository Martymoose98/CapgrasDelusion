#include "wwise/CAkAudioMgr.h"

#include <cmath>

#include <Windows.h>

#include "capgras/Log.h"

static constexpr uint32_t kVorbisPlugin = 0x00040001;
static constexpr double kMillisecondsPerSecond = 1000.0;

static int64_t ToFrames(double Milliseconds) noexcept
{
    return std::llround(Milliseconds * kAkSampleRate / kMillisecondsPerSecond);
}

void CAkAudioMgr::Init(const AkInitSettings& Settings)
{
    m_Settings = Settings;
    m_Thread = std::thread(&CAkAudioMgr::Run, this);
}

bool CAkAudioMgr::InitOffline(const AkInitSettings& Settings)
{
    m_Settings = Settings;
    m_bIsOffline = true;

    return Load();
}

void CAkAudioMgr::Term(void)
{
    if (m_Thread.joinable())
    {
        {
            const std::lock_guard Lock(m_Mutex);
            m_bIsEnding = true;
        }

        m_HasWork.notify_one();
        m_Thread.join();
    }

    m_Sink.Stop();
}

void CAkAudioMgr::PostEvent(uint32_t EventId)
{
    if (m_bIsOffline)
    {
        HandleEvent(EventId);
        return;
    }

    {
        const std::lock_guard Lock(m_Mutex);
        m_Events.push_back(EventId);
    }

    m_HasWork.notify_one();
}

bool CAkAudioMgr::Load(void)
{
    if (!m_Codebooks.Load(m_Settings.m_ProgramPath) || !m_Banks.Load(m_Settings.m_SoundFolder, m_Settings.m_Language))
    {
        return false;
    }

    capgras::Log("sound: %zu objects in the banks", m_Banks.GetObjectCount());

    return true;
}

void CAkAudioMgr::Run(void)
{
    SetThreadDescription(GetCurrentThread(), L"AK::EventManager");

    // Without banks or a device the game goes on in silence, as retail does.
    const bool IsReady = Load() && m_Sink.Start(m_Engine);
    std::unique_lock Lock(m_Mutex);

    while (!m_bIsEnding)
    {
        if (m_Events.empty())
        {
            m_HasWork.wait(Lock);
            continue;
        }

        const uint32_t EventId = m_Events.front();
        m_Events.pop_front();
        Lock.unlock();

        if (IsReady)
        {
            HandleEvent(EventId);
        }

        Lock.lock();
    }
}

void CAkAudioMgr::HandleEvent(uint32_t EventId, uint32_t Depth)
{
    static constexpr uint32_t kMaxDepth = 8; // ours: an event that posts itself would never end

    for (const uint32_t ActionId : m_Banks.FindEvent(EventId))
    {
        const std::optional<AkActionInfo> Action = m_Banks.FindAction(ActionId);

        if (!Action)
        {
            continue;
        }

        if (Action->GetKind() == AkActionInfo::kSetState)
        {
            m_States[Action->m_StateGroup] = Action->m_State;
            UpdateMusic();
        }
        else if (Action->GetKind() == AkActionInfo::kPostEvent)
        {
            if (Depth < kMaxDepth)
            {
                HandleEvent(Action->m_TargetId, Depth + 1);
            }
        }
        else if (Action->GetKind() != AkActionInfo::kPlay)
        {
            if (m_UnknownActions.insert(Action->GetKind()).second)
            {
                capgras::Log("not built yet: sound actions of kind 0x%02X", Action->GetKind());
            }
        }
        else if (m_Banks.IsOfType(Action->m_TargetId, AkHircType::MusicSwitchCntr))
        {
            m_MusicSwitchId = Action->m_TargetId;
            UpdateMusic();
        }
        else
        {
            PlaySound(Action->m_TargetId);
        }
    }
}

void CAkAudioMgr::PlaySound(uint32_t SoundId)
{
    const std::optional<AkSoundInfo> Sound = m_Banks.FindSound(SoundId);

    if (!Sound)
    {
        capgras::Log("not built yet: sounds that are chosen by chance or by a switch");
        return;
    }

    if (std::shared_ptr<const AkPcm> Pcm = GetPcm(Sound->m_Source))
    {
        m_Engine.PlaySound(std::move(Pcm), AkDecibelsToGain(m_Banks.GetVolumeDb(Sound->m_Params)));
    }
}

std::shared_ptr<const AkPcm> CAkAudioMgr::GetPcm(const AkBankSource& Source)
{
    const auto Known = m_Pcm.find(Source.m_SourceId);

    if (Known != m_Pcm.end())
    {
        return Known->second;
    }

    auto Pcm = std::make_shared<AkPcm>();
    const std::vector<uint8_t> File = m_Banks.ReadMedia(Source);
    const bool IsDecoded = Source.m_PluginId == kVorbisPlugin && !File.empty() && AkDecodeVorbis(File, m_Codebooks, *Pcm);

    // Every sound of the title has the engine's own rate.
    if (IsDecoded && Pcm->m_SampleRate != kAkSampleRate)
    {
        capgras::Log("not built yet: sounds of another rate than 48 kHz");
    }

    if (!IsDecoded || Pcm->m_SampleRate != kAkSampleRate)
    {
        capgras::Log("sound: source %u cannot be played", Source.m_SourceId);
        Pcm.reset();
    }

    m_Pcm[Source.m_SourceId] = Pcm;

    return Pcm;
}

// ---- Music -----------------------------------------------------------------------------------------------------------------------

/** @brief Goes down the tree, one state group per level: the branch of the state itself, or the one for any state. */
uint32_t CAkAudioMgr::ChooseMusic(const AkMusicSwitchInfo& Switch) const
{
    static constexpr uint32_t kFirstChildMask = 0xFFFF;
    static constexpr uint32_t kChildCountShift = 16;

    size_t Current = 0;

    for (const uint32_t Group : Switch.m_StateGroups)
    {
        if (Current >= Switch.m_Nodes.size())
        {
            return 0;
        }

        const auto State = m_States.find(Group);
        const uint32_t Wanted = State != m_States.end() ? State->second : 0;
        const size_t First = Switch.m_Nodes[Current].m_Target & kFirstChildMask;
        const size_t End = First + (Switch.m_Nodes[Current].m_Target >> kChildCountShift);
        size_t Best = Switch.m_Nodes.size();

        for (size_t Child = First; Child < End && Child < Switch.m_Nodes.size(); ++Child)
        {
            const uint32_t Key = Switch.m_Nodes[Child].m_Key;
            Best = Key == Wanted || (Key == 0 && Best == Switch.m_Nodes.size()) ? Child : Best;
        }

        Current = Best;
    }

    return Current < Switch.m_Nodes.size() ? Switch.m_Nodes[Current].m_Target : 0;
}

void CAkAudioMgr::UpdateMusic(void)
{
    const std::optional<AkMusicSwitchInfo> Switch = m_Banks.FindMusicSwitch(m_MusicSwitchId);

    if (!Switch)
    {
        return;
    }

    const uint32_t Chosen = ChooseMusic(*Switch);

    if (Chosen == m_MusicId)
    {
        return;
    }

    m_MusicId = Chosen;
    std::unique_ptr<CAkMusicRenderer> Music = Chosen != 0 ? CreateMusic(Chosen) : nullptr;
    m_Engine.PlayMusic(std::move(Music));
}

bool CAkAudioMgr::AddPart(uint32_t SegmentId, std::vector<AkMusicPart>& Parts)
{
    const std::optional<AkMusicSegmentInfo> Segment = m_Banks.FindSegment(SegmentId);

    if (!Segment)
    {
        return false;
    }

    AkMusicPart Part;
    Part.m_Duration = ToFrames(Segment->m_ExitCue) - ToFrames(Segment->m_EntryCue);

    for (const uint32_t TrackId : Segment->m_Children)
    {
        const std::optional<AkMusicTrackInfo> Track = m_Banks.FindTrack(TrackId);

        if (!Track)
        {
            continue;
        }

        const float Gain = AkDecibelsToGain(m_Banks.GetVolumeDb(Track->m_Params));

        for (const AkTrackClip& Clip : Track->m_Clips)
        {
            for (const AkBankSource& Source : Track->m_Sources)
            {
                std::shared_ptr<const AkPcm> Pcm = Source.m_SourceId == Clip.m_SourceId ? GetPcm(Source) : nullptr;

                if (!Pcm)
                {
                    continue;
                }

                const int64_t SourceStart = ToFrames(Clip.m_BeginTrim);
                const int64_t Start = ToFrames(Clip.m_PlayAt + Clip.m_BeginTrim - Segment->m_EntryCue);
                int64_t Length = ToFrames(Clip.m_SourceDuration + Clip.m_EndTrim) - SourceStart;

                // The files round their times, so that a clip can end a frame before its segment, which would tick at every loop.
                Length += Start + Length == Part.m_Duration - 1 ? 1 : 0;
                Part.m_Clips.push_back({ std::move(Pcm), Start, SourceStart, Length, Gain });
                break;
            }
        }
    }

    Parts.push_back(std::move(Part));

    return true;
}

/** @brief Turns the playlist's lines, a tree written down from the top, into steps. */
static AkMusicStep BuildStep(const std::vector<AkPlaylistItem>& Items, size_t& Index, std::vector<uint32_t>& Segments)
{
    AkMusicStep Step;

    if (Index >= Items.size())
    {
        return Step;
    }

    const AkPlaylistItem& Item = Items[Index];
    ++Index;
    Step.m_LoopCount = Item.m_LoopCount;

    if (Item.m_ChildCount == 0)
    {
        Step.m_Part = Segments.size();
        Segments.push_back(Item.m_SegmentId);
        return Step;
    }

    if (Item.m_Order != 0)
    {
        capgras::Log("not built yet: music playlists in random order or one step at a time");
    }

    for (uint32_t Child = 0; Child < Item.m_ChildCount && Index < Items.size(); ++Child)
    {
        Step.m_Children.push_back(BuildStep(Items, Index, Segments));
    }

    return Step;
}

std::unique_ptr<CAkMusicRenderer> CAkAudioMgr::CreateMusic(uint32_t PlaylistId)
{
    const std::optional<AkMusicPlaylistInfo> Playlist = m_Banks.FindPlaylist(PlaylistId);

    if (!Playlist)
    {
        return nullptr;
    }

    std::vector<uint32_t> Segments;
    std::vector<AkMusicPart> Parts;
    size_t Index = 0;
    AkMusicStep Order = BuildStep(Playlist->m_Items, Index, Segments);

    for (const uint32_t Segment : Segments)
    {
        if (!AddPart(Segment, Parts))
        {
            return nullptr;
        }
    }

    return std::make_unique<CAkMusicRenderer>(std::move(Parts), std::move(Order));
}
