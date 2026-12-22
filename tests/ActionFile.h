#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "libtp/fnd/Hash.h"
#include "libtp/fwk/ResActionCommand.h"

/** @brief A .bact file, put together from lists of commands. Its texts, lists and commands lie one behind the other. */
class ActionFile
{
public:
    using Command = std::vector<uint8_t>;

    /** @brief The bytes of a command's fields; a text becomes a pointer to one. */
    template <typename... T>
    static Command Make(uint32_t Type, T... Fields)
    {
        Command Bytes(sizeof(Type));
        memcpy(Bytes.data(), &Type, sizeof(Type));
        (Append(Bytes, &Fields, sizeof(Fields)), ...);

        return Bytes;
    }

    void Add(const char* Name, std::vector<Command> Commands) { m_Lists[tp::fnd::HashText(Name)] = { Name, std::move(Commands) }; }

    std::vector<uint8_t> Write(void) const
    {
        static constexpr uint32_t kHeaderSize = 20;
        static constexpr uint32_t kVersion = 3;

        std::vector<uint8_t> File = { 'B', 'X', 'O', 'N' };
        const auto Put = [&File](auto Value) { Append(File, &Value, sizeof(Value)); };
        const auto Point = [&File](size_t From) // from there to the end
        {
            const int32_t Way = static_cast<int32_t>(File.size() - From);
            memcpy(File.data() + From, &Way, sizeof(Way));
        };

        Put(kVersion);
        Put(tp::fwk::ActionCommandParam::kTypeId);
        Put(uint32_t{});
        Put(static_cast<int32_t>(kHeaderSize - 16 + sizeof(uint32_t))); // over the type's name, which is empty
        Point(12);
        Put(uint32_t{});
        Put(static_cast<uint32_t>(m_Lists.size()));
        Put(static_cast<int32_t>(sizeof(int32_t)));

        const size_t First = File.size();
        File.resize(First + m_Lists.size() * sizeof(tp::fwk::ActionCommandList));
        size_t At = First;

        for (const auto& [Hash, List] : m_Lists)
        {
            const uint32_t Count = static_cast<uint32_t>(List.m_Commands.size());
            memcpy(File.data() + At, &Hash, sizeof(Hash));
            memcpy(File.data() + At + 16, &Count, sizeof(Count));
            Point(At + 4);
            Append(File, List.m_Name.c_str(), List.m_Name.size() + 1);
            Point(At + 20);

            const size_t Pointers = File.size();
            File.resize(Pointers + Count * sizeof(int32_t));

            for (uint32_t Index = 0; Index < Count; ++Index)
            {
                Point(Pointers + Index * sizeof(int32_t));
                Append(File, List.m_Commands[Index].data(), List.m_Commands[Index].size());
            }

            At += sizeof(tp::fwk::ActionCommandList);
        }

        return File;
    }

private:
    struct List
    {
        std::string m_Name;
        std::vector<Command> m_Commands;
    };

    static void Append(std::vector<uint8_t>& Bytes, const void* pBytes, size_t Count)
    {
        Bytes.insert(Bytes.end(), static_cast<const uint8_t*>(pBytes), static_cast<const uint8_t*>(pBytes) + Count);
    }

    std::map<uint32_t, List> m_Lists;
};

inline std::unique_ptr<tp::fwk::ResActionCommand> LoadActions(const std::vector<uint8_t>& File)
{
    auto Loaded = std::make_unique<tp::fwk::ResActionCommand>();
    Loaded->SetHeader(tp::fnd::HashTextPtr("test.bact"), File);
    Loaded->Init();

    return Loaded;
}
