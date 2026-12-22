#pragma once

#include <optional>
#include <string_view>

#include "game/ActorMan.h"
#include "game/CRunner.h"

/**
 * @brief Which class an actor has by the name of its model, and how fast it is. The program fills a list of 289 names when it starts
 * (0x140005AA0) and has the speeds by class (0x14110AC40); here are only those whose class is built (both measured). The name is ours.
 */
struct ActorKind
{
    std::string_view m_Model;
    ActorMan::ClassNumber m_Class;
    RunnerSpeeds m_Speeds;
};

/** @brief Null for one that is not built. */
const ActorKind* FindActorKind(std::string_view Model) noexcept;
