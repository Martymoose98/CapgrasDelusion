#include "libtp/gx/ResShader.h"

#include <cstring>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "libtp/gx/GxRenderSystem.h"

namespace tp::gx
{

/** @brief The start of a .shbin file (measured on the files). The names are ours; the rest of its 128 bytes is 0. */
struct ShaderFileHeader
{
    char m_Magic[4]; // "TPSB"
    uint32_t m_Unknown;
    uint32_t m_BytecodeOffset;
};

/** @brief The start of Direct3D's own container, DXBC, up to its table of parts. */
struct DxbcHeader
{
    char m_Magic[4];
    uint8_t m_Checksum[16];
    uint32_t m_Version;
    uint32_t m_Size;
    uint32_t m_PartCount;
};

/** @brief A part of the container; the program's own part starts with its version. */
struct DxbcPart
{
    char m_Name[4];
    uint32_t m_Size;
    uint32_t m_ProgramVersion;
};

static constexpr char kShaderFileMagic[4] = { 'T', 'P', 'S', 'B' };
static constexpr char kDxbcMagic[4] = { 'D', 'X', 'B', 'C' };
static constexpr char kProgramPartNames[][4] = { { 'S', 'H', 'E', 'X' }, { 'S', 'H', 'D', 'R' } };
static constexpr uint32_t kProgramTypeShift = 16; // in the version; below it are the shader model's two numbers
static constexpr uint32_t kProgramTypePixel = 0;
static constexpr uint32_t kProgramTypeVertex = 1;

/** @brief Which stage the bytecode is for; 0 for one that ours has no use for yet or for a damaged file. */
static uint32_t GetStage(std::span<const uint8_t> Bytecode)
{
    const capgras::ByteRange Bytes(Bytecode.data(), Bytecode.size());
    const auto* Header = reinterpret_cast<const DxbcHeader*>(Bytecode.data());
    const auto* Offsets = reinterpret_cast<const uint32_t*>(Header + 1);

    if (!Bytes.ContainsArray(Offsets, Header->m_PartCount))
    {
        return 0;
    }

    for (uint32_t Index = 0; Index < Header->m_PartCount; ++Index)
    {
        const auto* Part = reinterpret_cast<const DxbcPart*>(Bytecode.data() + Offsets[Index]);

        if (!Bytes.Contains(Part, sizeof(DxbcPart)))
        {
            return 0;
        }

        for (const char(&Name)[4] : kProgramPartNames)
        {
            if (memcmp(Part->m_Name, Name, sizeof(Name)) == 0)
            {
                const uint32_t Type = Part->m_ProgramVersion >> kProgramTypeShift;

                return Type == kProgramTypeVertex ? rhi::StageMask_Vertex : Type == kProgramTypePixel ? rhi::StageMask_Pixel : 0;
            }
        }
    }

    return 0;
}

const rhi::RefPtr<rhi::Shader>& ResShader::GetShader(void)
{
    if (m_Shader)
    {
        return m_Shader;
    }

    const std::span<const uint8_t> File = GetHeader();
    const capgras::ByteRange Bytes(File.data(), File.size());
    const auto* Header = reinterpret_cast<const ShaderFileHeader*>(File.data());
    std::span<const uint8_t> Bytecode;

    if (Bytes.Contains(Header, sizeof(ShaderFileHeader)) && memcmp(Header->m_Magic, kShaderFileMagic, sizeof(kShaderFileMagic)) == 0)
    {
        const auto* Dxbc = reinterpret_cast<const DxbcHeader*>(File.data() + Header->m_BytecodeOffset);

        if (Bytes.Contains(Dxbc, sizeof(DxbcHeader)) && memcmp(Dxbc->m_Magic, kDxbcMagic, sizeof(kDxbcMagic)) == 0 &&
            Dxbc->m_Size >= sizeof(DxbcHeader) && Bytes.Contains(Dxbc, Dxbc->m_Size))
        {
            Bytecode = { reinterpret_cast<const uint8_t*>(Dxbc), Dxbc->m_Size };
        }
    }

    const uint32_t Stage = !Bytecode.empty() ? GetStage(Bytecode) : 0;

    if (Stage != 0)
    {
        m_Shader = GxRenderSystem::GetInstance().GetDevice().CreateShader(static_cast<rhi::StageMask>(Stage), Bytecode);
    }
    else
    {
        capgras::Log("%s: no vertex or pixel shader in it", GetName());
    }

    return m_Shader;
}

} // namespace tp::gx
