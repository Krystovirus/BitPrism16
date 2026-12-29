#pragma once

#include <aaudio/AAudio.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace bitprism::audio {

// Low-latency Android NDK AAudio stereo output with lock-free SPSC ring buffer
// and linear resampler (32040 Hz SNES / 44100 Hz NES -> device native rate).
class PrismAudioEngine {
public:
    PrismAudioEngine() = default;
    ~PrismAudioEngine() { stop(); }

    PrismAudioEngine(const PrismAudioEngine&) = delete;
    PrismAudioEngine& operator=(const PrismAudioEngine&) = delete;

    bool start();
    void stop();

    void pushSamples(const int16_t* stereoPcm, size_t frameCount, uint32_t sourceRate);
    void setMuted(bool muted) { m_muted.store(muted, std::memory_order_relaxed); }

private:
    static aaudio_data_callback_result_t dataCallback(AAudioStream* stream, void* userData,
                                                      void* audioData, int32_t numFrames);

    static constexpr uint32_t kRingCapacity = 16384u; // Power of 2 stereo frames
    static constexpr uint32_t kRingMask     = kRingCapacity - 1u;

    AAudioStream* m_stream = nullptr;
    int32_t m_deviceRate   = 48000;

    std::vector<int16_t> m_ring; // interleaved stereo (kRingCapacity * 2)
    std::atomic<uint32_t> m_writeIdx{0};
    std::atomic<uint32_t> m_readIdx{0};
    std::atomic<bool> m_muted{false};

    double m_resamplePos = 0.0;
    int16_t m_prevL = 0;
    int16_t m_prevR = 0;
};

} // namespace bitprism::audio
