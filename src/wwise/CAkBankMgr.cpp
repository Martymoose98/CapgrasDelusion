#include "wwise/CAkBankMgr.h"

#include <cstring>

#include "capgras/Log.h"
#include "wwise/CAkContainers.h"
#include "wwise/CAkMusicNode.h"

static constexpr const char* kPackageNames[] = { "info.pck", "media.pck", "stream.pck", "stream2.pck" };
static constexpr uint32_t kInitBankId = 0x50C63A23; // the hash of "init"
static constexpr size_t kAcousticTextureSize = 28;

bool CAkBankMgr::OpenPackages(const std::string& Folder, const std::string& Language)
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

    return true;
}

bool CAkBankMgr::LoadAllBanks(void)
{
    if (!LoadBank(kInitBankId))
    {
        return false;
    }

    for (const std::unique_ptr<CAkFilePackage>& Package : m_Packages)
    {
        for (const AkFileEntry& Entry : Package->GetBanks())
        {
            if (Package->IsForLanguage(Entry, m_Language) && !m_Slots.contains(Entry.m_Id))
            {
                LoadBank(Entry.m_Id);
            }
        }
    }

    m_Index.m_Buses.ForEach([this](CAkBus& Bus) { Bus.ResolveSends(m_Index); });

    return true;
}

bool CAkBankMgr::LoadBank(uint32_t BankId)
{
    if (const auto Known = m_Slots.find(BankId); Known != m_Slots.end())
    {
        ++Known->second->m_RefCount;
        return true;
    }

    auto Slot = std::make_unique<CAkUsageSlot>();
    Slot->m_BankId = BankId;
    bool IsFound = false;
    bool IsFine = true;

    for (const std::unique_ptr<CAkFilePackage>& Package : m_Packages)
    {
        for (const AkFileEntry& Entry : Package->GetBanks())
        {
            if (Entry.m_Id == BankId && Package->IsForLanguage(Entry, m_Language) && IsFine)
            {
                IsFound = true;
                IsFine = ReadBankFile(*Package, Entry, *Slot);
            }
        }
    }

    if (!IsFound || !IsFine)
    {
        capgras::Log("sound bank %08X: %s", BankId, IsFound ? "it cannot be loaded" : "there is none");
        ReleaseItems(*Slot);
        return false;
    }

    m_Slots.emplace(BankId, std::move(Slot));

    return true;
}

bool CAkBankMgr::ReadBankFile(CAkFilePackage& Package, const AkFileEntry& Entry, CAkUsageSlot& Slot)
{
    struct SubchunkHeader
    {
        char m_Tag[4];
        uint32_t m_Size;
    };

    std::vector<MediaHeader> Headers;
    const uint64_t End = Entry.m_Offset + Entry.m_Size;
    bool IsFirst = true;

    for (uint64_t Offset = Entry.m_Offset; Offset + sizeof(SubchunkHeader) <= End;)
    {
        SubchunkHeader Header = {};
        const std::vector<uint8_t> HeaderBytes = Package.Read(Offset, sizeof(Header));

        if (HeaderBytes.size() != sizeof(Header))
        {
            return false;
        }

        memcpy(&Header, HeaderBytes.data(), sizeof(Header));
        Offset += sizeof(Header);
        const auto IsTagged = [&Header](const char (&Tag)[5]) { return memcmp(Header.m_Tag, Tag, sizeof(Header.m_Tag)) == 0; };

        if (Header.m_Size > End - Offset || IsFirst != IsTagged("BKHD"))
        {
            return false;
        }

        if (IsFirst)
        {
            const std::vector<uint8_t> Bytes = Package.Read(Offset, sizeof(uint32_t));
            const uint32_t Version = AkRecordReader(Bytes).Read<uint32_t>();
            IsFirst = false;

            if (Version != kBankVersion)
            {
                capgras::Log("a sound bank of version %u: only %u is known", Version, kBankVersion);
                return false;
            }
        }
        else if (IsTagged("DIDX"))
        {
            const std::vector<uint8_t> Bytes = Package.Read(Offset, Header.m_Size);
            Headers.resize(Bytes.size() / sizeof(MediaHeader));
            memcpy(Headers.data(), Bytes.data(), Headers.size() * sizeof(MediaHeader));
        }
        else if (IsTagged("DATA"))
        {
            AddMedia(Package, Headers, Offset, Slot);
        }
        else if (IsTagged("HIRC"))
        {
            if (!ProcessHircChunk(Package.Read(Offset, Header.m_Size), Slot))
            {
                return false;
            }
        }
        else if (IsTagged("STMG"))
        {
            if (!ProcessGlobalSettingsChunk(Package.Read(Offset, Header.m_Size)))
            {
                return false;
            }
        }
        else if (IsTagged("ENVS"))
        {
            capgras::NotBuilt(0x1409C6690, "Wwise's curves for obstruction and occlusion");
        }
        else if (IsTagged("INIT"))
        {
            capgras::NotBuilt(0x1409BE030, "Wwise's plug-ins by name");
        }

        // STID, the banks' names, and PLAT, the platform's name, change nothing that is heard.
        Offset += Header.m_Size;
    }

    return true;
}

