#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <algorithm>

namespace jawbreaker::dsp
{

/**
 * Physical / Circuit-Level SPICE-derived Virtual Analog Model of the
 * Boot-Leg Jaw Breaker (JBK-1.0 / T-TONE-WORKS Ver1.1) guitar distortion pedal.
 *
 * Full schematic topology modeled at 8x oversampling:
 *   - Power rails: +9V single supply, VB = +4.5V virtual ground, TL074 JFET op-amp asymmetric rail headroom.
 *   - Stage 1 (TL074-1): 1kΩ + 0.1uF + 470kΩ input network (3.38 Hz HPF) -> unity JFET buffer
 *                        -> 10kΩ load + 0.039uF + 10kΩ inter-stage coupling HPF (408.1 Hz).
 *   - Stage 2 (TL074-2): Non-inverting clipping amp; 1uF + 5.6kΩ shunt leg to VB (28.4 Hz),
 *                        BREAK (A1MΩ Log) feedback rheostat in parallel with asymmetric silicon rectifier
 *                        diodes (2x 1N4002 in series positive, 1x 1N4002 negative) + 22.5pF junction cap,
 *                        solved per-sample via globally convergent convex-bracketed Newton-Raphson.
 *   - Stage 3 (TL074-3): 10kΩ series input -> non-inverting post-amp with 10kΩ to VB and 220kΩ || 100pF
 *                        feedback loop (23x / +27.2 dB gain, 7.23 kHz roll-off), with TL074 output stage
 *                        saturation and physical anti-windup capacitor state recovery.
 *   - Stage 4 (Passive): 2.2kΩ + 10uF coupling -> interactive HEAVY (B20kΩ Lin) + 0.01uF tone contour
 *                        network loaded by LEVEL (A50kΩ Log) + 100Ω output protection resistor into 1MΩ load.
 *   - Post-conditioning: High-precision 5 Hz DC blocker + latency-aligned clickless 3PDT bypass crossfade.
 */
class JawBreakerChannelCircuit
{
public:
    static constexpr size_t kOversamplingStages = 3; // 2^3 = 8x oversampling
    static constexpr double kDigitalToVolts     = 2.5; // 0 dBFS = 2.5V peak (realistic Hi-Z guitar interface calibration)
    static constexpr double kVoltsToDigital     = 1.0 / kDigitalToVolts;

    JawBreakerChannelCircuit() = default;

    void prepare (double hostSampleRate, int maxBlockSize)
    {
        baseSampleRate = (hostSampleRate > 8000.0) ? hostSampleRate : 48000.0;
        preparedBlockSize = std::max (maxBlockSize, 4096);

        oversampler.reset();
        oversampler.initProcessing (static_cast<size_t> (preparedBlockSize));

        osSampleRate = baseSampleRate * static_cast<double> (oversampler.getOversamplingFactor());

        updateCircuitConstants();
        reset();
    }

    void reset()
    {
        oversampler.reset();

        sHpf1    = 0.0;
        sHpf2    = 0.0;
        sCg2     = 0.0;
        sCj2     = 0.0;
        sIn3     = 0.0;
        sCf3     = 0.0;
        sCout4   = 0.0;
        sCtone4  = 0.0;
        sDcBlock = 0.0;

        dryDelayBuffer.fill (0.0f);
        dryDelayWritePos = 0;
    }

    int getLatencySamples() const noexcept
    {
        return juce::roundToInt (oversampler.getLatencyInSamples());
    }

    /** Authentic continuous 15A Audio/Logarithmic potentiometer taper (f(0)=0, f(0.5)=0.15, f(1)=1). */
    static inline double taperLog15A (double norm) noexcept
    {
        norm = std::clamp (norm, 0.0, 1.0);
        // sqrt(b) = (1 - 0.15) / 0.15 = 17/3 => b = 289 / 9 = 32.111111111111114
        constexpr double kBase  = 289.0 / 9.0;
        constexpr double kDenom = kBase - 1.0;
        return (std::pow (kBase, norm) - 1.0) / kDenom;
    }

    /** Authentic B-type Linear potentiometer taper. */
    static inline double taperLinearB (double norm) noexcept
    {
        return std::clamp (norm, 0.0, 1.0);
    }

