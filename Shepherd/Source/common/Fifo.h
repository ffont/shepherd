/*
  ==============================================================================

    Fifo.h

    A lock-free queue of up to Capacity items between one thread that pushes
    and another that pulls (e.g. the message thread and the audio thread). Its
    items are copied in when pushed and moved out when pulled (so the queue
    keeps no reference to what it handed over).

  ==============================================================================
*/

#pragma once

#include <array>
#include <atomic>
#include <cstddef>

template <typename T, size_t Capacity = 30>
class Fifo
{
public:
    static constexpr size_t getSize() noexcept { return Capacity; }

    /** Adds an item (producer thread). Returns false if the queue is full. */
    bool push (const T& item)
    {
        const auto tail = writeIndex.load (std::memory_order_relaxed);
        const auto next = advance (tail);
        if (next == readIndex.load (std::memory_order_acquire))
            return false;
        slots[tail] = item;
        writeIndex.store (next, std::memory_order_release);
        return true;
    }

    /** Takes the oldest item (consumer thread). Returns false if the queue is empty. */
    bool pull (T& item)
    {
        const auto head = readIndex.load (std::memory_order_relaxed);
        if (head == writeIndex.load (std::memory_order_acquire))
            return false;
        item = std::move (slots[head]);
        slots[head] = T();
        readIndex.store (advance (head), std::memory_order_release);
        return true;
    }

    int getNumAvailableForReading() const
    {
        const auto head = readIndex.load (std::memory_order_acquire), tail = writeIndex.load (std::memory_order_acquire);
        return (int) ((tail + numSlots - head) % numSlots);
    }

    int getAvailableSpace() const { return (int) Capacity - getNumAvailableForReading(); }

private:
    // One slot more than the capacity: the read and write indices are equal only when the queue is empty
    static constexpr size_t numSlots = Capacity + 1;
    static constexpr size_t advance (size_t index) noexcept { return (index + 1) % numSlots; }

    std::array<T, numSlots> slots {};
    std::atomic<size_t> readIndex { 0 }, writeIndex { 0 };
};
