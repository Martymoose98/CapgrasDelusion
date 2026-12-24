#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "game/CAudioMan.h"
#include "game/CCamera.h"
#include "game/CActor.h"
#include "game/PathFile.h"
#include "libtp/effect_lib/CEffectMan.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

class CActorModelBase;

namespace snow
{
class ActorPlayable;
}

/**
 * @brief The short scenes that a script plays in the map itself, such as the coming of the giant in the first one: the camera, the player
 * and others go ways out of a file "CPF" (PathFile). Six of the game's scripts do so, 74 times (measured).
 *
 * Retail has the ways in its PathPointMan (its name is in a marker of the program) at 0x1447C3890, and for the script a ScriptPathItem
 * (RTTI, vtable 0x140BA9600) each; here both are one. Not built: the camera's shake, the blur, and the pad, which no file of the game asks for.
 */
class ScriptPathScenes
{
public:
    static constexpr int32_t kEnemyId = 1001; // 0x1404259C0 (read)

    /** @brief What _StartPathScene says, but for its third value, one of eight lists that the item goes into. 0x140709920 (read). */
    struct StartValues
    {
        int32_t m_File = 0;
        int32_t m_Scene = 0;
        std::function<void(void)> m_OnDone;
        float m_SecondsBeforeEnd = 0.0f; // m_OnDone comes so much earlier
        float m_BlendIn = 0.0f;          // the camera's way there and back, in seconds
        float m_BlendOut = 0.0f;
        bool m_bLoops = false;
    };

    static ScriptPathScenes& GetInstance(void);

    /** @brief _LoadPathScene: before the map is there. */
    void Want(int32_t Number) { m_Files.try_emplace(Number); }

    /** @brief 0x140419F00 (read). A file that is not there is none, in retail too. */
    void LoadFiles(std::string Level);
    bool IsLoading(void) const noexcept;

    /** @brief One of the ways of a file that the script has asked for, or null; good until Clear. 0x14040D960 (read). */
    const PathFile::Way* FindWay(int32_t File, int32_t Way);

    /** @brief At the end of a map. 0x14040D5E0 (read at its caller). */
    void StopAll(void);

    /** @brief With the script that has asked for them. */
    void Clear(void);

    /** @brief False without the file or the scene: nothing happens then, and nobody is called. 0x14041D060 and 0x14040E6E0 (read). */
    bool Start(StartValues Values);

    /** @brief One frame, before that of the actors. 0x14040C950 and 0x140429750 (read). */
    void Update(float Seconds);
    bool IsRunning(void) const noexcept { return !m_Scenes.empty(); }

    /** @brief How fast the game's time goes, but for the camera's: a key of the camera's way says so. 0x144B1D3B4. */
    float GetTimeSpeed(void) const noexcept { return m_TimeSpeed; }

private:
    struct File
    {
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
        PathFile m_Ways;
        bool m_bIsRead = false;
    };

    /** @brief Somebody, or nobody, who goes a way. 320 bytes in retail. */
    struct Walker
    {
        const PathFile::Way* m_pWay = nullptr; // +0x50
        const Walker* m_pTarget = nullptr;     // +0x58
        float m_Speed = 1.0f;                  // +0x70
        PathPlayer m_Player;                   // +0x80; the camera has its own
        CCamera* m_pCameraBefore = nullptr;    // +0xF0
        CActor::Handle m_Actor;                // +0xF8
        std::array<tp::effect_lib::CEffectHandle, CpfKey::kEffects> m_Effects; // +0x100
        std::array<int32_t, CpfKey::kEffects> m_EffectNumbers = {};            // retail asks the effect
        SoundHandle m_Sound;                                                   // +0x110
        int32_t m_SoundNumber = CpfKey::kNothing;                              // retail asks the sound
        bool m_bRuns = false;                                                  // +0x00

        bool IsCamera(void) const noexcept { return m_pWay->m_Header.m_Kind == CpfWay::Kind::Camera; }
        const PathPlayer& GetPlayer(void) const noexcept;
    };

    struct Scene
    {
        StartValues m_Values;
        float m_Speed = 1.0f;
        std::vector<std::unique_ptr<Walker>> m_Walkers; // 12 at most
    };

    void ReadFile(File& Which) const;
    Walker* AddWalker(Scene& To, const PathFile& Ways, int32_t Index);
    void StartWalker(Walker& Who, const StartValues& Values);
    static void BringActor(Walker& Who);

    /** @brief Speed and light of the map, as the camera's key says. The first part of 0x14040C950 (read). */
    void FollowCamera(void);
    void UpdateWalker(Walker& Who, float Seconds) const;
    void MoveActor(Walker& Who, CActorModelBase& Actor, float Seconds) const;
    void BeginMotion(const Walker& Who, CActorModelBase& Actor, const PathFile::Key& Key) const;

    /** @brief What the map's own action does with the player, instead of the motions in the file; null for all other maps. */
    const char* GetPlayersAction(void) const noexcept;

    static void UpdateEffects(Walker& Who, const PathFile::Key* pNew, const tp::K_MATH::CMatrix& Place);
    static void UpdateSound(Walker& Who, const PathFile::Key* pNew, const tp::K_MATH::CVector& Place);
    static void ChangePicture(const PathFile::Key& Key);

    /** @brief 0x14040EA20 (read). @param AtOnce at the end of a map: the effects do not fade, and the enemies go, too. */
    void Stop(Walker& Who, float Seconds, bool AtOnce);
    static float GetSecondsLeft(const Scene& Which) noexcept;

    std::string m_Level; // in small letters
    std::map<int32_t, File> m_Files;
    std::vector<Scene> m_Scenes;
    float m_SceneSpeed = 1.0f; // 0x1432E7940
    float m_TimeSpeed = 1.0f;
};
