#pragma once

#include <array>
#include <memory>
#include <vector>

#include "libtp/effect_lib/CEffect.h"
#include "libtp/effect_lib/EffectDrawList.h"

namespace tp::effect_lib
{

/**
 * @brief Every effect at work, in the order in which they were started. Class name from RTTI (vtable 0x140AC3678). Retail's also holds the
 * files, the vertices and the pipelines; the drawing is a part of its own here.
 */
class CEffectMan
{
public:
    static constexpr uint32_t kMaxCount = 4096; // of its pool (measured in its constructor 0x1407F5880)

    CEffectMan(void);

    /**
     * @brief Starts an effect. 0x1407FB930 (read). It is moved for the first time in the next Update.
     * @return a handle that names nothing if there is no such effect or no room.
     */
    CEffectHandle Create(const eft::ResEfd& File, int32_t Effect, const CMatrix& Transform);

    /** @brief The same for one that a particle starts. @param Parent the effect of a particle that keeps hold of it, else nothing. */
    CEffectHandle CreateChild(const eft::ResEfd& File, int32_t Effect, const CMatrix& Transform, CEffectHandle Parent);

    /**
     * @brief Whether the effect was started by the game, or by one that was and still is there. Others come a frame later to their first
     * particles and to the effects that these start. 0x14081F580 (read).
     */
    bool IsHeld(const CEffect& Effect) const noexcept;

    /** @brief Null once it is gone. */
    CEffect* Find(CEffectHandle Handle) const noexcept;

    /** @brief A frame for all, then the effects that particles bear. 0x140827C90 (read). */
    void Update(float Seconds);

    /** @brief All of them end now. */
    void Clear(void);

    /** @brief @param View from the world to the camera, which looks along its -z. @param Near distance of the first thing that is drawn. */
    void SetCamera(const CMatrix& View, const CMatrix& Projection, float Near);

    /** @brief Colour and brightness of the scene, for what is not lit. Set in 0x140835290 (read). */
    void SetSceneColor(const Vector4& Color) noexcept { m_SceneColor = Color; }

    /**
     * @brief Metres in a second, for the emitters that take it; 0 until somebody sets it. 0x14081B7D0 (read). Retail also knows winds that
     * blow away from a place, which no file has.
     */
    void SetWind(const Vector4& Wind) noexcept { m_Wind = Wind; }
    const Vector4& GetWind(void) const noexcept { return m_Wind; }

    /** @brief The sprites of all effects that are seen, from far to near. 0x14080DC00 and 0x1407FE7D0 (read). */
    void Draw(EffectDrawLists& Lists);

    /** @brief Whether a sphere is not altogether beside the picture or behind the camera. 0x1408D6140 (read). */
    bool IsInPicture(const Vector4& Middle, float Radius) const noexcept;

    const CMatrix& GetView(void) const noexcept { return m_View; }
    const CMatrix& GetCameraTransform(void) const noexcept { return m_CameraTransform; }
    const Vector4& GetCameraPosition(void) const noexcept { return m_CameraPosition; }
    const Vector4& GetSceneColor(void) const noexcept { return m_SceneColor; }

    /** @brief A sprite's axes when it faces the camera, or only turns to it and stays upright. Set by 0x1407FB190. */
    const CMatrix& GetBillboard(bool bUpright) const noexcept { return bUpright ? m_UprightBillboard : m_Billboard; }

    /** @brief The seed for the next effect. Retail's begins with 1 when the program starts (0x14151EB8C) and is never set again. */
    void SetSeed(uint32_t Seed) noexcept { m_Seed.SetSeed(Seed); }

    size_t GetCount(void) const noexcept { return m_Order.size(); }

    /** @brief Calls Visit with every effect, in the order in which they were started. */
    template <typename Visitor>
    void ForEach(Visitor&& Visit) const
    {
        for (const uint32_t Index : m_Order)
        {
            Visit(*m_Slots[Index].m_Effect);
        }
    }

private:
    static constexpr uint32_t kFirstSeed = 1; // 0x14151EB8C
    static constexpr uint32_t kSideCount = 4;

    struct Slot
    {
        std::unique_ptr<CEffect> m_Effect;
        uint32_t m_Generation = 1;
    };

    void Release(uint32_t Index);

    CEffectHandle Start(const eft::ResEfd& File, int32_t Effect, const CMatrix& Transform, CEffectHandle Parent, bool bIsRoot);

    /** @brief The planes on the four sides of the picture. In 0x1408D5D70 (inferred). */
    void UpdateSides(const CMatrix& Projection) noexcept;

    std::vector<Slot> m_Slots;
    std::vector<uint32_t> m_FreeSlots;
    std::vector<uint32_t> m_Order; // places in m_Slots
    EffectRandom m_Seed{ kFirstSeed };
    CMatrix m_View;
    CMatrix m_CameraTransform;
    Vector4 m_CameraPosition;
    float m_Near = 0.0f;
    std::array<Vector4, kSideCount> m_Sides = {}; // planes that look into the picture
    Vector4 m_SceneColor = { 1.0f, 1.0f, 1.0f, 1.0f };
    Vector4 m_Wind; // +0x641720
    CMatrix m_Billboard;
    CMatrix m_UprightBillboard;
};

} // namespace tp::effect_lib