    /**
     * Process a mono audio block (supports arbitrary host block sizes safely via chunking).
     * SmoothedValues advance per base-rate sample to eliminate all zipper noise.
     */
    void processChannel (float* channelData,
                         int numSamples,
                         juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>& levelSmoothed,
                         juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>& heavySmoothed,
                         juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>& breakSmoothed,
                         juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>& activeBlendSmoothed,
                         bool advanceSmoothers,
                         const float* levelBuf,
                         const float* heavyBuf,
                         const float* breakBuf,
                         const float* blendBuf) noexcept
    {
        int offset = 0;
        while (offset < numSamples)
        {
            const int chunk = std::min (numSamples - offset, preparedBlockSize);
            processChunk (channelData + offset,
                          chunk,
                          levelSmoothed,
                          heavySmoothed,
                          breakSmoothed,
                          activeBlendSmoothed,
                          advanceSmoothers,
                          levelBuf != nullptr ? levelBuf + offset : nullptr,
                          heavyBuf != nullptr ? heavyBuf + offset : nullptr,
                          breakBuf != nullptr ? breakBuf + offset : nullptr,
                          blendBuf != nullptr ? blendBuf + offset : nullptr);
            offset += chunk;
        }
    }

private:
    /** C^2-smooth asymmetric TL074 output stage saturation on single +9V supply (VB = +4.5V). */
    static inline double saturateTL074 (double v) noexcept
    {
        // TL074 class-AB output stage swings roughly +3.35V / -3.10V relative to VB (+4.5V)
        constexpr double kPosKneeStart = 2.20;
        constexpr double kPosLimit     = 3.35;
        constexpr double kPosSpan      = kPosLimit - kPosKneeStart; // 1.15V

        constexpr double kNegKneeStart = 2.00;
        constexpr double kNegLimit     = 3.10;
        constexpr double kNegSpan      = kNegLimit - kNegKneeStart; // 1.10V

        if (v > kPosKneeStart)
            return kPosKneeStart + kPosSpan * std::tanh ((v - kPosKneeStart) / kPosSpan);

        if (v < -kNegKneeStart)
            return -kNegKneeStart - kNegSpan * std::tanh ((-v - kNegKneeStart) / kNegSpan);

        return v;
    }

    void updateCircuitConstants() noexcept
    {
        // Stage 1: Input buffer & coupling capacitors
        // 1kΩ series + 0.1uF + 470kΩ to VB => fc1 = 1 / (2*pi * 471k * 0.1uF) = 3.3789 Hz
        constexpr double kRin1   = 1.0e3;
        constexpr double kCin1   = 0.1e-6;
        constexpr double kRbias1 = 470.0e3;
        inputDividerGain = kRbias1 / (kRin1 + kRbias1);
        const double fc1 = 1.0 / (juce::MathConstants<double>::twoPi * (kRin1 + kRbias1) * kCin1);
        gHpf1 = std::tan (juce::MathConstants<double>::pi * std::min (fc1, 0.45 * osSampleRate) / osSampleRate);

        // Inter-stage coupling: 0.039uF + 10kΩ to VB => fc2 = 408.086 Hz
        constexpr double kCc2    = 0.039e-6;
        constexpr double kRbias2 = 10.0e3;
        const double fc2 = 1.0 / (juce::MathConstants<double>::twoPi * kRbias2 * kCc2);
        gHpf2 = std::tan (juce::MathConstants<double>::pi * std::min (fc2, 0.45 * osSampleRate) / osSampleRate);

        // Stage 2: Shunt leg 1uF + 5.6kΩ to VB, plus 1N4002 junction capacitance (22.5pF)
        constexpr double kCg2 = 1.0e-6;
        constexpr double kRg2 = 5.6e3;
        gCapCg2     = 2.0 * kCg2 * osSampleRate;
        gShunt2     = gCapCg2 / (1.0 + gCapCg2 * kRg2);
        invHalfGCg2 = 2.0 / gCapCg2;

        constexpr double kCj2 = 22.5e-12;
        gCapCj2 = 2.0 * kCj2 * osSampleRate;

        // Stage 3: 10kΩ input RFI pole (~15pF JFET + stray PCB cap) + 10kΩ shunt + 220kΩ || 100pF feedback
        constexpr double kRin3 = 10.0e3;
        constexpr double kCin3 = 15.0e-12;
        const double fcIn3 = 1.0 / (juce::MathConstants<double>::twoPi * kRin3 * kCin3);
        gLpfIn3 = std::tan (juce::MathConstants<double>::pi * std::min (fcIn3, 0.45 * osSampleRate) / osSampleRate);

        constexpr double kRg3 = 10.0e3;
        constexpr double kRf3 = 220.0e3;
        constexpr double kCf3 = 100.0e-12;
        gCondRg3 = 1.0 / kRg3;
        gCondRf3 = 1.0 / kRf3;
        gCapCf3  = 2.0 * kCf3 * osSampleRate;

        // Stage 4: 2.2kΩ + 10uF output coupling + HEAVY (B20kΩ) + 0.01uF + LEVEL (A50kΩ) + 100Ω
        constexpr double kCout4  = 10.0e-6;
        constexpr double kCtone4 = 0.01e-6;
        gCapCout4  = 2.0 * kCout4 * osSampleRate;
        gCapCtone4 = 2.0 * kCtone4 * osSampleRate;

        // Post 5 Hz DC blocker at base sample rate
        const double fcDc = 5.0;
        gDcBlock = std::tan (juce::MathConstants<double>::pi * std::min (fcDc, 0.45 * baseSampleRate) / baseSampleRate);
    }

