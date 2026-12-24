#include "game/PlayableManager.h"

#include <algorithm>
#include <cctype>
#include <span>
#include <utility>

#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "game/CPlayerParam.h"
#include "game/WeaponMan.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fwk/ResActionCommand.h"
#include "libtp/xon/ResXon.h"

namespace snow
{

static constexpr const char* kParamPack = "param/xon/player_param"; // 0x1412FDFF0
static constexpr const char* kSeedFile = "player_seed_app.bxon";    // 0x1412FE000
static constexpr const char* kSpecFile = "player_spec_app.bxon";
static constexpr const char* kBookFile = "book_spec_app.bxon";
static constexpr const char* kStatusFile = "status_spec.bxon";
static constexpr const char* kBattleFile = "battle_status_app.bxon";
static constexpr const char* kMagicFile = "magic_spec_app.bxon";
static constexpr const char* kActionFolder = "param/action/";
static constexpr const char* kModelFolder = "snow/chara/";

PlayableManager& PlayableManager::GetInstance(void)
{
    static PlayableManager s_Instance;

    return s_Instance;
}

void PlayableManager::Choose(std::string Name, uint32_t Clothes)
{
    m_Packs.m_Name = std::move(Name);
    m_Packs.m_Clothes = Clothes;
}

void PlayableManager::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kParamPack);
    }
}

template <typename T>
const T* PlayableManager::FindPayload(const char* File, capgras::ByteRange& Bytes) const noexcept
{
    const auto* const pFile =
        m_Files && m_Files->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(File))) : nullptr;

    if (pFile == nullptr)
    {
        return nullptr;
    }

    Bytes = capgras::ByteRange(pFile->GetHeader().data(), pFile->GetHeader().size());

    return pFile->GetPayload<T>();
}

/** @brief A row of a table by its name, or null. */
template <typename Row>
static const Row* FindRow(const Row* pRows, uint32_t Count, const char* Name, const capgras::ByteRange& Bytes) noexcept
{
    if (Name == nullptr || !Bytes.ContainsArray(pRows, Count))
    {
        return nullptr;
    }

    const std::span<const Row> Rows(pRows, Count);
    const uint32_t Hash = tp::fnd::HashText(Name);
    const auto Found = std::find_if(Rows.begin(), Rows.end(), [Hash](const Row& Candidate) { return Candidate.m_Name.m_Hash == Hash; });

    return Found != Rows.end() ? &*Found : nullptr;
}

const PlayerSeed* PlayableManager::FindSeed(const char* Name) const noexcept
{
    capgras::ByteRange Bytes(nullptr, 0);
    const auto* const pPackage = FindPayload<PlayerSeedPackage>(kSeedFile, Bytes);

    return pPackage != nullptr ? FindRow(pPackage->m_Seeds.Get(), pPackage->m_Count, Name, Bytes) : nullptr;
}

const PlayerSetup* PlayableManager::FindSetup(const PlayerSeed& Seed, const PlayerSpecPackage*& pPackage,
                                               capgras::ByteRange& Bytes) const noexcept
{
    pPackage = FindPayload<PlayerSpecPackage>(kSpecFile, Bytes);

    return pPackage != nullptr ? FindRow(pPackage->m_Setups.Get(), pPackage->m_SetupCount, Seed.m_Setup.Get(), Bytes) : nullptr;
}

const RunnerSpec* PlayableManager::FindRunnerSpec(const PlayerSeed& Seed) const noexcept
{
    capgras::ByteRange Bytes(nullptr, 0);
    const PlayerSpecPackage* pPackage = nullptr;
    const PlayerSetup* const pSetup = FindSetup(Seed, pPackage, Bytes);

    return pSetup != nullptr ? FindRow(pPackage->m_Runners.Get(), pPackage->m_RunnerCount, pSetup->m_Runner.Get(), Bytes) : nullptr;
}

const DamageSpec* PlayableManager::FindDamageSpec(const PlayerSeed& Seed) const noexcept
{
    capgras::ByteRange Bytes(nullptr, 0);
    const PlayerSpecPackage* pPackage = nullptr;
    const PlayerSetup* const pSetup = FindSetup(Seed, pPackage, Bytes);

    return pSetup != nullptr ? FindRow(pPackage->m_Damages.Get(), pPackage->m_DamageCount, pSetup->m_Damage.Get(), Bytes) : nullptr;
}

