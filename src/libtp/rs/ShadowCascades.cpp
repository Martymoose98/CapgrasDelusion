#include "libtp/rs/ShadowCascades.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace tp::rs
{

using K_MATH::BoundingBox;
using K_MATH::CMatrix;
using K_MATH::CVector;

static constexpr uint32_t kCornerCount = BoundingBox::kCornerCount;

static float Dot(const CVector& Left, const CVector& Right) noexcept
{
    return Left.m_X * Right.m_X + Left.m_Y * Right.m_Y + Left.m_Z * Right.m_Z;
}

static CVector Cross(const CVector& Left, const CVector& Right) noexcept
{
    return { Left.m_Y * Right.m_Z - Left.m_Z * Right.m_Y, Left.m_Z * Right.m_X - Left.m_X * Right.m_Z,
             Left.m_X * Right.m_Y - Left.m_Y * Right.m_X };
}

/** @brief The world as seen from Eye along Direction, right-handed. 0x140899240 (read); the choice of what is up is in 0x140897480. */
static CMatrix MakeLightView(const CVector& Eye, const CVector& Direction) noexcept
{
    static constexpr float kNearlyAlongZ = 0.99f; // 0x140AF4CC8

    const CVector Up = std::abs(Direction.m_Z) <= kNearlyAlongZ ? CVector{ 0.0f, 0.0f, -1.0f } : CVector{ 0.0f, 1.0f, 0.0f };
    const CVector Back = Direction * -1.0f;
    const CVector Across = Cross(Up, Back);
    const CVector Side = Across * (1.0f / std::sqrt(Dot(Across, Across)));
    const CVector Rows[] = { Side, Cross(Back, Side), Back };

    CMatrix View;

    for (size_t Row = 0; Row < std::size(Rows); ++Row)
    {
        View.m_Rows[Row][0] = Rows[Row].m_X;
        View.m_Rows[Row][1] = Rows[Row].m_Y;
        View.m_Rows[Row][2] = Rows[Row].m_Z;
        View.m_Rows[Row][K_MATH::kTranslationColumn] = -Dot(Rows[Row], Eye);
    }

    return View;
}

/** @brief What the camera sees between two distances. 0x140899F00 and 0x140899B10 (read) work it out from the inverse projection. */
static std::array<CVector, kCornerCount> GetSliceCorners(const ShadowCamera& Camera, float Near, float Far) noexcept
{
    const CMatrix World = K_MATH::Inverse(Camera.m_View);
    std::array<CVector, kCornerCount> Corners;

    for (uint32_t Index = 0; Index < kCornerCount; ++Index)
    {
        const float Distance = (Index & 4) != 0 ? Far : Near;
        const float X = (Index & 1) != 0 ? Camera.m_HalfWidth : -Camera.m_HalfWidth;
        const float Y = (Index & 2) != 0 ? Camera.m_HalfHeight : -Camera.m_HalfHeight;
        Corners[Index] = K_MATH::Transform(World, { X * Distance, Y * Distance, -Distance });
    }

    return Corners;
}

/** @brief How often the map's half goes into a width, with room for the steps in which the map moves, and in few different sizes. */
static float FitScale(float Width, float MapSize, float StepsPerHalf) noexcept
{
    static constexpr float kSizesPerPixel = 0.25f; // 0x140D4F060

    const float Scale = 1.0f / ((1.0f / StepsPerHalf + 1.0f) * Width * 0.5f);
    const float SizeCount = std::ceil(MapSize * kSizesPerPixel);

    return Scale >= 1.0f / SizeCount ? std::floor(SizeCount * Scale) / SizeCount : Scale;
}

/** @brief The map over what is in both boxes, which are the light's; its depth reaches over the whole scene. 0x140897B50 (read). */
static bool FitCascade(const BoundingBox& Slice, const BoundingBox& Scene, const CMatrix& LightView, uint32_t MapSize,
                       CMatrix& Result) noexcept
{
    static constexpr float kStep = 14.0f; // 0x140AF9738: the map moves by 14 / size of its half, 7 pixels, so that edges do not swim

    const BoundingBox Box = { { std::max(Slice.m_Min.m_X, Scene.m_Min.m_X), std::max(Slice.m_Min.m_Y, Scene.m_Min.m_Y),
                                std::max(Slice.m_Min.m_Z, Scene.m_Min.m_Z) },
                              { std::min(Slice.m_Max.m_X, Scene.m_Max.m_X), std::min(Slice.m_Max.m_Y, Scene.m_Max.m_Y),
                                std::min(Slice.m_Max.m_Z, Scene.m_Max.m_Z) } };

    if (Box.IsEmpty())
    {
        return false;
    }

    const float Size = static_cast<float>(MapSize);
    const float StepsPerHalf = Size / kStep;
    const float ScaleX = FitScale(Box.m_Max.m_X - Box.m_Min.m_X, Size, StepsPerHalf);
    const float ScaleY = FitScale(Box.m_Max.m_Y - Box.m_Min.m_Y, Size, StepsPerHalf);
    const float ScaleZ = 1.0f / (Scene.m_Max.m_Z - Scene.m_Min.m_Z);

    CMatrix Crop;
    Crop.m_Rows[0][0] = ScaleX;
    Crop.m_Rows[1][1] = ScaleY;
    Crop.m_Rows[2][2] = ScaleZ;
    Crop.m_Rows[0][K_MATH::kTranslationColumn] = -0.5f * (Box.m_Min.m_X + Box.m_Max.m_X) * ScaleX;
    Crop.m_Rows[1][K_MATH::kTranslationColumn] = -0.5f * (Box.m_Min.m_Y + Box.m_Max.m_Y) * ScaleY;
    Crop.m_Rows[2][K_MATH::kTranslationColumn] = -Scene.m_Min.m_Z * ScaleZ; // what is seen lies along -z, so the least z is the farthest

    Result = Crop * LightView;

    for (int Row = 0; Row < 2; ++Row)
    {
        float& Place = Result.m_Rows[Row][K_MATH::kTranslationColumn];
        Place = std::floor(Place * StepsPerHalf + 0.5f) / StepsPerHalf;
    }

    return true;
}

/** @brief Where the cascades end when a stage does not say it: between even steps and even ratios. 0x140898390 (read). */
static float WorkOutSplit(const SunShadowSettings& Settings, float Near, float Far, uint32_t Index) noexcept
{
    const float Part = static_cast<float>(Index) / static_cast<float>(Settings.m_CascadeCount);
    const float EvenStep = Near + (Far - Near) * Part;
    const float EvenRatio = Near * std::pow(Far / Near, Part);

    return EvenStep * (1.0f - Settings.m_SplitRatio) + EvenRatio * Settings.m_SplitRatio;
}

SunCascades MakeSunCascades(const SunShadowSettings& Settings, const ShadowCamera& Camera, const CVector& Direction,
                            const BoundingBox& Scene, uint32_t MapSize) noexcept
{
    static constexpr float kSceneMargin = 0.1f; // 0x140D4F044

    const BoundingBox Larger = { Scene.m_Min - CVector{ kSceneMargin, kSceneMargin, kSceneMargin },
                                 Scene.m_Max + CVector{ kSceneMargin, kSceneMargin, kSceneMargin } };
    const std::array<CVector, kCornerCount> SceneCorners = Larger.GetCorners();
    const CVector Eye = K_MATH::Inverse(Camera.m_View).GetColumn(K_MATH::kTranslationColumn);
    const CMatrix LightView = MakeLightView(Eye, Direction);
    const BoundingBox SceneInLight = K_MATH::MakeBox(SceneCorners, LightView);
    const BoundingBox SceneInView = K_MATH::MakeBox(SceneCorners, Camera.m_View);

    // No farther than the scene goes, and no nearer than it begins.
    const float Near = std::max(std::min(-SceneInView.m_Max.m_Z, Settings.m_FadeEnd), Camera.m_Near);
    const float Far = std::min({ std::max(-SceneInView.m_Min.m_Z, Camera.m_Near), Settings.m_FadeEnd, Camera.m_Far });

    SunCascades Result;
    Result.m_Count = Settings.m_SplitMode == SunShadowSettings::SplitMode::OneMap ? 1 : std::min(Settings.m_CascadeCount, kMaxCascades);
    Result.m_Splits.fill(Far);

    for (uint32_t Index = 0; Index < Result.m_Count; ++Index)
    {
        if (Settings.m_SplitMode == SunShadowSettings::SplitMode::Given)
        {
            Result.m_Splits[Index] = Settings.m_Splits[Index];
        }
        else if (Settings.m_SplitMode == SunShadowSettings::SplitMode::WorkedOut && Settings.m_CascadeCount > 1)
        {
            Result.m_Splits[Index] = Index + 1 == Settings.m_CascadeCount ? Far : WorkOutSplit(Settings, Near, Far, Index + 1);
        }
    }

    for (uint32_t Index = 0; Index < kMaxCascades; ++Index)
    {
        Result.m_BlendBands[Index] = (Result.m_Splits[Index] - (Index > 0 ? Result.m_Splits[Index - 1] : 0.0f)) * Settings.m_BlendBand;
    }

    for (uint32_t Index = 0; Index < Result.m_Count; ++Index)
    {
        // A cascade begins where the one before it begins to mix.
        const float Begin = Index > 0 ? Result.m_Splits[Index - 1] - Result.m_BlendBands[Index - 1] : Near;
        const std::array<CVector, kCornerCount> Slice = GetSliceCorners(Camera, std::max(Begin, 0.0f), Result.m_Splits[Index]);

        Result.m_bIsUsed[Index] =
            FitCascade(K_MATH::MakeBox(Slice, LightView), SceneInLight, LightView, MapSize, Result.m_WorldToMap[Index]);
    }

    return Result;
}

} // namespace tp::rs
