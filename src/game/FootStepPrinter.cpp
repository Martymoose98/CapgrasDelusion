#include "game/FootStepPrinter.h"

#include <algorithm>
#include <cstddef>
#include <iterator>

#include "capgras/ByteRange.h"
#include "game/ActorActionBody.h"
#include "game/ActorEffects.h"
#include "game/AppDecalManager.h"
#include "game/AssetManager.h"
#include "game/CollisionWorld.h"
#include "game/GroundMaterials.h"
#include "game/SnowEffectMan.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/xon/ResXon.h"

namespace snow
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

/** @brief One print: what it looks like, and where it is, in metres along its own axes from the point under the foot. */
struct FootPrint
{
    float m_Offset[3];
    EffectLook m_Look;
};

static_assert(sizeof(FootPrint) == 84);

/** @brief The payload of foot_step.bxon in param/xon/player_param. The type's name and number are the file's. */
struct FootStepPackage
{
    static constexpr uint32_t kTypeId = 0x7B6BCE47;
    static constexpr size_t kMaterials = static_cast<size_t>(GroundMaterial::Count);

    struct Set
    {
        tp::xon::hash_utf8_ptr m_Name;
        FootPrint m_Bloody[kMaterials];
        FootPrint m_Wet[kMaterials]; // without any name in the game's file
        FootPrint m_Plain[kMaterials];
    };

    float m_PrintSeconds;      // how long a print stays
    int32_t m_Unknown04;       // 5
    int32_t m_Steps;           // for so many steps a foot stays bloody or wet
    float m_PaintedRadius;     // of blood that is painted on the ground
    float m_Unknown10;         //
    float m_FirstRadius;       // +0x14, of a pool, metres
    float m_LastRadius;        // +0x18
    float m_GrowSeconds;       // +0x1C
    float m_PoolSeconds;       // +0x20
    float m_Unknown24[2];      //
    int32_t m_SetCount;        // +0x2C
    tp::fnd::RelPtr<Set> m_Sets;
};

static_assert(sizeof(FootStepPackage::Set) == 3788 && offsetof(FootStepPackage, m_Sets) == 0x30);

static constexpr const char* kParamPack = "param/xon/player_param";
static constexpr const char* kStepFile = "foot_step.bxon";

FootStepPrinter& FootStepPrinter::GetInstance(void)
{
    static FootStepPrinter s_Instance;

    return s_Instance;
}

void FootStepPrinter::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kParamPack);
    }
}

const FootStepPackage* FootStepPrinter::GetPackage(void) const noexcept
{
    const auto* const pFile =
        m_Files && m_Files->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(kStepFile))) : nullptr;
    const auto* const pPackage = pFile != nullptr ? pFile->GetPayload<FootStepPackage>() : nullptr;

    if (pPackage == nullptr || pPackage->m_SetCount < 0)
    {
        return nullptr;
    }

    const capgras::ByteRange Bytes(pFile->GetHeader().data(), pFile->GetHeader().size());

    return Bytes.ContainsArray(pPackage->m_Sets.Get(), static_cast<uint32_t>(pPackage->m_SetCount)) ? pPackage : nullptr;
}

void FootStepPrinter::EndMap(void) noexcept
{
    for (const FootStamp& Stamp : m_Stamps)
    {
        SnowEffectMan::GetInstance().Stop(Stamp.m_Effect, true);
    }

    m_Stamps.clear();
    m_Pools.clear();
    m_bIsMapRunning = false;
}

void FootStepPrinter::Finalize(void) noexcept
{
    m_Stamps.clear();
    m_Pools.clear();
    m_Files.Reset();
}

void FootStepPrinter::OnEffect(uint32_t Number, const CMatrix& Place)
{
    static constexpr uint32_t kPoolEffect = 379;

    const FootStepPackage* const pPackage = m_bIsMapRunning && Number == kPoolEffect ? GetPackage() : nullptr;

    if (pPackage != nullptr && m_Pools.size() < kLimit)
    {
        GroundBlood New;
        New.m_Place = Place.GetColumn(tp::K_MATH::kTranslationColumn);
        New.m_SecondsLeft = pPackage->m_PoolSeconds;
        New.m_Radius = pPackage->m_FirstRadius;
        m_Pools.push_back(New);
    }
}

void FootStepPrinter::OnDecal(uint32_t Decal, int32_t Kind, const CVector& Place, float Seconds, float Delay, bool IsSmall)
{
    static constexpr int32_t kBloodyKinds[] = { 7, 12, 6 }; // two of the lists in actor_decal_setting.bxon, put together
    static constexpr float kSmall = 0.6f;

    const FootStepPackage* const pPackage = m_bIsMapRunning ? GetPackage() : nullptr;
    const bool IsBloody = std::ranges::find(kBloodyKinds, Kind) != std::end(kBloodyKinds);

    if (pPackage != nullptr && IsBloody && m_Pools.size() < kLimit)
    {
        GroundBlood New;
        New.m_Decal = Decal;
        New.m_Place = Place;
        New.m_SecondsLeft = Seconds;
        New.m_Radius = pPackage->m_PaintedRadius * (IsSmall ? kSmall : 1.0f);
        New.m_Delay = Delay;
        New.m_bIsSmall = IsSmall;
        m_Pools.push_back(New);
    }
}