void CAkBankMgr::AddMedia(CAkFilePackage& Package, const std::vector<MediaHeader>& Headers, uint64_t DataOffset, CAkUsageSlot& Slot)
{
    const std::lock_guard Lock(m_MediaMutex);

    for (const MediaHeader& Header : Headers)
    {
        Media& File = m_Media.try_emplace(Header.m_Id, Media{ &Package, DataOffset + Header.m_Offset, Header.m_Size, 0 }).first->second;
        ++File.m_RefCount;
        Slot.m_MediaIds.push_back(Header.m_Id);
    }
}

bool CAkBankMgr::ProcessGlobalSettingsChunk(std::span<const uint8_t> Bytes)
{
    static constexpr size_t kTransitionSize = 3 * sizeof(uint32_t);
    static constexpr size_t kValueSize = 2 * sizeof(uint32_t) + 3 * sizeof(float) + sizeof(uint8_t);

    AkRecordReader Record(Bytes);
    Record.Skip(sizeof(float) + 2 * sizeof(uint16_t)); // the volume below which a sound is not played, and how many there may be

    for (uint32_t Left = Record.ReadCount<uint32_t>(kTransitionSize); Left > 0; --Left)
    {
        const uint32_t GroupId = Record.Read<uint32_t>();
        m_StateMgr.SetDefaultTransitionTime(GroupId, Record.Read<uint32_t>());

        for (uint32_t LeftTimes = Record.ReadCount<uint32_t>(kTransitionSize); LeftTimes > 0; --LeftTimes)
        {
            const uint32_t FromId = Record.Read<uint32_t>();
            const uint32_t ToId = Record.Read<uint32_t>();
            m_StateMgr.AddTransition(GroupId, FromId, ToId, Record.Read<uint32_t>());
        }
    }

    // Switches that follow a value of the game: the game has none.
    if (Record.Read<uint32_t>() != 0)
    {
        capgras::NotBuilt(0x1409AF160, "switches that follow a value of the game");
        return true;
    }

    for (uint32_t Left = Record.ReadCount<uint32_t>(kValueSize); Left > 0; --Left)
    {
        const uint32_t ValueId = Record.Read<uint32_t>();
        m_RTPCMgr.SetDefault(ValueId, Record.Read<float>());
        const uint32_t Ramp = Record.Read<uint32_t>();
        Record.Skip(2 * sizeof(float));
        const auto BuiltIn = Record.Read<AkBuiltInParam>();

        if (Ramp != 0)
        {
            capgras::NotBuilt(0x1409893D0, "values of the game that move at a set speed");
        }

        if (BuiltIn > AkBuiltInParam::Elevation)
        {
            capgras::NotBuilt(0x140984450, "values that the engine sets itself, but for distance and direction");
        }
        else if (BuiltIn != AkBuiltInParam::None)
        {
            m_RTPCMgr.SetBuiltIn(ValueId, BuiltIn);
        }
    }

    Record.Skip(uint64_t{ Record.ReadCount<uint32_t>(1) } * kAcousticTextureSize);

    return Record.IsAtEnd();
}

// ---- Objects -----------------------------------------------------------------------------------------------------------------------

/** @brief A count, then objects: kind, size, number, record. An object that cannot be read ends the bank. 0x1409BCC90 (read). */
bool CAkBankMgr::ProcessHircChunk(std::span<const uint8_t> Bytes, CAkUsageSlot& Slot)
{
    static constexpr size_t kHeaderSize = sizeof(uint8_t) + sizeof(uint32_t);

    const uint32_t Count = AkRecordReader(Bytes).Read<uint32_t>();
    size_t Offset = sizeof(uint32_t);

    for (uint32_t Left = Count; Left > 0; --Left)
    {
        if (Offset + kHeaderSize + sizeof(uint32_t) > Bytes.size())
        {
            return false;
        }

        AkRecordReader Header(Bytes.subspan(Offset));
        const AkHircType Type = Header.Read<AkHircType>();
        const uint32_t Size = Header.Read<uint32_t>(); // of the number and what follows it
        const uint32_t Id = Header.Read<uint32_t>();
        Offset += kHeaderSize;

        if (Size < sizeof(Id) || Size > Bytes.size() - Offset)
        {
            return false;
        }

        if (!ProcessObject(Type, Id, Bytes.subspan(Offset + sizeof(Id), Size - sizeof(Id)), Slot))
        {
            capgras::Log("a sound bank's object %08X of kind %u is damaged", Id, static_cast<uint32_t>(Type));
            return false;
        }

        Offset += Size;
    }

    return true;
}

