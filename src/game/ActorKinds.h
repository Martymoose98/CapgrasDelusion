#pragma once

#include <optional>
#include <span>
#include <string_view>

#include "game/ActorMan.h"
#include "game/CRunner.h"

/**
 * @brief Which class an actor has by the name of its model, and how fast it is. The program fills a list of 289 names when it starts
 * (0x140005AA0), with the motions of each, and has the speeds by class (0x14110AC40); here are only those whose class is built, and
 * the motions of those who live by a program (both measured). The name is ours.
 */
struct ActorKind
{
    std::string_view m_Model;
    ActorMan::ClassNumber m_Class;
    RunnerSpeeds m_Speeds;

    /** @brief Only for those who live by a program: their motions by its numbers, that is what stands behind the model's name. */
    std::span<const std::string_view> m_Motions = {};

    /** @brief Whose program that is, if it is not named after the model itself. */
    std::string_view m_Program = {};

    std::string_view GetProgram(void) const noexcept { return m_Program.empty() ? m_Model : m_Program; }
};

/** @brief Null for one that is not built. */
const ActorKind* FindActorKind(std::string_view Model) noexcept;