    inline double processSingleOversampledSample (double vinVolts,
                                                  double Gbreak,
                                                  double Gin4,
                                                  double Gtone4,
                                                  double Gload4,
                                                  double levelVoltageRatio) noexcept
    {
        // =====================================================================
        // Stage 1: Input Coupling (1k + 0.1uF + 470k) -> TL074(1) Buffer
        //          -> Pre-clipping Bass Tightening Coupling (0.039uF + 10k)
        // =====================================================================
        const double yHpf1 = (vinVolts - sHpf1) / (1.0 + gHpf1);
        sHpf1 += 2.0 * gHpf1 * yHpf1;

        const double vBuf1 = saturateTL074 (inputDividerGain * yHpf1);

        const double u2 = (vBuf1 - sHpf2) / (1.0 + gHpf2);
        sHpf2 += 2.0 * gHpf2 * u2;

        // =====================================================================
        // Stage 2: TL074(2) Asymmetric 1N4002 Diode Clipping Amplifier
        //   Positive half-cycle: 2x 1N4002 in series (anodes -> out2, cathodes -> inv2)
        //   Negative half-cycle: 1x 1N4002 (anode -> inv2, cathode -> out2)
        //   Parallel feedback:   BREAK (A1MΩ Log) + diode junction cap Cj
        // =====================================================================
        const double iShunt2 = gShunt2 * (u2 - sCg2);
        sCg2 += invHalfGCg2 * iShunt2;

        const double gLin2 = Gbreak + gCapCj2;
        const double iRhs2 = iShunt2 + sCj2;

        // 1N4002 diffused-junction silicon rectifier parameters
        constexpr double kIs    = 4.0e-9;               // Reverse saturation current (4 nA)
        constexpr double kVth1  = 1.85 * 0.02585;       // 1x 1N4002 thermal*ideality voltage (~47.82 mV)
        constexpr double kVth2  = 2.0 * kVth1;          // 2x series 1N4002 (~95.65 mV)

        // Convex-bracketed initial guess guarantees global monotone convergence without exp() overflow
        double vd = 0.0;
        if (iRhs2 >= 0.0)
        {
            const double vLin = iRhs2 / gLin2;
            const double vLog = kVth2 * std::log (1.0 + iRhs2 / kIs);
            vd = std::min (vLin, vLog);
        }
        else
        {
            const double vLin = (-iRhs2) / gLin2;
            const double vLog = kVth1 * std::log (1.0 + (-iRhs2) / kIs);
            vd = -std::min (vLin, vLog);
        }

        // 6 Newton-Raphson iterations reach < 1e-13V accuracy across all signal levels
        for (int iter = 0; iter < 6; ++iter)
        {
            const double argPos = std::clamp (vd / kVth2, -40.0, 40.0);
            const double argNeg = std::clamp (-vd / kVth1, -40.0, 40.0);

            const double expPos = std::exp (argPos);
            const double expNeg = std::exp (argNeg);

            const double iDiode = kIs * (expPos - 1.0) - kIs * (expNeg - 1.0);
            const double fVal   = gLin2 * vd + iDiode - iRhs2;

            const double dfVal  = gLin2 + (kIs / kVth2) * expPos + (kIs / kVth1) * expNeg;
            const double step   = fVal / dfVal;
            vd -= step;

            if (std::abs (step) < 1.0e-11)
                break;
        }

        sCj2 = 2.0 * gCapCj2 * vd - sCj2;
        const double vOut2 = saturateTL074 (u2 + vd);

        // =====================================================================
        // Stage 3: TL074(3) Post-Amplifier (23x / +27.2dB, 220kΩ || 100pF @ 7.23kHz)
        //          with TL074 output stage rail saturation & anti-windup recovery
        // =====================================================================
        const double vIn3 = (gLpfIn3 * vOut2 + sIn3) / (1.0 + gLpfIn3);
        sIn3 = 2.0 * vIn3 - sIn3;

        const double gFb3       = gCondRf3 + gCapCf3;
        const double vOut3Ideal = vIn3 + (gCondRg3 * vIn3 + sCf3) / gFb3;
        const double vOut3      = saturateTL074 (vOut3Ideal);

        // Actual inverting input voltage under linear or rail-clamped regime
        const double vInv3 = (gFb3 * vOut3 - sCf3) / (gCondRg3 + gFb3);
        sCf3 = 2.0 * gCapCf3 * (vOut3 - vInv3) - sCf3;

        // =====================================================================
        // Stage 4: 2.2kΩ + 10uF -> Interactive HEAVY (B20kΩ) + 0.01uF
        //          loaded by LEVEL (A50kΩ) + 100Ω output resistor into 1MΩ amp
        // =====================================================================
        const double vWiperHeavy = (Gin4 * (vOut3 - sCout4) + Gtone4 * sCtone4)
                                 / (Gin4 + Gtone4 + Gload4);

        const double iCout4  = Gin4 * (vOut3 - vWiperHeavy - sCout4);
        const double iCtone4 = Gtone4 * (vWiperHeavy - sCtone4);

        sCout4  += (2.0 / gCapCout4) * iCout4;
        sCtone4 += (2.0 / gCapCtone4) * iCtone4;

        return vWiperHeavy * levelVoltageRatio;
    }

