#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "capgras/ByteRange.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/gx/ResShader.h"
#include "libtp/res/Asset.h"
#include "libtp/xon/Bxon.h"

namespace tp::gx
{

/**
 * @brief All shaders of one pass for one kind of material ("material/program/gbuffer_pass_rs_standard"), as the object in that PACK's .xap.
 * The type name is retail's; which field is which is read in tp::gx::AssetPassProgram's initialisation, 0x1408726E0, and in 0x1408731D0.
 */
struct tpGxPassProgram
{
    static constexpr uint32_t kTypeId = 0x09C6E2AC;

    /** @brief A switch the shaders were compiled with ("TPSVAR_ENABLE_INSTANCING") and the values there are shaders for. */
    struct Variant
    {
        xon::hash_utf8_ptr m_Name;
        int32_t m_Default;
        int32_t m_ValueCount;
        fnd::RelPtr<int32_t> m_Values;

        std::span<const int32_t> GetValues(void) const noexcept { return { m_Values.Get(), static_cast<size_t>(m_ValueCount) }; }
    };

    /** @brief The two shaders for one setting of all switches: the numbers in their files' names. */
    struct Entry
    {
        uint32_t m_Key;
        uint32_t m_VertexShader;
        uint32_t m_PixelShader;
    };

    uint32_t m_TypeId;
    xon::hash_utf8_ptr m_Name;
    int32_t m_VariantCount;
    fnd::RelPtr<Variant> m_Variants;
    int32_t m_EntryCount;
    fnd::RelPtr<Entry> m_Entries; // not in order

    std::span<const Variant> GetVariants(void) const noexcept { return { m_Variants.Get(), static_cast<size_t>(m_VariantCount) }; }
    std::span<const Entry> GetEntries(void) const noexcept { return { m_Entries.Get(), static_cast<size_t>(m_EntryCount) }; }

    /** @brief Whether every table and name lies inside Bytes. Ours. */
    bool IsIntact(const capgras::ByteRange& Bytes) const noexcept;
};

static_assert(sizeof(tpGxPassProgram::Variant) == 20);
static_assert(sizeof(tpGxPassProgram::Entry) == 12);
static_assert(sizeof(tpGxPassProgram) == 0x1C);

/** @brief The values of a pass program's switches, in the program's order. */
using VariantValues = std::vector<int32_t>;

/** @brief A pass program and the shaders in its PACK. Class name from RTTI (vtable 0x140CEC878). */
class AssetPassProgram final : public res::Asset
{
public:
    /** @brief The shaders of one entry. Either may be missing in a damaged PACK. */
    struct Shaders
    {
        rhi::RefPtr<rhi::Shader> m_Vertex;
        rhi::RefPtr<rhi::Shader> m_Pixel;
    };

    /** @brief 0x1408726E0 (read). */
    bool Init(const res::ResourcePack& Pack) override;

    std::span<const tpGxPassProgram::Variant> GetVariants(void) const noexcept { return m_pProgram->GetVariants(); }
    VariantValues GetDefaults(void) const;

    /** @brief Whether the shaders know a switch of this name. 0x140872FC0 (read), which answers its index or -1. */
    bool HasVariant(const char* Name) const noexcept;

    /** @brief A value there are no shaders for becomes the default; an unknown name changes nothing. 0x1408731D0 (read). */
    void SetVariant(VariantValues& Values, const char* Name, int32_t Value) const noexcept;

    /** @brief The same for all values at once. 0x1408730F0 (read). */
    void Correct(VariantValues& Values) const noexcept;

    /** @brief FNV-1a over the values as 32-bit numbers. In 0x14084CC50 (read); measured to give every key of two programs. */
    static uint32_t MakeKey(const VariantValues& Values) noexcept;

    /** @brief Null when there are no shaders for the values. 0x140872F60 (read). */
    const tpGxPassProgram::Entry* FindEntry(const VariantValues& Values) const noexcept;

    /** @brief The entry's shaders, made at their first use. */
    Shaders GetShaders(const tpGxPassProgram::Entry& Entry) const;

    /** @brief The files of the entry's two shaders, the vertices' first; null for one that is not in the PACK. */
    std::array<ResShader*, 2> FindFiles(const tpGxPassProgram::Entry& Entry) const;

    /** @brief The PACK's name without its folder, "gbuffer_pass_rs_standard". */
    const std::string& GetFileName(void) const noexcept { return m_FileName; }

private:
    ResShader* FindFile(const char* Format, uint32_t Number) const;

    const res::ResourcePack* m_pPack = nullptr;
    const tpGxPassProgram* m_pProgram = nullptr;
    std::string m_FileName;                              // of the PACK, without folder and extension
    std::vector<const tpGxPassProgram::Entry*> m_Sorted; // by key; retail has a tree
};

} // namespace tp::gx
