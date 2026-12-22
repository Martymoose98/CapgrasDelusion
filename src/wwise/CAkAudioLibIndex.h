#pragma once

#include "wwise/CAkAction.h"
#include "wwise/CAkAttenuation.h"
#include "wwise/CAkEvent.h"
#include "wwise/CAkFxBase.h"
#include "wwise/CAkIndexable.h"
#include "wwise/CAkModulator.h"
#include "wwise/CAkParameterNodeBase.h"
#include "wwise/CAkStateMgr.h"

/**
 * @brief Every object of the loaded banks, by kind and number. After Wwise's class of that name; retail's is at 0x145227E08, a row of
 * tables of 64 bytes: nodes, buses, states, events, actions and more (0x14098E020 and 0x1409BCC90, read).
 */
class CAkAudioLibIndex
{
public:
    // Destroyed from the last to the first: what points comes after what it points at.
    CAkIndexItem<CAkState> m_States;
    CAkIndexItem<CAkFxBase> m_ShareSets; // plug-ins that several nodes can use
    CAkIndexItem<CAkFxBase> m_CustomFx;  // plug-ins of one node
    CAkIndexItem<CAkModulator> m_Modulators;
    CAkIndexItem<CAkAttenuation> m_Attenuations; // +0x180
    CAkIndexItem<CAkBus> m_Buses;
    CAkIndexItem<CAkParameterNodeBase> m_Nodes;
    CAkIndexItem<CAkEvent> m_Events;
    CAkIndexItem<CAkAction> m_Actions;

    // Who follows a group of states. Who is gone is not found by its number any more.
    std::unordered_multimap<uint32_t, AkNodeRef> m_StateUsers;
};
