#include "game/PathFile.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <utility>

#include "capgras/Log.h"
#include "game/CollisionWorld.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::K_MATH::kForwardColumn;
using tp::K_MATH::kLeftColumn;
using tp::K_MATH::kTranslationColumn;
using tp::K_MATH::kUpColumn;

static constexpr float kFramesPerSecond = 60.0f;

// ---- The file ---------------------------------------------------------------------------------------------------------------------------

/** @brief Reads one thing after the other, and nothing any more once one was not all there. */
class PathReader
{
public:
    PathReader(std::span<const uint8_t> File, int64_t Start) noexcept
        : m_File(File), m_bIsGood(Start >= 0 && Start <= static_cast<int64_t>(File.size())),
          m_Next(m_bIsGood ? static_cast<size_t>(Start) : 0)
    {
    }

    template <typename T>
    T Read(void) noexcept
    {
        T Value = {};
        m_bIsGood = m_bIsGood && sizeof(T) <= m_File.size() - m_Next;

        if (m_bIsGood)
        {
            memcpy(&Value, m_File.data() + m_Next, sizeof(T));
            m_Next += sizeof(T);
        }

        return Value;
    }

    bool IsGood(void) const noexcept { return m_bIsGood; }

private:
    std::span<const uint8_t> m_File;
    bool m_bIsGood;
    size_t m_Next;
};

