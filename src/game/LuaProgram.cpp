#include "game/LuaProgram.h"

#include <algorithm>
#include <cstring>

using Value = LuaProgram::Value;

// ---- Reading ---------------------------------------------------------------------------------------------------------------------

class ProgramReader
{
public:
    explicit ProgramReader(std::span<const uint8_t> Bytes) noexcept : m_Bytes(Bytes) {}

    template <typename T>
    T Read(void) noexcept
    {
        T Result = {};

        if (Take(sizeof(T)))
        {
            memcpy(&Result, m_Bytes.data() + m_Offset - sizeof(T), sizeof(T));
        }

        return Result;
    }

    /** @brief A length that counts the zero at the end, and the letters. */
    std::string ReadText(void)
    {
        const size_t Length = m_SizeBytes == sizeof(uint64_t) ? static_cast<size_t>(Read<uint64_t>()) : Read<uint32_t>();

        if (Length == 0 || !Take(Length))
        {
            return {};
        }

        return { reinterpret_cast<const char*>(m_Bytes.data()) + m_Offset - Length, Length - 1 };
    }

    /** @brief How many of something follow, or none when they cannot. */
    size_t ReadCount(size_t ElementSize) noexcept
    {
        const auto Count = Read<uint32_t>();
        m_bIsDamaged = m_bIsDamaged || uint64_t{ Count } * ElementSize > m_Bytes.size() - m_Offset;

        return m_bIsDamaged ? 0 : Count;
    }

    bool ReadHeader(void) noexcept
    {
        static constexpr uint32_t kSignature = 0x61754C1B; // "\x1BLua"
        static constexpr uint8_t kVersion = 0x50;
        static constexpr uint8_t kIsLittleEndian = 1;
        static constexpr uint8_t kFieldBits[] = { 6, 8, 9, 9 }; // of an instruction: what to do, and with which three

        bool IsFine = Read<uint32_t>() == kSignature && Read<uint8_t>() == kVersion && Read<uint8_t>() == kIsLittleEndian;
        IsFine = IsFine && Read<uint8_t>() == sizeof(int32_t);
        m_SizeBytes = Read<uint8_t>();
        IsFine = IsFine && (m_SizeBytes == sizeof(uint32_t) || m_SizeBytes == sizeof(uint64_t)) && Read<uint8_t>() == sizeof(uint32_t);

        for (const uint8_t Bits : kFieldBits)
        {
            IsFine = IsFine && Read<uint8_t>() == Bits;
        }

        m_NumberBytes = Read<uint8_t>();
        IsFine = IsFine && (m_NumberBytes == sizeof(float) || m_NumberBytes == sizeof(double));

        return IsFine && Take(m_NumberBytes); // a number to compare with
    }

    void ReadFunction(LuaProgram::Function& Function, uint32_t Depth)
    {
        static constexpr uint32_t kMaxDepth = 32;

        if (Depth == kMaxDepth)
        {
            m_bIsDamaged = true;
            return;
        }

        ReadText();        // the source's name
        Read<uint32_t>(); // its line there
        Function.m_UpvalueCount = Read<uint8_t>();
        Function.m_ParameterCount = Read<uint8_t>();
        Read<uint8_t>(); // whether it takes any number of arguments
        Function.m_RegisterCount = Read<uint8_t>();

        Take(ReadCount(sizeof(uint32_t)) * sizeof(uint32_t)); // lines

        for (size_t Left = ReadCount(1); Left > 0 && !m_bIsDamaged; --Left) // the names of its variables, and where they live
        {
            ReadText();
            Take(2 * sizeof(uint32_t));
        }

        for (size_t Left = ReadCount(1); Left > 0 && !m_bIsDamaged; --Left) // the names of those from outside
        {
            ReadText();
        }

        for (size_t Left = ReadCount(1); Left > 0 && !m_bIsDamaged; --Left)
        {
            Function.m_Constants.push_back(ReadConstant());
        }

        const size_t FunctionCount = ReadCount(1);
        Function.m_Functions.reserve(FunctionCount); // others point at them

        for (size_t Left = FunctionCount; Left > 0 && !m_bIsDamaged; --Left)
        {
            ReadFunction(Function.m_Functions.emplace_back(), Depth + 1);
        }

        Function.m_Code.resize(ReadCount(sizeof(uint32_t)));

        for (uint32_t& Instruction : Function.m_Code)
        {
            Instruction = Read<uint32_t>();
        }
    }

    bool IsFine(void) const noexcept { return !m_bIsDamaged; }

private:
    bool Take(size_t Size) noexcept
    {
        m_bIsDamaged = m_bIsDamaged || Size > m_Bytes.size() - m_Offset;
        m_Offset += m_bIsDamaged ? 0 : Size;

        return !m_bIsDamaged;
    }

