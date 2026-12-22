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
    if (!m_Codebooks.Load(m_Settings.m_ProgramPath) || !m_Banks.OpenPackages(m_Settings.m_SoundFolder, m_Settings.m_Language) ||
        !m_Banks.LoadAllBanks())
    {
        return false;
    }

    capgras::Log("sound: %zu banks, %zu events, %zu actions, %zu nodes, %zu buses", m_Banks.GetBankCount(), m_Index.m_Events.GetCount(),
                 m_Index.m_Actions.GetCount(), m_Index.m_Nodes.GetCount(), m_Index.m_Buses.GetCount());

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

    const CAkEvent* Event = m_Index.m_Events.Find(EventId);

    if (Event == nullptr)
    {
        return;
    }

    for (const uint32_t ActionId : Event->GetActions())
    {
        const CAkAction* Action = m_Index.m_Actions.Find(ActionId);

        if (Action == nullptr)
        {
            continue;
        }

        switch (Action->GetKind())
        {
        case AkActionKind::SetState:
            m_States[Action->GetStateGroupId()] = Action->GetStateId();
            UpdateMusic();
            break;
        case AkActionKind::PostEvent:
            if (Depth < kMaxDepth)
            {
                HandleEvent(Action->GetTargetId(), Depth + 1);
            }

            break;
        case AkActionKind::Play:
            if (const CAkSound* Sound = FindNode<CAkSound>(Action->GetTargetId()))
            {
                PlaySound(*Sound);
            }
            else if (FindNode<CAkMusicSwitchCntr>(Action->GetTargetId()) != nullptr)
            {
                m_MusicSwitchId = Action->GetTargetId();
                UpdateMusic();
            }
            else
            {
                capgras::Log("not built yet: sounds that are chosen by chance or by a switch");
            }

            break;
        default:
            if (m_UnknownActions.insert(Action->GetKind()).second)
            {
                capgras::Log("not built yet: sound actions of kind 0x%02X", static_cast<uint32_t>(Action->GetKind()));
            }

            break;
        }
    }
}

void CAkAudioMgr::PlaySound(const CAkSound& Sound)
{
    if (std::shared_ptr<const AkPcm> Pcm = GetPcm(Sound.GetSource()))
    {
        m_Engine.PlaySound(std::move(Pcm), AkDecibelsToGain(Sound.GetTotalVolumeDb()));
    }
}

std::shared_ptr<const AkPcm> CAkAudioMgr::GetPcm(const AkBankSourceData& Source)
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
uint32_t CAkAudioMgr::ChooseMusic(const CAkMusicSwitchCntr& Switch) const
{
    static constexpr uint32_t kFirstChildMask = 0xFFFF;
    static constexpr uint32_t kChildCountShift = 16;

    const std::vector<AkDecisionTreeNode>& Tree = Switch.GetTree();
    size_t Current = 0;

    for (const CAkMusicSwitchCntr::Argument& Level : Switch.GetArguments())
    {
        if (Current >= Tree.size())
        {
            return 0;
        }

        const auto State = m_States.find(Level.m_GroupId);
        const uint32_t Wanted = State != m_States.end() ? State->second : 0;
        const size_t First = Tree[Current].m_Target & kFirstChildMask;
        const size_t End = First + (Tree[Current].m_Target >> kChildCountShift);
        size_t Best = Tree.size();

        for (size_t Child = First; Child < End && Child < Tree.size(); ++Child)
        {
            const uint32_t Key = Tree[Child].m_Key;
            Best = Key == Wanted || (Key == 0 && Best == Tree.size()) ? Child : Best;
        }

        Current = Best;
    }

    return Current < Tree.size() ? Tree[Current].m_Target : 0;
}

void CAkAudioMgr::UpdateMusic(void)
{
    const CAkMusicSwitchCntr* Switch = FindNode<CAkMusicSwitchCntr>(m_MusicSwitchId);

    if (Switch == nullptr)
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
    const CAkMusicSegment* Segment = FindNode<CAkMusicSegment>(SegmentId);

    if (Segment == nullptr)
    {
        return false;
    }

    AkMusicPart Part;
    Part.m_Duration = ToFrames(Segment->GetExitCue()) - ToFrames(Segment->GetEntryCue());

    for (const uint32_t TrackId : Segment->GetChildren())
    {
        const CAkMusicTrack* Track = FindNode<CAkMusicTrack>(TrackId);

        if (Track == nullptr)
        {
            continue;
        }

        const float Gain = AkDecibelsToGain(Track->GetTotalVolumeDb());

        for (const AkTrackSrcInfo& Clip : Track->GetPlaylist())
        {
            for (const AkBankSourceData& Source : Track->GetSources())
            {
                std::shared_ptr<const AkPcm> Pcm = Source.m_SourceId == Clip.m_SourceId ? GetPcm(Source) : nullptr;

                if (!Pcm)
                {
                    continue;
                }

                const int64_t SourceStart = ToFrames(Clip.m_BeginTrim);
                const int64_t Start = ToFrames(Clip.m_PlayAt + Clip.m_BeginTrim - Segment->GetEntryCue());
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
static AkMusicStep BuildStep(const std::vector<AkMusicRanSeqPlaylistItem>& Items, size_t& Index, std::vector<uint32_t>& Segments)
{
    AkMusicStep Step;

    if (Index >= Items.size())
    {
        return Step;
    }

    const AkMusicRanSeqPlaylistItem& Item = Items[Index];
    ++Index;
    Step.m_LoopCount = static_cast<uint32_t>(Item.m_LoopCount);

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
    const CAkMusicRanSeqCntr* Playlist = FindNode<CAkMusicRanSeqCntr>(PlaylistId);

    if (Playlist == nullptr)
    {
        return nullptr;
    }

    std::vector<uint32_t> Segments;
    std::vector<AkMusicPart> Parts;
    size_t Index = 0;
    AkMusicStep Order = BuildStep(Playlist->GetPlaylist(), Index, Segments);

    for (const uint32_t Segment : Segments)
    {
        if (!AddPart(Segment, Parts))
        {
            return nullptr;
        }
    }

    return std::make_unique<CAkMusicRenderer>(std::move(Parts), std::move(Order));
}
