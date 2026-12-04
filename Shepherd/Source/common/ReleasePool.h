/*
  ==============================================================================

    ReleasePool.h

    Keeps reference counted objects alive until no one else uses them, and
    then releases them on the message thread: so that an object handed to the
    audio thread is never deleted there (when the audio thread drops it, the
    pool still holds it). Objects can be added from any thread (from other
    threads than the message thread, through a lock-free queue); every second
    the pool releases the ones it is the only holder of.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Fifo.h"

template <typename ObjectType>
class ReleasePool : private juce::Timer
{
public:
    using Ptr = typename ObjectType::Ptr;

    ReleasePool() { startTimer (1000); }
    ~ReleasePool() override { stopTimer(); }

    void add (Ptr object)
    {
        if (object == nullptr)
            return;
        if (juce::MessageManager::getInstance()->isThisTheMessageThread())
            keep (std::move (object));
        else if (! pending.push (object))
            jassertfalse;  // The queue is full: the timer is not keeping up
    }

private:
    void keep (Ptr object)
    {
        for (const auto& kept : objects)
            if (kept.get() == object.get())
                return;
        objects.push_back (std::move (object));
    }

    void timerCallback() override
    {
        Ptr object;
        while (pending.pull (object))
            keep (std::move (object));
        object = nullptr;
        // Released here (on the message thread) when the pool is their only holder
        objects.erase (std::remove_if (objects.begin(), objects.end(), [] (const Ptr& kept) { return kept->getReferenceCount() <= 1; }),
                       objects.end());
    }

    Fifo<Ptr, 512> pending;
    std::vector<Ptr> objects;
};
