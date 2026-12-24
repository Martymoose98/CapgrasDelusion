#include "libtp/movie/MovieReaderWin.h"

#include <algorithm>
#include <cstring>
#include <utility>

#include <Windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include "capgras/Log.h"

using Microsoft::WRL::ComPtr;

namespace tp::movie
{

/** @brief What stands before the film. */
struct MarcHeader
{
    char m_Magic[4]; // "MARC"
    uint32_t m_Version;
    uint32_t m_HeaderSize;
    uint32_t m_Unknown0C; // 0
    uint64_t m_FileSize;  // of the film
};

static_assert(sizeof(MarcHeader) == 24);

/** @brief A part of a file as a stream that Media Foundation can read. Only what it asks for is there. */
class FilePartStream final
    : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IStream, ISequentialStream>
{
public:
    ~FilePartStream(void) override
    {
        if (m_hFile != INVALID_HANDLE_VALUE)
        {
            CloseHandle(m_hFile);
        }
    }

    /** @brief False when there is no such file, or something else in it. */
    bool Open(const std::filesystem::path& Path)
    {
        static constexpr char kMagic[4] = { 'M', 'A', 'R', 'C' };

        m_hFile = CreateFileW(Path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);

        MarcHeader Header = {};
        DWORD Count = 0;

        if (m_hFile == INVALID_HANDLE_VALUE || !ReadFile(m_hFile, &Header, sizeof(Header), &Count, nullptr) || Count != sizeof(Header) ||
            memcmp(Header.m_Magic, kMagic, sizeof(kMagic)) != 0)
        {
            return false;
        }

        m_Start = Header.m_HeaderSize;
        m_Size = Header.m_FileSize;

        return true;
    }

    STDMETHODIMP Read(void* pTarget, ULONG Size, ULONG* pCount) override
    {
        const auto Wanted = static_cast<ULONG>(std::min<uint64_t>(Size, m_Size - std::min(m_Position, m_Size)));
        const uint64_t From = m_Start + m_Position;
        OVERLAPPED Place = {};
        Place.Offset = static_cast<DWORD>(From);
        Place.OffsetHigh = static_cast<DWORD>(From >> 32);
        DWORD Count = 0;

        if (Wanted != 0 && !ReadFile(m_hFile, pTarget, Wanted, &Count, &Place))
        {
            return HRESULT_FROM_WIN32(GetLastError());
        }

        m_Position += Count;

        if (pCount != nullptr)
        {
            *pCount = Count;
        }

        return Count == Size ? S_OK : S_FALSE;
    }

    STDMETHODIMP Seek(LARGE_INTEGER Way, DWORD Origin, ULARGE_INTEGER* pPlace) override
    {
        const uint64_t From = Origin == STREAM_SEEK_CUR ? m_Position : Origin == STREAM_SEEK_END ? m_Size : 0;
        m_Position = From + static_cast<uint64_t>(Way.QuadPart);

        if (pPlace != nullptr)
        {
            pPlace->QuadPart = m_Position;
        }

        return S_OK;
    }

    STDMETHODIMP Stat(STATSTG* pAbout, DWORD) override
    {
        *pAbout = {};
        pAbout->type = STGTY_STREAM;
        pAbout->cbSize.QuadPart = m_Size;
        pAbout->grfMode = STGM_READ;

        return S_OK;
    }

    STDMETHODIMP Write(const void*, ULONG, ULONG*) override { return E_NOTIMPL; }
    STDMETHODIMP SetSize(ULARGE_INTEGER) override { return E_NOTIMPL; }
    STDMETHODIMP CopyTo(IStream*, ULARGE_INTEGER, ULARGE_INTEGER*, ULARGE_INTEGER*) override { return E_NOTIMPL; }
    STDMETHODIMP Commit(DWORD) override { return S_OK; }
    STDMETHODIMP Revert(void) override { return E_NOTIMPL; }
    STDMETHODIMP LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    STDMETHODIMP UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    STDMETHODIMP Clone(IStream**) override { return E_NOTIMPL; }

private:
    HANDLE m_hFile = INVALID_HANDLE_VALUE;
    uint64_t m_Start = 0;
    uint64_t m_Size = 0;
    uint64_t m_Position = 0;
};

// ---- Outside the thread -----------------------------------------------------------------------------------------------------------------

void MovieReaderWin::Open(const std::filesystem::path& Path)
{
    Close();
    m_Thread = std::thread(&MovieReaderWin::Run, this, Path);
}

void MovieReaderWin::Close(void)
{
    if (m_Thread.joinable())
    {
        {
            const std::scoped_lock Guard(m_Lock);
            m_bShallEnd = true;
        }

        m_Changed.notify_all();
        m_Thread.join();
    }

    m_Pictures.clear();
    m_Empty.clear();
    m_Width = 0;
    m_Height = 0;
    m_bHasFirst = false;
    m_bIsOver = false;
    m_bHasFailed = false;
    m_bShallEnd = false;
}

bool MovieReaderWin::IsReady(void) const
{
    const std::scoped_lock Guard(m_Lock);

    return m_bHasFirst || m_bIsOver;
}

bool MovieReaderWin::HasFailed(void) const
{
    const std::scoped_lock Guard(m_Lock);

    return m_bHasFailed;
}

std::unique_ptr<MovieReaderWin::Picture> MovieReaderWin::Take(double Seconds)
{
    std::unique_ptr<Picture> Found;

    {
        const std::scoped_lock Guard(m_Lock);

        while (!m_Pictures.empty() && m_Pictures.front()->m_Seconds <= Seconds)
        {
            if (Found)
            {
                m_Empty.push_back(std::move(Found));
            }

            Found = std::move(m_Pictures.front());
            m_Pictures.pop_front();
        }
    }

    m_Changed.notify_all();

    return Found;
}

void MovieReaderWin::Return(std::unique_ptr<Picture> Used)
{
    const std::scoped_lock Guard(m_Lock);
    m_Empty.push_back(std::move(Used));
}

bool MovieReaderWin::IsAtEnd(void) const
{
    const std::scoped_lock Guard(m_Lock);

    return m_bIsOver && m_Pictures.empty();
}

// ---- The thread -------------------------------------------------------------------------------------------------------------------------

bool MovieReaderWin::Add(std::unique_ptr<Picture> New)
{
    std::unique_lock Guard(m_Lock);
    m_Changed.wait(Guard, [this](void) { return m_bShallEnd || m_Pictures.size() < kPicturesAhead; });

    if (m_bShallEnd)
    {
        return false;
    }

    m_Pictures.push_back(std::move(New));
    m_bHasFirst = true;

    return true;
}

std::unique_ptr<MovieReaderWin::Picture> MovieReaderWin::TakeEmpty(void)
{
    const std::scoped_lock Guard(m_Lock);

    if (m_Empty.empty())
    {
        return std::make_unique<Picture>();
    }

    std::unique_ptr<Picture> Found = std::move(m_Empty.back());
    m_Empty.pop_back();

    return Found;
}

/** @brief A reader that gives the first film of the stream in 32 bits a pixel, or null. */
static ComPtr<IMFSourceReader> MakeReader(IStream& Stream)
{
    static constexpr DWORD kAll = static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS);
    static constexpr DWORD kFilm = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);

    ComPtr<IMFByteStream> Bytes;
    ComPtr<IMFAttributes> About;
    ComPtr<IMFAttributes> Wishes;
    ComPtr<IMFSourceReader> Reader;
    ComPtr<IMFMediaType> Type;

    const bool IsMade = SUCCEEDED(MFCreateMFByteStreamOnStream(&Stream, &Bytes)) && SUCCEEDED(Bytes.As(&About)) &&
                        SUCCEEDED(About->SetString(MF_BYTESTREAM_CONTENT_TYPE, L"video/x-ms-wmv")) &&
                        SUCCEEDED(MFCreateAttributes(&Wishes, 1)) &&
                        SUCCEEDED(Wishes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE)) &&
                        SUCCEEDED(MFCreateSourceReaderFromByteStream(Bytes.Get(), Wishes.Get(), &Reader)) &&
                        SUCCEEDED(Reader->SetStreamSelection(kAll, FALSE)) && SUCCEEDED(Reader->SetStreamSelection(kFilm, TRUE)) &&
                        SUCCEEDED(MFCreateMediaType(&Type)) && SUCCEEDED(Type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video)) &&
                        SUCCEEDED(Type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32)) &&
                        SUCCEEDED(Reader->SetCurrentMediaType(kFilm, nullptr, Type.Get()));

    return IsMade ? Reader : nullptr;
}

