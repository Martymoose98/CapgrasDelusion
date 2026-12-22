#pragma once

#include <cstdint>

#include "capgras/ByteRange.h"
#include "libtp/effect_lib/EmtPlayer.h"
#include "libtp/res/Resource.h"

namespace tp::eft
{

/**
 * @brief The start of a KPK, a file made of numbered parts. The offsets count from the start of the file; as many sizes follow them. Read
 * in 0x140818360, which also knows a kind with 64-bit offsets. The names are ours.
 */
struct KpkHeader
{
    char m_Magic[4];
    uint32_t m_Count;
    uint32_t m_Version_maybe;
    uint32_t m_Offsets[1];
};

/** @brief The start of a table in it: "CTFd", then the records. */
struct EffectTableHeader
{
    char m_Magic[4];
    uint32_t m_Unknown0;
    uint32_t m_Count;
    uint32_t m_Unknown1;
};

/** @brief An effect: up to 16 emitters. Ours only knows what the title's flower needs (docs/title_scene.md). */
struct EffectRecord
{
    static constexpr uint32_t kEmitterCount = 16;

    uint32_t m_Index;
    int32_t m_Emitters[kEmitterCount]; // -1 for none
    uint8_t m_Unknown[172];
};

static_assert(sizeof(EffectRecord) == 240);

/** @brief An emitter: when, where and how many particles come. Its place in the table is also that of its ParticleRecord. */
struct EmitterRecord
{
    uint8_t m_Unknown0[984];
    int32_t m_Animation;         // +0x3D8, moves the emitter, by the number of the EMT file; -1 for none (0x1408186A9, read)
    int32_t m_BirthAnimation;    // +0x3DC, places the particles (0x1408D0BA3, read)
    uint8_t m_Unknown1[32];
};

static_assert(sizeof(EmitterRecord) == 1024);

/** @brief What a particle looks like. */
struct ParticleRecord
{
    static constexpr uint32_t kKindModel = 3; // a CModelParticle (inferred: these have a mesh)
    static constexpr uint32_t kNameSize = 32;

    uint32_t m_Kind;
    uint8_t m_Unknown0[16];
    char m_MeshName[kNameSize]; // +0x14, of a PACK that the effect's PACK needs (0x1407FCB0A, read)
    uint8_t m_Unknown1[164];
    int32_t m_ChildEffect_maybe; // +0xD8
    uint8_t m_Unknown2[108];
    float m_Size[3];             // +0x148; that it scales the mesh was checked against the level's flower (measured)
    uint8_t m_Unknown3[108];
};

static_assert(offsetof(ParticleRecord, m_ChildEffect_maybe) == 0xD8);
static_assert(offsetof(ParticleRecord, m_Size) == 0x148);
static_assert(sizeof(ParticleRecord) == 448);

/** @brief An .efd of a loaded PACK: the effects of an area, still in the tables of the older game. Class name from RTTI. */
class ResEfd final : public res::Resource
{
public:
    /** @brief Finds the tables. A damaged file has no effects. */
    void Init(void) override;
    void Release(void) override {}

    /** @brief By the name in the file, for example "efG_title_flower01"; null for none. */
    const EffectRecord* FindEffect(const char* Name) const noexcept;

    /** @brief Null for a number that is not in the file. */
    const EmitterRecord* GetEmitter(int32_t Index) const noexcept;
    const ParticleRecord* GetParticle(int32_t Index) const noexcept;

    /** @brief A player without an animation for a number that is not in the file. */
    effect_lib::CEmtPlayer GetAnimation(int32_t Index) const noexcept;

private:
    template <typename Record>
    struct Table
    {
        const Record* m_Records = nullptr;
        uint32_t m_Count = 0;

        const Record* Get(int32_t Index) const noexcept
        {
            return Index >= 0 && static_cast<uint32_t>(Index) < m_Count ? m_Records + Index : nullptr;
        }
    };

    struct NameRecord
    {
        char m_Text[ParticleRecord::kNameSize];
    };

    template <typename Record>
    Table<Record> FindTable(const uint8_t* Part) const noexcept;

    Table<EffectRecord> m_Effects;
    Table<EmitterRecord> m_Emitters;
    Table<ParticleRecord> m_Particles;
    Table<NameRecord> m_Names; // of the effects, in their order
    const uint8_t* m_pAnimations = nullptr;
};

} // namespace tp::eft
