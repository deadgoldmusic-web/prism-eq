// Prism EQ — Dead Gold Plugins
// Lock-free, wait-free triple buffer for handing per-bin data from the audio thread to the UI.
#pragma once

#include "Common.h"
#include <atomic>
#include <memory>

namespace dg
{

class DisplayBridge
{
public:
    struct Frame
    {
        int numBins = 0;
        double sampleRate = 48000.0;
        std::array<float, kMaxBins> reductionDb {};   // positive dB of gain reduction per bin
        std::array<float, kMaxBins> autoEqDb {};      // Auto EQ correction per bin (+ = boost)
        bool autoEqActive = false;
    };

    DisplayBridge() : frames (std::make_unique<Frame[]> (3)) {}

    // writer (audio thread)
    Frame& beginWrite() noexcept    { return frames[(size_t) back]; }
    void endWrite() noexcept        { back = middle.exchange (back | freshBit, std::memory_order_acq_rel) & indexMask; }

    // reader (UI thread): newest frame if one was published since the last call, else nullptr
    const Frame* read() noexcept
    {
        if ((middle.load (std::memory_order_acquire) & freshBit) == 0)
            return nullptr;
        front = middle.exchange (front, std::memory_order_acq_rel) & indexMask;
        return &frames[(size_t) front];
    }

private:
    static constexpr int freshBit = 4, indexMask = 3;
    std::unique_ptr<Frame[]> frames;
    std::atomic<int> middle { 1 };
    int back = 0, front = 2;
};

} // namespace dg
