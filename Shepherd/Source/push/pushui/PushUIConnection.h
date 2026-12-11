/*
  ==============================================================================

    PushUIConnection.h

    Shepherd's side of the link with a plugin's page (PushUIProtocol.h): sends
    messages, one at a time (the others wait), and gets the plugin's answers,
    on the message thread. connect() finds how to talk to a plugin:

    - With SHEPHERD_DEBUG_PUSH_UI=demo|demo-drawn, a demo page inside Shepherd
      (any plugin gets it, for testing; PushUIDemoPage.h), called directly.
    - Otherwise a socket: the plugin is told where Shepherd is in its track
      name (see trackNameMarker in PushUIProtocol.h) and connects to
      PushUIServer (127.0.0.1, a free port). This works for all formats, in
      Shepherd's process or not (AUv3). Plugins that don't connect within a
      few seconds have no page (remembered for that plugin instance).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <deque>
#include "PushUIProtocol.h"

struct PluginSlot;
namespace shepherd::pushui { class PushUIExtension; }


class PushUIConnection
{
public:
    virtual ~PushUIConnection() = default;

    using AnswerCallback = std::function<void (const shepherd::pushui::Message&)>;
    /** Sends a message (after the ones waiting); its answer goes to onAnswer, on the message thread (maybe before send
        returns). False if it can't be sent (the answer won't come). */
    virtual bool send (const shepherd::pushui::Message& message, AnswerCallback onAnswer) = 0;
    /** Whether answers are still to come. */
    virtual bool isWaiting() const { return false; }
    /** Whether it can send (a socket: the plugin has connected). */
    virtual bool isReady() const { return true; }
    /** Whether the plugin has no page, or the link is gone. */
    virtual bool hasFailed() const { return false; }
    /** The answers still to come go nowhere (their page is gone). */
    virtual void cancelCallbacks() {}

    /** How to talk to the page of a plugin, if it may have one (nullptr otherwise). trackName and trackColour: the
        plugin's track (given to the plugin). */
    static std::shared_ptr<PushUIConnection> connect (const std::shared_ptr<PluginSlot>& slot, const juce::String& trackName, juce::Colour trackColour);
};


/** A plugin in Shepherd's process, called directly through its C entry point. */
class EntryConnection : public PushUIConnection
{
public:
    /** keepAlive: what keeps the entry point valid (e.g. a demo page's extension). */
    EntryConnection (shepherd::pushui::ShepherdPushUIEntry* entryToUse, std::shared_ptr<void> keepAliveToUse)
        : entry (entryToUse), keepAlive (std::move (keepAliveToUse)) {}

    bool send (const shepherd::pushui::Message& message, AnswerCallback onAnswer) override;

private:
    shepherd::pushui::ShepherdPushUIEntry* entry;
    std::shared_ptr<void> keepAlive;
};


/** A plugin connected to PushUIServer. */
class SocketConnection : public PushUIConnection
{
public:
    explicit SocketConnection (const juce::String& tokenToUse) : token (tokenToUse), created (juce::Time::getMillisecondCounterHiRes()) {}
    ~SocketConnection() override;

    bool send (const shepherd::pushui::Message& message, AnswerCallback onAnswer) override;
    bool isWaiting() const override { return ! queue.empty(); }
    bool isReady() const override { return peer != nullptr; }
    bool hasFailed() const override;
    void cancelCallbacks() override;

    const juce::String& getToken() const { return token; }
    /** Whether the plugin had connected, and the link is gone. */
    bool wasLost() const { return lost; }

private:
    friend class PushUIServer;
    void attach (juce::InterprocessConnection* newPeer);
    void detach();
    void answerReceived (const juce::MemoryBlock& data);
    void sendNext();

    struct Pending { shepherd::pushui::Message message; AnswerCallback onAnswer; bool sent = false; };
    juce::String token;
    double created;
    juce::InterprocessConnection* peer = nullptr;  // Owned by PushUIServer
    bool lost = false;
    std::deque<Pending> queue;
};


/** Where plugins connect (127.0.0.1, a free port), started the first time a plugin's page is looked for. */
class PushUIServer : private juce::InterprocessConnectionServer, private juce::Timer, private juce::DeletedAtShutdown
{
public:
    static PushUIServer& getInstance();
    ~PushUIServer() override;

    int getPort() const { return port; }
    /** The connection with a plugin instance (an existing one, or a new one, waiting for the plugin). */
    std::shared_ptr<SocketConnection> connectionFor (const std::shared_ptr<PluginSlot>& slot, const juce::String& trackName, juce::Colour trackColour);

private:
    PushUIServer();
    juce::InterprocessConnection* createConnectionObject() override;  // (on the listener thread)
    void timerCallback() override;  // The plugins that didn't connect get their name back
    class Peer;
    void peerMessage (Peer& peer, const juce::MemoryBlock& data);
    void peerLost (Peer& peer);

    struct Entry
    {
        std::weak_ptr<PluginSlot> slot;
        std::shared_ptr<SocketConnection> connection;
        juce::String trackName;
        juce::Colour trackColour;
        bool nameRestored = false;
    };
    int port = 0;
    std::vector<Entry> entries;
    juce::CriticalSection peersLock;
    std::vector<std::unique_ptr<Peer>> peers;
};
