#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <d3d11_1.h>

#include "libtp/rhi/PipelineState.h"
#include "libtp/rhi/Resources.h"

namespace tp::rhi
{

/**
 * @brief Holds what the shaders of a draw or dispatch ask for against what Direct3D has bound, and keeps what is missing. The shaders are
 * the game's own, so whatever they read and nobody gives them is something of the renderer's that is not built. Ours.
 *
 * It works on the thread that replays, right before each draw, and slows it down.
 */
class BindingAudit
{
public:
    enum class Kind : uint32_t
    {
        Texture,        // or a buffer that is read like one
        Sampler,        // Direct3D has one of its own then: linear, clamped
        Constants,      // a whole constant buffer
        ShortConstants, // it is there, but smaller than the shader's
        ZeroConstant,   // a number, vector or matrix that the shader uses and that is 0
        Output,
        VertexStream,
        Count,
    };

    /** @brief One name that shaders ask for in one named range of the frame. */
    struct Input
    {
        std::wstring m_Pass;
        Kind m_Kind = Kind::Texture;
        std::string m_Name;              // "texShadow0", "SystemCbScene.gTime"
        uint64_t m_WantedCount = 0;      // draws whose shaders have it
        uint64_t m_MissingCount = 0;     // of them, those without it
        std::set<std::string> m_Shaders; // that went without
    };

    /** @brief The innermost named range counts (CommandList::BeginEvent). */
    void BeginEvent(const wchar_t* Name) { m_Passes.emplace_back(Name); }
    void EndEvent(void);

    /** @brief A constant buffer is about to be bound: where its numbers can be looked up. */
    void NoteConstants(const Buffer& Source, uint32_t Version) { m_Constants[Source.GetBuffer()] = { &Source, Version }; }

    /** @brief The next draw has nothing in this slot for its vertices. */
    void NoteEmptySlot(uint32_t Slot) { m_EmptySlots.push_back(Slot); }

    /** @brief Everything is bound for a draw with this pipeline, or for a dispatch. */
    void Check(ID3D11DeviceContext& Context, const PipelineState& State);

    /**
     * @brief What some draw went without; of the constants only those that were 0 in every draw. In the order of passes, kinds and names.
     */
    std::vector<Input> GetMissing(void) const;

    /** @brief How many draws and dispatches there were. */
    uint64_t GetCheckedCount(void) const noexcept { return m_CheckedCount; }

private:
    /** @brief What one shader of a pipeline has at a register. */
    struct Want
    {
        Input* m_pInput = nullptr;
        const std::string* m_pShader = nullptr;
        StageMask m_Stage = StageMask_Vertex;
        uint32_t m_Register = 0;
        uint32_t m_Offset = 0; // of a constant
        uint32_t m_Size = 0;   // of a constant or of a whole buffer
    };

    struct Plan
    {
        RefPtr<PipelineState> m_State; // which must not go: another could get its address
        std::vector<Want> m_Wants;
        std::vector<Input*> m_Streams; // by slot
        std::string m_VertexShader;
    };

    struct Constants
    {
        const Buffer* m_pBuffer = nullptr;
        uint32_t m_Version = 0;
    };

    Input& Find(Kind What, const std::string& Name);
    Plan& FindPlan(const PipelineState& State);
    void AddShader(Plan& Target, const Shader& Source);
    bool IsMissing(ID3D11DeviceContext& Context, const Want& Wanted) const;
    bool AreConstantsMissing(ID3D11Buffer* Bound, const Want& Wanted) const;

    std::vector<std::wstring> m_Passes; // that are open
    std::map<ID3D11Buffer*, Constants> m_Constants;
    std::vector<uint32_t> m_EmptySlots;
    std::map<std::tuple<std::wstring, Kind, std::string>, Input> m_Inputs;
    std::map<std::pair<std::wstring, const PipelineState*>, Plan> m_Plans;
    uint64_t m_CheckedCount = 0;
};

} // namespace tp::rhi
