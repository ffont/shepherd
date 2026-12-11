/*
  ==============================================================================

    PushUIConnection.h

    Shepherd's side of the link with a plugin's page (PushUIProtocol.h): sends
    a message and gets the plugin's answer, on the message thread. connect()
    finds how to talk to a plugin (see design/push-plugin-ui.md, Transports):
    the C entry point of plugins in Shepherd's process, or, with
    SHEPHERD_DEBUG_PUSH_UI=demo|demo-drawn, a demo page inside Shepherd (any
    plugin gets it, for testing; PushUIDemoPage.h).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PushUIProtocol.h"

struct PluginSlot;
namespace shepherd::pushui { class PushUIExtension; }


class PushUIConnection
{
public:
    virtual ~PushUIConnection() = default;

    using AnswerCallback = std::function<void (const shepherd::pushui::Message&)>;
    /** Sends a message; its answer goes to onAnswer, on the message thread (maybe before send returns). False if it
        couldn't be sent (the answer won't come). */
    virtual bool send (const shepherd::pushui::Message& message, AnswerCallback onAnswer) = 0;
    /** Whether an answer is still to come (Shepherd sends one message at a time). */
    virtual bool isWaiting() const { return false; }

    /** How to talk to the page of a plugin, if it has one (nullptr otherwise). */
    static std::unique_ptr<PushUIConnection> connect (const std::shared_ptr<PluginSlot>& slot);
};


/** A plugin in Shepherd's process: its C entry point (called directly). */
class EntryConnection : public PushUIConnection
{
public:
    /** keepAlive: what keeps the entry point valid (the plugin slot, or a demo page's extension). */
    EntryConnection (shepherd::pushui::ShepherdPushUIEntry* entryToUse, std::shared_ptr<void> keepAliveToUse)
        : entry (entryToUse), keepAlive (std::move (keepAliveToUse)) {}

    bool send (const shepherd::pushui::Message& message, AnswerCallback onAnswer) override;

private:
    shepherd::pushui::ShepherdPushUIEntry* entry;
    std::shared_ptr<void> keepAlive;
};
