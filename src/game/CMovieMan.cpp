#include "game/CMovieMan.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <utility>

#include "capgras/Log.h"
#include "game/CCaptionText.h"
#include "game/GameProgress.h"
#include "game/ScreenFade.h"
#include "game/ScriptSounds.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxRenderSystem.h"
#include "libtp/xon/ResXon.h"

using tp::fwk::tanda::RenderProcessDefault;
using tp::movie::MovieReaderWin;

static constexpr const char* kFadePack = "param/xon/movie_fade_param";
static constexpr const char* kFadeFile = "movie_fade_param.bxon";

const CMovieMan::Film CMovieMan::kFilms[] = {
    { "MOVIE_EID_2000", "EID_2000_a0142_NIER010", "MA_EID_2000_a0142" },
    { "MOVIE_EID_4430", "EID_4430_a0090_NIER020", "MA_EID_4430_a0090" },
    { "MOVIE_EID_6000_a", "EID_6000_a0130_NIER020", "MA_EID_6000_a0130_A" },
    { "MOVIE_EID_6000_b", "", "MA_EID_6000_a0130_B" },
    { "MOVIE_EID_6000", "EID_6000_a0130_NIER020", "MA_EID_6000_a0130" },
    { "MOVIE_EID_9400_memory", "EID_9400_memory", "MA_EID_9400_memory" },
    { "MOVIE_EID_9400_ending", "EID_9400_a0270", "MA_EID_9400_a0270" },
    { "MOVIE_ATRACT_REPLICANT", "TITLE_NIER_PS3JP", "MA_ATTRACT_REPLICANT" },
    { "MOVIE_ATRACT_GESTALT", "TITLE_NIER_360JP", "MA_ATTRACT_GESTALT" },
};

CMovieMan& CMovieMan::GetInstance(void)
{
    static CMovieMan s_Instance;

    return s_Instance;
}

// ---- What belongs to it -----------------------------------------------------------------------------------------------------------------

/** @brief A scene has another sound with the music of NieR:Automata, and one when a flag of the story is on. In 0x1403D4F60 (read). */
std::string CMovieMan::GetSoundName(void) const
{
    static constexpr size_t kWithTwoEndings = 1;
    static constexpr size_t kFirstOfTitle = 7;
    static constexpr int32_t kFlagOfOther = 918; // bit 22 of the word at +0x570 of the save

    const auto Number = static_cast<size_t>(m_pFilm - kFilms);
    const std::string Name = m_pFilm->m_pSound;

    if (Number >= kFirstOfTitle)
    {
        return Name;
    }

    if (Number == kWithTwoEndings && GameProgress::GetInstance().IsFlagOn(GameProgress::Set::Game, kFlagOfOther))
    {
        return Name + "_B";
    }

    return Name + (ScriptSounds::GetInstance().HasOtherMusic() ? "_T" : "_R");
}

const MovieFade* CMovieMan::FindFade(void) const noexcept
{
    const auto* const pFile = m_FadeFile && m_FadeFile->IsReady()
                                  ? dynamic_cast<const tp::xon::ResXon*>(m_FadeFile->Find(tp::fnd::HashTextPtr(kFadeFile)))
                                  : nullptr;
    const auto* const pTable = pFile != nullptr ? pFile->GetPayload<MovieFadeTable>() : nullptr;

    if (pTable == nullptr || m_pFilm == nullptr)
    {
        return nullptr;
    }

    const MovieFade* const pRows = pTable->m_Rows.Get();
    const MovieFade* const pEnd = pRows + pTable->m_Count;
    const MovieFade* const pFound =
        std::find_if(pRows, pEnd, [this](const MovieFade& Row) { return strcmp(Row.m_Name.Get(), m_pFilm->m_pName) == 0; });

    return pFound != pEnd ? pFound : nullptr;
}

/** @brief The picture goes under a colour, if there is to be one. */
void CMovieMan::Cover(MovieFade::Colour Colour, float Seconds)
{
    if (Colour != MovieFade::Colour::None)
    {
        const ScreenFade::Colour Which = Colour == MovieFade::Colour::White ? ScreenFade::Colour::White : ScreenFade::Colour::Black;
        ScreenFade::GetInstance().HidePicture(Which, Seconds);
    }
}

// ---- Its steps --------------------------------------------------------------------------------------------------------------------------