    Value ReadConstant(void)
    {
        enum Kind : uint8_t
        {
            Kind_Nil = 0,
            Kind_Number = 3,
            Kind_Text = 4,
        };

        switch (Read<uint8_t>())
        {
        case Kind_Nil:
            return {};
        case Kind_Number:
            return m_NumberBytes == sizeof(float) ? double{ Read<float>() } : Read<double>();
        case Kind_Text:
            return ReadText();
        default:
            m_bIsDamaged = true;
            return {};
        }
    }

    std::span<const uint8_t> m_Bytes;
    size_t m_Offset = 0;
    uint8_t m_SizeBytes = 0;
    uint8_t m_NumberBytes = 0;
    bool m_bIsDamaged = false;
};

std::optional<LuaProgram> LuaProgram::Read(std::span<const uint8_t> Bytes)
{
    ProgramReader Reader(Bytes);

    if (!Reader.ReadHeader())
    {
        return {};
    }

    LuaProgram Program;
    Program.m_Main = std::make_unique<Function>();
    Reader.ReadFunction(*Program.m_Main, 0);

    return Reader.IsFine() ? std::optional(std::move(Program)) : std::nullopt;
}

// ---- Carrying out ----------------------------------------------------------------------------------------------------------------

/** @brief The instructions of Lua 5.0 that are known here. */
enum class LuaOpcode : uint8_t
{
    Move = 0,
    LoadConstant = 1,
    LoadBool = 2,
    LoadNil = 3,
    GetGlobal = 5,
    SetGlobal = 7,
    SetTable = 9,
    NewTable = 10,
    Jump = 20,
    Equal = 21,
    Less = 22,
    LessOrEqual = 23,
    Test = 24,
    Call = 25,
    TailCall = 26,
    Return = 27,
    SetList = 31,
    Closure = 34,
};

/** @brief What to do, and three operands; the last two together are one longer number. */
struct LuaInstruction
{
    explicit LuaInstruction(uint32_t Bits) noexcept
        : m_Opcode(static_cast<LuaOpcode>(Bits & 0x3F)), m_A(Bits >> 24), m_B(Bits >> 15 & 0x1FF), m_C(Bits >> 6 & 0x1FF),
          m_BC(Bits >> 6 & 0x3FFFF)
    {
    }

    LuaOpcode m_Opcode;
    uint32_t m_A;
    uint32_t m_B;
    uint32_t m_C;
    uint32_t m_BC;
};

static bool IsTrue(const Value& Which) noexcept
{
    const bool* const pBool = std::get_if<bool>(&Which);

    return pBool != nullptr ? *pBool : !std::holds_alternative<std::monostate>(Which);
}

bool LuaRunner::Call(const std::string& Name)
{
    static constexpr uint32_t kMaxSteps = 100000;

    const auto Found = m_Globals.find(Name);
    m_StepsLeft = kMaxSteps;

    return Found != m_Globals.end() && CallValue(Value(Found->second), {}, 0).has_value();
}

std::optional<LuaRunner::Values> LuaRunner::CallValue(const Value& Callee, std::span<const Value> Arguments, uint32_t Depth)
{
    if (const auto* const ppFunction = std::get_if<const LuaProgram::Function*>(&Callee))
    {
        return Run(**ppFunction, Arguments, Depth + 1);
    }

    // Names that the program does not have stand for themselves.
    if (const auto* const pName = std::get_if<std::string>(&Callee))
    {
        return Values{ m_Host.Call(*pName, Arguments) };
    }

    return {};
}