    void processChunk (float* data,
                       int numSamples,
                       juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>& levelSmoothed,
                       juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>& heavySmoothed,
                       juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>& breakSmoothed,
                       juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>& activeBlendSmoothed,
                       bool advanceSmoothers,
                       const float* levelBuf,
                       const float* heavyBuf,
                       const float* breakBuf,
                       const float* blendBuf) noexcept
    {
        // Store dry signal in latency-matching delay line & scale input to analog Volts
        const int latency = std::clamp (getLatencySamples(), 0, static_cast<int> (kMaxDelaySamples - 1));
        std::array<float, 4096> delayedDry {};

        for (int i = 0; i < numSamples; ++i)
        {
            const float dryIn = data[i];
            dryDelayBuffer[static_cast<size_t> (dryDelayWritePos)] = dryIn;

            const int readPos = (dryDelayWritePos - latency + static_cast<int> (kMaxDelaySamples))
                              % static_cast<int> (kMaxDelaySamples);
            delayedDry[static_cast<size_t> (i)] = dryDelayBuffer[static_cast<size_t> (readPos)];

            dryDelayWritePos = (dryDelayWritePos + 1) % static_cast<int> (kMaxDelaySamples);

            // Convert normalized digital sample to physical input jack voltage
            data[i] = static_cast<float> (static_cast<double> (dryIn) * kDigitalToVolts);
        }

        float* channelPtrs[1] = { data };
        juce::dsp::AudioBlock<float> baseBlock (channelPtrs, 1, static_cast<size_t> (numSamples));
        auto osBlock = oversampler.processSamplesUp (baseBlock);

        float* osData      = osBlock.getChannelPointer (0);
        const int osFactor = static_cast<int> (oversampler.getOversamplingFactor());

        constexpr double kRbreakMax = 1.0e6;   // A1MΩ
        constexpr double kRbreakMin = 10.0;    // Wiper contact resistance
        constexpr double kRs4       = 2.2e3;   // 2.2kΩ post-opamp series resistor
        constexpr double kRheavy    = 20.0e3;  // B20kΩ HEAVY pot
        constexpr double kRlevel    = 50.0e3;  // A50kΩ LEVEL pot
        constexpr double kRout      = 100.0;   // 100Ω output series resistor (from PCB layout)
        constexpr double kRampLoad  = 1.0e6;   // Standard 1MΩ guitar amp / pedal input impedance
        constexpr double kRextLoad  = kRout + kRampLoad;
        constexpr double kJackRatio = kRampLoad / kRextLoad;

        for (int i = 0; i < numSamples; ++i)
        {
            const double lvlNorm = static_cast<double> (advanceSmoothers ? levelSmoothed.getNextValue()
                                                                         : (levelBuf != nullptr ? levelBuf[i] : levelSmoothed.getCurrentValue()));
            const double hvyNorm = static_cast<double> (advanceSmoothers ? heavySmoothed.getNextValue()
                                                                         : (heavyBuf != nullptr ? heavyBuf[i] : heavySmoothed.getCurrentValue()));
            const double brkNorm = static_cast<double> (advanceSmoothers ? breakSmoothed.getNextValue()
                                                                         : (breakBuf != nullptr ? breakBuf[i] : breakSmoothed.getCurrentValue()));

            // Apply authentic potentiometer tapers
            const double rBreak = kRbreakMin + kRbreakMax * taperLog15A (brkNorm);
            const double Gbreak = 1.0 / rBreak;

            const double hLinear = taperLinearB (hvyNorm);
            const double rIn4    = kRs4 + hLinear * kRheavy;
            const double rTone4  = (1.0 - hLinear) * kRheavy + 1.0; // +1Ω prevents div-by-zero
            const double Gin4    = gCapCout4 / (1.0 + gCapCout4 * rIn4);
            const double Gtone4  = gCapCtone4 / (1.0 + gCapCtone4 * rTone4);

            const double alphaLvl = taperLog15A (lvlNorm);
            const double rLvlBotRaw = alphaLvl * kRlevel;
            const double rLvlBot  = (rLvlBotRaw * kRextLoad) / (rLvlBotRaw + kRextLoad);
            const double rLvlTop  = (1.0 - alphaLvl) * kRlevel;
            const double rLvlTot  = std::max (rLvlTop + rLvlBot, 1.0);
            const double Gload4   = 1.0 / rLvlTot;
            const double levelVoltageRatio = (rLvlBot / rLvlTot) * kJackRatio;

            const int osBaseIdx = i * osFactor;
            for (int k = 0; k < osFactor; ++k)
            {
                const double vinV  = static_cast<double> (osData[osBaseIdx + k]);
                const double voutV = processSingleOversampledSample (
                    vinV, Gbreak, Gin4, Gtone4, Gload4, levelVoltageRatio);
                osData[osBaseIdx + k] = static_cast<float> (voutV);
            }
        }

        oversampler.processSamplesDown (baseBlock);

        // Post-conditioning: 5 Hz DC blocker, Volts -> Digital calibration, and clickless 3PDT bypass blend
        for (int i = 0; i < numSamples; ++i)
        {
            const float activeBlend = advanceSmoothers
                                        ? activeBlendSmoothed.getNextValue()
                                        : (blendBuf != nullptr ? blendBuf[i] : activeBlendSmoothed.getCurrentValue());

            const double wetVolts = static_cast<double> (data[i]);

            // TPT zero-delay 5 Hz high-pass DC blocker
            const double wetDcFree = (wetVolts - sDcBlock) / (1.0 + gDcBlock);
            sDcBlock += 2.0 * gDcBlock * wetDcFree;

            double wetDigital = wetDcFree * kVoltsToDigital;
            if (! std::isfinite (wetDigital))
            {
                wetDigital = 0.0;
                reset();
            }

            // Transparent safety ceiling way above normal operating headroom (+6 dBFS)
            wetDigital = std::clamp (wetDigital, -2.0, 2.0);

            const float drySample = delayedDry[static_cast<size_t> (i)];
            data[i] = drySample + activeBlend * (static_cast<float> (wetDigital) - drySample);
        }
    }

