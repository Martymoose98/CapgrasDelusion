#include "enlighten/LightList.h"

#include <algorithm>
#include <array>
#include <new>

#include "capgras/Log.h"
#include "enlighten/GeoHash.h"

namespace Enlighten
{

// ---- sorting -------------------------------------------------------------------------------------------------------

/** @brief Takes the memory for as many pointers as there can be. */
template <typename Light>
static bool Reserve(LightGroup<Light>& Group, size_t Capacity, ScratchMemory& Memory) noexcept
{
    Group.m_Count = 0;
    Group.m_Lights = Memory.Take<const Light*>(Capacity);

    return Group.m_Lights != nullptr;
}

template <typename Light>
static bool PrepareGroup(LightGroup<Light>& Group, std::span<const InputLightBase* const> Lights, const uint8_t* const* Visibility,
                         ScratchMemory& Memory) noexcept
{
    const auto IsMine = [Lights, Visibility](size_t Index)
    { return Lights[Index]->m_Type == Light::Input::kType && Visibility[Index] != LightList::kLightIsOff; };

    size_t Count = 0;

    for (size_t Index = 0; Index < Lights.size(); ++Index)
    {
        Count += IsMine(Index) ? 1 : 0;
    }

    auto* Prepared = Memory.Take<Light>(Count);

    if (Prepared == nullptr || !Reserve(Group, Count, Memory))
    {
        return false;
    }

    for (size_t Index = 0; Index < Lights.size(); ++Index)
    {
        if (IsMine(Index))
        {
            const auto& Source = static_cast<const typename Light::Input&>(*Lights[Index]);
            Group.m_Lights[Group.m_Count] = new (Prepared + Group.m_Count) Light(Source, Visibility[Index]);
            ++Group.m_Count;
        }
    }

    return true;
}

bool LightList::Prepare(std::span<const InputLightBase* const> Lights, const uint8_t* const* Visibility, ScratchMemory& Memory) noexcept
{
    if (std::ranges::any_of(Lights, [](const InputLightBase* Light) { return Light->m_Type == InputLightType::Frustum; }))
    {
        capgras::NotBuilt(0x140774980, "frustum lights in the global illumination");
    }

    return PrepareGroup(m_BoxSpotlights, Lights, Visibility, Memory) && PrepareGroup(m_RectangleLights, Lights, Visibility, Memory) &&
           PrepareGroup(m_DirectionalLights, Lights, Visibility, Memory) && PrepareGroup(m_PointLights, Lights, Visibility, Memory) &&
           PrepareGroup(m_Spotlights, Lights, Visibility, Memory);
}

size_t LightList::GetScratchSize(std::span<const InputLightBase* const> Lights) noexcept
{
    static constexpr size_t kListCount = 4;  // all, and those of the system, the block and the cluster
    static constexpr size_t kGroupCount = 5; // each can lose up to 15 bytes to the alignment
    size_t Size = kGroupCount * ScratchMemory::kAlignment;

    for (const InputLightBase* Light : Lights)
    {
        switch (Light->m_Type)
        {
        case InputLightType::Spotlight: Size += sizeof(PreparedSpotlight); break;
        case InputLightType::Point: Size += sizeof(PreparedPointLight); break;
        case InputLightType::Directional: Size += sizeof(PreparedDirectionalLight); break;
        case InputLightType::Rectangle: Size += sizeof(PreparedRectangleLight); break;
        case InputLightType::BoxSpotlight: Size += sizeof(PreparedBoxSpotlight); break;
        default: break;
        }
    }

    return Size + kListCount * (Lights.size() * sizeof(void*) + kGroupCount * ScratchMemory::kAlignment);
}

// ---- what reaches what ---------------------------------------------------------------------------------------------

static bool DoBoxesTouch(Float4 FirstMin, Float4 FirstMax, const SampleBounds& Bounds) noexcept
{
    return !IsAny(IsLess(FirstMax, Bounds.m_Min) | IsLess(Bounds.m_Max, FirstMin));
}

/** @brief The point is further from the box than the square root of RangeSquared. */
static bool IsOutOfRange(Float4 Point, Float4 RangeSquared, const SampleBounds& Bounds) noexcept
{
    const Float4 Below = IsLess(Point, Bounds.m_Min);
    const Float4 Above = IsLess(Bounds.m_Max, Point);
    const Float4 Offset = Point - Select(Above, Bounds.m_Max, Select(Below, Bounds.m_Min, Point));

    return IsAny(IsLess(RangeSquared, Dot4(Offset, Offset)));
}

/** @brief The largest dot product that a normal within the bounds can have with the direction. */
static Float4 GetHighestDot(Float4 Direction, const SampleBounds& Bounds) noexcept
{
    const Float4 TakeLast = IsLess(Float4::Zero(), Direction) ^ IsLess(Bounds.m_LastNormal, Bounds.m_FirstNormal);

    return Dot4(Select(TakeLast, Bounds.m_LastNormal, Bounds.m_FirstNormal), Direction);
}

/** @brief A part of the box is on the inner side of all four planes. */
static bool IsInPyramid(const PreparedBoxSpotlight& Light, const SampleBounds& Bounds) noexcept
{
    const Float4 W1(0.0f, 0.0f, 0.0f, 1.0f);

    for (const Float4& Plane : Light.m_Planes)
    {
        const Float4 Corner = KeepXyz(Select(IsLess(Plane, Float4::Zero()), Bounds.m_Min, Bounds.m_Max)) | W1;

        if (!AreAll(IsLess(Float4::Zero(), Dot4(Corner, Plane))))
        {
            return false;
        }
    }

    return true;
}

/** @brief To length 1; nothing at all stays nothing. */
static Float4 NormalizeOrZero(Float4 Value) noexcept
{
    static constexpr float kNothing = 1.0e-35f;
    const Float4 LengthSquared = LengthSquared3(Value);
    const Float4 Scaled = (InverseSquareRoot(LengthSquared) * Value) & IsLess(Float4::Splat(kNothing), LengthSquared);

    return Select(MaskXyz(), Scaled, Value);
}

/**
 * @brief Whether a spotlight's cone reaches a box: first the ball around the box, then its corners. The end of 0x140785050 and of
 * 0x140784590, which are the same (read).
 */
static bool DoesConeReach(const PreparedSpotlight& Light, const SampleBounds& Bounds) noexcept
{
    const Float4 Zero = Float4::Zero();
    const Float4 Position = Light.m_Position;
    const Float4 Direction = Light.m_Direction;
    const Float4 Cosine = Light.m_OuterCosine;

    if (!IsAny(IsLess(Position, Bounds.m_Min)) && !IsAny(IsLess(Bounds.m_Max, Position)))
    {
        return true; // it stands inside
    }

    if (IsOutOfRange(Position, Light.m_RangeSquared, Bounds))
    {
        return false;
    }

    // The point of the cone's axis next to the middle of the box, and how wide the cone is there.
    const Float4 Middle = (Bounds.m_Max + Bounds.m_Min) * Float4::Splat(0.5f);
    const Float4 Range = SquareRoot(Light.m_RangeSquared);
    const Float4 Axis = Direction * Range;
    const Float4 Along =
        Min(Float4::Splat(1.0f), Max(Zero, Reciprocal(Dot4(Axis, Axis)) * Dot4(Middle - Position, Axis)));
    const Float4 Distance = SquareRoot(LengthSquared3(Middle - (Along * Axis + Position)));
    const Float4 Width = Reciprocal(Cosine) * Along * Range * Negate(Light.m_MinusOuterSine);

    if (AreAll(IsLess(Width, Distance)))
    {
        const Float4 ToSide = (Distance - Width) * Cosine;

        if (AreAll(IsLess(LengthSquared3(Bounds.m_Max - Middle), ToSide * ToSide)))
        {
            return false;
        }
    }

    // The corners, seen from the light: each with the one across.
    static constexpr size_t kPairCount = 4;
    const Float4 Low = Bounds.m_Min - Position;
    const Float4 High = Bounds.m_Max - Position;
    const Float4 MaskX = LaneMask(true, false, false, false);
    const Float4 MaskY = LaneMask(false, true, false, false);
    const Float4 MaskZ = LaneMask(false, false, true, false);
    const Float4 Corners[kPairCount] = { Low, Select(MaskX, Low, High), Select(MaskY, Low, High), Select(MaskZ, Low, High) };
    const Float4 Across[kPairCount] = { High, Select(MaskY | MaskZ, Low, High), Select(MaskX | MaskZ, Low, High),
                                        Select(MaskX | MaskY, Low, High) };
    Float4 IsInFront = Zero;

    for (size_t Pair = 0; Pair < kPairCount; ++Pair)
    {
        IsInFront = IsInFront | IsLess(Zero, Dot4(Direction, Corners[Pair])) | IsLess(Zero, Dot4(Direction, Across[Pair]));
    }

    if (!IsAny(IsInFront))
    {
        return false; // all of the box is behind it
    }

    Float4 Units[kPairCount];
    Float4 IsInside = Zero;

    for (size_t Pair = 0; Pair < kPairCount; ++Pair)
    {
        Units[Pair] = NormalizeOrZero(Corners[Pair]);
        IsInside = IsInside | IsLess(Cosine, Dot4(Direction, Units[Pair]));
    }

    if (IsAny(IsInside))
    {
        return true;
    }

    // The plane that touches the cone on the side of a corner: the box is cut by it if the corner across lies on its other side.
    const Float4 AxisPart = Light.m_MinusOuterSine * Direction;

    for (size_t Pair = 0; Pair < kPairCount; ++Pair)
    {
        const Float4 Side = Cross(Direction, Cross(Units[Pair], Direction));

        if (AreAll(IsLess(Dot4(Side * Cosine + AxisPart, Across[Pair]), Zero)))
        {
            return true;
        }
    }

    return false;
}

// ---- picking -------------------------------------------------------------------------------------------------------

template <typename Light, typename Predicate>
static bool Pick(LightGroup<Light>& Group, const LightGroup<Light>& From, ScratchMemory& Memory, Predicate DoesReach) noexcept
{
    if (!Reserve(Group, From.m_Count, Memory))
    {
        return false;
    }

    for (const Light* Candidate : From.Get())
    {
        if (DoesReach(*Candidate))
        {
            Group.m_Lights[Group.m_Count++] = Candidate;
        }
    }

    return true;
}

static constexpr auto kTakeAll = [](const PreparedLight&) { return true; };

bool LightList::PickForSystem(const LightList& All, const SampleBounds& Bounds, ScratchMemory& Memory) noexcept
{
    const auto DoesPyramidReach = [&Bounds](const PreparedBoxSpotlight& Light)
    { return !IsOutOfRange(Light.m_Position, Light.m_RangeSquared, Bounds) && IsInPyramid(Light, Bounds); };
    const auto DoesPointReach = [&Bounds](const PreparedPointLight& Light)
    { return !IsOutOfRange(Light.m_Position, Light.m_RangeSquared, Bounds); };
    const auto DoesSpotReach = [&Bounds](const PreparedSpotlight& Light) { return DoesConeReach(Light, Bounds); };

    return Pick(m_BoxSpotlights, All.m_BoxSpotlights, Memory, DoesPyramidReach) &&
           Pick(m_RectangleLights, All.m_RectangleLights, Memory, kTakeAll) &&
           Pick(m_DirectionalLights, All.m_DirectionalLights, Memory, kTakeAll) &&
           Pick(m_PointLights, All.m_PointLights, Memory, DoesPointReach) && Pick(m_Spotlights, All.m_Spotlights, Memory, DoesSpotReach);
}

bool LightList::PickForBlock(const LightList& All, const SampleBounds& Bounds, ScratchMemory& Memory) noexcept
{
    const auto DoesBoxTouch = [&Bounds](const auto& Light) { return DoBoxesTouch(Light.m_BoxMin, Light.m_BoxMax, Bounds); };
    const auto DoesFace = [&Bounds](const PreparedDirectionalLight& Light)
    { return AreAll(IsLess(Float4::Zero(), GetHighestDot(Light.m_Direction, Bounds))); };
    const auto DoesSpotReach = [&Bounds](const PreparedSpotlight& Light)
    {
        return DoBoxesTouch(Light.m_BoxMin, Light.m_BoxMax, Bounds) &&
               !IsAny(IsLess(GetHighestDot(Light.m_Direction, Bounds), Light.m_MinusOuterSine));
    };

    return Pick(m_BoxSpotlights, All.m_BoxSpotlights, Memory, DoesBoxTouch) &&
           Pick(m_RectangleLights, All.m_RectangleLights, Memory, kTakeAll) &&
           Pick(m_DirectionalLights, All.m_DirectionalLights, Memory, DoesFace) &&
           Pick(m_PointLights, All.m_PointLights, Memory, DoesBoxTouch) && Pick(m_Spotlights, All.m_Spotlights, Memory, DoesSpotReach);
}

bool LightList::PickForCluster(const LightList& All, const SampleBounds& Bounds, ScratchMemory& Memory) noexcept
{
    const auto DoesPyramidReach = [&Bounds](const PreparedBoxSpotlight& Light)
    {
        return !IsAny(IsLess(GetHighestDot(Light.m_Forward, Bounds), Light.m_MinusOuterSines.Splat<3>())) &&
               !IsOutOfRange(Light.m_Position, Light.m_RangeSquared, Bounds) && IsInPyramid(Light, Bounds);
    };
    const auto DoesPointReach = [&Bounds](const PreparedPointLight& Light)
    {
        return DoBoxesTouch(Light.m_BoxMin, Light.m_BoxMax, Bounds) && !IsOutOfRange(Light.m_Position, Light.m_RangeSquared, Bounds);
    };
    const auto DoesSpotReach = [&Bounds](const PreparedSpotlight& Light)
    {
        return DoBoxesTouch(Light.m_BoxMin, Light.m_BoxMax, Bounds) &&
               !IsAny(IsLess(GetHighestDot(Light.m_Direction, Bounds), Light.m_MinusOuterSine)) && DoesConeReach(Light, Bounds);
    };

    return Pick(m_BoxSpotlights, All.m_BoxSpotlights, Memory, DoesPyramidReach) &&
           Pick(m_RectangleLights, All.m_RectangleLights, Memory, kTakeAll) &&
           Pick(m_DirectionalLights, All.m_DirectionalLights, Memory, kTakeAll) &&
           Pick(m_PointLights, All.m_PointLights, Memory, DoesPointReach) && Pick(m_Spotlights, All.m_Spotlights, Memory, DoesSpotReach);
}

// ---- the hash ------------------------------------------------------------------------------------------------------

bool LightList::HasAlwaysSolve(void) const noexcept
{
    const auto IsSet = [](const PreparedLight* Light) { return Light->m_bAlwaysSolve != 0; };

    return std::ranges::any_of(m_Spotlights.Get(), IsSet) || std::ranges::any_of(m_PointLights.Get(), IsSet) ||
           std::ranges::any_of(m_DirectionalLights.Get(), IsSet) || std::ranges::any_of(m_RectangleLights.Get(), IsSet) ||
           std::ranges::any_of(m_BoxSpotlights.Get(), IsSet);
}

/** @brief Adds one thing after the other to a hash. */
class LightHasher
{
public:
    template <typename T>
    void Add(const T& Value) noexcept
    {
        static_assert(sizeof(T) % sizeof(uint32_t) == 0);
        m_Hash = Geo::HashWords(&Value, sizeof(T) / sizeof(uint32_t), m_Hash);
    }