static std::unique_ptr<CAkParameterNodeBase> CreateNode(AkHircType Type, uint32_t Id)
{
    switch (Type)
    {
    case AkHircType::Sound:
        return std::make_unique<CAkSound>(Id);
    case AkHircType::ActorMixer:
        return std::make_unique<CAkActorMixer>(Id);
    case AkHircType::MusicSegment:
        return std::make_unique<CAkMusicSegment>(Id);
    case AkHircType::MusicTrack:
        return std::make_unique<CAkMusicTrack>(Id);
    case AkHircType::MusicSwitchCntr:
        return std::make_unique<CAkMusicSwitchCntr>(Id);
    case AkHircType::MusicRanSeqCntr:
        return std::make_unique<CAkMusicRanSeqCntr>(Id);
    case AkHircType::RanSeqCntr:
        return std::make_unique<CAkRanSeqCntr>(Id);
    case AkHircType::SwitchCntr:
        return std::make_unique<CAkSwitchCntr>(Id);
    case AkHircType::LayerCntr:
        return std::make_unique<CAkLayerCntr>(Id);
    default:
        return nullptr;
    }
}

/** @brief An object that another bank has brought is held once more; a new one is made, filled in and put into the index. */
template <typename T, typename Creator>
static bool AddObject(CAkIndexItem<T>& Table, uint32_t Id, CAkUsageSlot& Slot, const Creator& Create)
{
    T* Object = Table.FindAndAddRef(Id);

    if (Object == nullptr)
    {
        std::unique_ptr<T> Created = Create();

        if (!Created)
        {
            return false;
        }

        Object = Created.release();
        Table.Add(Object);
    }

    Slot.m_LoadedItems.push_back(Object);

    return true;
}

bool CAkBankMgr::ProcessObject(AkHircType Type, uint32_t Id, std::span<const uint8_t> Bytes, CAkUsageSlot& Slot)
{
    AkRecordReader Record(Bytes);

    // What follows states is told when one changes.
    const auto NoteStates = [this, Id](CAkNodeModifiers& Modifiers, bool IsBus)
    {
        for (const AkStateGroupChunk& Group : Modifiers.GetStateGroups())
        {
            m_Index.m_StateUsers.emplace(Group.m_GroupId, AkNodeRef{ Id, IsBus });
        }
    };

    switch (Type)
    {
    case AkHircType::State:
        return AddObject(m_Index.m_States, Id, Slot,
                         [Id, &Record](void)
                         {
                             auto State = std::make_unique<CAkState>(Id);
                             return State->SetInitialValues(Record) ? std::move(State) : nullptr;
                         });
    case AkHircType::FxShareSet:
    case AkHircType::FxCustom:
        return AddObject(Type == AkHircType::FxShareSet ? m_Index.m_ShareSets : m_Index.m_CustomFx, Id, Slot,
                         [Id, &Record](void)
                         {
                             auto Fx = std::make_unique<CAkFxBase>(Id);
                             return Fx->SetInitialValues(Record) ? std::move(Fx) : nullptr;
                         });
    case AkHircType::LfoModulator:
    case AkHircType::EnvelopeModulator:
    case AkHircType::TimeModulator:
        return AddObject(m_Index.m_Modulators, Id, Slot,
                         [Id, Type, &Record](void)
                         {
                             const auto Kind = Type == AkHircType::LfoModulator        ? CAkModulator::Kind::Lfo
                                               : Type == AkHircType::EnvelopeModulator ? CAkModulator::Kind::Envelope
                                                                                       : CAkModulator::Kind::Time;
                             auto Modulator = std::make_unique<CAkModulator>(Id, Kind);
                             return Modulator->SetInitialValues(Record) ? std::move(Modulator) : nullptr;
                         });
    case AkHircType::Attenuation:
        return AddObject(m_Index.m_Attenuations, Id, Slot,
                         [Id, &Record](void)
                         {
                             auto Attenuation = std::make_unique<CAkAttenuation>(Id);
                             return Attenuation->SetInitialValues(Record) ? std::move(Attenuation) : nullptr;
                         });
    case AkHircType::Event:
        return AddObject(m_Index.m_Events, Id, Slot,
                         [Id, &Record](void)
                         {
                             auto Event = std::make_unique<CAkEvent>(Id);
                             return Event->SetInitialValues(Record) ? std::move(Event) : nullptr;
                         });
    case AkHircType::Action:
        return AddObject(m_Index.m_Actions, Id, Slot,
                         [Id, &Record](void)
                         {
                             std::unique_ptr<CAkAction> Action = CAkAction::Create(Id, Record.Read<uint16_t>());
                             return Action && Action->SetInitialValues(Record) ? std::move(Action) : nullptr;
                         });
    case AkHircType::Bus:
    case AkHircType::AuxBus:
        return AddObject(m_Index.m_Buses, Id, Slot,
                         [this, Id, Type, &Record, &NoteStates](void)
                         {
                             auto Bus = std::make_unique<CAkBus>(Id, Type == AkHircType::AuxBus);
                             const bool IsFine = Bus->SetInitialValues(Record, m_Index);
                             NoteStates(Bus->GetModifiers(), true);
                             return IsFine ? std::move(Bus) : nullptr;
                         });
    case AkHircType::Sound:
    case AkHircType::ActorMixer:
    case AkHircType::RanSeqCntr:
    case AkHircType::SwitchCntr:
    case AkHircType::LayerCntr:
    case AkHircType::MusicSegment:
    case AkHircType::MusicTrack:
    case AkHircType::MusicSwitchCntr:
    case AkHircType::MusicRanSeqCntr:
        return AddObject(m_Index.m_Nodes, Id, Slot,
                         [this, Type, Id, &Record, &NoteStates](void)
                         {
                             std::unique_ptr<CAkParameterNodeBase> Node = CreateNode(Type, Id);
                             const bool IsFine = Node->SetInitialValues(Record, m_Index);
                             NoteStates(Node->GetModifiers(), false);
                             Node->GetModifiers().ResolveModulators(m_Index.m_Modulators);
                             return IsFine ? std::move(Node) : nullptr;
                         });
    default:
        capgras::NotBuilt(0x1409BCC90, "Wwise's output devices");
        return true;
    }
}