/** @brief The rows of a picture, one below the other whichever way they lie in memory. */
static bool CopyPixels(IMFSample& Sample, uint32_t Width, uint32_t Height, bool IsUpsideDown, std::vector<uint8_t>& Pixels)
{
    static constexpr uint8_t kOpaque = 0xFF;

    const size_t RowSize = static_cast<size_t>(Width) * MovieReaderWin::kBytesPerPixel;
    ComPtr<IMFMediaBuffer> Buffer;
    BYTE* pSource = nullptr;
    DWORD Size = 0;

    if (FAILED(Sample.ConvertToContiguousBuffer(&Buffer)) || FAILED(Buffer->Lock(&pSource, nullptr, &Size)))
    {
        return false;
    }

    const bool IsWhole = Size >= RowSize * Height;
    Pixels.resize(RowSize * Height);

    for (uint32_t Row = 0; IsWhole && Row < Height; ++Row)
    {
        const uint32_t From = IsUpsideDown ? Height - 1 - Row : Row;
        memcpy(Pixels.data() + Row * RowSize, pSource + From * RowSize, RowSize);
    }

    // The fourth byte is nothing to Media Foundation, and 0; to who draws it, it says how solid the picture is.
    for (size_t Alpha = MovieReaderWin::kBytesPerPixel - 1; IsWhole && Alpha < Pixels.size(); Alpha += MovieReaderWin::kBytesPerPixel)
    {
        Pixels[Alpha] = kOpaque;
    }

    Buffer->Unlock();

    return IsWhole;
}

