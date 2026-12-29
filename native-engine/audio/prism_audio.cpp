#include "prism_audio.h"

#include <android/log.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#define AUD_LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "PrismAudio", __VA_ARGS__)
#define AUD_LOGW(...) __android_log_print(ANDROID_LOG_WARN,  "PrismAudio", __VA_ARGS__)

namespace bitprism::audio {

bool PrismAudioEngine::start() {
    stop();
    m_ring.assign(static_cast<size_t>(kRingCapacity) * 2u, 0);
    m_writeIdx.store(0, std::memory_order_relaxed);
    m_readIdx.store(0, std::memory_order_relaxed);
    m_resamplePos = 0.0;
    m_prevL = 0;
    m_prevR = 0;

    AAudioStreamBuilder* builder = nullptr;
    if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK || !builder) {
        AUD_LOGW("AAudio_createStreamBuilder failed");
        return false;
    }

    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(builder, 2);
    AAudioStreamBuilder_setDataCallback(builder, &PrismAudioEngine::dataCallback, this);

    aaudio_result_t res = AAudioStreamBuilder_openStream(builder, &m_stream);
    AAudioStreamBuilder_delete(builder);
    if (res != AAUDIO_OK || !m_stream) {
        AUD_LOGW("AAudio openStream failed: %s", AAudio_convertResultToText(res));
        m_stream = nullptr;
        return false;
    }

    m_deviceRate = AAudioStream_getSampleRate(m_stream);
    if (m_deviceRate <= 0) m_deviceRate = 48000;

    res = AAudioStream_requestStart(m_stream);
    if (res != AAUDIO_OK) {
        AUD_LOGW("AAudio requestStart failed: %s", AAudio_convertResultToText(res));
        stop();
        return false;
    }

    AUD_LOGI("AAudio started at %d Hz (burst=%d)", m_deviceRate,
             AAudioStream_getFramesPerBurst(m_stream));
    return true;
}

void PrismAudioEngine::stop() {
    if (m_stream) {
        AAudioStream_requestStop(m_stream);
        AAudioStream_close(m_stream);
        m_stream = nullptr;
    }
}

void PrismAudioEngine::pushSamples(const int16_t* stereoPcm, size_t frameCount, uint32_t sourceRate) {
    if (!stereoPcm || frameCount == 0 || sourceRate == 0 || !m_stream) return;

    const double step = static_cast<double>(sourceRate) / static_cast<double>(m_deviceRate);
    uint32_t w = m_writeIdx.load(std::memory_order_relaxed);
    const uint32_t r = m_readIdx.load(std::memory_order_acquire);

    while (m_resamplePos < static_cast<double>(frameCount)) {
        const uint32_t used = w - r;
        if (used >= kRingCapacity - 1u) {
            break; // Ring full; drop excess rather than blocking game thread
        }
        const int idx0 = static_cast<int>(std::floor(m_resamplePos));
        const double frac = m_resamplePos - static_cast<double>(idx0);

        const int16_t l0 = (idx0 <= 0) ? m_prevL : stereoPcm[(idx0 - 1) * 2];
        const int16_t r0 = (idx0 <= 0) ? m_prevR : stereoPcm[(idx0 - 1) * 2 + 1];
        const int clamped1 = std::min(idx0, static_cast<int>(frameCount) - 1);
        const int16_t l1 = stereoPcm[clamped1 * 2];
        const int16_t r1 = stereoPcm[clamped1 * 2 + 1];

        const uint32_t slot = (w & kRingMask) * 2u;
        m_ring[slot]     = static_cast<int16_t>(l0 + (l1 - l0) * frac);
        m_ring[slot + 1] = static_cast<int16_t>(r0 + (r1 - r0) * frac);
        ++w;
        m_resamplePos += step;
    }

    m_resamplePos -= static_cast<double>(frameCount);
    if (m_resamplePos < 0.0) m_resamplePos = 0.0;
    m_prevL = stereoPcm[(frameCount - 1) * 2];
    m_prevR = stereoPcm[(frameCount - 1) * 2 + 1];

    m_writeIdx.store(w, std::memory_order_release);
}

aaudio_data_callback_result_t PrismAudioEngine::dataCallback(AAudioStream* /*stream*/, void* userData,
                                                             void* audioData, int32_t numFrames) {
    auto* self = static_cast<PrismAudioEngine*>(userData);
    auto* out  = static_cast<int16_t*>(audioData);
    if (!self || !out || numFrames <= 0) return AAUDIO_CALLBACK_RESULT_CONTINUE;

    const bool muted = self->m_muted.load(std::memory_order_relaxed);
    uint32_t r = self->m_readIdx.load(std::memory_order_relaxed);
    const uint32_t w = self->m_writeIdx.load(std::memory_order_acquire);
    const uint32_t avail = w - r;
    const uint32_t toRead = std::min(static_cast<uint32_t>(numFrames), avail);

    for (uint32_t i = 0; i < toRead; ++i) {
        const uint32_t slot = (r & kRingMask) * 2u;
        out[i * 2]     = muted ? 0 : self->m_ring[slot];
        out[i * 2 + 1] = muted ? 0 : self->m_ring[slot + 1];
        ++r;
    }
    if (toRead < static_cast<uint32_t>(numFrames)) {
        std::memset(out + toRead * 2u, 0,
                    static_cast<size_t>(numFrames - static_cast<int32_t>(toRead)) * 2u * sizeof(int16_t));
    }

    self->m_readIdx.store(r, std::memory_order_release);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

} // namespace bitprism::audio
