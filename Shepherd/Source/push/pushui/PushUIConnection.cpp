/*
  ==============================================================================

    PushUIConnection.cpp

  ==============================================================================
*/

#include "PushUIConnection.h"
#include "PushUIDemoPage.h"
#include "../../TrackAudioEngine.h"

namespace pu = shepherd::pushui;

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

std::unique_ptr<PushUIConnection> PushUIConnection::connect (const std::shared_ptr<PluginSlot>& slot)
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
        return std::make_unique<EntryConnection> (entry, std::shared_ptr<void> (extension));
    }
    // (The plugins' own pages: see design/push-plugin-ui.md, Transports; not done yet)
    return {};
}