// ---- Letting go --------------------------------------------------------------------------------------------------------------------

void CAkBankMgr::ReleaseItems(CAkUsageSlot& Slot)
{
    struct Releaser
    {
        CAkAudioLibIndex& m_Index;

        void operator()(CAkState* State) const { m_Index.m_States.Release(State); }
        void operator()(CAkFxBase* Fx) const
        {
            CAkIndexItem<CAkFxBase>& Table = m_Index.m_ShareSets.Find(Fx->GetId()) == Fx ? m_Index.m_ShareSets : m_Index.m_CustomFx;
            Table.Release(Fx);
        }
        void operator()(CAkModulator* Modulator) const { m_Index.m_Modulators.Release(Modulator); }
        void operator()(CAkAttenuation* Attenuation) const { m_Index.m_Attenuations.Release(Attenuation); }
        void operator()(CAkBus* Bus) const { m_Index.m_Buses.Release(Bus); }
        void operator()(CAkParameterNodeBase* Node) const { m_Index.m_Nodes.Release(Node); }
        void operator()(CAkEvent* Event) const { m_Index.m_Events.Release(Event); }
        void operator()(CAkAction* Action) const { m_Index.m_Actions.Release(Action); }
    };

    while (!Slot.m_LoadedItems.empty())
    {
        std::visit(Releaser{ m_Index }, Slot.m_LoadedItems.back());
        Slot.m_LoadedItems.pop_back();
    }

    const std::lock_guard Lock(m_MediaMutex);

    for (const uint32_t MediaId : Slot.m_MediaIds)
    {
        const auto Found = m_Media.find(MediaId);

        if (Found != m_Media.end() && --Found->second.m_RefCount == 0)
        {
            m_Media.erase(Found);
        }
    }

    Slot.m_MediaIds.clear();
}

void CAkBankMgr::UnloadBank(uint32_t BankId)
{
    const auto Found = m_Slots.find(BankId);

    if (Found != m_Slots.end() && --Found->second->m_RefCount == 0)
    {
        ReleaseItems(*Found->second);
        m_Slots.erase(Found);
    }
}

void CAkBankMgr::UnloadAll(void)
{
    for (const auto& [BankId, Slot] : m_Slots)
    {
        ReleaseItems(*Slot);
    }

    m_Slots.clear();
}

std::vector<uint8_t> CAkBankMgr::ReadMedia(const AkBankSourceData& Source)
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

    const std::lock_guard Lock(m_MediaMutex);
    const auto Found = m_Media.find(Source.m_SourceId);

    return Found != m_Media.end() ? Found->second.m_pPackage->Read(Found->second.m_Offset, Found->second.m_Size) : std::vector<uint8_t>();
}