const TargetSpec* PlayableManager::FindTargetSpec(const PlayerSeed& Seed) const noexcept
{
    capgras::ByteRange Bytes(nullptr, 0);
    const PlayerSpecPackage* pPackage = nullptr;
    const PlayerSetup* const pSetup = FindSetup(Seed, pPackage, Bytes);
    const PlayerTargetSpec* const pRow =
        pSetup != nullptr ? FindRow(pPackage->m_Targets.Get(), pPackage->m_TargetCount, pSetup->m_Target.Get(), Bytes) : nullptr;

    return pRow != nullptr ? &pRow->m_Spec : nullptr;
}

const StatusSpec* PlayableManager::FindStatusSpec(const PlayerSeed& Seed) const noexcept
{
    static constexpr uint8_t kWithOwnSpec = 4;

    capgras::ByteRange Bytes(nullptr, 0);
    const auto* const pPackage = FindPayload<StatusSpecPackage>(kStatusFile, Bytes);
    const StatusSpec* const pSpec = pPackage != nullptr ? &pPackage->m_Specs[Seed.m_Number == kWithOwnSpec ? 1 : 0] : nullptr;

    return pSpec != nullptr && Bytes.ContainsArray(pSpec->m_Levels.Get(), pSpec->m_Count) ? pSpec : nullptr;
}

/** @brief The model for the clothes; those that a player does not have look like the first. */
static const char* GetModelName(const PlayerSeed& Seed, uint32_t Clothes) noexcept
{
    const char* const pName = Seed.m_Models[Clothes < PlayerSeed::kClothes ? Clothes : 0].Get();

    return pName != nullptr && *pName != '\0' ? pName : Seed.m_Models[0].Get();
}

const MagicSpecPackage* PlayableManager::FindMagicSpec(void) const noexcept
{
    capgras::ByteRange Bytes(nullptr, 0);

    return FindPayload<MagicSpecPackage>(kMagicFile, Bytes);
}

const PlayerCommonSpec* PlayableManager::FindCommonSpec(void) const noexcept
{
    capgras::ByteRange Bytes(nullptr, 0);
    const auto* const pPackage = FindPayload<PlayerSpecPackage>(kSpecFile, Bytes);

    return pPackage != nullptr ? &pPackage->m_Common : nullptr;
}

const BattleStatusSetting* PlayableManager::FindBattleSetting(void) const noexcept
{
    capgras::ByteRange Bytes(nullptr, 0);

    return FindPayload<BattleStatusSetting>(kBattleFile, Bytes);
}

std::array<const PlayerParts*, 2> PlayableManager::FindParts(const PlayerSeed& Seed, uint32_t Clothes) const noexcept
{
    capgras::ByteRange Bytes(nullptr, 0);
    const auto* const pPackage = FindPayload<PlayerSpecPackage>(kSpecFile, Bytes);
    const PlayerSetup* const pSetup =
        pPackage != nullptr ? FindRow(pPackage->m_Setups.Get(), pPackage->m_SetupCount, Seed.m_Setup.Get(), Bytes) : nullptr;

    if (pSetup == nullptr)
    {
        return {};
    }

    const auto Find = [&](const char* Name) -> const PlayerParts*
    {
        const PlayerParts* const pFound = FindRow(pPackage->m_Parts.Get(), pPackage->m_PartsCount, Name, Bytes);

        return pFound != nullptr && pFound->m_Count > 0 &&
                       Bytes.ContainsArray(pFound->m_Parts.Get(), static_cast<uint32_t>(pFound->m_Count))
                   ? pFound
                   : nullptr;
    };

    const PlayerClothes* const pFirst = pSetup->m_PartsOfClothes.Get();
    const char* const pModel = GetModelName(Seed, Clothes);
    const PlayerParts* pOfClothes = nullptr;

    if (pModel != nullptr && Bytes.ContainsArray(pFirst, pSetup->m_PartsOfClothesCount))
    {
        const std::span<const PlayerClothes> Rows(pFirst, pSetup->m_PartsOfClothesCount);
        const uint32_t Hash = tp::fnd::HashText(pModel);
        const auto Found =
            std::find_if(Rows.begin(), Rows.end(), [Hash](const PlayerClothes& Next) { return Next.m_Model.m_Hash == Hash; });

        pOfClothes = Found != Rows.end() ? Find(Found->m_Row.Get()) : nullptr;
    }

    return { pOfClothes, Find(pSetup->m_Parts.Get()) };
}

