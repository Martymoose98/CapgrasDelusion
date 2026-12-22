#include "game/TextCalls.h"

#include <charconv>
#include <string>

#include "capgras/Log.h"
#include "game/GameProgress.h"
#include "game/ScriptCallbacks.h"
#include "game/TextTable.h"

static constexpr std::string_view kSeparator = ",";

/** @brief The whole of a text as a number; false for anything else. */
template <typename Number>
static bool ReadNumber(std::string_view Text, Number& Value) noexcept
{
    const auto Result = std::from_chars(Text.data(), Text.data() + Text.size(), Value);

    return Result.ec == std::errc() && Result.ptr == Text.data() + Text.size();
}

/** @brief 0x1400D8290 (read): numbers go as numbers, everything else as a text. */
static void CallFunction(std::string_view Rest, int32_t FirstArgument)
{
    const std::string Name(TakeTextUntil(Rest, kSeparator));
    ScriptValues Arguments;
    Arguments.Add(FirstArgument);

    while (!Rest.empty())
    {
        std::string_view Argument = TakeTextUntil(Rest, kSeparator);
        int32_t Whole = 0;
        float Fraction = 0.0f;

        if (ReadNumber(Argument, Whole))
        {
            Arguments.Add(Whole);
        }
        else if (ReadNumber(Argument, Fraction))
        {
            Arguments.Add(Fraction);
        }
        else
        {
            const size_t First = Argument.find_first_not_of('"');
            Argument.remove_prefix(First != std::string_view::npos ? First : Argument.size());
            Argument = Argument.substr(0, Argument.find('"'));
            Arguments.Add(std::string(Argument).c_str());
        }
    }

    ScriptCallbacks::GetInstance().Request(Name.c_str(), &Arguments);
}

/** @brief 0x1400D8A60 (read in part): of the kinds only B is there, which stands for the flags of the first game. */
static void SetFlag(std::string_view Rest)
{
    const std::string_view Kind = TakeTextUntil(Rest, kSeparator);
    int32_t Number = 0;

    if (Kind != "B" || !ReadNumber(TakeTextUntil(Rest, kSeparator), Number))
    {
        capgras::NotBuilt(0x1400D8A60, "other flags than those of kind B in a text");
        return;
    }

    GameProgress::GetInstance().SetFlag(GameProgress::Set::Game, Number, Rest == "TRUE");
}

void RunTextCalls(std::string_view Calls, int32_t FirstArgument)
{
    static constexpr int32_t kMostCalls = 16;
    static constexpr std::string_view kCall = "CB=";
    static constexpr std::string_view kFlag = "FLAG=";

    for (int32_t Count = 0; Count < kMostCalls; ++Count)
    {
        TakeTextUntil(Calls, "<");

        if (Calls.empty())
        {
            return;
        }

        std::string_view Tag = TakeTextUntil(Calls, ">");

        if (Tag.starts_with(kCall))
        {
            Tag.remove_prefix(kCall.size());
            CallFunction(Tag, FirstArgument);
        }
        else if (Tag.starts_with(kFlag))
        {
            Tag.remove_prefix(kFlag.size());
            SetFlag(Tag);
        }
    }
}
