#pragma once

#include <cstdint>
#include <vector>

#include "libtp/gx/MeshHead.h"
#include "libtp/res/Resource.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/rhi/Device.h"

namespace tp::gx
{

/** @brief A .rmesh of a loaded PACK, on the GPU. Class name and base from RTTI (vtable 0x140CECA00). */
class ResMesh final : public res::Resource
{
public:
    /** @brief One attribute of a shape's vertices, in a buffer of its own. */
    struct Attribute
    {
        MeshSemantic m_Semantic = MeshSemantic::Position;
        uint32_t m_SemanticIndex = 0;
        rhi::RefPtr<rhi::VertexBufferView> m_View;
    };

    /**
     * @brief A shape's buffers; 96 bytes in retail, which keeps the attributes in a map by {index, semantic} and gives each a view for
     * shaders too (0x1408744F0 and 0x140873DB0, read).
     */
    struct ShapeBuffers
    {
        std::vector<Attribute> m_Attributes;
        rhi::RefPtr<rhi::IndexBufferView> m_Indices;

        /** @brief Null when the vertices have no such attribute. */
        const rhi::VertexBufferView* Find(MeshSemantic Semantic, uint32_t SemanticIndex = 0) const noexcept;
    };

    /** @brief Finds the header and hands the mesh to GxCentral. 0x1408736C0 (read). */
    void Init(void) override;

    /** @brief 0x140873880 (read). */
    void Release(void) override;

    /** @brief Every shape's buffers, made with their contents. 0x140873CA0 with 0x140873DB0 (read). */
    bool CreateBuffers(rhi::Device& Device);

    /** @brief The header, or null for a damaged file. Known after Init. */
    const tpGxMeshHead* GetMeshHead(void) const noexcept { return m_pHead; }

    /** @brief One per shape of the header, in its order; empty for a damaged file. */
    const std::vector<ShapeBuffers>& GetShapes(void) const noexcept { return m_Shapes; }

private:
    bool CreateShape(rhi::Device& Device, const tpGxMeshHead::Shape& Source, ShapeBuffers& Target) const;

    const tpGxMeshHead* m_pHead = nullptr;
    std::vector<ShapeBuffers> m_Shapes;
};

/** @brief The PACK with the mesh: this one or one that it needs, or null. Ours, for models that are put together out of several PACKs. */
const res::ResourcePack* FindMeshPack(const res::ResourcePack& Pack);

} // namespace tp::gx
