#include "libtp/effect_lib/CEffectMan.h"

#include <algorithm>

#include "capgras/Log.h"
#include "libtp/eft/ResEfd.h"

namespace tp::effect_lib
{

CEffectMan::CEffectMan(void) : m_Slots(kMaxCount)
{
    m_FreeSlots.reserve(kMaxCount);

    for (uint32_t Index = kMaxCount; Index > 0; --Index)
    {
        m_FreeSlots.push_back(Index - 1);
    }
}

CEffectHandle CEffectMan::Create(const eft::ResEfd& File, int32_t Effect, const CMatrix& Transform)
{
    return Start(File, Effect, Transform, {}, true);
}

CEffectHandle CEffectMan::CreateChild(const eft::ResEfd& File, int32_t Effect, const CMatrix& Transform, CEffectHandle Parent)
{
    return Start(File, Effect, Transform, Parent, false);
}

CEffectHandle CEffectMan::Start(const eft::ResEfd& File, int32_t Effect, const CMatrix& Transform, CEffectHandle Parent, bool bIsRoot)
{
    const eft::EffectRecord* const Record = File.GetEffect(Effect);

    if (Record == nullptr || m_FreeSlots.empty())
    {
        return {};
    }

    // Retail keeps a list of these, and 0x14081B7D0 adds them to the wind that particles and swinging bones feel at a place (read).
    if (Record->m_Blast.m_X > 0.0f && Record->m_Blast.m_Z <= 0.0f)
    {
        capgras::NotBuilt(0x1407F7210, "tp::effect_lib: an effect that blows particles, hair and cloth away, of which effect_com has none");
    }

    const uint32_t Index = m_FreeSlots.back();
    m_FreeSlots.pop_back();

    Slot& Taken = m_Slots[Index];
    const CEffectHandle Handle = { Index, Taken.m_Generation };
    Taken.m_Effect = std::make_unique<CEffect>(*this, File, *Record, Transform, Handle, Parent, m_Seed);
    m_Order.push_back(Index);

    // The wrapper round retail's library marks those that the game starts: 0x140837AFB (read).
    if (bIsRoot)
    {
        Taken.m_Effect->SetRoot();
    }

    return Handle;
}

CEffect* CEffectMan::Find(CEffectHandle Handle) const noexcept
{
    const bool bNamed = Handle.m_Generation != 0 && Handle.m_Index < m_Slots.size();

    return bNamed && m_Slots[Handle.m_Index].m_Generation == Handle.m_Generation ? m_Slots[Handle.m_Index].m_Effect.get() : nullptr;
}

void CEffectMan::Release(uint32_t Index)
{
    Slot& Released = m_Slots[Index];
    Released.m_Effect.reset();
    ++Released.m_Generation;

    // 0 is the generation of a handle that names nothing.
    if (Released.m_Generation == 0)
    {
        ++Released.m_Generation;
    }

    m_FreeSlots.push_back(Index);
}

void CEffectMan::Update(float Seconds)
{
    for (const uint32_t Index : m_Order)
    {
        CEffect& Effect = *m_Slots[Index].m_Effect;
        Effect.Update(Effect.IsNew() ? 0.0f : Seconds);
    }

    std::erase_if(m_Order,
                  [this](uint32_t Index)
                  {
                      const bool bOver = m_Slots[Index].m_Effect->CountDown();

                      if (bOver)
                      {
                          Release(Index);
                      }

                      return bOver;
                  });

    const size_t OldCount = m_Order.size();

    // What is born here comes to the end of the order, and has its own first births at once.
    for (size_t Place = 0; Place < m_Order.size(); ++Place)
    {
        CEffect& Effect = *m_Slots[m_Order[Place]].m_Effect;

        if (Place >= OldCount)
        {
            if (!IsHeld(Effect))
            {
                continue;
            }

            Effect.Update(0.0f);
        }

        if (Effect.HasChildren())
        {
            Effect.StartChildren();
        }
    }

    // Retail does this where it makes the picture (0x1407FE7D0, read), which follows every update.
    for (const uint32_t Index : m_Order)
    {
        m_Slots[Index].m_Effect->SetDrawn();
    }
}

bool CEffectMan::IsHeld(const CEffect& Effect) const noexcept
{
    if (Effect.IsRoot())
    {
        return true;
    }

    const CEffect* const pParent = Find(Effect.GetParent());

    return pParent != nullptr && IsHeld(*pParent);
}

void CEffectMan::Clear(void)
{
    for (const uint32_t Index : m_Order)
    {
        Release(Index);
    }

    m_Order.clear();
}

/** @brief 0x1407FB190 (read), checked against retail's by running it. */
void CEffectMan::SetCamera(const CMatrix& View, const CMatrix& Projection, float Near)
{
    static constexpr int kDepthColumn = 2;
    static constexpr Vector4 kUp = { 0.0f, 1.0f, 0.0f, 0.0f };

    m_View = View;
    m_CameraTransform = K_MATH::Inverse(View);
    m_CameraPosition = GetTranslation(m_CameraTransform);
    m_Near = Near;
    UpdateSides(Projection);

    for (int Row = 0; Row < 3; ++Row)
    {
        for (int Column = 0; Column < 3; ++Column)
        {
            m_Billboard.m_Rows[Row][Column] = View.m_Rows[Column][Row];
        }
    }

    // Retail takes the column of the view and not its row, so a sprite that stays upright is a little askew when the camera looks up or
    // down.
    const Vector4 Depth = { View.m_Rows[0][kDepthColumn], View.m_Rows[1][kDepthColumn], View.m_Rows[2][kDepthColumn], 0.0f };
    const Vector4 First = Normalize(Cross(kUp, Depth));
    const Vector4 Last = Normalize(Cross(First, kUp));
    m_UprightBillboard = CMatrix();
    m_UprightBillboard.SetColumn(0, { First.m_X, 0.0f, Last.m_X });
    m_UprightBillboard.SetColumn(2, { First.m_Z, 0.0f, Last.m_Z });
}

void CEffectMan::UpdateSides(const CMatrix& Projection) noexcept
{
    static constexpr int kDepthRow = 3;
    const CMatrix ToPicture = Projection * m_View;

    for (uint32_t Side = 0; Side < kSideCount; ++Side)
    {
        const float(&Row)[4] = ToPicture.m_Rows[Side / 2];
        const float(&Depth)[4] = ToPicture.m_Rows[kDepthRow];
        const float Sign = Side % 2 == 0 ? 1.0f : -1.0f;
        const Vector4 Plane = { Depth[0] + Sign * Row[0], Depth[1] + Sign * Row[1], Depth[2] + Sign * Row[2], Depth[3] + Sign * Row[3] };
        const float Length = GetLength(Plane);
        m_Sides[Side] = Length > 0.0f ? Plane * (1.0f / Length) : Vector4();
    }
}

bool CEffectMan::IsInPicture(const Vector4& Middle, float Radius) const noexcept
{
    if (-TransformPoint(m_View, Middle).m_Z - m_Near + Radius < 0.0f)
    {
        return false;
    }

    return std::ranges::all_of(m_Sides,
                               [&Middle, Radius](const Vector4& Side)
                               {
                                   const float Distance = Side.m_X * Middle.m_X + Side.m_Y * Middle.m_Y + Side.m_Z * Middle.m_Z + Side.m_W;
                                   return Distance + Radius >= 0.0f;
                               });
}

void CEffectMan::Draw(EffectDrawLists& Lists)
{
    static constexpr float kOrderStep = 1.0f / 128.0f; // keeps those at the same place in the order in which they were started

    struct Entry
    {
        CEffect* m_pEffect;
        float m_Depth;
    };

    std::vector<Entry> Entries;
    Entries.reserve(m_Order.size());

    for (const uint32_t Index : m_Order)
    {
        CEffect& Effect = *m_Slots[Index].m_Effect;

        // That a hidden one gives no light either is inferred.
        if (!Effect.IsShown())
        {
            continue;
        }

        Effect.AddLights(Lists.m_Lights);

        if (!Effect.IsFinished())
        {
            const float Order = static_cast<float>(Entries.size()) * kOrderStep;
            Entries.push_back({ &Effect, Effect.GetSortDepth() + Order });
        }
    }

    // Retail's comb sort (0x1407F3BE0) may exchange two of exactly the same depth.
    std::ranges::stable_sort(Entries, {}, &Entry::m_Depth);

    for (const Entry& Current : Entries)
    {
        Current.m_pEffect->Draw(Lists, !Current.m_pEffect->IsSeen());
    }
}

} // namespace tp::effect_lib
