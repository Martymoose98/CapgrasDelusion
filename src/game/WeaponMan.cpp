#include "game/WeaponMan.h"

#include <algorithm>
#include <string>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "game/GameProgress.h"
#include "game/PlayableManager.h"
#include "libtp/gx/GxRenderSystem.h"
#include "libtp/xon/ResXon.h"

using snow::WeaponKind;
using snow::WeaponSpec;
using tp::K_MATH::CMatrix;

static constexpr const char* kParamPack = "param/xon/weapon_param"; // 0x14122D3F8
static constexpr const char* kSpecFile = "weapon_spec.bxon";        // 0x14122D400
static constexpr const char* kSwingFile = "weapon_swing_app.bxon";
static constexpr const char* kModelFolder = "snow/weapon/";

std::span<const WeaponSpec> snow::WeaponSpecPackage::Get(std::span<const uint8_t> File) const noexcept
{
    const capgras::ByteRange Bytes(File.data(), File.size());

    if (m_Count <= 0 || !Bytes.ContainsArray(m_Weapons.Get(), static_cast<uint32_t>(m_Count)))
    {
        return {};
    }

    const std::span<const WeaponSpec> Weapons(m_Weapons.Get(), static_cast<size_t>(m_Count));
    const auto HasModel = [&Bytes](const WeaponSpec& Weapon)
    { return Weapon.m_Model.Get() != nullptr && Bytes.ContainsText(Weapon.m_Model.Get()); };

    return std::all_of(Weapons.begin(), Weapons.end(), HasModel) ? Weapons : std::span<const WeaponSpec>();
}

WeaponMan& WeaponMan::GetInstance(void)
{
    static WeaponMan s_Instance;

    return s_Instance;
}

void WeaponMan::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kParamPack);
    }
}

size_t snow::WeaponSwingPackage::FindLevel(float Share) const noexcept
{
    size_t Level = 0;

    while (Level + 1 < kLevels && m_Shares[Level + 1] <= Share)
    {
        ++Level;
    }

    return Level;
}

const snow::WeaponStrength* WeaponMan::FindChosenStrength(void) const noexcept
{
    const WeaponSpec* const pSpec = FindSpec(GetCarried());

    if (pSpec == nullptr || pSpec->m_Number < 0 || static_cast<size_t>(pSpec->m_Number) >= GameSaveData::kWeaponCount)
    {
        return nullptr;
    }

    return pSpec->GetStrength(GameProgress::GetInstance().GetData().m_WeaponLevels[pSpec->m_Number]);
}

int32_t WeaponMan::GetLevel(int32_t Weapon) noexcept
{
    if (Weapon < 0 || static_cast<size_t>(Weapon) >= GameSaveData::kWeaponCount)
    {
        return 0;
    }

    return std::max<int32_t>(GameProgress::GetInstance().GetData().m_WeaponLevels[Weapon], 0);
}

size_t WeaponMan::GetSwingLevel(int32_t Power, int32_t Weight) const noexcept
{
    const auto* const pFile =
        m_Files && m_Files->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(kSwingFile))) : nullptr;
    const auto* const pPackage = pFile != nullptr ? pFile->GetPayload<snow::WeaponSwingPackage>() : nullptr;

    return pPackage != nullptr && Weight > 0 ? pPackage->FindLevel(static_cast<float>(Power) / static_cast<float>(Weight)) : 0;
}

const WeaponSpec* WeaponMan::FindSpec(int32_t Weapon) const noexcept
{
    const auto* const pFile =
        m_Files && m_Files->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(kSpecFile))) : nullptr;
    const auto* const pPackage = pFile != nullptr ? pFile->GetPayload<snow::WeaponSpecPackage>() : nullptr;

    if (pPackage == nullptr)
    {
        return nullptr;
    }

    const std::span<const WeaponSpec> Weapons = pPackage->Get(pFile->GetHeader());
    const auto Found = std::find_if(Weapons.begin(), Weapons.end(), [Weapon](const WeaponSpec& Next) { return Next.m_Number == Weapon; });

    return Found != Weapons.end() ? &*Found : nullptr;
}

