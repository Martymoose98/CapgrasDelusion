#pragma once

#include <cmath>

namespace tp::gx
{

/**
 * @brief How much of the last picture stays in this one, for a number that is meant for frames of a sixtieth of a second.
 *
 * Different from retail on purpose. Its passes that mix a picture with the one before it (TaaPass, FeedbackBlurPass, PassSsrComposite,
 * PassShadowVolumeTexture) take the number as it is, whatever a frame lasts. Its frames are never shorter than a sixtieth, but ours are,
 * and then all of it would be over in a quarter of the time.
 *
 * @param Seconds since the last picture; 0 for a picture that stands by itself, which takes the number as it is
 */
inline float GetKeptShare(float ShareOfFrame, float Seconds) noexcept
{
    static constexpr float kFramesPerSecond = 60.0f;

    return Seconds > 0.0f ? std::pow(ShareOfFrame, Seconds * kFramesPerSecond) : ShareOfFrame;
}

} // namespace tp::gx
