#include "game/CameraDither.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <span>

#include "capgras/ByteRange.h"
#include "game/AssetManager.h"
#include "libtp/fnd/Hash.h"
#include "libtp/xon/ResXon.h"

namespace snow
{

CameraDitherFile& CameraDitherFile::GetInstance(void)
{
    static CameraDitherFile s_Instance;

    return s_Instance;
}

void CameraDitherFile::LoadFiles(void)
{
    if (!m_File)
    {
        m_File = AssetManager::GetInstance().Load(AssetManager::Owner::Always, "param/camera/camera_dither_collision");
    }
}

const tp::xon::ResXon* CameraDitherFile::GetFile(void) const noexcept
{
    return m_File && m_File->IsReady()
               ? dynamic_cast<const tp::xon::ResXon*>(m_File->Find(tp::fnd::HashTextPtr("camera_dither_collision.bxon")))
               : nullptr;
}

const CameraDitherPackage* CameraDitherFile::Get(void) const noexcept
{
    const tp::xon::ResXon* const pFile = GetFile();

    return pFile != nullptr ? pFile->GetPayload<CameraDitherPackage>() : nullptr;
}

const CameraDitherModel* CameraDitherFile::Find(const std::string& Model) const noexcept
{
    const CameraDitherPackage* const pAll = Get();

    if (pAll == nullptr)
    {
        return nullptr;
    }

    const capgras::ByteRange Bytes(GetFile()->GetHeader().data(), GetFile()->GetHeader().size());

    if (!Bytes.ContainsArray(pAll->m_Models.Get(), static_cast<size_t>(pAll->m_ModelCount)))
    {
        return nullptr;
    }

    std::string Capitals = Model;
    std::ranges::transform(Capitals, Capitals.begin(), [](char Letter) { return static_cast<char>(std::toupper(static_cast<uint8_t>(Letter))); });
    const uint32_t Hashes[] = { tp::fnd::HashText(Model.c_str()), tp::fnd::HashText(Capitals.c_str()) };
    const std::span Models(pAll->m_Models.Get(), static_cast<size_t>(pAll->m_ModelCount));
    const auto IsIt = [&Hashes](const CameraDitherModel& Next) { return std::ranges::find(Hashes, Next.m_Hash) != std::end(Hashes); };
    const auto Found = std::ranges::find_if(Models, IsIt);

    const bool IsWhole = Found != Models.end() && Bytes.ContainsArray(Found->m_Shapes.Get(), static_cast<size_t>(Found->m_ShapeCount));

    return IsWhole ? &*Found : nullptr;
}

} // namespace snow
