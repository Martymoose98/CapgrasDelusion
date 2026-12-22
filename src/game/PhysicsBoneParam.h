#pragma once

#include <cstdint>
#include <span>

#include "libtp/fnd/RelPtr.h"
#include "libtp/mot/Pbs.h"
#include "libtp/xon/Bxon.h"

namespace snow
{

/** @brief A count and where the records are, as BXON documents have it. The name is ours. */
template <typename Record>
struct ParamList
{
    int32_t m_Count;
    tp::fnd::RelPtr<Record> m_Records;

    std::span<const Record> Get(void) const noexcept
    {
        return { m_Records.Get(), m_Records.Get() != nullptr ? static_cast<size_t>(m_Count) : 0 };
    }
};

/**
 * @brief The payload of param/xon/physics_bone_overwrite: values that take the place of those in the models' own files, by the name of the
 * model (docs/formats/swinging_bones.md). Everything is sorted by the hashes of the names. The type's name and id are retail's, those of
 * the fields ours. Read in 0x14015D300, 0x14015D5D0, 0x14015D920, 0x14015DF20 and 0x14015DC40.
 */
struct physics_bone_param_package
{
    static constexpr uint32_t kTypeId = 0x424CB6C1;
    static constexpr int32_t kShapesPerJoint = 4;

    /** @brief A shape for the older engine's chains. It takes the place of the model's shape with the same number. */
    struct Shape
    {
        enum Kind : uint8_t
        {
            Kind_None = 0,
            Kind_Sphere = 1,
            Kind_Capsule = 2,
            Kind_Box = 3,
        };

        tp::fnd::RelPtr<char> m_Name;
        tp::fnd::RelPtr<char> m_Joint;
        tp::fnd::RelPtr<char> m_OtherJoint;
        float m_Radius;
        float m_HalfSize[3]; // of a box
        float m_Length;      // of a capsule
        float m_Offset[3];
        Kind m_Kind;
        uint8_t m_Filler[3];
    };

    /** @brief Values of the chain that begins with a joint; one below 0 leaves the model's own. */
    struct ChainJoint
    {
        tp::xon::hash_utf8_ptr m_Joint;
        float m_Pull;
        float m_Spring;
        float m_Bounce;
        float m_WindResponse;
        int32_t m_Shapes[kShapesPerJoint];
    };

    /** @brief How much a bone of a .pbs answers to the wind; this one, and below it always the first child. */
    struct WindJoint
    {
        tp::xon::hash_utf8_ptr m_Joint;
        float m_Response;
    };

    /** @brief How strongly one joint swings during a motion. */
    struct MotionJoint
    {
        tp::xon::hash_utf8_ptr m_Joint;
        float m_Rate;
        float m_Seconds_maybe;
        float m_Unknown10;
    };

    /** @brief How strongly the bones swing while a motion plays; in the shipped file only one model has such. */
    struct Motion
    {
        tp::xon::hash_utf8_ptr m_Motion;
        bool m_bSetsAllJoints;
        uint8_t m_Filler09[3];
        float m_Rate;
        float m_Seconds_maybe;
        float m_Unknown14;
        ParamList<MotionJoint> m_Joints;
        float m_ModelRate;
        float m_ModelSeconds_maybe;
        bool m_bSetsModel;
        uint8_t m_Filler29[3];
    };

    /** @brief For a model of the older engine. */
    struct ChainModel
    {
        tp::xon::hash_utf8_ptr m_Model;
        ParamList<Shape> m_Shapes;
        ParamList<ChainJoint> m_Joints;
        ParamList<Motion> m_Motions;
    };

    /** @brief For a model with a .pbs. */
    struct BoneModel
    {
        tp::xon::hash_utf8_ptr m_Model;
        ParamList<WindJoint> m_Joints;
        ParamList<Motion> m_Motions;
    };

    /**
     * @brief How the bone "RightSheathe" of a player swings, on which the weapon hangs: one record for each kind of weapon. They are the
     * values of a PbsBone, which they take the place of. 0x1406BBD10 and 0x140623FB0 (read).
     */
    struct Sheathe
    {
        tp::xon::hash_utf8_ptr m_Name; // "right_sheathe_sws", "right_sheathe_swl", "right_sheathe_spr"
        float m_MotionShare;
        float m_Stiffness;
        float m_Damping;
        float m_LimitMin2;
        float m_LimitMax2;
        float m_LimitMin3;
        float m_LimitMax3;
        float m_Bounce;
        float m_Stretch;
        float m_StretchSpring;
        float m_StretchDamping;
        float m_StretchPower;
        float m_Length;
        float m_Slack;
        float m_Unknown40; // not read
        uint8_t m_bHangsAlongAxis;
        uint8_t m_bHalfSphere;
        uint8_t m_StretchEffect;
        uint8_t m_Filler47;

        /** @brief The same as a record of a .pbs, but for the axis, which is that of the player's own. 0x140623FB0 (read). */
        tp::mot::PbsBone MakeBone(const char* Joint) const noexcept;
    };

    ParamList<ChainModel> m_ChainModels;
    ParamList<BoneModel> m_BoneModels;
    ParamList<Sheathe> m_Sheathes;

    /** @brief The entry for a model by its name in small letters, or null. 0x14015D300 and 0x14015D5D0 (read). */
    const ChainModel* FindChainModel(const char* Name) const noexcept;
    const BoneModel* FindBoneModel(const char* Name) const noexcept;

    /** @brief The record by its name, or null. 0x1406BBD10 (read). */
    const Sheathe* FindSheathe(const char* Name) const noexcept;

    /** @brief Whether everything in it is inside the file. Ours. */
    bool IsIntact(std::span<const uint8_t> File) const noexcept;
};

static_assert(sizeof(physics_bone_param_package::Shape) == 48);
static_assert(sizeof(physics_bone_param_package::ChainJoint) == 40);
static_assert(sizeof(physics_bone_param_package::WindJoint) == 12);
static_assert(sizeof(physics_bone_param_package::MotionJoint) == 20);
static_assert(sizeof(physics_bone_param_package::Motion) == 44);
static_assert(sizeof(physics_bone_param_package::ChainModel) == 32);
static_assert(sizeof(physics_bone_param_package::BoneModel) == 24);
static_assert(sizeof(physics_bone_param_package::Sheathe) == 72);
static_assert(sizeof(physics_bone_param_package) == 24);

} // namespace snow
