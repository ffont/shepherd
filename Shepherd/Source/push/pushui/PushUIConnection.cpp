/*
  ==============================================================================

    PushUIConnection.cpp

  ==============================================================================
*/

#include "PushUIConnection.h"
#include "PushUIDemoPage.h"
#include "../../TrackAudioEngine.h"

namespace pu = shepherd::pushui;

namespace
{
    constexpr double connectSeconds = 3.0;  // A plugin that doesn't connect in that time has no page

    void setTrackProperties (PluginSlot& slot, const juce::String& name, juce::Colour colour)
    {
        if (slot.instance == nullptr)
            return;
        juce::AudioProcessor::TrackProperties properties;
        properties.name = name;
        properties.colourARGB = colour.getARGB();
        slot.instance->updateTrackProperties (properties);
    }
}

//==============================================================================
bool EntryConnection::send (const pu::Message& message, AnswerCallback onAnswer)
{
    if (entry == nullptr || entry->call == nullptr)
        return false;
    const auto bytes = message.encode();
    struct Reply { pu::Bytes bytes; bool received = false; } reply;
    entry->call (entry->context, bytes.data(), bytes.size(), [] (void* context, const uint8_t* answer, size_t size)
    {
        auto& r = *static_cast<Reply*> (context);
        r.bytes.assign (answer, answer + size);
        r.received = true;
    }, &reply);
    if (! reply.received)
        return false;
    pu::Message answer;
    if (! pu::Message::decode (reply.bytes, answer))
        answer = pu::makeMessage (pu::MessageType::none);
    if (onAnswer != nullptr)
        onAnswer (answer);
    return true;
}

//==============================================================================
SocketConnection::~SocketConnection() = default;

bool SocketConnection::hasFailed() const
{
    return lost || (peer == nullptr && juce::Time::getMillisecondCounterHiRes() - created > connectSeconds * 1000.0);
}

bool SocketConnection::send (const pu::Message& message, AnswerCallback onAnswer)
{
    if (hasFailed())
        return false;
    queue.push_back ({ message, std::move (onAnswer) });
    sendNext();
    return true;
}

void SocketConnection::sendNext()
{
    if (peer == nullptr || queue.empty() || queue.front().sent)
        return;
    const auto bytes = queue.front().message.encode();
    queue.front().sent = true;
    if (! peer->sendMessage (juce::MemoryBlock (bytes.data(), bytes.size())))
        detach();
}

void SocketConnection::answerReceived (const juce::MemoryBlock& data)
{
    if (queue.empty() || ! queue.front().sent)
        return;  // (not an answer)
    auto callback = std::move (queue.front().onAnswer);
    queue.pop_front();
    pu::Message answer;
    if (! pu::Message::decode ((const uint8_t*) data.getData(), data.getSize(), answer))
        answer = pu::makeMessage (pu::MessageType::none);
    if (callback != nullptr)
        callback (answer);
    sendNext();
}

void SocketConnection::cancelCallbacks()
{
    // The one sent keeps its place (its answer will come), without its callback
    for (auto& pending : queue)
        pending.onAnswer = nullptr;
    while (! queue.empty() && ! queue.back().sent)
        queue.pop_back();
}

void SocketConnection::attach (juce::InterprocessConnection* newPeer)
{
    peer = newPeer;
    lost = false;
    sendNext();
}

void SocketConnection::detach()
{
    peer = nullptr;
    lost = true;
    queue.clear();
}

//==============================================================================
class PushUIServer::Peer : public juce::InterprocessConnection
{
public:
    explicit Peer (PushUIServer& serverToUse) : juce::InterprocessConnection (true, pu::socketMagic), server (serverToUse) {}
    ~Peer() override { disconnect(); }

    void connectionMade() override {}
    void connectionLost() override { server.peerLost (*this); }
    void messageReceived (const juce::MemoryBlock& data) override { server.peerMessage (*this, data); }

    std::weak_ptr<SocketConnection> connection;  // Once the plugin said which it is

private:
    PushUIServer& server;
};

PushUIServer& PushUIServer::getInstance()
{
    static PushUIServer* instance = nullptr;
    if (instance == nullptr)
        instance = new PushUIServer();  // (deleted at shutdown)
    return *instance;
}

PushUIServer::PushUIServer()
{
    if (beginWaitingForSocket (0, "127.0.0.1"))
        port = getBoundPort();
}

PushUIServer::~PushUIServer()
{
    stop();
    const juce::ScopedLock lock (peersLock);
    peers.clear();
}