std::optional<ItemRecord> WeaponMan::FindThing(int32_t Item) const
{
    static constexpr uint32_t kWeaponFlag = 0x80; // one of those that there is one of

    if (const ItemRecord* const pRecord = CItemDatabase::GetInstance().Find(Item))
    {
        return *pRecord;
    }

    const int32_t Weapon = GetWeaponOfItem(Item);
    const snow::WeaponSpec* const pSpec = Weapon >= 0 ? FindSpec(Weapon) : nullptr;

    if (pSpec == nullptr)
    {
        return std::nullopt;
    }

    ItemRecord Made = {};
    Made.m_Number = Item;
    Made.m_Flags = kWeaponFlag;
    Made.m_NameText = pSpec->m_NameText;
    Made.m_DescriptionText = pSpec->m_DescriptionTexts[GetLevelOfItem(Item)];
    Made.m_SellPrice = pSpec->m_SellPrice;
    Made.m_BuyPrice = pSpec->m_BuyPrice;

    return Made;
}

int32_t WeaponMan::GetWeaponOfItem(int32_t Item) noexcept
{
    const int32_t Number = Item - kFirstItem;

    return GetLevelOfItem(Item) >= 0 && Number % kItemsPerLevel < static_cast<int32_t>(GameSaveData::kWeaponCount) ? Number % kItemsPerLevel
                                                                                                                   : -1;
}

int32_t WeaponMan::GetLevelOfItem(int32_t Item) noexcept
{
    const int32_t Number = Item - kFirstItem;

    return Number >= 0 && Number < static_cast<int32_t>(WeaponSpec::kLevels) * kItemsPerLevel ? Number / kItemsPerLevel : -1;
}

int32_t WeaponMan::GetChosen(void) noexcept
{
    const GameSaveData& Data = GameProgress::GetInstance().GetData();

    return Data.m_bIsKaineStory == 1 ? kKaineWeapon : Data.m_Weapon;
}

void WeaponMan::Choose(int32_t Weapon)
{
    static constexpr size_t kBoysPlace = 3;

    GameSaveData& Data = GameProgress::GetInstance().GetData();
    const WeaponSpec* const pSpec = FindSpec(Weapon);

    if (Weapon < 0 || static_cast<size_t>(Weapon) >= GameSaveData::kWeaponCount)
    {
        return;
    }

    // 0x140407500: whatever kind the first Nier has, it stands for the sword and in a place of its own.
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    const bool IsBoy = pPlayer != nullptr && pPlayer->GetPlayerNumber() == snow::PlayerSeed::kBoy;
    const size_t Place = IsBoy ? kBoysPlace : pSpec != nullptr ? static_cast<size_t>(pSpec->m_Kind) : 0;

    Data.m_Weapon = Data.m_bIsKaineStory == 1 ? kKaineWeapon : Weapon;
    Data.m_WeaponsOfKinds[Place] = Weapon;
    Data.m_WeaponsOfKinds[0] = IsBoy ? Weapon : Data.m_WeaponsOfKinds[0];
    Data.m_WeaponLevels[Weapon] = std::max(Data.m_WeaponLevels[Weapon], int8_t{ 0 });

    Ask(GetChosen());
}

/** @brief The model of a weapon at its level: "sword010" of the second level is "sword011". 0x1403C09B0 and 0x1403C0CB0 (read). */
void WeaponMan::Ask(int32_t Weapon)
{
    const WeaponSpec* const pSpec = FindSpec(Weapon);
    const GameSaveData& Data = GameProgress::GetInstance().GetData();

    if (pSpec == nullptr || static_cast<size_t>(pSpec->m_Kind) >= m_Slots.size())
    {
        return;
    }

    const int32_t Level = std::max<int32_t>(Data.m_WeaponLevels[Weapon], 0);
    Slot& Mine = m_Slots[static_cast<size_t>(pSpec->m_Kind)];

    if (Mine.m_Pack && Mine.m_Weapon == Weapon && Mine.m_Level == Level)
    {
        return;
    }

    std::string Name = pSpec->m_Model.Get();

    if (Name.empty())
    {
        return;
    }

    Name.back() = static_cast<char>('0' + Level);
    Mine.m_Weapon = Weapon;
    Mine.m_Level = Level;
    Mine.m_Pack = AssetManager::GetInstance().Load(AssetManager::Owner::Always, (kModelFolder + Name).c_str());
    Mine.m_bIsNew = true;
}

