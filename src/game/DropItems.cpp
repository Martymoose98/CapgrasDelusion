#include "game/DropItems.h"

#include <algorithm>
#include <array>
#include <span>

#include "capgras/Log.h"
#include "game/ActionTargets.h"
#include "game/ActorPlayable.h"
#include "game/AssetManager.h"
#include "game/CAudioMan.h"
#include "game/CollisionWorld.h"
#include "game/GameDifficult.h"
#include "game/GameProgress.h"
#include "game/GameRandom.h"
#include "game/ItemNotes.h"
#include "game/PlayableManager.h"
#include "game/SnowEffectMan.h"
#include "libtp/fnd/Hash.h"
#include "libtp/res/Kpk.h"
#include "libtp/res/ResFile.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr const char* kPack = "snow/script/__droptable__";
static constexpr const char* kPackage = "__droptable__.pak";
static constexpr const char* kTable = "__droptable__.settbll";
static constexpr const char* kSheet = "item_drop_table";

static constexpr uint32_t kTakenSound = 19; // in 0x140373B10

DropItems& DropItems::GetInstance(void)
{
    static DropItems s_Instance;

    return s_Instance;
}

void DropItems::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kPack);
    }
}

std::optional<int32_t> DropItems::Draw(const ScriptTable& Table, int32_t Row, float Rate)
{
    static constexpr int32_t kPairs = 4;
    static constexpr int32_t kFirstColumn = 1; // the item; behind it its share
    static constexpr float kNeverLess = 0.30000001f; // the share of what is so usual that a high rate does not make it rarer

    struct Choice
    {
        int32_t m_Item;
        float m_Share;
    };

    const int32_t Sheet = Table.FindSheet(kSheet);

    if (Row < 0 || Row >= Table.GetRowCount(Sheet))
    {
        return std::nullopt;
    }

    std::vector<Choice> Choices;
    float Whole = 0.0f;

    for (int32_t Pair = 0; Pair < kPairs; ++Pair)
    {
        const int32_t Column = kFirstColumn + 2 * Pair;

        if (!Table.IsEmpty(Sheet, Row, Column))
        {
            Choices.push_back({ Table.GetInt(Sheet, Row, Column), Table.GetFloat(Sheet, Row, Column + 1) });
            Whole += Choices.back().m_Share;
        }
    }

    // The last one has the first chance. If all of them together are more than sure, only the rare ones gain by the rate.
    const bool IsSure = Whole * Rate > 1.0f;
    const float Dice = GameRandom::GetShare();
    float Sum = 0.0f;

    for (auto Next = Choices.rbegin(); Next != Choices.rend(); ++Next)
    {
        Sum += IsSure && Next->m_Share > kNeverLess ? Next->m_Share : Next->m_Share * Rate;

        if (Sum >= Dice)
        {
            return Next->m_Item;
        }
    }

    return std::nullopt;
}

bool DropItems::Leave(const CActor& Who, int32_t Row, bool IsBody)
{
    static constexpr int32_t kFirstWeapon = 256;

    if (!m_Table.IsValid() && m_Files && m_Files->IsReady())
    {
        const auto* const pFile = dynamic_cast<const tp::res::ResFile*>(m_Files->Find(tp::fnd::HashTextPtr(kPackage)));
        const tp::res::Kpk Parts(pFile != nullptr ? pFile->GetHeader() : std::span<const uint8_t>());
        m_Table = ScriptTable(Parts.GetBytes(Parts.Find(kTable)));
    }

    const std::optional<int32_t> Item = Draw(m_Table, Row, snow::GameDifficult::GetInstance().Get().m_ItemRate);

    if (!Item)
    {
        return false;
    }

    if (*Item >= kFirstWeapon)
    {
        capgras::NotBuilt(0x140372C40, "weapons that somebody leaves");
        return false;
    }

    Thing New;
    New.m_Item = *Item;
    New.m_Place = Who.GetMatrix();

    if (IsBody)
    {
        static constexpr int32_t kSymbol = 8; // of the marker, by which the body knows what it is about, too
        static constexpr float kLeastReach = 1.0f;
        static constexpr float kOfBall = 1.3f;
        static constexpr float kShowsFrom = 2.5f; // times the reach
        static constexpr float kMarkerHeight = 1.5f;
        static constexpr float kAnyHeight = -1.0f;

        // Retail works the reach out for the first body, and all later ones have it, too.
        ActionTarget Target;
        Target.m_Id = ActionTarget::kNoId;
        Target.m_Actor = Who.GetHandle();
        Target.m_Place = Who.GetMatrix();
        Target.m_Reach = std::max(kLeastReach, Who.GetHitBallRadius(0) * kOfBall);
        Target.m_ShowDistance = Target.m_Reach * kShowsFrom;
        Target.m_ReachUp = kAnyHeight;
        Target.m_MarkerHeight = kMarkerHeight;
        Target.m_Symbol = kSymbol;
        Target.m_bStaysAfterUse = true;
        ActionTargets::GetInstance().Add(Target);
        New.m_Body = Who.GetHandle();
    }
    else
    {
        static constexpr float kAbove = 0.1f;
        static constexpr float kDepth = 5.0f;
        static constexpr float kSeconds = 30.0f;
        static constexpr uint32_t kGlowEffect = 345;
        static constexpr uint32_t kSound = 9803;

        const CollisionHit Ground = CollisionWorld::GetInstance().CheckFloor(Who.GetPosition(), kAbove, kDepth);

        if (!Ground.m_bHit)
        {
            return false;
        }

        // Not built: another glow and sound (572 and 9804) for what the table of the items marks (0x1403B65D0).
        New.m_Place.SetColumn(tp::K_MATH::kTranslationColumn, Ground.m_Point);
        New.m_Glow = SnowEffectMan::GetInstance().CreateByNumber(kGlowEffect, New.m_Place);
        New.m_Seconds = kSeconds;
        CAudioMan::GetInstance().PlaySe(kSound, &Ground.m_Point);
    }

    capgras::Log("item %d is left at (%.2f %.2f %.2f)", New.m_Item, Who.GetPosition().m_X, Who.GetPosition().m_Y, Who.GetPosition().m_Z);
    m_Things.push_back(New);

    return true;
}

