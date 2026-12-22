#include "libtp/gx/ResShader.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "libtp/gx/GxRenderSystem.h"

namespace tp::gx
{

/**
 * @brief The start of a .shbin file. Behind it come pairs of texts, each ended by a 0: the name of a texture and that of the sampler which
 * reads it. 0x1407A42B0 (read); the names are ours.
 */
struct ShaderFileHeader
{
    char m_Magic[4]; // "TPSB"
    int32_t m_PairCount;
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

/** @brief The stages in the order in which Direct3D numbers them. */
static constexpr uint32_t kStageOfProgramType[] = {
    rhi::StageMask_Pixel, rhi::StageMask_Vertex, rhi::StageMask_Geometry,
    rhi::StageMask_Hull,  rhi::StageMask_Domain, rhi::StageMask_Compute,
};

/** @brief Which stage the bytecode is for; 0 for a damaged file. */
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

                return Type < std::size(kStageOfProgramType) ? kStageOfProgramType[Type] : 0;
            }
        }
    }

    return 0;
}

/** @brief The pairs behind the header; what does not end inside the file is left out. */
static rhi::Shader::SamplerNames ReadSamplerNames(std::span<const uint8_t> File, int32_t PairCount)
{
    const char* const End = reinterpret_cast<const char*>(File.data() + File.size());
    const char* Next = reinterpret_cast<const char*>(File.data() + sizeof(ShaderFileHeader));
    rhi::Shader::SamplerNames Names;

    const auto ReadText = [&Next, End](std::string& Text)
    {
        const char* const Stop = std::find(Next, End, '\0');
        Text.assign(Next, Stop);
        Next = Stop != End ? Stop + 1 : End;

        return Stop != End;
    };

    for (std::pair<std::string, std::string> Pair; PairCount > 0 && ReadText(Pair.first) && ReadText(Pair.second); --PairCount)
    {
        Names.push_back(Pair);
    }

    return Names;
}

std::span<const uint8_t> ResShader::GetBytecode(void) const noexcept
{
    const std::span<const uint8_t> File = GetHeader();
    const capgras::ByteRange Bytes(File.data(), File.size());
    const auto* Header = reinterpret_cast<const ShaderFileHeader*>(File.data());

    if (!Bytes.Contains(Header, sizeof(ShaderFileHeader)) || memcmp(Header->m_Magic, kShaderFileMagic, sizeof(kShaderFileMagic)) != 0)
    {
        return {};
    }

    const auto* Dxbc = reinterpret_cast<const DxbcHeader*>(File.data() + Header->m_BytecodeOffset);
    const bool IsWhole = Bytes.Contains(Dxbc, sizeof(DxbcHeader)) && memcmp(Dxbc->m_Magic, kDxbcMagic, sizeof(kDxbcMagic)) == 0 &&
                         Dxbc->m_Size >= sizeof(DxbcHeader) && Bytes.Contains(Dxbc, Dxbc->m_Size);

    return IsWhole ? std::span(reinterpret_cast<const uint8_t*>(Dxbc), Dxbc->m_Size) : std::span<const uint8_t>();
}

const rhi::RefPtr<rhi::Shader>& ResShader::GetShader(void)
{
    if (m_Shader)
    {
        return m_Shader;
    }

    const std::span<const uint8_t> Bytecode = GetBytecode();
    const uint32_t Stage = !Bytecode.empty() ? GetStage(Bytecode) : 0;

    if (Stage != 0)
    {
        const std::span<const uint8_t> File = GetHeader();
        const auto* Header = reinterpret_cast<const ShaderFileHeader*>(File.data());
        m_Shader = GxRenderSystem::GetInstance().GetDevice().CreateShader(static_cast<rhi::StageMask>(Stage), Bytecode,
                                                                          ReadSamplerNames(File, Header->m_PairCount));

        if (m_Shader)
        {
            m_Shader->SetName(GetName());
        }
    }
    else
    {
        capgras::Log("%s: no shader in it", GetName());
    }

    return m_Shader;
}

} // namespace tp::gx