const FaceSpec* PlayableManager::FindFace(const PlayerSeed& Seed) const noexcept
{
    capgras::ByteRange Bytes(nullptr, 0);
    const PlayerSpecPackage* pPackage = nullptr;
    const PlayerSetup* const pSetup = FindSetup(Seed, pPackage, Bytes);

    return pSetup != nullptr ? &pSetup->m_Face : nullptr;
}

const char* PlayableManager::FindSoundOfClothes(const PlayerSeed& Seed, uint32_t Clothes) const noexcept
{
    capgras::ByteRange Bytes(nullptr, 0);
    const auto* const pPackage = FindPayload<PlayerSpecPackage>(kSpecFile, Bytes);
    const PlayerSetup* const pSetup =
        pPackage != nullptr ? FindRow(pPackage->m_Setups.Get(), pPackage->m_SetupCount, Seed.m_Setup.Get(), Bytes) : nullptr;

    if (pSetup == nullptr)
    {
        return nullptr;
    }

    const PlayerClothes* const pFirst = pSetup->m_ClothesSounds.Get();
    const char* const pModel = GetModelName(Seed, Clothes);

    if (pModel != nullptr && Bytes.ContainsArray(pFirst, pSetup->m_ClothesSoundCount))
    {
        const std::span<const PlayerClothes> Rows(pFirst, pSetup->m_ClothesSoundCount);
        const auto GetHash = [](const PlayerClothes& Next) { return Next.m_Model.m_Hash; };
        const auto Found = std::ranges::find(Rows, tp::fnd::HashText(pModel), GetHash);

        if (Found != Rows.end())
        {
            return Found->m_Row.Get();
        }
    }

    return pSetup->m_ClothesSound.Get();
}

bool PlayableManager::Packs::IsLoading(void) const noexcept
{
    const auto IsStillLoading = [](const auto& Pack) { return Pack && Pack->IsLoading(); };

    return IsStillLoading(m_Model) || std::ranges::any_of(m_Actions, IsStillLoading);
}

PlayableManager::Packs PlayableManager::LoadPacks(const char* Name, uint32_t Clothes) const
{
    Packs Result = { .m_Name = Name, .m_Clothes = Clothes };
    const PlayerSeed* const pSeed = FindSeed(Name);

    if (pSeed == nullptr || GetModelName(*pSeed, Clothes) == nullptr)
    {
        capgras::Log("nobody is called %s among those who can be played", Name);
        return Result;
    }

    std::string Model = std::string(kModelFolder) + GetModelName(*pSeed, Clothes);
    std::transform(Model.begin(), Model.end(), Model.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });
    Result.m_Model = AssetManager::GetInstance().Load(AssetManager::Owner::Always, Model.c_str());

    for (const tp::fnd::RelPtr<char>& File : std::span(pSeed->m_ActionFiles.Get(), pSeed->m_ActionCount))
    {
        Result.m_Actions.push_back(
            AssetManager::GetInstance().Load(AssetManager::Owner::Always, (std::string(kActionFolder) + File.Get()).c_str()));
    }

    return Result;
}

bool PlayableManager::LoadPlayer(void)
{
    const PlayerSeed* const pSeed = FindSeed(m_Packs.m_Name.c_str());
    m_Packs = LoadPacks(std::string(m_Packs.m_Name).c_str(), m_Packs.m_Clothes);

    if (pSeed == nullptr || !m_Packs.m_Model)
    {
        return false;
    }

    const char* const pBook = pSeed->m_Book.Get();
    m_BookModel = pBook != nullptr && *pBook != '\0'
                      ? AssetManager::GetInstance().Load(AssetManager::Owner::Always, (std::string(kModelFolder) + pBook).c_str())
                      : tp::fnd::SharedHandle<tp::res::ResourcePack>();

    static constexpr const char* kHandModels[] = { "snow/obj/blackhand030", "snow/obj/blackhand020" };

    for (size_t Index = 0; Index < m_HandModels.size(); ++Index)
    {
        m_HandModels[Index] = m_BookModel ? AssetManager::GetInstance().Load(AssetManager::Owner::Always, kHandModels[Index])
                                          : tp::fnd::SharedHandle<tp::res::ResourcePack>();
    }

    return true;
}