std::optional<LuaRunner::Values> LuaRunner::Run(const LuaProgram::Function& Function, std::span<const Value> Arguments, uint32_t Depth)
{
    static constexpr uint32_t kMaxDepth = 32;
    static constexpr uint32_t kFirstConstant = 250; // operands from here on are constants
    static constexpr uint32_t kJumpBias = 131071;
    static constexpr size_t kMostResults = 512; // that an instruction can name

    if (Depth == kMaxDepth)
    {
        return {};
    }

    m_StepsLeft = Depth == 0 && m_StepsLeft == 0 ? static_cast<uint32_t>(Function.m_Code.size()) : m_StepsLeft;
    Values Registers(size_t{ Function.m_RegisterCount } + kMostResults);
    std::copy_n(Arguments.begin(), std::min<size_t>(Arguments.size(), Function.m_ParameterCount), Registers.begin());
    size_t Top = 0; // behind the last result of a call that gives any number of them

    const auto Get = [&Function, &Registers](uint32_t Operand) -> Value
    {
        if (Operand < kFirstConstant)
        {
            return Registers[Operand];
        }

        return Operand - kFirstConstant < Function.m_Constants.size() ? Function.m_Constants[Operand - kFirstConstant] : Value();
    };

    for (size_t Next = 0; Next < Function.m_Code.size() && m_StepsLeft > 0; --m_StepsLeft)
    {
        const LuaInstruction Step(Function.m_Code[Next++]);
        Value& Target = Registers[Step.m_A];
        const Value Constant = Step.m_BC < Function.m_Constants.size() ? Function.m_Constants[Step.m_BC] : Value();
        const auto* const pName = std::get_if<std::string>(&Constant);

        switch (Step.m_Opcode)
        {
        case LuaOpcode::Move:
            Target = Value(Registers[Step.m_B]);
            break;

        case LuaOpcode::LoadConstant:
            Target = Constant;
            break;

        case LuaOpcode::LoadBool:
            Target = Step.m_B != 0;
            Next += Step.m_C != 0 ? 1 : 0;
            break;

        case LuaOpcode::LoadNil:
            for (size_t Index = Step.m_A; Index <= Step.m_B; ++Index)
            {
                Registers[Index] = {};
            }

            break;

        case LuaOpcode::GetGlobal:
        {
            const auto Found = pName != nullptr ? m_Globals.find(*pName) : m_Globals.end();
            Target = Found != m_Globals.end() ? Found->second : Constant;

            break;
        }

        case LuaOpcode::SetGlobal:
            if (pName != nullptr)
            {
                m_Globals[*pName] = Target;
            }

            break;

        // A table is nothing at all here. The programs make a few before they name their functions.
        case LuaOpcode::NewTable:
            Target = {};
            break;

        case LuaOpcode::SetTable:
        case LuaOpcode::SetList:
            break;

        case LuaOpcode::Closure:
            if (Step.m_BC >= Function.m_Functions.size())
            {
                return {};
            }

            // What it takes from outside stands behind it, an instruction each. It is not kept: a function that asks for it is given up.
            Target = &Function.m_Functions[Step.m_BC];
            Next += Function.m_Functions[Step.m_BC].m_UpvalueCount;
            break;

        case LuaOpcode::Jump:
            Next += size_t{ Step.m_BC } - kJumpBias;
            break;

        case LuaOpcode::Equal:
            Next += (Get(Step.m_B) == Get(Step.m_C)) != (Step.m_A != 0) ? 1 : 0;
            break;

        case LuaOpcode::Less:
        case LuaOpcode::LessOrEqual:
        {
            const Value Left = Get(Step.m_B);
            const Value Right = Get(Step.m_C);
            const double* const pLeft = std::get_if<double>(&Left);
            const double* const pRight = std::get_if<double>(&Right);

            if (pLeft == nullptr || pRight == nullptr)
            {
                return {};
            }

            const bool IsSo = Step.m_Opcode == LuaOpcode::Less ? *pLeft < *pRight : *pLeft <= *pRight;
            Next += IsSo != (Step.m_A != 0) ? 1 : 0;

            break;
        }

        case LuaOpcode::Test:
            if (IsTrue(Registers[Step.m_B]) == (Step.m_C != 0))
            {
                Target = Value(Registers[Step.m_B]);
            }
            else
            {
                ++Next;
            }

            break;

        case LuaOpcode::Call:
        case LuaOpcode::TailCall:
        {
            const size_t First = size_t{ Step.m_A } + 1;
            const size_t End = Step.m_B != 0 ? First + Step.m_B - 1 : std::max(Top, First);
            const std::optional<Values> Results = CallValue(Value(Target), std::span(Registers).subspan(First, End - First), Depth);

            if (!Results || Step.m_Opcode == LuaOpcode::TailCall)
            {
                return Results;
            }

            const size_t Wanted = Step.m_C != 0 ? Step.m_C - 1 : std::min(Results->size(), kMostResults);
            Top = Step.m_A + Wanted;

            for (size_t Index = 0; Index < Wanted; ++Index)
            {
                Registers[Step.m_A + Index] = Index < Results->size() ? (*Results)[Index] : Value();
            }

            break;
        }

        case LuaOpcode::Return:
        {
            const size_t End = Step.m_B != 0 ? size_t{ Step.m_A } + Step.m_B - 1 : std::max<size_t>(Top, Step.m_A);

            return Values(Registers.begin() + Step.m_A, Registers.begin() + static_cast<ptrdiff_t>(End));
        }

        default:
            return {};
        }
    }

    return {};
}

double GetNumber(std::span<const Value> Values, size_t Index, double Missing) noexcept
{
    const double* const pNumber = Index < Values.size() ? std::get_if<double>(&Values[Index]) : nullptr;

    return pNumber != nullptr ? *pNumber : Missing;
}