bool CMovieMan::Load(const char* pName)
{
    Stop();

    const Film* const pFound =
        std::find_if(std::begin(kFilms), std::end(kFilms), [pName](const Film& One) { return strcmp(One.m_pName, pName) == 0; });

    if (pFound == std::end(kFilms))
    {
        capgras::Log("there is no film %s", pName);
        return false;
    }

    m_pFilm = pFound;
    m_Reader.Open(m_Folder + pName + ".arc");

    if (!m_FadeFile)
    {
        m_FadeFile = tp::fwk::ResourceManager::GetInstance().Load(kFadePack);
    }

    return true;
}

bool CMovieMan::IsReady(void) const
{
    return m_pFilm == nullptr || (m_Reader.IsReady() && !(m_FadeFile && m_FadeFile->IsLoading()));
}

void CMovieMan::Play(void)
{
    if (m_pFilm == nullptr || m_Reader.HasFailed())
    {
        return;
    }

    m_Seconds = 0.0;
    m_bIsPlaying = true;
    m_bIsSkipped = false;
    m_New = m_Reader.Take(m_Seconds);
    m_Sound = CAudioMan::GetInstance().PlayScene(GetSoundName().c_str(), 1.0f, 0.0f);

    ScriptCaptions& Captions = ScriptCaptions::GetInstance();
    Captions.GetBoard().Open(false);
    Captions.StartScene(m_pFilm->m_pCaptions);

    if (const MovieFade* const pFade = FindFade(); pFade != nullptr && pFade->m_In != MovieFade::Colour::None)
    {
        const bool IsWhite = pFade->m_In == MovieFade::Colour::White;
        ScreenFade::GetInstance().ShowPicture(IsWhite ? ScreenFade::Colour::White : ScreenFade::Colour::Black, pFade->m_InSeconds);
    }

    capgras::Log("the film %s: %u x %u, with %s", m_pFilm->m_pName, m_Reader.GetWidth(), m_Reader.GetHeight(), GetSoundName().c_str());
}

void CMovieMan::Skip(void)
{
    static constexpr float kSoundSeconds = 1.0f; // 0x1406EEFBE

    if (!m_bIsPlaying || std::exchange(m_bIsSkipped, true))
    {
        return;
    }

    CAudioMan::GetInstance().Stop(m_Sound, kSoundSeconds);
    ScriptCaptions::GetInstance().CloseAll();

    if (const MovieFade* const pFade = FindFade())
    {
        Cover(pFade->m_Skip, pFade->m_SkipSeconds);
    }
}

void CMovieMan::CoverPicture(void)
{
    if (const MovieFade* const pFade = m_bIsPlaying ? FindFade() : nullptr)
    {
        Cover(pFade->m_Out, pFade->m_OutSeconds);
    }
}

bool CMovieMan::IsCovered(void) const noexcept
{
    const MovieFade* const pFade = m_bIsPlaying ? FindFade() : nullptr;

    if (pFade == nullptr || (m_bIsSkipped ? pFade->m_Skip : pFade->m_Out) == MovieFade::Colour::None)
    {
        return true;
    }

    return ScreenFade::GetInstance().GetCover() >= 1.0f && ScreenFade::GetInstance().IsDone();
}

void CMovieMan::Stop(void)
{
    if (m_bIsPlaying)
    {
        CAudioMan::GetInstance().Stop(m_Sound, 0.0f);
        ScriptCaptions::GetInstance().CloseAll();
        ScriptCaptions::GetInstance().GetBoard().Close(false);
    }

    m_Reader.Close();
    m_New.reset();
    m_Sound = {};
    m_pFilm = nullptr;
    m_bIsPlaying = false;
    m_bHasPicture = false;
}

void CMovieMan::Update(float DeltaSeconds)
{
    static constexpr double kFarthestApart = 0.1; // seconds between the two clocks

    if (!m_bIsPlaying)
    {
        return;
    }

    const double Before = m_Seconds;
    m_Seconds += DeltaSeconds;

    if (const double Heard = CAudioMan::GetInstance().GetPosition(m_Sound); Heard > 0.0 && std::abs(Heard - m_Seconds) > kFarthestApart)
    {
        m_Seconds = std::max(Heard, Before); // it never goes back
    }

    if (std::unique_ptr<MovieReaderWin::Picture> Next = m_Reader.Take(m_Seconds))
    {
        if (m_New)
        {
            m_Reader.Return(std::move(m_New));
        }

        m_New = std::move(Next);
    }

    ScriptCaptions::GetInstance().UpdateScene(static_cast<float>(m_Seconds - Before));
}

