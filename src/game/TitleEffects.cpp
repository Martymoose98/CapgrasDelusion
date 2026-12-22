#include "game/TitleEffects.h"

#include <cmath>
#include <string>

#include "capgras/Log.h"

using tp::eft::EffectRecord;
using tp::eft::EmitterRecord;
using tp::eft::ParticleRecord;
using tp::eft::ResEfd;
using tp::K_MATH::CMatrix;

static constexpr const char* kPackName = "effect/TITLE";
static constexpr const char* kFileName = "TITLE.efd";
static constexpr float kFramesPerSecond = 60.0f; // of every animation: 0x140818735 (read)

static const char* GetEffectName(TitleEffects::Number Effect)
{
    return Effect == TitleEffects::Number::Flower ? "efG_title_flower01" : "efG_title_sword01";
}

/** @brief The PACK of a mesh among those that the effect's PACK needs: "effect/model/efg/efg_flower010/msh_efg_flower010" for its end. */
static const tp::res::ResourcePack* FindMeshPack(const tp::res::ResourcePack& Pack, const std::string& MeshName)
{
    for (const tp::res::ResourcePack::Depend& Needed : Pack.GetDepends())
    {
        const std::string Name = Needed.m_Name.GetText();

        if (Needed.m_Pack && Name.substr(Name.rfind('/') + 1) == MeshName)
        {
            return Needed.m_Pack.Get();
        }
    }

    return nullptr;
}

void TitleEffects::Load(void)
{
    m_Pack = tp::fwk::ResourceManager::GetInstance().Load(kPackName);
}

void TitleEffects::Finalize(void)
{
    m_Models.clear();
    m_Emitters.clear();
    m_pFile = nullptr;
    m_Pack = {};
    m_Seconds = 0.0f;
}

bool TitleEffects::Create(Number Effect, const CMatrix& World)
{
    if (!m_Pack || !m_Pack->IsReady() || IsPlaying())
    {
        return IsPlaying();
    }

    const auto* File = dynamic_cast<const ResEfd*>(m_Pack->Find(tp::fnd::HashTextPtr(kFileName)));
    const EffectRecord* Record = File != nullptr ? File->FindEffect(GetEffectName(Effect)) : nullptr;

    if (Record == nullptr)
    {
        capgras::Log("%s has no effect %s", kPackName, GetEffectName(Effect));
        m_Pack = {}; // or it would be looked for in every frame

        return false;
    }

    m_pFile = File;
    m_World = World;
    m_Seconds = 0.0f;

    for (const int32_t Index : Record->m_Emitters)
    {
        const EmitterRecord* Emitter = File->GetEmitter(Index);
        const ParticleRecord* Particle = File->GetParticle(Index);

        if (Emitter != nullptr && Particle != nullptr)
        {
            AddEmitter(*Emitter, *Particle);
        }
    }

    return true;
}

void TitleEffects::AddEmitter(const EmitterRecord& Record, const ParticleRecord& Particle)
{
    Emitter Added;
    Added.m_Animation = m_pFile->GetAnimation(Record.m_Animation);
    Added.m_Size = { Particle.m_Size[0], Particle.m_Size[1], Particle.m_Size[2] };

    if (Particle.m_Kind != ParticleRecord::kKindModel || Added.m_Animation.GetLength() == 0.0f)
    {
        capgras::NotBuilt(0x1408D27D0, "tp::effect_lib: the birth and flight of particles, here the petals around the weapons");
        return;
    }

    const std::string MeshName(Particle.m_MeshName, strnlen(Particle.m_MeshName, sizeof(Particle.m_MeshName)));
    EffectModel Model;
    Model.m_pMeshPack = FindMeshPack(*m_Pack, MeshName);

    if (Model.m_pMeshPack == nullptr)
    {
        capgras::Log("%s has no mesh %s", kPackName, MeshName.c_str());
        return;
    }

    m_Emitters.push_back(Added);
    m_Models.push_back(Model);
}

void TitleEffects::Update(float DeltaSeconds)
{
    for (size_t Index = 0; Index < m_Emitters.size(); ++Index)
    {
        const Emitter& Source = m_Emitters[Index];
        EffectModel& Model = m_Models[Index];
        CMatrix Moved;
        Model.m_bVisible = Source.m_Animation.GetMatrix(std::fmod(m_Seconds * kFramesPerSecond, Source.m_Animation.GetLength()), Moved);

        // The order of 0x140818360: effect, emitter, particle.
        Model.m_World = m_World * Moved;
        Model.m_World.SetColumn(0, Model.m_World.GetColumn(0) * Source.m_Size.m_X);
        Model.m_World.SetColumn(1, Model.m_World.GetColumn(1) * Source.m_Size.m_Y);
        Model.m_World.SetColumn(2, Model.m_World.GetColumn(2) * Source.m_Size.m_Z);
    }

    m_Seconds += DeltaSeconds;
}
