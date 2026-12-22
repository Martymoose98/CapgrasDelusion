#pragma once

#include "game/EventSceneText.h"
#include "libtp/fwk/ResActionCommand.h"
#include "libtp/res/ResourcePack.h"

/** @brief The blurs in the lists beside a scene's text: 221, 223, 224 and 236. False for another command. A part of 0x140389F40. */
bool ReadEventBlur(const tp::fwk::ActionCommand& Command, EventBlock& Block);

/** @brief Whether ReadEventBlur knows a type. */
bool IsEventBlur(uint32_t Type) noexcept;

/**
 * @brief What of the blurs of a cut, or of the whole scene, begins between two times of it, in seconds; and those that are told anew in every
 * frame. A part of 0x140397930 (read).
 * @param pFiles the PACK of the scene's text, with the curves; null for none
 */
void RunEventBlurs(const EventBlock& Block, float Now, float Before, bool IsFirst, const tp::res::ResourcePack* pFiles);
