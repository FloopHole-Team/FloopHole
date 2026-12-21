#pragma once

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include <cstdio>

namespace flbr {

class VST3LatencyNotifications {
public:
    static constexpr int intervalMs = 30;

    void setProcessingConfigured(bool configured) { m_processingConfigured = configured; }
    void resetHandler() { m_notifiedLatency = 0; }

    // Called only on the host's UI thread, not from the native latency callback.
    void poll(Steinberg::Vst::IAudioProcessor& processor, Steinberg::Vst::IComponentHandler* handler) {
        if (!handler || !m_processingConfigured || m_notifyingLatency) return;
        const auto latency = processor.getLatencySamples();
        if (latency == m_notifiedLatency) return;

        const Steinberg::IPtr<Steinberg::Vst::IAudioProcessor> keepAlive(&processor);
        const Steinberg::IPtr<Steinberg::Vst::IComponentHandler> keepHandler(handler);
        m_notifiedLatency = latency;
        m_notifyingLatency = true;
        const auto result = keepHandler->restartComponent(Steinberg::Vst::kLatencyChanged);
        m_notifyingLatency = false;
        if (result != Steinberg::kResultOk)
            std::fprintf(stderr, "FloopHole: host rejected latency change notification (%d)\n", result);
    }

private:
    Steinberg::uint32 m_notifiedLatency = 0;
    bool m_processingConfigured = false;
    bool m_notifyingLatency = false;
};

} // namespace flbr
