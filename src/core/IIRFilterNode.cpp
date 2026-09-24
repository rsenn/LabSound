// License: BSD 2 Clause
// Copyright (C) 2015+, The LabSound Authors. All rights reserved.

#include "LabSound/core/IIRFilterNode.h"
#include "LabSound/core/AudioBus.h"
#include "LabSound/core/AudioNodeInput.h"
#include "LabSound/core/AudioNodeOutput.h"
#include "LabSound/extended/AudioContextLock.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>
#include <stdexcept>

namespace lab
{

AudioNodeDescriptor * IIRFilterNode::desc()
{
    static AudioNodeDescriptor d {nullptr, nullptr, 1};
    return &d;
}

class IIRFilterNode::IIRFilterNodeInternal : public AudioProcessor
{
    friend class IIRFilterNode;

    // Power of two above kMaxCoefficients so history indexing is a mask.
    static constexpr size_t kHistory = 32;

    struct ChannelState
    {
        double x[kHistory] = {};
        double y[kHistory] = {};
        size_t pos = 0;
    };

public:
    IIRFilterNodeInternal(const std::vector<double> & feedforward, const std::vector<double> & feedback)
    {
        if (feedforward.empty() || feedforward.size() > kMaxCoefficients)
            throw std::invalid_argument("IIRFilterNode: feedforward must have 1 to 20 coefficients");
        if (feedback.empty() || feedback.size() > kMaxCoefficients)
            throw std::invalid_argument("IIRFilterNode: feedback must have 1 to 20 coefficients");
        if (feedback[0] == 0)
            throw std::invalid_argument("IIRFilterNode: feedback[0] must be non-zero");
        if (std::all_of(feedforward.begin(), feedforward.end(), [](double c) { return c == 0; }))
            throw std::invalid_argument("IIRFilterNode: feedforward must contain a non-zero coefficient");

        const double a0 = feedback[0];
        for (double c : feedforward) m_b.push_back(c / a0);
        for (double c : feedback) m_a.push_back(c / a0);
    }

    virtual void initialize() override {}
    virtual void uninitialize() override {}

    virtual void process(ContextRenderLock &, const AudioBus * sourceBus, AudioBus * destinationBus, int framesToProcess) override
    {
        const int channels = sourceBus->numberOfChannels();
        if (m_state.size() != static_cast<size_t>(channels))
            m_state.assign(channels, ChannelState());

        constexpr size_t mask = kHistory - 1;
        const size_t nb = m_b.size();
        const size_t na = m_a.size();

        for (int c = 0; c < channels; ++c)
        {
            const float * src = sourceBus->channel(c)->data();
            float * dst = destinationBus->channel(c)->mutableData();
            ChannelState & s = m_state[c];

            for (int i = 0; i < framesToProcess; ++i)
            {
                s.x[s.pos & mask] = src[i];

                double acc = 0;
                for (size_t k = 0; k < nb; ++k) acc += m_b[k] * s.x[(s.pos - k) & mask];
                for (size_t k = 1; k < na; ++k) acc -= m_a[k] * s.y[(s.pos - k) & mask];

                // Flush denormals: a decaying tail would otherwise stall the CPU.
                if (std::fabs(acc) < 1e-30) acc = 0;

                s.y[s.pos & mask] = acc;
                dst[i] = static_cast<float>(acc);
                ++s.pos;
            }
        }
    }

    virtual void reset() override { m_state.clear(); }
    virtual double tailTime(ContextRenderLock &) const override { return 0.25; }
    virtual double latencyTime(ContextRenderLock &) const override { return 0; }

    void getFrequencyResponse(ContextRenderLock & r, const std::vector<float> & frequencyHz, std::vector<float> & magResponse, std::vector<float> & phaseResponse) const
    {
        const size_t n = std::min(frequencyHz.size(), std::min(magResponse.size(), phaseResponse.size()));
        const double nyquist = r.context()->sampleRate() * 0.5;
        const double nan = std::numeric_limits<double>::quiet_NaN();

        for (size_t i = 0; i < n; ++i)
        {
            const double f = frequencyHz[i];
            if (!(f >= 0 && f <= nyquist))
            {
                magResponse[i] = phaseResponse[i] = static_cast<float>(nan);
                continue;
            }

            const double w = -M_PI * f / nyquist;
            std::complex<double> num = evaluate(m_b, w);
            std::complex<double> den = evaluate(m_a, w);
            std::complex<double> h = num / den;
            magResponse[i] = static_cast<float>(std::abs(h));
            phaseResponse[i] = static_cast<float>(std::arg(h));
        }
    }

private:
    // Sum of c[k] * e^{j*w*k}, with w already carrying the sign.
    static std::complex<double> evaluate(const std::vector<double> & c, double w)
    {
        std::complex<double> sum = 0;
        for (size_t k = 0; k < c.size(); ++k) sum += c[k] * std::polar(1.0, w * static_cast<double>(k));
        return sum;
    }

    std::vector<double> m_b;
    std::vector<double> m_a;
    std::vector<ChannelState> m_state;
};

IIRFilterNode::IIRFilterNode(AudioContext & ac, const std::vector<double> & feedforward, const std::vector<double> & feedback)
    : AudioBasicProcessorNode(ac, *desc())
{
    iir_impl = new IIRFilterNodeInternal(feedforward, feedback);
    m_processor.reset(iir_impl);
    initialize();
}

IIRFilterNode::~IIRFilterNode()
{
    if (isInitialized()) uninitialize();
}

void IIRFilterNode::getFrequencyResponse(ContextRenderLock & r, const std::vector<float> & frequencyHz, std::vector<float> & magResponse, std::vector<float> & phaseResponse)
{
    iir_impl->getFrequencyResponse(r, frequencyHz, magResponse, phaseResponse);
}

}  // namespace lab
