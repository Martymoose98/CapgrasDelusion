#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

namespace tp::xon
{
class ResXon;
}

namespace snow
{

/** @brief A ball round a large model that the camera should not be in. The names of these three are ours. */
struct CameraDitherShape
{
    float m_Radius;               // +0x00, metres
    tp::fnd::RelPtr<char> m_Bone; // +0x04, where it is; or else
    int32_t m_Part;               // +0x08, a numbered place of the model, or the middle between two;
    int32_t m_OtherPart;          // +0x0C, below 0 for none. Without either it is where the actor is
    float m_Offset[3];            // +0x10, along the axes of the place
};

static_assert(sizeof(CameraDitherShape) == 28);

/** @brief The balls of one model. */
struct CameraDitherModel
{
    uint32_t m_Hash;                              // of the name, by which they are in order
    tp::fnd::RelPtr<char> m_Name;                 // "GMC010"
    float m_Share;                                // +0x08, how much of it is still seen while the camera is in one of them
    int32_t m_ShapeCount;                         // +0x0C
    tp::fnd::RelPtr<CameraDitherShape> m_Shapes;  // +0x10
};

static_assert(sizeof(CameraDitherModel) == 20);

/** @brief The payload of camera_dither_collision.bxon. The type id is the file's. */
struct CameraDitherPackage
{
    static constexpr uint32_t kTypeId = 0x62E29BED;

    float m_More;       // metres, on top of each radius
    float m_InSeconds;  // how long it takes until the model is as faint as that,
    float m_OutSeconds; // and until it is there again
    int32_t m_ModelCount;
    tp::fnd::RelPtr<CameraDitherModel> m_Models;
};

/** @brief Which models have such balls: giants and hands of magic, 31 in all. In retail ActorMan has the file (+0x67C00). */
class CameraDitherFile
{
public:
    static CameraDitherFile& GetInstance(void);

    /** @brief Asks for the file, which stays. */
    void LoadFiles(void);
    void Finalize(void) noexcept { m_File.Reset(); }

    /** @brief Null as long as it is not there. */
    const CameraDitherPackage* Get(void) const noexcept;

    /** @brief By the name of a model, in small letters or in capitals. 0x14015E0A0 (read). Null for one without. */
    const CameraDitherModel* Find(const std::string& Model) const noexcept;

private:
    const tp::xon::ResXon* GetFile(void) const noexcept;

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_File; // param/camera/camera_dither_collision
};

} // namespace snow
