#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace tp::movie
{

/**
 * @brief Reads the pictures of a film ahead, on a thread of its own. Class name from RTTI; as retail's it lets Windows' Media Foundation do
 * the work. How it is done here is ours. A file is `MARC`, 24 bytes, and then a film of Windows Media as it is.
 *
 * Sound is no part of it: most of the game's films have none, and for all of them there is an event of Wwise.
 */
class MovieReaderWin
{
public:
    /** @brief One picture, four bytes a pixel: blue, green, red and nothing, the topmost row first. */
    struct Picture
    {
        double m_Seconds = 0.0;
        std::vector<uint8_t> m_Pixels;
    };

    static constexpr uint32_t kBytesPerPixel = 4;

    MovieReaderWin(void) = default;
    ~MovieReaderWin(void) { Close(); }

    MovieReaderWin(const MovieReaderWin&) = delete;
    MovieReaderWin& operator=(const MovieReaderWin&) = delete;

    /** @brief Begins to read. What is wrong with the file is only known later. */
    void Open(const std::filesystem::path& Path);
    void Close(void);

    bool IsOpen(void) const noexcept { return m_Thread.joinable(); }

    /** @brief The first picture is there, or there will be none. */
    bool IsReady(void) const;
    bool HasFailed(void) const;

    /** @brief Known as soon as it is ready. */
    uint32_t GetWidth(void) const noexcept { return m_Width; }
    uint32_t GetHeight(void) const noexcept { return m_Height; }

    /** @brief The last picture whose time has come by then, if there is a new one; those before it are lost. */
    std::unique_ptr<Picture> Take(double Seconds);

    /** @brief A picture that is not needed any more, so that its memory is used again. */
    void Return(std::unique_ptr<Picture> Used);

    /** @brief Nothing comes after what was taken. */
    bool IsAtEnd(void) const;

private:
    static constexpr size_t kPicturesAhead = 8;

    /** @brief The thread. */
    void Run(const std::filesystem::path Path);

    /** @brief Waits for room and puts a picture behind the others. False when it shall end. */
    bool Add(std::unique_ptr<Picture> New);
    std::unique_ptr<Picture> TakeEmpty(void);

    std::thread m_Thread;
    mutable std::mutex m_Lock;
    std::condition_variable m_Changed;
    std::deque<std::unique_ptr<Picture>> m_Pictures; // the next one first
    std::vector<std::unique_ptr<Picture>> m_Empty;
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;
    bool m_bHasFirst = false;
    bool m_bIsOver = false; // the file has no more
    bool m_bHasFailed = false;
    bool m_bShallEnd = false;
};

} // namespace tp::movie
