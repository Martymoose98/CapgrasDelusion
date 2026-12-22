#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

/**
 * @brief A compiled Lua 5.0 program, as the packages of the maps bring it (.lub): the game's own tool made it, from source nobody has. Read
 * after the layout that Lua 5.0 documents in its own source (lundump.c, lopcodes.h); this code is ours.
 */
class LuaProgram
{
public:
    struct Function;

    /** @brief What a script calculates with. Tables are not among it. */
    using Value = std::variant<std::monostate, bool, double, std::string, const Function*>;

    struct Function
    {
        uint8_t m_UpvalueCount = 0;
        uint8_t m_ParameterCount = 0;
        uint8_t m_RegisterCount = 0;
        std::vector<Value> m_Constants;
        std::vector<Function> m_Functions; // those written inside of it
        std::vector<uint32_t> m_Code;
    };

    /** @brief Empty when the bytes are no such program. */
    static std::optional<LuaProgram> Read(std::span<const uint8_t> Bytes);

    const Function& GetMain(void) const noexcept { return *m_Main; }

private:
    std::unique_ptr<Function> m_Main;
};

/**
 * @brief Carries out simple functions of a program: calls, comparisons, jumps and names, which is all that the maps need to say what they
 * sound like (measured on all of them). Not Lua: no tables, closures, loops over lists or errors. A table is made as nil, and a function
 * that looks into one is given up. Ours, until the game's own Lua is there.
 */
class LuaRunner
{
public:
    /** @brief Who answers the functions that the program itself does not have: the game. */
    class Host
    {
    public:
        virtual ~Host(void) = default;
        virtual LuaProgram::Value Call(std::string_view Name, std::span<const LuaProgram::Value> Arguments) = 0;
    };

    LuaRunner(const LuaProgram& Program, Host& Game) : m_Program(Program), m_Host(Game) {}

    /** @brief Runs the program itself, which only gives names to its functions. */
    bool Start(void) { return Run(m_Program.GetMain(), {}, 0).has_value(); }

    bool Has(const std::string& Name) const { return m_Globals.contains(Name); }

    /** @brief False when there is no such function, or it was given up. */
    bool Call(const std::string& Name);

private:
    using Values = std::vector<LuaProgram::Value>;

    /** @brief Empty when it was given up. */
    std::optional<Values> Run(const LuaProgram::Function& Function, std::span<const LuaProgram::Value> Arguments, uint32_t Depth);
    std::optional<Values> CallValue(const LuaProgram::Value& Callee, std::span<const LuaProgram::Value> Arguments, uint32_t Depth);

    const LuaProgram& m_Program;
    Host& m_Host;
    std::unordered_map<std::string, LuaProgram::Value> m_Globals;
    uint32_t m_StepsLeft = 0;
};

/** @brief A number, or Missing for anything else. */
double GetNumber(std::span<const LuaProgram::Value> Values, size_t Index, double Missing = 0.0) noexcept;
