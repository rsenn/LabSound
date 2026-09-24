// License: BSD 2 Clause
// Copyright (C) 2015+, The LabSound Authors. All rights reserved.

#ifndef IIRFilterNode_h
#define IIRFilterNode_h

#include "LabSound/core/AudioBasicProcessorNode.h"

#include <vector>

namespace lab
{

// WebAudio IIRFilterNode: y[n] = (sum b[k] x[n-k] - sum_{k>=1} a[k] y[n-k]) / a[0].
// Coefficients are fixed at construction.
class IIRFilterNode : public AudioBasicProcessorNode
{
    class IIRFilterNodeInternal;
    IIRFilterNodeInternal * iir_impl;

public:
    static constexpr size_t kMaxCoefficients = 20;

    // Throws std::invalid_argument if either vector is empty or longer than
    // kMaxCoefficients, if feedback[0] is zero, or if every feedforward
    // coefficient is zero.
    IIRFilterNode(AudioContext & ac, const std::vector<double> & feedforward, const std::vector<double> & feedback);
    virtual ~IIRFilterNode();

    static const char * static_name() { return "IIRFilter"; }
    virtual const char * name() const override { return static_name(); }
    static AudioNodeDescriptor * desc();

    // Magnitude (linear gain) and phase (radians) of the filter at each
    // frequency in Hz. Frequencies outside [0, nyquist] yield NaN.
    void getFrequencyResponse(ContextRenderLock &, const std::vector<float> & frequencyHz, std::vector<float> & magResponse, std::vector<float> & phaseResponse);
};

}  // namespace lab

#endif  // IIRFilterNode_h
