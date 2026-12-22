#include "libtp/mot/Cjf.h"

#include <cstring>

#include "capgras/ByteRange.h"

namespace tp::mot
{

static constexpr char kMagic[4] = { 'C', 'J', 'F', '\x01' };
static constexpr uint32_t kHierarchyTables = 3; // parents, first children, next siblings
static constexpr uint32_t kFloatsPerMatrix = 16;
static constexpr int32_t kRowsPerMatrix = 4;

template <typename T>
static const T* At(std::span<const uint8_t> File, uint32_t Offset) noexcept
{
    return reinterpret_cast<const T*>(File.data() + Offset);
}

static bool HasWholeNames(const CjfHeader::BoneName* Names, uint32_t Count) noexcept
{
    for (uint32_t Bone = 0; Bone < Count; ++Bone)
    {
        if (memchr(Names[Bone].m_Name, '\0', CjfHeader::BoneName::kSize) == nullptr)
        {
            return false;
        }
    }

    return true;
}

Cjf::Cjf(std::span<const uint8_t> File)
{
    const auto* Header = reinterpret_cast<const CjfHeader*>(File.data());

    if (File.size() < sizeof(CjfHeader) || memcmp(Header->m_Magic, kMagic, sizeof(kMagic)) != 0 || Header->m_BoneCount > kMaxBones)
    {
        return;
    }

    const capgras::ByteRange Bytes(File.data(), File.size());
    const uint32_t Count = Header->m_BoneCount;

    m_pNames = At<CjfHeader::BoneName>(File, Header->m_BoneNames);
    m_pLengths = At<float>(File, Header->m_Lengths);
    m_pParents = At<int16_t>(File, Header->m_Hierarchy);
    m_pInverseRestMatrices = At<float>(File, Header->m_InverseRestMatrices);
    m_pRestPose = At<BonePose>(File, Header->m_RestPose);

    const bool Fits = Bytes.ContainsText(Header->m_Name) && Bytes.ContainsArray(m_pNames, Count) &&
                      Bytes.ContainsArray(m_pLengths, Count) && Bytes.ContainsArray(m_pParents, Count * kHierarchyTables) &&
                      Bytes.ContainsArray(m_pInverseRestMatrices, Count * kFloatsPerMatrix) && Bytes.ContainsArray(m_pRestPose, Count);

    if (Fits && HasWholeNames(m_pNames, Count) && FindOrder(static_cast<int32_t>(Count)))
    {
        m_pHeader = Header;
    }
}

/** @brief Fails if a parent is no bone, or if the bones go round in a circle. */
bool Cjf::FindOrder(int32_t Count)
{
    std::vector<bool> Placed(static_cast<size_t>(Count));
    std::vector<int32_t> Waiting;

    for (int32_t Bone = 0; Bone < Count; ++Bone)
    {
        // Climb until a bone that has its place already, then come down again.
        for (int32_t Next = Bone; Next >= 0 && !Placed[static_cast<size_t>(Next)]; Next = m_pParents[Next])
        {
            Waiting.push_back(Next);

            if (m_pParents[Next] >= Count || Waiting.size() > static_cast<size_t>(Count))
            {
                return false;
            }
        }

        for (; !Waiting.empty(); Waiting.pop_back())
        {
            Placed[static_cast<size_t>(Waiting.back())] = true;
            m_Order.push_back(static_cast<uint8_t>(Waiting.back()));
        }
    }

    return true;
}

int32_t Cjf::FindBone(const char* Name) const noexcept
{
    for (int32_t Bone = 0; Bone < GetBoneCount(); ++Bone)
    {
        if (Name != nullptr && _strnicmp(Name, GetBoneName(Bone), CjfHeader::BoneName::kSize) == 0)
        {
            return Bone;
        }
    }

    return kNoBone;
}

std::vector<int32_t> Cjf::GetBranch(int32_t Bone) const
{
    std::vector<bool> Below(static_cast<size_t>(GetBoneCount()));
    std::vector<int32_t> Branch;

    for (const int32_t Next : m_Order)
    {
        const int32_t Parent = GetParent(Next);

        if (Next == Bone || (Parent >= 0 && Below[static_cast<size_t>(Parent)]))
        {
            Below[static_cast<size_t>(Next)] = true;
            Branch.push_back(Next);
        }
    }

    return Branch;
}

std::span<const BonePose> Cjf::GetRestPose(void) const noexcept { return { m_pRestPose, static_cast<size_t>(GetBoneCount()) }; }

K_MATH::CMatrix Cjf::GetInverseRestMatrix(int32_t Bone) const noexcept
{
    const float* Stored = m_pInverseRestMatrices + static_cast<size_t>(Bone) * kFloatsPerMatrix;
    K_MATH::CMatrix Matrix;

    for (int32_t Row = 0; Row < kRowsPerMatrix; ++Row)
    {
        for (int32_t Column = 0; Column < kRowsPerMatrix; ++Column)
        {
            Matrix.m_Rows[Row][Column] = Stored[Column * kRowsPerMatrix + Row];
        }
    }

    return Matrix;
}

} // namespace tp::mot
