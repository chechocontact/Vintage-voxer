#pragma once

#include <atomic>
#include <memory>

namespace vv
{
    // Hands heap objects from the message thread to the audio thread without locks
    // and without ever freeing memory on the audio thread.
    //
    //   message thread:  publish (std::make_unique<T> (...))   new object for the audio thread
    //                    collectGarbage()                       frees what the audio thread let go
    //   audio thread:    acquire()                              at the start of a block; returns
    //                                                           the object to use for that block
    //
    // There are exactly three slots, each a single atomic pointer:
    //   pending  - published, not yet seen by the audio thread
    //   current  - in use by the audio thread (audio thread only)
    //   retired  - released by the audio thread, waiting to be freed
    //
    // The audio thread only swaps in a pending object when the retired slot is free,
    // so it never needs to free or queue anything. This avoids the
    // std::atomic<std::shared_ptr> question of SHARED_DEVELOPMENT_STANDARDS §2.6:
    // every operation here is a plain pointer exchange, which is lock-free on x64.
    template <typename T>
    class ClipExchange
    {
    public:
        ClipExchange() = default;
        ClipExchange (const ClipExchange&) = delete;
        ClipExchange& operator= (const ClipExchange&) = delete;

        ~ClipExchange()
        {
            delete pending.exchange (nullptr);
            delete retired.exchange (nullptr);
            delete current;
        }

        static constexpr bool isLockFree() noexcept { return std::atomic<T*>::is_always_lock_free; }

        // Message thread. Replaces anything published and not yet taken.
        void publish (std::unique_ptr<T> object) noexcept
        {
            // If the audio thread has not taken the previous one, it never will: the
            // exchange removed it from the slot, so it is ours to free.
            delete pending.exchange (object.release(), std::memory_order_acq_rel);
        }

        // Message thread, regularly (a timer).
        void collectGarbage() noexcept
        {
            delete retired.exchange (nullptr, std::memory_order_acq_rel);
        }

        // Audio thread. Returns the object to use for this block (may be nullptr).
        T* acquire() noexcept
        {
            if (pending.load (std::memory_order_acquire) != nullptr && retired.load (std::memory_order_acquire) == nullptr)
            {
                if (T* incoming = pending.exchange (nullptr, std::memory_order_acq_rel))
                {
                    retired.store (current, std::memory_order_release);
                    current = incoming;
                    justChanged = true;
                }
            }

            return current;
        }

        // Audio thread: true once after acquire() switched to a new object.
        bool consumeChanged() noexcept
        {
            const bool changed = justChanged;
            justChanged = false;
            return changed;
        }

    private:
        std::atomic<T*> pending { nullptr };
        std::atomic<T*> retired { nullptr };
        T* current = nullptr; // audio thread only
        bool justChanged = false;
    };
}
