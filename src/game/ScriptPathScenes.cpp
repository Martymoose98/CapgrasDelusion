#include "game/ScriptPathScenes.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <memory>
#include <span>

#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "game/ScriptActors.h"
#include "libtp/fnd/Text.h"
#include "libtp/math/KMath.h"
#include "libtp/res/ResFile.h"
#include "libtp/res/ResourcePack.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

// ---- the file: as far as it is needed here, measured in the one of the first map -----------------------------------------

struct PathSceneHeader
{
    static constexpr char kMagic[4] = { 'C', 'P', 'F', 2 };

    char m_Magic[4];
    uint32_t m_NodeCount; // the place of each node in the file follows the header
    uint32_t m_Models;
};

struct PathSceneNode
{
    uint32_t m_Unknown00[9];
    int32_t m_Enemy; // its number in the sheet "enemy" of the map; below 0 for anything else. In 0x14040C5F0 (read)
    char m_Model[64];
    uint32_t m_KeyCount;
};

static_assert(sizeof(PathSceneNode) == 0x6C);

struct PathSceneKey
{
    float m_Axes[3][3]; // rows
    CVector m_Position;
    uint32_t m_Unknown30[32];
};

static_assert(sizeof(PathSceneKey) == 0xB0);

template <typename T>
static bool ReadAt(std::span<const uint8_t> Bytes, size_t Offset, T& Value) noexcept
{
    if (Offset > Bytes.size() || sizeof(T) > Bytes.size() - Offset)
    {
        return false;
    }

    memcpy(&Value, Bytes.data() + Offset, sizeof(T));

    return true;
}

/** @brief Puts the enemies of a scene where its last picture has them. */
static void PutEnemies(std::span<const uint8_t> Bytes)
{
    static constexpr int kForwardAxis = 2;
    PathSceneHeader Header = {};

    if (!ReadAt(Bytes, 0, Header) || memcmp(Header.m_Magic, PathSceneHeader::kMagic, sizeof(Header.m_Magic)) != 0 ||
        Header.m_NodeCount > Bytes.size() / sizeof(uint32_t))
    {
        return;
    }

    for (uint32_t Index = 0; Index < Header.m_NodeCount; ++Index)
    {
        uint32_t Offset = 0;
        PathSceneNode Node = {};
        PathSceneKey Last = {};

        const bool IsNode = ReadAt(Bytes, sizeof(Header) + size_t{ Index } * sizeof(uint32_t), Offset) && ReadAt(Bytes, Offset, Node);

        if (!IsNode || Node.m_Enemy < 0 || Node.m_Model[0] == '\0' || Node.m_KeyCount == 0 ||
            !ReadAt(Bytes, Offset + sizeof(Node) + (size_t{ Node.m_KeyCount } - 1) * sizeof(PathSceneKey), Last))
        {
            continue;
        }

        CMatrix Place = tp::K_MATH::MakeRotationY(std::atan2(Last.m_Axes[0][kForwardAxis], Last.m_Axes[2][kForwardAxis]));
        Place.SetColumn(tp::K_MATH::kTranslationColumn, Last.m_Position);
        ScriptActors::GetInstance().Put(ScriptActors::Kind::Enemy, Node.m_Enemy, ScriptPathScenes::kEnemyId, Place);
        capgras::Log("a scene along a path leaves enemy %d at (%.2f %.2f %.2f)", Node.m_Enemy, Last.m_Position.m_X, Last.m_Position.m_Y,
                     Last.m_Position.m_Z);
    }
}

// ---- scenes ------------------------------------------------------------------------------------------------------------

ScriptPathScenes& ScriptPathScenes::GetInstance(void)
{
    static ScriptPathScenes s_Instance;

    return s_Instance;
}

void ScriptPathScenes::LoadFiles(std::string Level)
{
    static constexpr int32_t kNameLength = 256;

    std::transform(Level.begin(), Level.end(), Level.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    for (auto& [Number, Pack] : m_Files)
    {
        const tp::fnd::TextFormat<kNameLength> Name("snow/path/%s_path%03d_scrl", Level.c_str(), Number);
        Pack = AssetManager::GetInstance().Load(AssetManager::Owner::Script, Name.Get());
    }
}

bool ScriptPathScenes::IsLoading(void) const noexcept
{
    return std::any_of(m_Files.begin(), m_Files.end(), [](const auto& Asked) { return Asked.second && Asked.second->IsLoading(); });
}

bool ScriptPathScenes::Start(int32_t Number, const std::function<void(void)>& OnDone)
{
    const auto Found = m_Files.find(Number);

    if (Found == m_Files.end() || !Found->second || !Found->second->IsReady())
    {
        capgras::Log("the level has no scene %d along a path", Number);
        return false;
    }

    capgras::NotBuilt(0x14040E6E0, "scenes along a path: they are over at once, and their enemies are there");

    for (const std::unique_ptr<tp::res::Resource>& File : Found->second->GetResources())
    {
        if (const auto* const pFile = dynamic_cast<const tp::res::ResFile*>(File.get()))
        {
            PutEnemies(pFile->GetHeader());
        }
    }

    if (OnDone)
    {
        OnDone();
    }

    return true;
}