void WeaponMan::Load(void)
{
    if (m_Only)
    {
        Ask(*m_Only);
        return;
    }

    const GameSaveData& Data = GameProgress::GetInstance().GetData();

    for (const int32_t Weapon : Data.m_WeaponsOfKinds)
    {
        if (Weapon >= 0 && Weapon != GetChosen())
        {
            Ask(Weapon);
        }
    }

    Choose(GetChosen());
}

bool WeaponMan::IsLoading(void) const noexcept
{
    return std::any_of(m_Slots.begin(), m_Slots.end(), [](const Slot& Next) { return Next.m_Pack && Next.m_Pack->IsLoading(); });
}

/** @brief 0x1403C0580 (read), at the start of a map. Here also in the middle of one, when a model has arrived. */
void WeaponMan::SetModels(void)
{
    for (Slot& Next : m_Slots)
    {
        if (!Next.m_bIsNew || !Next.m_Pack || Next.m_Pack->IsLoading())
        {
            continue;
        }

        Next.m_bIsNew = false;

        // The last picture may still be drawn with the old model.
        if (Next.m_Actor && tp::gx::GxRenderSystem::GetInstance().HasDevice())
        {
            tp::gx::GxRenderSystem::GetInstance().GetDevice().WaitIdle();
        }

        Next.m_Actor = std::make_unique<CActorWeapon>();

        if (!Next.m_Actor->SetModel(Next.m_Pack))
        {
            capgras::Log("%s: there is no such weapon", Next.m_Pack->GetName().GetText());
            Next.m_Actor.reset();
            continue;
        }

        Next.m_Actor->OnModelSet();
        Next.m_Actor->GetPhysics().RequestReset(true);
    }
}

CActorWeapon* WeaponMan::GetCurrent(void) noexcept
{
    const WeaponSpec* const pSpec = FindSpec(GetCarried());

    return pSpec != nullptr && static_cast<size_t>(pSpec->m_Kind) < m_Slots.size()
               ? m_Slots[static_cast<size_t>(pSpec->m_Kind)].m_Actor.get()
               : nullptr;
}

void WeaponMan::Place(const CMatrix& Matrix, bool IsShown) noexcept
{
    const CActorWeapon* const pCurrent = GetCurrent();

    for (const Slot& Next : m_Slots)
    {
        if (Next.m_Actor)
        {
            Next.m_Actor->SetMatrix(Matrix);
            Next.m_Actor->SetShown(IsShown && Next.m_Actor.get() == pCurrent);
        }
    }
}

void WeaponMan::RequestReset(bool AtRest) noexcept
{
    CActorWeapon* const pCurrent = GetCurrent();

    if (pCurrent == nullptr)
    {
        return;
    }

    pCurrent->GetPhysics().RequestReset(false);

    if (AtRest)
    {
        pCurrent->GetPhysics().RequestRest();
    }
}

void WeaponMan::PrepareExecute(float Seconds)
{
    SetModels();

    for (const Slot& Next : m_Slots)
    {
        if (Next.m_Actor)
        {
            Next.m_Actor->PrepareExecute(Seconds);
        }
    }
}

void WeaponMan::Execute(float Seconds)
{
    for (const Slot& Next : m_Slots)
    {
        if (Next.m_Actor)
        {
            Next.m_Actor->Execute(Seconds);
        }
    }
}

void WeaponMan::UpdateModel(float Seconds, float Dither)
{
    for (const Slot& Next : m_Slots)
    {
        if (Next.m_Actor)
        {
            Next.m_Actor->UpdateModel(Seconds);
            Next.m_Actor->AddDither(Dither);
            Next.m_Actor->LastUpdate(Seconds);
        }
    }
}

void WeaponMan::Draw(void)
{
    if (CActorWeapon* const pCurrent = GetCurrent(); pCurrent != nullptr && pCurrent->IsShown())
    {
        pCurrent->Draw();
    }
}

void WeaponMan::Unload(void) noexcept { m_Slots = {}; }

void WeaponMan::Finalize(void) noexcept
{
    Unload();
    m_Files = {};
}
