#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "libtp/eft/ResEfd.h"
#include "libtp/fwk/ResourceManager.h"

/** @brief A mesh that an effect moves. */
struct EffectModel
{
    const tp::res::ResourcePack* m_pMeshPack = nullptr;
    tp::K_MATH::CMatrix m_World;
    bool m_bVisible = false;
};

/**
 * @brief The title's effects, for as long as there is no tp::effect_lib. Ours. It plays emitters with one particle that is a mesh and moves
 * by an animation, which is all of the title's flower; the petals of the other effect are left out (docs/title_scene.md).
 */
class TitleEffects
{
public:
    /** @brief The numbers that 0x14042CE60 asks for (read). That they are these two effects of the file is inferred from their names. */
    enum class Number : uint32_t
    {
        Flower = 14901, // "efG_title_flower01"
        Swords = 14902, // "efG_title_sword01"
    };

    /** @brief Asks for effect/TITLE; 0x140359230 (read at its caller 0x14042CBF0). */
    void Load(void);

    void Finalize(void);

    /**
     * @brief Starts an effect, once its file is there. 0x1403573E0 (read).
     * @return whether it plays now; retail asks again in every frame until it does.
     */
    bool Create(Number Effect, const tp::K_MATH::CMatrix& World);

    bool IsPlaying(void) const noexcept { return m_pFile != nullptr; }

    /** @brief The part of 0x140818360 that moves an emitter by its animation (read). */
    void Update(float DeltaSeconds);

    /** @brief Stays as it is, but for places and visibility, from Create to Finalize. */
    std::span<const EffectModel> GetModels(void) const noexcept { return m_Models; }

private:
    struct Emitter
    {
        tp::effect_lib::CEmtPlayer m_Animation;
        tp::K_MATH::CVector m_Size;
    };

    void AddEmitter(const tp::eft::EmitterRecord& Record, const tp::eft::ParticleRecord& Particle);

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
    const tp::eft::ResEfd* m_pFile = nullptr; // in m_Pack
    tp::K_MATH::CMatrix m_World;
    std::vector<Emitter> m_Emitters;
    std::vector<EffectModel> m_Models; // one for every emitter
    float m_Seconds = 0.0f;
};