void MovieReaderWin::Run(const std::filesystem::path Path)
{
    static constexpr double kTicksPerSecond = 1e7; // Media Foundation's
    static constexpr DWORD kFilm = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);

    const HRESULT Apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool HasFoundation = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
    bool IsRight = false;

    {
        const auto Stream = Microsoft::WRL::Make<FilePartStream>();
        const ComPtr<IMFSourceReader> Reader = HasFoundation && Stream->Open(Path) ? MakeReader(*Stream.Get()) : nullptr;
        ComPtr<IMFMediaType> Type;
        UINT32 Width = 0;
        UINT32 Height = 0;

        if (Reader && SUCCEEDED(Reader->GetCurrentMediaType(kFilm, &Type)) &&
            SUCCEEDED(MFGetAttributeSize(Type.Get(), MF_MT_FRAME_SIZE, &Width, &Height)))
        {
            const bool IsUpsideDown = static_cast<int32_t>(MFGetAttributeUINT32(Type.Get(), MF_MT_DEFAULT_STRIDE, 0)) < 0;
            m_Width = Width; // before the first picture is there nobody asks
            m_Height = Height;
            IsRight = true;

            for (;;)
            {
                DWORD Flags = 0;
                LONGLONG Ticks = 0;
                ComPtr<IMFSample> Sample;
                IsRight = SUCCEEDED(Reader->ReadSample(kFilm, 0, nullptr, &Flags, &Ticks, &Sample)) &&
                          (Flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)) == 0;

                if (!IsRight || (Flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0)
                {
                    break;
                }

                if (!Sample)
                {
                    continue;
                }

                std::unique_ptr<Picture> New = TakeEmpty();
                New->m_Seconds = static_cast<double>(Ticks) / kTicksPerSecond;
                IsRight = CopyPixels(*Sample.Get(), Width, Height, IsUpsideDown, New->m_Pixels);

                if (!IsRight || !Add(std::move(New)))
                {
                    break;
                }
            }
        }
    }

    if (!IsRight)
    {
        capgras::Log("the film %s cannot be read", Path.filename().string().c_str());
    }

    {
        const std::scoped_lock Guard(m_Lock);
        m_bIsOver = true;
        m_bHasFailed = !IsRight;
    }

    if (HasFoundation)
    {
        MFShutdown();
    }

    if (SUCCEEDED(Apartment))
    {
        CoUninitialize();
    }
}

} // namespace tp::movie
