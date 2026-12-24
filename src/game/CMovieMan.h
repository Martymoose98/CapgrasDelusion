#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>

#include "game/CAudioMan.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"
#include "libtp/movie/MovieReaderWin.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/Resources.h"

/** @brief How the picture comes and goes round a film. A row of movie_fade_param.bxon; read in 0x1403D4A90, 0x1403D4A30 and 0x1403D5350. */
struct MovieFade
{
    /** @brief The numbers are the file's. */
    enum class Colour : uint8_t
    {
        None = 0, // the picture stays as it is
        White = 1,
        Black = 2,
    };

    tp::fnd::RelPtr<char> m_Name; // of the film
    float m_InSeconds;
    float m_OutSeconds;
    float m_SkipSeconds; // when the player has cut it short
    Colour m_In;
    Colour m_Out;
    Colour m_Skip;
    uint8_t m_Filler;
};

static_assert(sizeof(MovieFade) == 20);

struct MovieFadeTable
{
    static constexpr uint32_t kTypeId = 0xEE94821E; // 0x1406DE090 (read)

    uint32_t m_Count;
    tp::fnd::RelPtr<MovieFade> m_Rows;
};

static_assert(sizeof(MovieFadeTable) == 8);

/**
 * @brief The films of the game: one at a time, with the sound and the captions that belong to it. Class name from RTTI (0x141220418). The
 * steps are those of retail's _PlayMovie (0x1406EEEF0, read): load, play, cover the picture, stop.
 */
class CMovieMan
{
public:
    static CMovieMan& GetInstance(void);

    /** @brief Where the game is installed; its films are in data\movie there. */
    void SetGameFolder(const std::string& GameFolder) { m_Folder = GameFolder + "data/movie/"; }

    /** @brief False for a name that is none of the nine. 0x1403D4F60 (read). */
    bool Load(const char* pName);
    bool IsLoaded(void) const { return m_pFilm != nullptr; }

    /** @brief The first picture is there; also if there will be none. 0x1403D4C40 (read). */
    bool IsReady(void) const;

    /** @brief Its first picture, sound and captions begin, and the picture comes. 0x1403D4C80 and 0x1403D4A90 (read). */
    void Play(void);
    bool IsPlaying(void) const noexcept { return m_bIsPlaying; }
    bool IsAtEnd(void) const { return !m_bIsPlaying || m_Reader.IsAtEnd(); }

    /** @brief The player has seen enough: the picture goes. 0x1403D5350 (read). */
    void Skip(void);
    bool IsSkipped(void) const noexcept { return m_bIsSkipped; }

    /** @brief The film is over: the picture goes, if its row says so. 0x1403D4A30 (read). */
    void CoverPicture(void);

    /** @brief Whether nothing is seen of it any more, or it is not to be covered. 0x1403D4B70 (read). */
    bool IsCovered(void) const noexcept;

    /** @brief 0x1403D5470 (read). */
    void Stop(void);

    /** @brief By the clock of its sound, or without one by that of the game. 0x1403D4990 (read). */
    void Update(float DeltaSeconds);

    /** @brief Whether there is anything to draw. */
    bool HasPicture(void) const noexcept { return m_bIsPlaying && m_View && m_bHasPicture; }

    /** @brief A new picture on its way to the GPU, outside of a pass, and then where to draw it: over all of the canvas. */
    void RecordUploads(tp::rhi::CommandList& Commands);
    tp::fwk::tanda::RenderProcessDefault::Quad GetQuad(const tp::tanda::Vector2& Canvas) const noexcept;

    /** @brief While nothing is drawn any more. */
    void Finalize(void);

private:
    /** @brief What belongs to a film. The tables at 0x141220450, 0x1412204A0 and 0x1412204F0 (measured). */
    struct Film
    {
        const char* m_pName;
        const char* m_pCaptions; // the name of their file, as for a scene
        const char* m_pSound;    // of the event, without its ending
    };

    static constexpr size_t kUploads = 3; // one is written while the GPU may still read the others

    static const Film kFilms[];

    CMovieMan(void) = default;

    std::string GetSoundName(void) const;
    const MovieFade* FindFade(void) const noexcept;
    static void Cover(MovieFade::Colour Colour, float Seconds);
    bool CreateTextures(void);

    std::string m_Folder;
    const Film* m_pFilm = nullptr;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_FadeFile;
    tp::movie::MovieReaderWin m_Reader;
    std::unique_ptr<tp::movie::MovieReaderWin::Picture> m_New; // not on the GPU yet
    SoundHandle m_Sound;
    double m_Seconds = 0.0;
    bool m_bIsPlaying = false;
    bool m_bIsSkipped = false;
    bool m_bHasPicture = false;

    tp::rhi::RefPtr<tp::rhi::Texture> m_Texture;
    tp::rhi::RefPtr<tp::rhi::TextureView> m_View;
    std::array<tp::rhi::RefPtr<tp::rhi::Texture>, kUploads> m_Uploads;
    size_t m_NextUpload = 0;
};