    void AddVisibility(const uint8_t* Data, uint32_t Size) noexcept
    {
        m_Hash = Geo::HashWords(Data, (Size + sizeof(uint32_t) - 1) / sizeof(uint32_t), m_Hash);
    }

    uint32_t Get(void) const noexcept { return m_Hash; }

private:
    uint32_t m_Hash = UINT32_MAX;
};

uint32_t LightList::GetHash(uint32_t ClusterCount, uint32_t VisibilitySize) const noexcept
{
    LightHasher Hasher;

    for (const PreparedBoxSpotlight* Light : m_BoxSpotlights.Get())
    {
        Hasher.Add(Light->m_Colour);
        Hasher.Add(Light->m_Position);
        Hasher.Add(Light->m_Forward);
        Hasher.Add(Light->m_Colour); // twice in retail
        Hasher.Add(Light->m_Planes);
        Hasher.Add(Light->m_BoxMin);
        Hasher.Add(Light->m_BoxMax);
        Hasher.Add(Light->m_Cone);
        Hasher.AddVisibility(Light->m_Visibility.m_Data, VisibilitySize & Light->m_Visibility.m_IndexMask);
    }

    for (const PreparedRectangleLight* Light : m_RectangleLights.Get())
    {
        Hasher.Add(Light->m_Position);
        Hasher.Add(Light->m_Colour);
        Hasher.Add(Light->m_Forward);
        Hasher.Add(Light->m_Up);
        Hasher.Add(Light->m_Right);
        Hasher.Add(Light->m_Width);
        Hasher.Add(Light->m_Height);
        Hasher.AddVisibility(Light->m_Visibility.m_Data, VisibilitySize & Light->m_Visibility.m_IndexMask);
        Hasher.Add(Light->m_Visibility.m_IndexMask);
    }

    for (const PreparedDirectionalLight* Light : m_DirectionalLights.Get())
    {
        const uint32_t Mask = Light->m_ClusterVisibilityMask;

        Hasher.Add(Light->m_Direction);
        Hasher.Add(Light->m_Colour);
        Hasher.AddVisibility(Light->m_VisibilityData, ClusterCount & Light->m_VisibilityIndexMask & (Mask + VisibilitySize) & ~Mask);
    }

    for (const PreparedPointLight* Light : m_PointLights.Get())
    {
        Hasher.Add(Light->m_Position);
        Hasher.Add(Light->m_Colour);
        Hasher.Add(Light->m_BoxMin);
        Hasher.Add(Light->m_BoxMax);
        Hasher.Add(std::array{ Light->m_FadeScale, Light->m_Falloff });
        Hasher.AddVisibility(Light->m_Visibility.m_Data, VisibilitySize & Light->m_Visibility.m_IndexMask);
    }

    for (const PreparedSpotlight* Light : m_Spotlights.Get())
    {
        Hasher.Add(Light->m_Direction); // its position only counts through the box
        Hasher.Add(Light->m_Colour);
        Hasher.Add(Light->m_BoxMin);
        Hasher.Add(Light->m_BoxMax);
        Hasher.Add(Light->m_Cone);
        Hasher.Add(std::array{ Light->m_FadeScale, Light->m_Falloff });
        Hasher.AddVisibility(Light->m_Visibility.m_Data, VisibilitySize & Light->m_Visibility.m_IndexMask);
    }

    return Hasher.Get();
}

} // namespace Enlighten
