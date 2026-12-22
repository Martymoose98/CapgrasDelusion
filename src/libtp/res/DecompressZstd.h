#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

struct ZSTD_DCtx_s;

namespace tp::res
{

/**
 * @brief Unpacks zstd frames into one buffer of known size. zstd lives in a workspace the caller sizes, so it allocates nothing
 * itself. Class name and virtual destructor are retail's (RTTI, constructor 0x1408EE3C0). Retail also keeps
 * ZSTD_estimateDStreamSize_fromFrame of the first input; nothing read so far uses it, so it is left out.
 */
class DecompressZstd
{
public:
    /** @brief What retail gives every stream (read at 0x1408ED730). It holds zstd's state and a window of 32 KB. */
    static constexpr size_t kWorkspaceSize = 0x40000;

    DecompressZstd(void) = default;
    virtual ~DecompressZstd(void) = default;

    /** @brief The unpacked size the first frame of Source declares, 0 when it has none. 0x1408EE650 (read). */
    static uint64_t GetUnpackedSize(const void* Source, size_t Size) noexcept;

    /** @brief 0x1408EE660 (read). */
    void Allocate(size_t WorkspaceSize);

    /** @brief Starts a stream that fills Size bytes at Destination. 0x1408EE6E0 (read). */
    void Begin(void* Destination, size_t Size) noexcept;

    /** @brief Unpacks Source until it is used up or the destination is full; false on a zstd error. 0x1408EE540 (read). */
    bool Write(const void* Source, size_t Size) noexcept;

    /** @brief Whether the destination is full. 0x1408EE530 (read). */
    bool IsComplete(void) const noexcept { return m_Written == m_DestinationSize; }

private:
    std::unique_ptr<uint8_t[]> m_Workspace;
    size_t m_WorkspaceSize = 0;
    ZSTD_DCtx_s* m_pStream = nullptr;
    size_t m_Written = 0;
    void* m_pDestination = nullptr;
    size_t m_DestinationSize = 0;
};

} // namespace tp::res