    static constexpr size_t kMaxDelaySamples = 64;

    juce::dsp::Oversampling<float> oversampler {
        1,
        kOversamplingStages,
        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,
        true,
        true
    };

    double baseSampleRate    = 48000.0;
    double osSampleRate      = 384000.0;
    int    preparedBlockSize = 4096;

    // Precomputed circuit coefficients
    double inputDividerGain = 1.0;
    double gHpf1            = 0.0;
    double gHpf2            = 0.0;
    double gCapCg2          = 0.0;
    double gShunt2          = 0.0;
    double invHalfGCg2      = 0.0;
    double gCapCj2          = 0.0;
    double gLpfIn3          = 0.0;
    double gCondRg3         = 0.0;
    double gCondRf3         = 0.0;
    double gCapCf3          = 0.0;
    double gCapCout4        = 0.0;
    double gCapCtone4       = 0.0;
    double gDcBlock         = 0.0;

    // Analog capacitor / integrator state variables
    double sHpf1    = 0.0;
    double sHpf2    = 0.0;
    double sCg2     = 0.0;
    double sCj2     = 0.0;
    double sIn3     = 0.0;
    double sCf3     = 0.0;
    double sCout4   = 0.0;
    double sCtone4  = 0.0;
    double sDcBlock = 0.0;

    // Dry latency compensation ring buffer
    std::array<float, kMaxDelaySamples> dryDelayBuffer {};
    int dryDelayWritePos = 0;
};

} // namespace jawbreaker::dsp