void DropItems::Use(CActor& Body)
{
    const auto IsIt = [&Body](const Thing& Next) { return CActor::Find(Next.m_Body) == &Body; };
    snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (pPlayer != nullptr && std::any_of(m_Things.begin(), m_Things.end(), IsIt))
    {
        pPlayer->HandleMessage({ ActorMessage::kStripsAnimal, &Body });
    }
}

bool DropItems::GiveToPlayer(const Thing& What) const
{
    snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    const ActorMessage Takes = { ActorMessage::kTakesItem, CActor::Find(What.m_Body), What.m_Item, What.m_Count };

    if (pPlayer == nullptr || pPlayer->HandleMessage(Takes) == 0)
    {
        return false;
    }

    const CVector Place = What.m_Place.GetColumn(tp::K_MATH::kTranslationColumn);
    CAudioMan::GetInstance().PlaySe(kTakenSound, &Place);
    ItemNotes::GetInstance().Show(What.m_Item);
    StopGlow(What);
    capgras::Log("the player takes item %d, and has %d of it", What.m_Item, GameProgress::GetInstance().GetItemCount(What.m_Item));

    return true;
}

bool DropItems::Take(const CActor::Handle& Body)
{
    const CActor* const pBody = CActor::Find(Body);
    const auto Found =
        std::find_if(m_Things.begin(), m_Things.end(), [pBody](const Thing& Next) { return CActor::Find(Next.m_Body) == pBody; });

    if (pBody == nullptr || Found == m_Things.end() || !GiveToPlayer(*Found))
    {
        return false;
    }

    ActionTargets::GetInstance().RemoveOf(Body);
    m_Things.erase(Found);

    return true;
}

void DropItems::Update(float Seconds)
{
    static constexpr float kNear = 1.2f;

    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    std::erase_if(m_Things,
                  [&](Thing& Next)
                  {
                      if (Next.m_Seconds >= 0.0f)
                      {
                          Next.m_Seconds = std::max(Next.m_Seconds - Seconds, 0.0f);

                          if (Next.m_Seconds == 0.0f)
                          {
                              StopGlow(Next);
                              return true;
                          }
                      }

                      const bool LiesThere = Next.m_Body == CActor::Handle();

                      if (!LiesThere)
                      {
                          return CActor::Find(Next.m_Body) == nullptr;
                      }

                      const CVector Way = Next.m_Place.GetColumn(tp::K_MATH::kTranslationColumn) -
                                          (pPlayer != nullptr ? pPlayer->GetPosition() : CVector());

                      return pPlayer != nullptr && tp::K_MATH::GetLength(Way) <= kNear && GiveToPlayer(Next);
                  });
}

std::optional<CVector> DropItems::FindOnGround(const CVector& From) const noexcept
{
    std::optional<CVector> Nearest;

    for (const Thing& Next : m_Things)
    {
        const CVector Place = Next.m_Place.GetColumn(tp::K_MATH::kTranslationColumn);

        if (Next.m_Body == CActor::Handle() && (!Nearest || tp::K_MATH::GetLength(Place - From) < tp::K_MATH::GetLength(*Nearest - From)))
        {
            Nearest = Place;
        }
    }

    return Nearest;
}

void DropItems::StopGlow(const Thing& What) noexcept { SnowEffectMan::GetInstance().Stop(What.m_Glow, false); }

void DropItems::Clear(void) noexcept
{
    for (const Thing& Next : m_Things)
    {
        StopGlow(Next);
    }

    m_Things.clear();
}

void DropItems::Finalize(void) noexcept
{
    Clear();
    m_Table = {};
    m_Files.Reset();
}