void FootStepPrinter::Print(ActorActionBody& Actor, const FootPrint& Which, const CVector& Forward, const CollisionHit& Ground,
                            float Seconds)
{
    static constexpr float kOverGround = 0.01f; // 0x140AD78E0

    if (m_Stamps.size() >= kLimit)
    {
        return;
    }

    // The bone's third axis goes to the side, so the print looks along what stands on it and on the ground.
    const CVector& Up = Ground.m_Normal;
    const CVector Ahead = { Up.m_Y * Forward.m_Z - Up.m_Z * Forward.m_Y, Up.m_Z * Forward.m_X - Up.m_X * Forward.m_Z,
                            Up.m_X * Forward.m_Y - Up.m_Y * Forward.m_X };
    CMatrix Place = StandOn(Up, Ahead);
    const CVector Offset = tp::K_MATH::Transform(Place, { Which.m_Offset[0], Which.m_Offset[1], Which.m_Offset[2] });
    Place.SetColumn(tp::K_MATH::kTranslationColumn, Ground.m_Point + Up * kOverGround + Offset);

    const tp::effect_lib::CEffectHandle Effect = Actor.GetEffects().StartAt(Which.m_Look, Place);

    if (SnowEffectMan::GetInstance().IsPlaying(Effect))
    {
        m_Stamps.push_back({ Effect, Seconds });
    }
}

void FootStepPrinter::TakeStep(ActorActionBody& Actor, Foot& Which, const CVector& Forward, const CollisionHit& Ground,
                               const char* SetName)
{
    static constexpr float kFootLength = 0.26f;
    static constexpr int32_t kStepsOfSmallPool = 2; // 0x1412FE21C

    const FootStepPackage* const pPackage = GetPackage();

    if (pPackage == nullptr || !Ground.m_bHit)
    {
        return;
    }

    const GroundMaterial Material = GroundMaterials::ToMaterial(Ground.m_Material);
    Which.m_Material = Ground.m_Material;

    if (Material == GroundMaterial::Water)
    {
        Which.m_State = Foot::State::Wet;
        Which.m_StepsLeft = pPackage->m_Steps;

        return;
    }

    const auto Pool = std::ranges::find_if(m_Pools,
                                           [&Ground](const GroundBlood& Next) {
                                               return tp::K_MATH::GetLength(Next.m_Place - Ground.m_Point) <= Next.m_Radius + kFootLength;
                                           });
    const bool IsInPool = Pool != m_Pools.end();

    if (IsInPool)
    {
        const bool WasBloody = Which.m_State == Foot::State::Bloody;
        Which.m_State = Foot::State::Bloody;
        Which.m_StepsLeft = Pool->m_bIsSmall ? kStepsOfSmallPool : pPackage->m_Steps;

        if (!WasBloody)
        {
            return;
        }
    }
    else if (Material == GroundMaterial::Snow && Which.m_State != Foot::State::Bloody)
    {
        Which.m_State = Foot::State::Wet;
        Which.m_StepsLeft = pPackage->m_Steps;
    }

    const FootStepPackage::Set* const pSets = pPackage->m_Sets.Get();
    const uint32_t Hash = SetName != nullptr ? tp::fnd::HashTextPtr(SetName).GetHash() : 0;
    const auto* const pSet = std::find_if(pSets, pSets + pPackage->m_SetCount,
                                          [Hash](const FootStepPackage::Set& Next) { return Next.m_Name.m_Hash == Hash; });

    if (SetName == nullptr || *SetName == '\0' || pSet == pSets + pPackage->m_SetCount)
    {
        return;
    }

    const size_t Index = static_cast<size_t>(Material);
    Print(Actor, pSet->m_Plain[Index], Forward, Ground, pPackage->m_PrintSeconds);

    if (Which.m_State == Foot::State::Clean)
    {
        return;
    }

    if (Which.m_State == Foot::State::Bloody && !IsInPool)
    {
        Print(Actor, pSet->m_Bloody[Index], Forward, Ground, pPackage->m_PrintSeconds);
    }
    else if (Which.m_State == Foot::State::Wet && Material != GroundMaterial::Snow)
    {
        Print(Actor, pSet->m_Wet[Index], Forward, Ground, pPackage->m_PrintSeconds);
    }

    if (--Which.m_StepsLeft <= 0)
    {
        Which.m_State = Foot::State::Clean;
    }
}

void FootStepPrinter::Update(float Seconds)
{
    static constexpr float kLeastSeconds = 0.1f; // 0x140D4F044

    const FootStepPackage* const pPackage = GetPackage();

    if (pPackage == nullptr)
    {
        return;
    }

    std::erase_if(m_Stamps,
                  [Seconds](FootStamp& Stamp)
                  {
                      Stamp.m_SecondsLeft -= Seconds;

                      if (Stamp.m_SecondsLeft <= 0.0f)
                      {
                          SnowEffectMan::GetInstance().Stop(Stamp.m_Effect, false);
                      }

                      return Stamp.m_SecondsLeft <= 0.0f || !SnowEffectMan::GetInstance().IsPlaying(Stamp.m_Effect);
                  });

    const float GrowSeconds = std::max(pPackage->m_GrowSeconds, kLeastSeconds);

    for (GroundBlood& Pool : m_Pools)
    {
        if (Pool.m_Delay > 0.0f)
        {
            Pool.m_Delay -= Seconds;
            continue;
        }

        Pool.m_SecondsLeft -= Seconds;

        if (Pool.m_Decal == 0)
        {
            Pool.m_Age += Seconds;
            const float Part = std::min(Pool.m_Age, GrowSeconds) / GrowSeconds;
            Pool.m_Radius = pPackage->m_FirstRadius + (pPackage->m_LastRadius - pPackage->m_FirstRadius) * Part;
        }
    }

    const auto IsOver = [](const GroundBlood& Pool)
    { return Pool.m_SecondsLeft <= 0.0f || (Pool.m_Decal != 0 && !AppDecalManager::GetInstance().Has(Pool.m_Decal)); };
    std::erase_if(m_Pools, IsOver);
}

} // namespace snow
