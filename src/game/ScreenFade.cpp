#include "game/ScreenFade.h"

ScreenFade& ScreenFade::GetInstance(void)
{
    static ScreenFade s_Instance;

    return s_Instance;
}

ScreenFade& ScreenFade::GetSceneInstance(void)
{
    static ScreenFade s_Instance;

    return s_Instance;
}

void ScreenFade::ShowPicture(Colour Which, float Seconds) noexcept
{
    if (m_Colour != Which)
    {
        m_Colour = Which;
        m_Cover = kCovered;
    }
    else
    {
        Seconds *= m_Cover / kCovered; // it is on its way already
    }

    m_Goal = 0.0f;
    m_SecondsLeft = 0.0f;

    if (m_Cover == 0.0f || Seconds <= 0.0f)
    {
        m_Cover = 0.0f;
    }
    else
    {
        m_SecondsLeft = Seconds;
    }

    m_bIsMoving = true;
    m_bShowsLater = false;
    m_bMayStart = false;
    m_bHasSettled = true;
    m_PausedSeconds = 0.0f;
}

void ScreenFade::HidePicture(Colour Which, float Seconds) noexcept
{
    if (m_Colour != Which)
    {
        m_Colour = Which;
        m_Cover = 0.0f;
    }
    else
    {
        Seconds *= (kCovered - m_Cover) / kCovered;
    }

    m_Goal = kCovered;
    m_SecondsLeft = 0.0f;

    if (m_Cover == kCovered || Seconds <= 0.0f)
    {
        m_Cover = kCovered;
    }
    else
    {
        m_SecondsLeft = Seconds;
    }

    m_bIsMoving = true;
    m_bShowsLater = false;
    m_bMayStart = true;
    m_bHasSettled = false;
    m_PausedSeconds = 0.0f;
}

void ScreenFade::ShowPictureLater(float Seconds, float Delay) noexcept
{
    m_bShowsLater = true;
    m_LaterDelay = Delay;
    m_LaterSeconds = Seconds;
}

void ScreenFade::Update(float DeltaSeconds) noexcept
{
    if (m_bShowsLater)
    {
        m_LaterDelay -= DeltaSeconds;

        if (m_LaterDelay <= 0.0f)
        {
            m_bShowsLater = false;
            ShowPicture(m_Colour, m_LaterSeconds);
        }
    }

    if (m_bIsMoving)
    {
        if (!m_bMayStart)
        {
            if (m_PausedSeconds < kPauseSeconds)
            {
                m_PausedSeconds += DeltaSeconds;
                return;
            }

            m_bMayStart = true;
            m_PausedSeconds = 0.0f;
        }

        if (m_SecondsLeft == 0.0f)
        {
            m_bIsMoving = false;
        }
        else if (m_SecondsLeft - DeltaSeconds <= 0.0f)
        {
            m_SecondsLeft = 0.0f;
            m_Cover = m_Goal;
        }
        else
        {
            m_Cover += (m_Goal - m_Cover) * DeltaSeconds / m_SecondsLeft;
            m_SecondsLeft -= DeltaSeconds;
        }
    }

    if (m_bIsMoving || m_bHasSettled)
    {
        return;
    }

    if (m_PausedSeconds < kPauseSeconds)
    {
        m_PausedSeconds += DeltaSeconds;
        return;
    }

    m_bHasSettled = true;
    m_PausedSeconds = 0.0f;
}
