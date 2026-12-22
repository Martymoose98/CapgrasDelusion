#include "libtp/fs/File.h"

#include "libtp/fnd/Text.h"

namespace tp::fs
{

static constexpr int32_t kMaxPath = 256;

File::~File(void)
{
    Close();
}

bool File::Open(const char* Path) noexcept
{
    fnd::Text<kMaxPath> FullPath;

    if (!FullPath.Format("%s%s", m_pRoot, Path))
    {
        return false;
    }

    Close();

    return fopen_s(&m_pFile, FullPath.Get(), "rb") == 0;
}

void File::Close(void) noexcept
{
    if (m_pFile != nullptr)
    {
        fclose(m_pFile);
        m_pFile = nullptr;
    }
}

int64_t File::GetSize(void) const noexcept
{
    const int64_t Position = _ftelli64(m_pFile);
    _fseeki64(m_pFile, 0, SEEK_END);

    const int64_t Size = _ftelli64(m_pFile);
    _fseeki64(m_pFile, Position, SEEK_SET);

    return Size;
}

bool File::Seek(int64_t Offset) noexcept
{
    return _fseeki64(m_pFile, Offset, SEEK_SET) == 0;
}

size_t File::Read(void* Buffer, size_t Size) noexcept
{
    return fread(Buffer, 1, Size, m_pFile);
}

} // namespace tp::fs
