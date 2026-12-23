#include "tagscript/Machine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

namespace tagscript
{

/** @brief Retail's instructions by their numbers; the names are ours. Those that are left out do nothing. */
enum InstructionNumber : uint32_t
{
    PushConstant = 0x01,
    PushCopy = 0x02, // of one so far below the top
    Drop = 0x03,
    And = 0x04,
    Or = 0x05,
    Equal = 0x06, // nearly
    OtherInt = 0x07,
    Not = 0x08,
    LessInt = 0x09,
    AtMostInt = 0x0A,
    MoreInt = 0x0B,
    AtLeastInt = 0x0C,
    Less = 0x0D,
    AtMost = 0x0E,
    More = 0x0F,
    AtLeast = 0x10,
    Exchange = 0x11, // the top with one so far below it
    MakeInt = 0x12,
    MakeFloat = 0x13,
    AddInt = 0x14,
    Add = 0x15,
    SubtractInt = 0x16,
    Subtract = 0x17,
    Negate = 0x18,
    MultiplyInt = 0x19,
    Multiply = 0x1A,
    DivideInt = 0x1B,
    Divide = 0x1C,
    ShiftLeft = 0x1D,
    ShiftRight = 0x1E,
    Remainder = 0x1F,
    JumpAlways = 0x20,
    JumpByTable = 0x21,
    JumpIfSet = 0x22,
    JumpToTop = 0x23,
    CallGameStack = 0x24,
    CallGameCode = 0x25, // its arguments follow in the code
    PushLocal = 0x26,
    PopLocal = 0x27,
    ReturnToCaller = 0x28,
    CallFunction = 0x29,
    LocalEqualInt = 0x2A,
    LocalOtherInt = 0x2B,
    LocalMoreInt = 0x2C,
    LocalAtLeastInt = 0x2D,
    LocalLessInt = 0x2E,
    LocalAtMostInt = 0x2F,
    LocalMore = 0x30,
    LocalAtLeast = 0x31,
    LocalLess = 0x32,
    LocalAtMost = 0x33,
    Reserve = 0x34,
    PushGlobal = 0x35,
    PopGlobal = 0x36,
    ShrinkTo = 0x37, // to so many above the frame
};

/** @brief What lies at the beginning of a function's frame; its own values follow. */
enum FramePart : int32_t
{
    CallersFrame,
    ReturnPosition,
    ArgumentCount,
    FrameSize,
};

static constexpr uint32_t kWord = sizeof(uint32_t);
static constexpr float kNearly = 1.0e-6f;

/** @brief As the processor does it: what does not fit becomes the lowest number. */
static int32_t Truncate(float Number) noexcept
{
    static constexpr float kEnd = 2147483648.0f; // 2 to the 31st

    return Number >= -kEnd && Number < kEnd ? static_cast<int32_t>(Number) : std::numeric_limits<int32_t>::min();
}

/** @brief The lower 32 bits of a number that is made whole with 64. */
static uint32_t TruncateLong(float Number) noexcept
{
    static constexpr float kEnd = 9223372036854775808.0f; // 2 to the 63rd

    return Number >= -kEnd && Number < kEnd ? static_cast<uint32_t>(static_cast<int64_t>(Number)) : 0;
}

/** @brief The answer of most comparisons is a number like any other. */
static Value ToNumber(bool IsTrue) noexcept { return Value(IsTrue ? 1.0f : 0.0f); }
static Value ToInt(bool IsTrue) noexcept { return Value(IsTrue ? 1 : 0); }

// ---- the stack and the code ----------------------------------------------------------------------------------------------------

Value& Machine::At(int64_t Index) noexcept
{
    if (Index < 0 || Index >= static_cast<int64_t>(m_Stack.size()))
    {
        Fail();
        m_Nothing = {};

        return m_Nothing;
    }

    return m_Stack[static_cast<size_t>(Index)];
}

uint32_t Machine::ReadCode(size_t Position) noexcept
{
    const std::span<const uint8_t> Code = m_Program.GetCode();
    uint32_t Word = 0;

    if (Position > Code.size() || kWord > Code.size() - Position)
    {
        Fail();
        return Word;
    }

    memcpy(&Word, Code.data() + Position, kWord);

    return Word;
}

Value Machine::GetGlobal(uint32_t Number) const noexcept
{
    return Number < m_Stack.size() ? m_Stack[m_Stack.size() - 1 - Number] : Value();
}

// ---- calling -------------------------------------------------------------------------------------------------------------------

void Machine::SetProgram(const Program& New)
{
    m_Program = New;
    std::fill(m_Stack.begin(), m_Stack.end(), Value());
    m_Top = 0;
    m_Frame = 0;
    m_Position = 0;
    m_bHasFailed = !New.IsValid();

    Call(0);
}

void Machine::ResetStack(int32_t Top) noexcept
{
    m_Top = Top;
    m_Frame = Top;
    m_Position = GetCodeSize();
}

bool Machine::Begin(int32_t Function, std::span<const Value> Arguments)
{
    const std::optional<uint32_t> Start = m_Program.GetFunctionStart(Function);

    if (!Start || m_bHasFailed)
    {
        return false;
    }

    // Where it was, since a function of the game may call one of the program.
    Push(Value(m_Position));
    Push(Value(m_Frame));

    for (const Value Argument : Arguments)
    {
        Push(Argument);
    }

    // It returns to the end of the code, which is what ends it.
    const int32_t Frame = m_Top;
    Push(Value(0));
    Push(Value(GetCodeSize()));
    Push(Value(static_cast<int32_t>(Arguments.size())));
    m_Frame = Frame;
    m_Position = *Start;

    return true;
}

bool Machine::Resume(void)
{
    if (!m_bHasFailed && m_Position < GetCodeSize())
    {
        Run();
    }

    return !m_bHasFailed && m_Position < GetCodeSize();
}

Value Machine::Call(int32_t Function, std::span<const Value> Arguments)
{
    if (!Begin(Function, Arguments))
    {
        return {};
    }

    while (Resume())
    {
    }

    const Value Answer = Pop();
    m_Frame = Pop().GetInt();
    m_Position = Pop().GetBits();

    return Answer;
}

bool Machine::CallGameFromStack(uint32_t Number, uint32_t Count)
{
    const int32_t Before = m_Top;
    const int32_t First = Before - static_cast<int32_t>(Count);

    if (First < 0 || First > Before || Before > static_cast<int32_t>(m_Stack.size()))
    {
        Fail();
        return true;
    }

    const bool LetsGo = CallNative(Number, std::span<const Value>(m_Stack).subspan(static_cast<size_t>(First), Count));

    // What it has pushed takes the place of the arguments.
    const int32_t Answers = std::max(m_Top - Before, 0);

    for (int32_t Index = 0; Index < Answers; ++Index)
    {
        At(int64_t{ First } + Index) = At(int64_t{ Before } + Index);
    }

    m_Top = First + Answers;

    return LetsGo;
}

bool Machine::CallGameFromCode(uint32_t Number, uint32_t Position, uint32_t Count)
{
    static constexpr uint32_t kMostArguments = 64; // ours

    std::array<Value, kMostArguments> Arguments;

    if (Count > kMostArguments)
    {
        Fail();
        return true;
    }

    for (uint32_t Index = 0; Index < Count; ++Index)
    {
        Arguments[Index] = Value(ReadCode(Position + size_t{ Index } * kWord));
    }

    return CallNative(Number, std::span<const Value>(Arguments).first(Count));
}

// ---- the instructions ------------------------------------------------------------------------------------------------------------

void Machine::Compute(uint32_t Number)
{
    // Those with one value.
    switch (Number)
    {
    case Not: Top() = ToInt(Top().GetInt() == 0); return;
    case MakeInt: Top() = Value(Truncate(Top().GetFloat())); return;
    case MakeFloat: Top() = Value(static_cast<float>(Top().GetInt())); return;
    case Negate: Top() = Value(-Top().GetFloat()); return;
    default: break;
    }

    const Value Right = Pop();
    Value& Left = Top();
    const int32_t A = Left.GetInt();
    const int32_t B = Right.GetInt();
    const float X = Left.GetFloat();
    const float Y = Right.GetFloat();

    // Bits and remainders are taken of numbers that are held as floats.
    static constexpr int32_t kShiftMask = 31;
    const int32_t WholeX = Truncate(X);
    const int32_t WholeY = Truncate(Y);

    switch (Number)
    {
    case And: Left = Value(static_cast<float>(TruncateLong(X) & TruncateLong(Y))); break;
    case Or: Left = Value(static_cast<float>(TruncateLong(X) | TruncateLong(Y))); break;
    case Equal: Left = ToNumber(std::abs(Y - X) <= kNearly); break;
    case OtherInt: Left = ToInt(A != B); break;
    case LessInt: Left = ToInt(A < B); break;
    case AtMostInt: Left = ToInt(A <= B); break;
    case MoreInt: Left = ToInt(A > B); break;
    case AtLeastInt: Left = ToInt(A >= B); break;
    case Less: Left = ToNumber(X < Y); break;
    case AtMost: Left = ToNumber(X <= Y); break;
    case More: Left = ToNumber(X > Y); break;
    case AtLeast: Left = ToNumber(X >= Y); break;
    case AddInt: Left = Value(Left.GetBits() + Right.GetBits()); break;
    case Add: Left = Value(X + Y); break;
    case SubtractInt: Left = Value(Left.GetBits() - Right.GetBits()); break;
    case Subtract: Left = Value(X - Y); break;
    case MultiplyInt: Left = Value(Left.GetBits() * Right.GetBits()); break;
    case Multiply: Left = Value(X * Y); break;
    case Divide: Left = Value(X / Y); break;
    case ShiftLeft: Left = Value(static_cast<float>(WholeX << (WholeY & kShiftMask))); break;
    case ShiftRight: Left = Value(static_cast<float>(WholeX >> (WholeY & kShiftMask))); break;

    // The processor stops at a division by zero, and at the one whose answer does not fit; so does ours, but only the program.
    case DivideInt:
    case Remainder:
    {
        const int32_t Whole = Number == DivideInt ? A : WholeX;
        const int32_t Divisor = Number == DivideInt ? B : WholeY;

        if (Divisor == 0 || (Divisor == -1 && Whole == std::numeric_limits<int32_t>::min()))
        {
            Fail();
            break;
        }

        Left = Number == DivideInt ? Value(Whole / Divisor) : Value(static_cast<float>(Whole % Divisor));
        break;
    }

    default: break;
    }
}

void Machine::CompareLocal(uint32_t Number, Value Local, Value Constant)
{
    const int32_t A = Local.GetInt();
    const int32_t B = Constant.GetInt();
    const float X = Local.GetFloat();
    const float Y = Constant.GetFloat();
    bool IsTrue = false;

    switch (Number)
    {
    case LocalEqualInt: IsTrue = A == B; break;
    case LocalOtherInt: IsTrue = A != B; break;
    case LocalMoreInt: IsTrue = A > B; break;
    case LocalAtLeastInt: IsTrue = A >= B; break;
    case LocalLessInt: IsTrue = A < B; break;
    case LocalAtMostInt: IsTrue = A <= B; break;
    case LocalMore: IsTrue = X > Y; break;
    case LocalAtLeast: IsTrue = X >= Y; break;
    case LocalLess: IsTrue = X < Y; break;
    case LocalAtMost: IsTrue = X <= Y; break;
    default: break;
    }

    Push(ToInt(IsTrue));
}

void Machine::Run(void)
{
    static constexpr uint32_t kNumberMask = 0xFFFF;
    static constexpr uint32_t kLengthShift = 16;

    uint32_t Position = m_Position;

    while (!m_bHasFailed)
    {
        const uint32_t Header = ReadCode(Position);
        const uint32_t Number = Header & kNumberMask;
        const uint32_t Length = Header >> kLengthShift;
        const uint32_t First = Length >= kWord ? ReadCode(Position + kWord) : 0;
        const uint32_t Second = Length >= 2 * kWord ? ReadCode(Position + 2 * kWord) : 0;
        const int64_t Local = int64_t{ m_Frame } + static_cast<int32_t>(First);
        const int64_t BelowTop = int64_t{ m_Top } - 1 - static_cast<int32_t>(First);

        m_Position = Position; // a function of the game may call one of the program, which comes back to here
        Position += kWord + Length;

        switch (Number)
        {
        case PushConstant: Push(Value(First)); break;
        case PushCopy: Push(At(BelowTop)); break;
        case Drop: m_Top -= static_cast<int32_t>(First); break;
        case Exchange: std::swap(At(BelowTop), Top()); break;
        case PushLocal: Push(At(Local)); break;
        case PopLocal: At(Local) = Pop(); break;
        case PushGlobal: Push(GlobalAt(First)); break;
        case PopGlobal: GlobalAt(First) = Pop(); break;
        case Reserve: m_Top += static_cast<int32_t>(First); break;
        case ShrinkTo: m_Top = static_cast<int32_t>(Local); break;

        // The code has the places to which it jumps as floats.
        case JumpAlways: Position = TruncateLong(Value(First).GetFloat()); break;
        case JumpToTop: Position = TruncateLong(Pop().GetFloat()); break;

        case JumpIfSet:
            if (Pop().GetInt() != 0)
            {
                Position = TruncateLong(Value(First).GetFloat());
            }
            break;

        case JumpByTable: // which stays on the stack
            Position = TruncateLong(Value(ReadCode(m_Position + kWord + size_t{ Top().GetBits() } * kWord)).GetFloat());
            break;

        case CallGameStack:
            if (CallGameFromStack(First, Second))
            {
                m_Position = Position;
                return;
            }
            break;

        case CallGameCode: // its number, then as many arguments as there is room for
            if (CallGameFromCode(First, m_Position + 2 * kWord, Length / kWord - 1))
            {
                m_Position = Position;
                return;
            }
            break;

        case CallFunction:
        {
            const int32_t Frame = m_Top;
            Push(Value(m_Frame));
            Push(Value(Position));
            Push(Value(First));
            m_Frame = Frame;
            Position = Second;
            break;
        }

        // What the function leaves on the top takes the place of its arguments.
        case ReturnToCaller:
        {
            const Value Answer = Top();
            const int32_t Arguments = At(int64_t{ m_Frame } + ArgumentCount).GetInt();
            const int64_t Place = int64_t{ m_Frame } - Arguments;
            Position = At(int64_t{ m_Frame } + ReturnPosition).GetBits();
            m_Frame = At(int64_t{ m_Frame } + CallersFrame).GetInt();
            At(Place) = Answer;
            m_Top = static_cast<int32_t>(Place) + 1;

            if (Position >= GetCodeSize())
            {
                m_Position = Position;
                return;
            }

            break;
        }

        default:
            if (Number >= LocalEqualInt && Number <= LocalAtMost)
            {
                CompareLocal(Number, At(Local), Value(Second));
            }
            else if (Number >= And && Number <= Remainder)
            {
                Compute(Number);
            }
            break;
        }
    }
}

} // namespace tagscript
