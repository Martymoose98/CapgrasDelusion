#include "libtp/res/DecompressZstd.h"

#define ZSTD_STATIC_LINKING_ONLY // ZSTD_initStaticDStream
#include <zstd.h>

namespace tp::res
{

uint64_t DecompressZstd::GetUnpackedSize(const void* Source, size_t Size) noexcept
{
    return ZSTD_getDecompressedSize(Source, Size);
}

void DecompressZstd::Allocate(size_t WorkspaceSize)
{
    m_Workspace = std::make_unique<uint8_t[]>(WorkspaceSize);
    m_WorkspaceSize = WorkspaceSize;
}

void DecompressZstd::Begin(void* Destination, size_t Size) noexcept
{
    m_pStream = ZSTD_initStaticDStream(m_Workspace.get(), m_WorkspaceSize);
    m_Written = 0;
    m_pDestination = Destination;
    m_DestinationSize = Size;
}

bool DecompressZstd::Write(const void* Source, size_t Size) noexcept
{
    ZSTD_inBuffer Input = { Source, Size, 0 };

    while (Input.pos < Input.size)
    {
        ZSTD_outBuffer Output = { m_pDestination, m_DestinationSize, m_Written };
        const size_t Result = ZSTD_decompressStream(m_pStream, &Output, &Input);
        m_Written = Output.pos;

        if (ZSTD_isError(Result))
        {
            return false;
        }

        if (IsComplete())
        {
            break;
        }
    }

    return true;
}

} // namespace tp::res
