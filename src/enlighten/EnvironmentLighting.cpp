#include "enlighten/EnvironmentLighting.h"

#include <cstring>

namespace Enlighten
{

size_t GetEnvironmentValueCount(size_t Resolution) noexcept
{
    static constexpr size_t kExtraValues = 2; // the whole sky, and the last one
    size_t Count = kExtraValues;

    for (size_t Width = Resolution; Width > 0; Width /= 2)
    {
        Count += kCubeFaces * Width * Width;
    }

    return Count;
}

size_t GetEnvironmentBufferSize(size_t Resolution, PrecisionHint Precision) noexcept
{
    return sizeof(InputLightingBuffer) + GetEnvironmentValueCount(Resolution) * GetLightValueSize(Precision);
}

InputLightingBuffer* CreateEnvironmentInputLightingBuffer(void* Memory, size_t Resolution, PrecisionHint Precision) noexcept
{
    if (Memory == nullptr)
    {
        return nullptr;
    }

    auto* Buffer = static_cast<InputLightingBuffer*>(Memory);
    Buffer->m_SystemId = Geo::kEnvironmentGuid;
    Buffer->m_ClusterCount = static_cast<int32_t>(kCubeFaces * Resolution * Resolution);
    Buffer->m_Size = static_cast<uint32_t>(GetEnvironmentBufferSize(Resolution, Precision));
    Buffer->m_Unknown18 = 0;
    Buffer->m_Precision = Precision;
    memset(Buffer->GetValues(), 0, Buffer->m_Size - sizeof(InputLightingBuffer));

    return Buffer;
}

bool SetEnvironmentLightValues(InputLightingBuffer& Environment, std::span<const Float4> BaseValues, size_t Resolution) noexcept
{
    static constexpr float kThird = 1.0f / 3.0f;
    static constexpr float kQuarter = 0.25f;
    static constexpr float kSixth = 1.0f / 6.0f;
    const size_t BaseCount = kCubeFaces * Resolution * Resolution;

    if (BaseValues.size() < BaseCount || Environment.GetValueCount() != GetEnvironmentValueCount(Resolution))
    {
        return false;
    }

    const auto Load = [&Environment](size_t Index) { return LoadLightValue(Environment.GetValues(), Index, Environment.m_Precision); };
    const auto Store = [&Environment](size_t Index, Float4 Value)
    { StoreLightValue(Environment.GetValues(), Index, Environment.m_Precision, Value); };
    const Float4 ChangeWeights = KeepXyz(Float4::Splat(kThird));

    for (size_t Index = 0; Index < BaseCount; ++Index)
    {
        const Float4 Change = Dot4(ChangeWeights, Absolute(Load(Index) - BaseValues[Index]));
        Store(Index, Select(MaskXyz(), BaseValues[Index], Change));
    }

    // Each smaller picture is made from the one before: four pixels become one.
    size_t Larger = 0;
    size_t Next = BaseCount;

    for (size_t Width = Resolution / 2; Width > 0; Width /= 2)
    {
        const size_t LargerWidth = 2 * Width;
        const size_t Start = Next;

        for (size_t Face = 0; Face < kCubeFaces; ++Face)
        {
            for (size_t Pixel = 0; Pixel < Width * Width; ++Pixel, ++Next)
            {
                const size_t Row = Face * LargerWidth + Pixel / Width * 2;
                const size_t First = Larger + Row * LargerWidth + Pixel % Width * 2;
                const Float4 Sum = Load(First + 1) + Load(First) + Load(First + LargerWidth) + Load(First + LargerWidth + 1);

                Store(Next, Sum * Float4::Splat(kQuarter));
            }
        }

        Larger = Start;
    }

    // One value for the whole sky, from the last six, in retail's order.
    Float4 Sum = Load(Next - 1) + Load(Next - 2);

    for (size_t Face = 3; Face <= kCubeFaces; ++Face)
    {
        Sum = Sum + Load(Next - Face);
    }

    Store(Next, Sum * Float4::Splat(kSixth));

    return true;
}

} // namespace Enlighten
