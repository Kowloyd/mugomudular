#pragma once

#include <atomic>
#include <memory>
#include <utility>

namespace mm
{

/** Passes objects from control threads to the audio thread, which never allocates, frees or waits.
    Only the newest one matters: an object that was not fetched in time is replaced.

    publish() and collect() belong to the control side and must not overlap each other;
    take() and retire() belong to the audio thread. */
template <typename T>
class Handover
{
public:
    struct Holder
    {
        T value;
        Holder* next = nullptr;
    };

    Handover() = default;
    Handover (const Handover&) = delete;
    Handover& operator= (const Handover&) = delete;
    ~Handover()
    {
        delete pending_.exchange (nullptr);
        collect();
    }

    void publish (T value)
    {
        delete pending_.exchange (new Holder { std::move (value), nullptr }, std::memory_order_acq_rel);
        collect();
    }

    /** Frees what the audio thread has finished with. */
    void collect()
    {
        for (auto* h = retired_.exchange (nullptr, std::memory_order_acquire); h != nullptr;)
            delete std::exchange (h, h->next);
    }

    /** The newest object, or null if there is none since the last call. */
    [[nodiscard]] Holder* take() noexcept
    {
        return pending_.load (std::memory_order_relaxed) != nullptr ? pending_.exchange (nullptr, std::memory_order_acq_rel) : nullptr;
    }

    void retire (Holder* h) noexcept
    {
        if (h == nullptr)
            return;
        h->next = retired_.load (std::memory_order_relaxed);
        while (! retired_.compare_exchange_weak (h->next, h, std::memory_order_release, std::memory_order_relaxed))
        {
        }
    }

private:
    std::atomic<Holder*> pending_ { nullptr }, retired_ { nullptr };
};

} // namespace mm