bool PlayableManager::IsLoading(void) const noexcept
{
    const auto IsStillLoading = [](const auto& Pack) { return Pack && Pack->IsLoading(); };

    return m_Packs.IsLoading() || IsStillLoading(m_BookModel) || std::ranges::any_of(m_HandModels, IsStillLoading);
}

/** @brief The files of actions in a PACK. */
static void AddActions(ActorPlayable& Player, const tp::fnd::SharedHandle<tp::res::ResourcePack>& Pack)
{
    if (!Pack || !Pack->IsReady())
    {
        return;
    }

    for (const std::unique_ptr<tp::res::Resource>& File : Pack->GetResources())
    {
        if (const auto* const pActions = dynamic_cast<const tp::fwk::ResActionCommand*>(File.get()))
        {
            Player.AddActions(*pActions);
        }
    }
}

/**
 * @brief Deliberate difference from retail: there the player goes on from map to map and gets the numbers once, which fills life and magic
 * up (0x140407A70). Ours is a new actor in each map, and keeps what it had.
 */
static void GiveNumbers(ActorPlayable& Player, const StatusSpec* pSpec, CPlayerParam& Numbers) noexcept
{
    if (Numbers.GetSpec() != pSpec)
    {
        Numbers.SetSpec(pSpec);
    }
    else
    {
        Numbers.SetLevel(Numbers.GetLevel(), false, false);
    }

    Numbers.LevelUp(); // ours: a game that begins at a chapter has the experience, and gets its level here

    Player.SetParameters(&Numbers);
}

std::unique_ptr<ActorPlayable> PlayableManager::MakeActor(const Packs& Files, WeaponMan& Weapons, CPlayerParam& Numbers) const
{
    const PlayerSeed* const pSeed = FindSeed(Files.m_Name.c_str());
    auto Made = std::make_unique<ActorPlayable>();

    if (pSeed == nullptr || !Made->SetModel(Files.m_Model))
    {
        return nullptr;
    }

    if (const RunnerSpec* const pSpec = FindRunnerSpec(*pSeed))
    {
        Made->SetRunnerSpec(*pSpec);
    }
    else
    {
        capgras::Log("no numbers say how %s moves", Files.m_Name.c_str());
    }

    if (const DamageSpec* const pSpec = FindDamageSpec(*pSeed))
    {
        Made->SetDamageSpec(*pSpec);
    }

    Made->SetBelongings(Weapons, Numbers);
    Made->GetTargetFinder().SetSpec(FindTargetSpec(*pSeed));
    Made->SetCommonSpec(FindCommonSpec());
    GiveNumbers(*Made, FindStatusSpec(*pSeed), Numbers);

    for (const auto& Pack : Files.m_Actions)
    {
        AddActions(*Made, Pack);
    }

    const auto [pOfClothes, pCommon] = FindParts(*pSeed, Files.m_Clothes);
    Made->SetParts(pOfClothes, pCommon);
    Made->SetSoundSwitch("costume", FindSoundOfClothes(*pSeed, Files.m_Clothes)); // the two groups: 0x141300330
    Made->SetSoundSwitch("chr", pSeed->m_Voice.Get());
    Made->SetSeed(*pSeed);
    Made->GetFace().Create(FindFace(*pSeed), Made->GetMotionWork());
    Made->SetDashesByItself(m_bDashesByItself);

    return Made;
}

std::unique_ptr<ActorPlayable> PlayableManager::Exchange(std::unique_ptr<ActorPlayable> pOther) noexcept
{
    return std::exchange(m_Player, std::move(pOther));
}

bool PlayableManager::CreatePlayer(void)
{
    const CPlayerParam& Numbers = CPlayerParam::Get(0);
    std::unique_ptr<ActorPlayable> Made = MakeActor(m_Packs, WeaponMan::GetInstance(), CPlayerParam::Get(0));

    if (Made == nullptr)
    {
        return false;
    }

    capgras::Log("the player: level %d, life %d of %d, attack %d, %d against a guard, %d against endurance", Numbers.GetLevel() + 1,
                 Numbers.GetLife(), Numbers.GetMaxLife(), Numbers.GetAttack(), Numbers.GetGuardAttack(), Numbers.GetEnduranceAttack());

    m_Player = std::move(Made);
    CreateBook();

    return true;
}