// ---- Its picture ------------------------------------------------------------------------------------------------------------------------

/** @brief libtp's number for the pixels that Media Foundation gives, whose values are those of a screen. */
static tp::rhi::Format FindPixelFormat(void) noexcept
{
    static constexpr uint32_t kFormatsAtMost = 256;

    for (uint32_t Number = 1; Number < kFormatsAtMost; ++Number)
    {
        if (GetDxgiFormat(static_cast<tp::rhi::Format>(Number)) == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB)
        {
            return static_cast<tp::rhi::Format>(Number);
        }
    }

    return tp::rhi::Format::Unknown;
}

bool CMovieMan::CreateTextures(void)
{
    if (m_Texture && m_Texture->GetDesc().m_Width == m_Reader.GetWidth() && m_Texture->GetDesc().m_Height == m_Reader.GetHeight())
    {
        return true;
    }

    tp::rhi::Device& Device = tp::gx::GxRenderSystem::GetInstance().GetDevice();
    tp::rhi::TextureDesc About;
    About.m_Width = m_Reader.GetWidth();
    About.m_Height = m_Reader.GetHeight();
    About.m_Format = FindPixelFormat();
    m_Texture = Device.CreateTexture("movie", About);
    m_View = m_Texture ? Device.CreateTextureView(*m_Texture) : tp::rhi::RefPtr<tp::rhi::TextureView>();
    About.m_Usage = tp::rhi::TextureUsage::Upload;
    About.m_Flags = 0;

    for (tp::rhi::RefPtr<tp::rhi::Texture>& Upload : m_Uploads)
    {
        Upload = Device.CreateTexture("movie_upload", About);
    }

    return m_View && std::ranges::all_of(m_Uploads, [](const auto& Upload) { return static_cast<bool>(Upload); });
}

void CMovieMan::RecordUploads(tp::rhi::CommandList& Commands)
{
    if (!m_New || !CreateTextures())
    {
        return;
    }

    tp::rhi::Texture& Upload = *m_Uploads[std::exchange(m_NextUpload, (m_NextUpload + 1) % kUploads)];
    const uint64_t RowPitch = Upload.GetSubresourceLayout(0).m_RowPitch;
    const size_t RowSize = static_cast<size_t>(m_Reader.GetWidth()) * MovieReaderWin::kBytesPerPixel;
    uint8_t* const pTarget = Upload.Map();

    for (uint32_t Row = 0; Row < m_Reader.GetHeight(); ++Row)
    {
        memcpy(pTarget + Row * RowPitch, m_New->m_Pixels.data() + Row * RowSize, RowSize);
    }

    Upload.Unmap();
    Commands.CopyTextureRegion(*m_Texture, 0, Upload, 0);
    m_Reader.Return(std::move(m_New));
    m_bHasPicture = true;
}

RenderProcessDefault::Quad CMovieMan::GetQuad(const tp::tanda::Vector2& Canvas) const noexcept
{
    static constexpr size_t kCorners = 4;

    const auto Width = static_cast<float>(m_Reader.GetWidth());
    const auto Height = static_cast<float>(m_Reader.GetHeight());
    const float Scale = std::min(Canvas.m_X / Width, Canvas.m_Y / Height);
    const float Left = (Canvas.m_X - Width * Scale) / 2.0f;
    const float Top = (Canvas.m_Y - Height * Scale) / 2.0f;

    RenderProcessDefault::Quad Picture = {};
    Picture.m_pTexture = &m_View;

    for (size_t Index = 0; Index < kCorners; ++Index)
    {
        const bool IsRight = (Index & 1) != 0;
        const bool IsBottom = (Index & 2) != 0;

        RenderProcessDefault::Vertex& Corner = Picture.m_Corners[Index];
        Corner.m_Position[0] = IsRight ? Canvas.m_X - Left : Left;
        Corner.m_Position[1] = IsBottom ? Canvas.m_Y - Top : Top;
        Corner.m_TexCoord[0] = IsRight ? 1.0f : 0.0f;
        Corner.m_TexCoord[1] = IsBottom ? 1.0f : 0.0f;
        std::fill(std::begin(Corner.m_Color), std::end(Corner.m_Color), 1.0f);
    }

    return Picture;
}

void CMovieMan::Finalize(void)
{
    Stop();
    m_FadeFile.Reset();
    m_View.Reset();
    m_Texture.Reset();
    m_Uploads = {};
}