static std::string GetName(const char (&Name)[CpfWay::kNameSize])
{
    std::string Text(Name, strnlen(Name, std::size(Name)));
    std::transform(Text.begin(), Text.end(), Text.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    return Text;
}

static PathFile::Key MakeKey(const CpfKey& Source) noexcept
{
    const auto ToVector = [](const float (&Numbers)[3]) { return CVector{ Numbers[0], Numbers[1], Numbers[2] }; };

    PathFile::Key Key;
    Key.m_Seconds = static_cast<float>(Source.m_Frame) / kFramesPerSecond;
    Key.m_Matrix.SetColumn(kLeftColumn, ToVector(Source.m_Axes[0]));
    Key.m_Matrix.SetColumn(kUpColumn, ToVector(Source.m_Axes[1]));
    Key.m_Matrix.SetColumn(kForwardColumn, ToVector(Source.m_Axes[2]));
    Key.m_Matrix.SetColumn(kTranslationColumn, ToVector(Source.m_Place));
    Key.m_Data = Source;

    return Key;
}

/**
 * @brief In 0x14040DAC0 (read), by the numbers 0x37 and 0x1D of the maps; that these are the two is inferred from the names of the actions
 * that the player does there.
 */
void PathFile::Mend(Key& Mended, size_t Number, std::string_view Level) noexcept
{
    static constexpr float kUpwards = -0.0349066f; // two degrees, 0x140BA5200
    static constexpr float kSeconds = 1.8333334f;
    static constexpr float kLeft = -1.0f; // 0x140D4F0D4
    static constexpr size_t kTurned = 4;
    static constexpr size_t kLater = 5;
    static constexpr size_t kMoved = 2;

    if (Level == "c_tokyo_field_01" && Number == kTurned)
    {
        Mended.m_Matrix = Mended.m_Matrix * tp::K_MATH::MakeRotationX(kUpwards);
    }
    else if (Level == "c_tokyo_field_01" && Number == kLater)
    {
        Mended.m_Seconds = kSeconds;
    }
    else if (Level == "b_castle_field_02" && Number == kMoved)
    {
        CVector Place = Mended.m_Matrix.GetColumn(kTranslationColumn);
        Place.m_X = kLeft;
        Mended.m_Matrix.SetColumn(kTranslationColumn, Place);
    }
}

PathFile::PathFile(std::span<const uint8_t> File, std::string_view Level)
{
    static constexpr int32_t kMostWays = 32; // as many as retail reads

    PathReader Header(File, 0);
    const auto Start = Header.Read<CpfHeader>();

    if (!Header.IsGood() || memcmp(Start.m_Magic, "CPF", sizeof(Start.m_Magic)) != 0 || Start.m_Version != CpfHeader::kVersion)
    {
        return;
    }

    bool IsGood = true;

    for (int32_t Index = 0; Index < std::min(Start.m_WayCount, kMostWays) && IsGood; ++Index)
    {
        PathReader Reader(File, Header.Read<int32_t>());
        Way& New = m_Ways.emplace_back();
        New.m_Header = Reader.Read<CpfWay>();
        New.m_Name = GetName(New.m_Header.m_Name);

        for (int32_t Key = 0; Key < New.m_Header.m_KeyCount && Reader.IsGood(); ++Key)
        {
            New.m_Keys.push_back(MakeKey(Reader.Read<CpfKey>()));

            if (New.m_Header.m_Kind == CpfWay::Kind::Camera)
            {
                Mend(New.m_Keys.back(), static_cast<size_t>(Key), Level);
            }
        }

        const auto MotionCount = Reader.Read<int32_t>();

        for (int32_t Motion = 0; Motion < MotionCount && Reader.IsGood(); ++Motion)
        {
            const auto Named = Reader.Read<CpfMotion>();
            New.m_Motions.insert_or_assign(Named.m_Number, GetName(Named.m_Name));
        }

        IsGood = Header.IsGood() && Reader.IsGood();
    }

    const auto SceneCount = Header.Read<int32_t>();
    PathReader Reader(File, Header.Read<int32_t>());

    for (int32_t Scene = 0; Scene < SceneCount && IsGood; ++Scene)
    {
        m_Scenes.push_back(Reader.Read<CpfScene>());
        IsGood = Header.IsGood() && Reader.IsGood();
    }

    if (!IsGood)
    {
        capgras::Log("a file with ways is damaged");
        m_Ways.clear();
        m_Scenes.clear();
    }
}

// ---- On the way -------------------------------------------------------------------------------------------------------------------------

/** @brief A curve through two points, by way of what lies before and behind them. 0x140409B10 and 0x140409750 (read). */
class PathCurve
{
public:
    static constexpr size_t kPoints = 4;

    explicit PathCurve(const std::array<CVector, kPoints>& Points) noexcept : m_Points(Points) {}

    /** @brief At a share of the numbers from the second point to the third; the lengths of the steps differ. */
    CVector Get(float Share) const noexcept
    {
        const float Square = Share * Share;
        const float Cube = Square * Share;

        return m_Points[0] * (Square - (Cube + Share) * 0.5f) + m_Points[1] * (Cube * 1.5f - Square * 2.5f + 1.0f) +
               m_Points[2] * (Square + Square - Cube * 1.5f + Share * 0.5f) + m_Points[3] * ((Cube - Square) * 0.5f);
    }

    /** @brief The same by the length of the way. */
    CVector GetEvenly(float Share) const noexcept
    {
        const float Wanted = GetLength() * Share;

        if (Wanted <= 0.0f)
        {
            return Get(0.0f);
        }

        CVector Last = m_Points[1];
        float Passed = 0.0f;
        float Before = 0.0f;

        for (int32_t Step = 1; Step <= kSteps; ++Step)
        {
            const float Now = static_cast<float>(Step) / kSteps;
            const CVector Next = Get(Now);
            const float Sum = Passed + tp::K_MATH::GetLength(Next - Last);

            if (Sum >= Wanted)
            {
                return Get(Sum > Passed ? (Wanted - Passed) / (Sum - Passed) * (Now - Before) + Before : Now);
            }

            Last = Next;
            Passed = Sum;
            Before = Now;
        }

        return Get(1.0f);
    }

private:
    static constexpr int32_t kSteps = 64;

    float GetLength(void) const noexcept
    {
        CVector Last = m_Points[1];
        float Sum = 0.0f;

        for (int32_t Step = 1; Step <= kSteps; ++Step)
        {
            const CVector Next = Get(static_cast<float>(Step) / kSteps);
            Sum += tp::K_MATH::GetLength(Next - Last);
            Last = Next;
        }

        return Sum;
    }

    std::array<CVector, kPoints> m_Points;
};

size_t PathFile::Way::FindKey(float Seconds, float& Share) const noexcept
{
    const auto Next = std::ranges::find_if(m_Keys, [Seconds](const Key& Other) { return Other.m_Seconds > Seconds; });
    const auto Behind = static_cast<size_t>(Next - m_Keys.begin());
    const size_t Found = Behind > 0 ? Behind - 1 : 0;

    Share = 1.0f;

    if (Found + 1 < m_Keys.size())
    {
        Share = (Seconds - m_Keys[Found].m_Seconds) / (m_Keys[Found + 1].m_Seconds - m_Keys[Found].m_Seconds);
    }

    return Found;
}

CMatrix PathFile::Way::GetMatrix(size_t Key, float Share) const
{
    static constexpr size_t kLeastForCurve = 3;

    if (m_Keys.empty())
    {
        return {};
    }

    if (Key + 1 >= m_Keys.size())
    {
        return m_Keys.back().m_Matrix;
    }

    const CMatrix& From = m_Keys[Key].m_Matrix;
    const CMatrix& To = m_Keys[Key + 1].m_Matrix;

    if (m_Keys[Key].m_Data.m_bIsSmooth == 0 || m_Keys.size() < kLeastForCurve)
    {
        const CVector Place = tp::K_MATH::Lerp(From.GetColumn(kTranslationColumn), To.GetColumn(kTranslationColumn), Share);

        return tp::K_MATH::MakeTransform(Place, tp::K_MATH::Slerp(tp::K_MATH::GetRotation(From), tp::K_MATH::GetRotation(To), Share), 1.0f);
    }

    // At the ends of the way the last point counts twice.
    const CMatrix* const pAround[] = { &m_Keys[Key > 0 ? Key - 1 : 0].m_Matrix, &From, &To,
                                       &m_Keys[std::min(Key + 2, m_Keys.size() - 1)].m_Matrix };

    std::array<CVector, PathCurve::kPoints> Places;
    std::array<CVector, PathCurve::kPoints> Aheads; // a metre before each of them
    std::array<CVector, PathCurve::kPoints> Lefts;

    for (size_t Point = 0; Point < PathCurve::kPoints; ++Point)
    {
        Places[Point] = pAround[Point]->GetColumn(kTranslationColumn);
        Aheads[Point] = Places[Point] + pAround[Point]->GetColumn(kForwardColumn);
        Lefts[Point] = pAround[Point]->GetColumn(kLeftColumn);
    }

    const CVector Place = PathCurve(Places).GetEvenly(Share);
    const CVector Ahead = tp::K_MATH::Normalize(PathCurve(Aheads).GetEvenly(Share) - Place);
    const CVector Up = tp::K_MATH::Normalize(tp::K_MATH::Cross(Ahead, tp::K_MATH::Normalize(PathCurve(Lefts).Get(Share))));

    CMatrix Result;
    Result.SetColumn(kLeftColumn, tp::K_MATH::Cross(Up, Ahead));
    Result.SetColumn(kUpColumn, Up);
    Result.SetColumn(kForwardColumn, Ahead);
    Result.SetColumn(kTranslationColumn, Place);

    return Result;
}

float PathFile::Way::GetValue(size_t Key, float Share, CpfKey::Value Which, float Default) const noexcept
{
    float From = Default;

    for (size_t Before = std::min(Key + 1, m_Keys.size()); Before-- > 0;)
    {
        if (m_Keys[Before].m_Data.m_Values[Which] >= 0.0f)
        {
            From = m_Keys[Before].m_Data.m_Values[Which];
            break;
        }
    }

    const float To = Key + 1 < m_Keys.size() ? m_Keys[Key + 1].m_Data.m_Values[Which] : -1.0f;

    return To >= 0.0f ? From + (To - From) * Share : From;
}

// ---- Somebody on it ---------------------------------------------------------------------------------------------------------------------

PathPlayer::PathPlayer(const PathFile::Way& Way, float Speed, bool Loops) : m_pWay(&Way), m_Speed(Speed), m_bLoops(Loops)
{
    Look();
    m_bIsAtNewKey = !Way.m_Keys.empty();
}

const PathFile::Key* PathPlayer::GetKey(void) const noexcept
{
    return m_pWay != nullptr && m_Key < m_pWay->m_Keys.size() ? &m_pWay->m_Keys[m_Key] : nullptr;
}

float PathPlayer::GetValue(CpfKey::Value Which, float Default) const noexcept
{
    return m_pWay != nullptr ? m_pWay->GetValue(m_Key, m_Share, Which, Default) : Default;
}

void PathPlayer::Look(void)
{
    m_Key = m_pWay->FindKey(m_Seconds, m_Share);
    m_Matrix = m_pWay->GetMatrix(m_Key, m_Share);

    // The end of 0x14040A760 (read).
    const CpfWay& Header = m_pWay->m_Header;
    const PathFile::Key* const pKey = GetKey();

    if (Header.m_bIsOnFloor == 0 || Header.m_FloorDepth < 0.0f || pKey == nullptr || pKey->m_Data.m_bLeavesFloor != 0)
    {
        return;
    }

    const CVector Place = m_Matrix.GetColumn(kTranslationColumn);
    const CollisionHit Floor = CollisionWorld::GetInstance().CheckFloor(Place, Header.m_FloorDepth, Header.m_FloorDepth * 2.0f);
    m_Matrix.SetColumn(kTranslationColumn, (Floor.m_bHit ? Floor.m_Point : Place) + CVector{ 0.0f, Header.m_FloorHeight, 0.0f });
}

void PathPlayer::Advance(float Seconds)
{
    if (m_pWay == nullptr)
    {
        return;
    }

    const float Length = m_pWay->GetLength();
    const size_t Before = m_Key;
    m_Seconds += Seconds * m_Speed;
    const bool BeginsAgain = m_Seconds > Length && m_bLoops;
    m_Seconds = BeginsAgain ? m_Seconds - Length : std::min(m_Seconds, Length);

    // When a way begins again, retail looks for the key twice, and so nothing begins that belongs to the first one.
    Look();
    m_bIsAtNewKey = !BeginsAgain && m_Key != Before;
}