void PlayableManager::CreateBook(void)
{
    capgras::ByteRange Bytes(nullptr, 0);
    const auto* const pSpec = FindPayload<WhiteBookSpecPackage>(kBookFile, Bytes);
    auto Made = std::make_unique<ActorWhiteBook>();
    m_Book.reset();

    if (!m_BookModel || !Made->SetModel(m_BookModel))
    {
        return;
    }

    if (pSpec != nullptr && Bytes.ContainsArray(pSpec->m_Sets.Get(), pSpec->m_SetCount) &&
        Bytes.ContainsArray(pSpec->m_IdleMotions.Get(), pSpec->m_IdleCount))
    {
        Made->SetSpec(pSpec);
    }

    Made->OnModelSet();
    m_Book = std::move(Made);
}

void PlayableManager::RemovePlayer(void) noexcept
{
    m_Player.reset();
    m_bIgnoresPause = false;
    m_Book.reset();
}

void PlayableManager::Begin(void)
{
    if (m_Player && m_Book)
    {
        m_Book->Follow(*m_Player);
    }
}

void PlayableManager::SetDashesByItself(bool Value) noexcept
{
    m_bDashesByItself = Value;

    if (m_Player)
    {
        m_Player->SetDashesByItself(Value);
    }
}

void PlayableManager::SetInput(const PlayerInput& Input, float Seconds) noexcept
{
    if (m_Player)
    {
        m_Player->SetInput(Input, Seconds);
    }
}

void PlayableManager::Update(float Seconds)
{
    if (m_Player)
    {
        if (!m_Player->IsMovedByScene())
        {
            m_Player->PrepareExecute(Seconds * m_Player->GetSpeed());
            m_Player->Execute(Seconds * m_Player->GetSpeed());
        }

        m_Player->GetWeapons().PrepareExecute(Seconds);
        m_Player->GetWeapons().Execute(Seconds);
    }

    if (m_Player && m_Book)
    {
        m_Book->SetMayIdle(m_Player->IsRelaxed());
        m_Book->SetShootingMode(m_Player->GetShootingMode());
        m_Book->PrepareExecute(Seconds);
        m_Book->Execute(Seconds);
    }
}

void PlayableManager::SetWeaponCarrier(const CActorModelBase* pActor, bool GoesOver) noexcept
{
    m_WeaponCarrier = pActor != nullptr ? pActor->GetHandle() : CActor::Handle();
    m_bWeaponGoesOver = GoesOver;
}

void PlayableManager::PlaceWeapon(void)
{
    const auto* const pCarrier = dynamic_cast<const CActorModelBase*>(CActor::Find(m_WeaponCarrier));
    const CActor& Owner = pCarrier != nullptr ? static_cast<const CActor&>(*pCarrier) : *m_Player;
    const bool IsShown = Owner.IsShown() && m_Player->IsWeaponShown() && m_bShowsWeaponInScene;

    m_Player->GetWeapons().Place(pCarrier != nullptr
                                     ? m_Player->GetWeaponPlaceOn(*pCarrier, m_bHasWeaponInHandInScenes, m_bWeaponGoesOver)
                                     : m_Player->GetWeaponPlace(),
                                 IsShown);
}

void PlayableManager::UpdateModel(float Seconds)
{
    if (m_Player)
    {
        if (m_Player->IsMovedByScene())
        {
            m_Player->UpdateInScene(Seconds);
        }
        else
        {
            m_Player->UpdateModel(Seconds * m_Player->GetSpeed());
            m_Player->LastUpdate(Seconds * m_Player->GetSpeed());
        }

        PlaceWeapon();
        m_Player->GetWeapons().UpdateModel(Seconds, m_Player->IsMovedByScene() ? 1.0f : m_Player->GetDither());
    }

    if (m_Player && m_Book)
    {
        m_Book->UpdateModel(Seconds);
        m_Book->LastUpdate(Seconds);
    }
}

void PlayableManager::Draw(void)
{
    if (m_Player && m_Player->IsShown())
    {
        m_Player->Draw();
    }

    if (m_Player)
    {
        m_Player->GetWeapons().Draw();
    }

    if (m_Book && m_Book->IsShown())
    {
        m_Book->Draw();
    }
}

void PlayableManager::Finalize(void) noexcept
{
    RemovePlayer();
    m_Packs = { .m_Name = m_Packs.m_Name, .m_Clothes = m_Packs.m_Clothes };
    m_BookModel.Reset();
    m_HandModels = {};
    m_Files.Reset();
}

} // namespace snow
