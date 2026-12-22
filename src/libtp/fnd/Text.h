#pragma once

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace tp::fnd
{

/**
 * @brief The storage of libtp's fixed-size texts: a virtual destructor, then N characters in place. The names of the three
 * classes and their order are retail's (RTTI).
 */
template <typename CharType, int32_t N>
class TextImpl
{
public:
    TextImpl(void) noexcept { m_Text[0] = 0; }
    virtual ~TextImpl(void) = default;

    const CharType* Get(void) const noexcept { return m_Text; }
    bool IsEmpty(void) const noexcept { return m_Text[0] == 0; }

protected:
    CharType m_Text[N];
};

template <int32_t N>
class Text : public TextImpl<char, N>
{
public:
    Text(void) = default;
    explicit Text(const char* Source) noexcept { Set(Source); }

    /**
     * @brief Copies Source, cut to N - 1 characters; null empties the text. Read in the constructor of tp::res::ResourcePack
     * (0x1407B8720), where it is inlined.
     */
    void Set(const char* Source) noexcept
    {
        size_t Length = Source != nullptr ? strlen(Source) : 0;

        if (Length > kMaxLength)
        {
            Length = kMaxLength;
        }

        if (Length > 0)
        {
            memcpy(this->m_Text, Source, Length);
        }

        this->m_Text[Length] = '\0';
    }

    /**
     * @brief printf into the text, cut to N - 1 characters. 0x1402ABE00 for N = 256 (read).
     * @return false when it was cut. Retail returns printf's length, which nobody checks.
     */
    bool Format(const char* Pattern, ...) noexcept
    {
        va_list Arguments;
        va_start(Arguments, Pattern);
        const bool bFits = FormatList(Pattern, Arguments);
        va_end(Arguments);

        return bFits;
    }

protected:
    bool FormatList(const char* Pattern, va_list Arguments) noexcept
    {
        const int32_t Length = vsnprintf(this->m_Text, N, Pattern, Arguments);

        return Length >= 0 && Length < N;
    }

private:
    static constexpr size_t kMaxLength = N - 1;
};

/**
 * @brief A Text whose constructor formats it. 0x1403BE5B0 for N = 256 (read).
 */
template <int32_t N>
class TextFormat : public Text<N>
{
public:
    explicit TextFormat(const char* Pattern, ...) noexcept
    {
        va_list Arguments;
        va_start(Arguments, Pattern);
        this->FormatList(Pattern, Arguments);
        va_end(Arguments);
    }
};

} // namespace tp::fnd
