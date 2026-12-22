#pragma once

#include "wwise/CAkAction.h"
#include "wwise/CAkEvent.h"
#include "wwise/CAkIndexable.h"
#include "wwise/CAkParameterNodeBase.h"

/**
 * @brief Every object of the loaded banks, by kind and number. After Wwise's class of that name; retail's is at 0x145227E08, a row of
 * tables of 64 bytes: nodes, buses, states, events, actions and more (0x14098E020 and 0x1409BCC90, read).
 */
class CAkAudioLibIndex
{
public:
    // Destroyed from the last to the first: what points comes after what it points at.
    CAkIndexItem<CAkBus> m_Buses;
    CAkIndexItem<CAkParameterNodeBase> m_Nodes;
    CAkIndexItem<CAkEvent> m_Events;
    CAkIndexItem<CAkAction> m_Actions;
};