juce::InterprocessConnection* PushUIServer::createConnectionObject()
{
    // A plugin connected (listener thread): its connection is kept here, its callbacks come on the message thread
    auto peer = std::make_unique<Peer> (*this);
    auto* raw = peer.get();
    const juce::ScopedLock lock (peersLock);
    peers.push_back (std::move (peer));
    return raw;
}

void PushUIServer::peerMessage (Peer& peer, const juce::MemoryBlock& data)
{
    if (auto connection = peer.connection.lock())
    {
        connection->answerReceived (data);
        return;
    }
    // The first message: Hello with the token of a connection waiting
    pu::Message message;
    if (! pu::Message::decode ((const uint8_t*) data.getData(), data.getSize(), message) || message.type != pu::MessageType::hello)
        return;
    const juce::String token (message.object.getString (pu::fToken));
    for (auto& entry : entries)
    {
        if (entry.connection->getToken() != token || entry.connection->isReady())
            continue;
        peer.connection = entry.connection;
        entry.connection->attach (&peer);
        if (auto slot = entry.slot.lock())
            setTrackProperties (*slot, entry.trackName, entry.trackColour);  // Its name without the marker
        return;
    }
}

void PushUIServer::peerLost (Peer& peer)
{
    if (auto connection = peer.connection.lock())
        connection->detach();
    // Deleted later (not from its own callback)
    juce::MessageManager::callAsync ([this, raw = &peer]
    {
        const juce::ScopedLock lock (peersLock);
        peers.erase (std::remove_if (peers.begin(), peers.end(), [raw] (const auto& p) { return p.get() == raw; }), peers.end());
    });
}

std::shared_ptr<SocketConnection> PushUIServer::connectionFor (const std::shared_ptr<PluginSlot>& slot, const juce::String& trackName, juce::Colour trackColour)
{
    if (slot == nullptr || slot->instance == nullptr || port <= 0)
        return {};
    // Forget the plugins gone, and the links lost
    entries.erase (std::remove_if (entries.begin(), entries.end(), [] (const Entry& e)
    {
        return e.slot.expired() || e.connection->wasLost();  // (lost: the plugin is told again, next time)
    }), entries.end());
    for (auto& entry : entries)
    {
        if (entry.slot.lock() != slot)
            continue;
        if (entry.connection->isReady() || ! entry.connection->hasFailed())
        {
            if (entry.trackName != trackName || entry.trackColour != trackColour)
            {
                entry.trackName = trackName;
                entry.trackColour = trackColour;
                if (entry.connection->isReady())
                    setTrackProperties (*slot, trackName, trackColour);
            }
            return entry.connection;
        }
        return {};  // It didn't connect: no page (until the plugin is loaded again)
    }
    // Tell the plugin where Shepherd is (in its track name), and wait for it
    const auto token = juce::Uuid().toString().substring (0, 12);
    auto connection = std::make_shared<SocketConnection> (token);
    entries.push_back ({ slot, connection, trackName, trackColour });
    startTimer (1000);
    setTrackProperties (*slot, trackName + " " + pu::trackNameMarker + juce::String (port) + ":" + token + "]", trackColour);
    return connection;
}

void PushUIServer::timerCallback()
{
    bool waiting = false;
    for (auto& entry : entries)
    {
        if (entry.nameRestored || entry.connection->isReady())
            continue;
        if (! entry.connection->hasFailed())
        {
            waiting = true;
            continue;
        }
        entry.nameRestored = true;
        if (auto slot = entry.slot.lock())
            setTrackProperties (*slot, entry.trackName, entry.trackColour);  // Its name without the marker
    }
    if (! waiting)
        stopTimer();
}

//==============================================================================
std::shared_ptr<PushUIConnection> PushUIConnection::connect (const std::shared_ptr<PluginSlot>& slot, const juce::String& trackName, juce::Colour trackColour)
{
    if (slot == nullptr || slot->instance == nullptr)
        return {};
    // SHEPHERD_DEBUG_PUSH_UI=demo|demo-drawn: Shepherd's demo page, for any plugin
    const auto debug = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_PUSH_UI", {});
    if (debug == "demo" || debug == "demo-drawn")
    {
        auto* instance = slot->instance.get();
        const bool drawn = debug == "demo-drawn";
        auto extension = std::make_shared<pu::PushUIExtension> ([instance, drawn] { return std::make_unique<PushUIDemoPage> (*instance, drawn); }, instance);
        auto* entry = extension->getEntry();
        return std::make_shared<EntryConnection> (entry, std::shared_ptr<void> (extension));
    }
    return PushUIServer::getInstance().connectionFor (slot, trackName, trackColour);
}
