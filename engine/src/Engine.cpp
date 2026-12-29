#include "reverb1/Engine.h"

#include "plugkit/NonFinite.h"
#include "plugkit/Placement.h"
#include "plugkit/Units.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <numbers>

namespace reverb1
{

namespace
{

// Pre-delay's reads are whole samples, so linear reads them exactly.
constexpr auto preDelayInterpolation = plugkit::Interpolation::linear;
// How long the tank's level is averaged over for Infinite's ceiling, in seconds, and how far under the ceiling it
// falls before the input goes back in, in dB.
constexpr double tankEnergySeconds = 0.05;
constexpr double ceilingHysteresisDb = 1.0;

// Preserve the 48 kHz voicing of bright Tone settings. A bilinear one-pole's loss at 8 kHz
// depends on the ratio of the prewarped gains there and at its corner. Keep that ratio
// fixed across rates. At and below 8 kHz retain the dial's exact corner.
double tankCorner (double tone, double rate)
{
    constexpr double referenceRate = 48000.0;
    constexpr double anchor = 8000.0;
    if (tone <= anchor || rate == referenceRate || rate <= 2.0 * anchor)
        return tone;
    const double ratio = plugkit::prewarpedGain (tone, referenceRate) / plugkit::prewarpedGain (anchor, referenceRate);
    return rate / std::numbers::pi * std::atan (ratio * plugkit::prewarpedGain (anchor, rate));
}

// Limit ringing in the eight allpasses when their lengths are large relative to Decay.
// A stage repeats with amplitude g^n. Scaling log(g) with length / Decay bounds its
// ringing without retuning the delays. At 0.6 seconds per unit scale even the largest
// coefficient (0.75) is below the limit.
double shortDiffusion (double amount, double lengthScale, double decay)
{
    if (decay >= 0.6 * lengthScale)
        return amount;
    constexpr double dampingSeconds = 0.17;
    // At the largest Sizes keep enough recirculation to spread the initially sparse reflections.
    constexpr double minimumLimit = 0.30;
    const double seconds = std::max (decay, parameterRanges::decaySeconds.low);
    const double limit = std::max (minimumLimit, std::exp (-dampingSeconds * lengthScale / seconds));
    return std::min (amount, limit / plugkit::maxDiffusionCoefficient);
}

double octavesOf (double hz) { return std::log2 (hz); }

} // namespace

void Engine::prepare (double newSampleRate, int, int numChannels)
{
    assert (newSampleRate > 0.0 && numChannels >= 1 && numChannels <= maxChannels);
    sampleRate = newSampleRate;
    channels = std::clamp (numChannels, 1, maxChannels);
    tailPeak.store (0.0f, std::memory_order_relaxed);
    inputAnalysis.prepare (sampleRate);
    wetAnalysis.prepare (sampleRate);

    // The reverb runs in stereo whatever the main channels: a mono input feeds both sides, and a mono output hears
    // their mean.
    freeze.prepare (sampleRate);
    for (auto& state : lowCut)
        state.reset();
    preDelayLine.prepare (maxChannels, plugkit::delaySamplesFor (longestPreDelaySeconds + maxTailOnsetMs / 1000.0, sampleRate) + 2);
    preDelay.prepare (sampleRate, preDelayTarget());
    preDelay.setMode (plugkit::DelayTimeMode::crossfade);
    tailDelay.prepare (sampleRate, tailDelayTarget());
    tailDelay.setMode (plugkit::DelayTimeMode::crossfade);
    for (auto& state : earlyHighCut)
        state.reset();
    early.prepare (sampleRate);
    early.reset();
    diffuser.prepare (sampleRate, maxChannels, diffuserStages, plugkit::defaultMaxDiffuserSize);
    // The longest line: Hall's at Size 200%, and the deepest modulation (which the tank adds itself).
    tank.prepare (sampleRate, maxChannels, voicing (Space::hall).longestLineSeconds * parameterRanges::size.high + 0.01);
    shifter.prepare (sampleRate, maxChannels);
    shapedSize = 0.0;
    shapedCrossovers = {};

    // Every glide at plugkit's time constant, settled once within a millionth.
    const double timeConstant = plugkit::glideTimeConstantSeconds * sampleRate;
    for (auto* smoother : { &lowCutOctaves, &earlyHighCutMix, &earlyHighCutGain, &lateLevel, &tankInput, &width })
        smoother->configure (timeConstant, 1.0e-6);
    tankInput.reset (1.0);
    postEq.prepare (sampleRate, maxChannels);
    tankEnergy = 0.0;
    tankEnergyCoefficient = 1.0 - std::exp (-plugkit::runSamples / (tankEnergySeconds * sampleRate));
    // Pieces of at most a run, so the Dry path never holds more.
    dryWet.prepare (sampleRate, channels, plugkit::runSamples, 0);
    keyListen.prepare (sampleRate);
    ducker.prepare (sampleRate);
    wetGate.prepare (sampleRate, channels);
    inputStage.prepare (sampleRate, channels);
    output.prepare (sampleRate, channels);
    autoGain.prepare (sampleRate, channels, channels);
    autoGainNow.store (0.0, std::memory_order_relaxed);
    runPosition = 0;
    apply (true);
}

void Engine::setSettings (const Settings& settings)
{
    current = settings;
    apply (false);
}

void Engine::setTransport (const plugkit::Transport& newTransport)
{
    transport = newTransport;
    preDelay.setTarget (preDelayTarget());
    tailDelay.setTarget (tailDelayTarget());
    if (current.gateHoldSync)
        applyDuckGate (false);
}

double Engine::tailSecondsFor (const Settings& settings, double bpm)
{
    if (settings.freeze || isInfinite (settings))
        return std::numeric_limits<double>::infinity();
    // At short Decay the input diffuser can outlast the tank. Its stage times scale with Space and Size.
    const double diffuserSeconds = 0.5 * voicing (settings.space, settings.spaceMorph).diffuserScale
                                   * std::clamp (settings.size, parameterRanges::size.low, parameterRanges::size.high);
    const double tankSeconds = 1.2 * settings.decaySeconds * std::max (1.0, settings.lowDecay);
    return preDelaySeconds (settings, bpm) + distanceVoicing (settings.distance).tailOnsetMs / 1000.0
           + std::max (tankSeconds, diffuserSeconds);
}

int Engine::latencySamplesFor (const Settings&, double) { return 0; }

double Engine::lateLevelFor (const Settings& settings)
{
    const auto v = voicing (settings.space, settings.spaceMorph);
    // The tank's lines' mean length, spread geometrically between the Space's shortest and longest, at Size.
    double meanSeconds = 0.0;
    for (int i = 0; i < plugkit::reverbTankLines; ++i)
        meanSeconds += v.shortestLineSeconds
                       * std::pow (v.longestLineSeconds / v.shortestLineSeconds, static_cast<double> (i) / (plugkit::reverbTankLines - 1));
    meanSeconds *= std::clamp (settings.size, parameterRanges::size.low, parameterRanges::size.high) / plugkit::reverbTankLines;
    const double decay = isInfinite (settings) ? parameterRanges::decaySeconds.high
                                               : std::clamp (settings.decaySeconds, parameterRanges::decaySeconds.low,
                                                             parameterRanges::decaySeconds.high);
    // The mean line's gain a pass, squared: 10^(-6 L / RT60).
    const double gainSquared = std::pow (10.0, -6.0 * meanSeconds / decay);
    return lateLevelScale * std::sqrt (1.0 - gainSquared) * std::pow (decay / referenceDecaySeconds, 0.25);
}

double Engine::preDelayTarget() const
{
    // Written, then read: a read of 1 is the sample just written.
    return std::round (preDelaySeconds (current, transport.tempo()) * sampleRate) + 1.0;
}

double Engine::tailDelayTarget() const
{
    return preDelayTarget() + std::round (distanceVoicing (current.distance).tailOnsetMs / 1000.0 * sampleRate);
}

void Engine::apply (bool snap)
{
    const auto v = voicing (current.space, current.spaceMorph);
    const bool infinite = isInfinite (current);
    const double size = std::clamp (current.size, parameterRanges::size.low, parameterRanges::size.high);

    // The Space and Size: the tank works its lines' lengths out again only when either changes.
    if (snap || current.space != shapedSpace || current.spaceMorph != shapedMorph || size != shapedSize)
    {
        tank.setLengths (v.shortestLineSeconds, v.longestLineSeconds);
        tank.setSize (size);
        shapedSpace = current.space;
        shapedMorph = current.spaceMorph;
        shapedSize = size;
    }
    const double diffuserSize = v.diffuserScale * size;
    diffuser.setSize (diffuserSize);
    early.setPattern (v.reflections);
    early.setBlend (v.blendToward, v.blendWeight);
    early.setSize (size);

    tank.setDecay (infinite ? parameterRanges::decaySeconds.high
                            : std::clamp (current.decaySeconds, parameterRanges::decaySeconds.low, parameterRanges::decaySeconds.high));
    tank.setDecayMultipliers (current.lowDecay, effectiveHighDecay (current));
    // The crossovers change at once (a one-pole's corner), so only when they move.
    if (const auto crossovers = tankCrossovers (current); crossovers != shapedCrossovers)
    {
        tank.setCrossovers (crossovers.first, crossovers.second);
        shapedCrossovers = crossovers;
    }
    if (snap || current.toneHz != shapedTone)
    {
        tank.setHighCut (tankCorner (current.toneHz, sampleRate));
        shapedTone = current.toneHz;
    }
    tank.setLossless (current.freeze || infinite);
    const auto character = characterVoicing (current.character);
    tank.setModulation (character.modulation * plugkit::maxTankModulationMs * v.modulationScale, v.modulationHz);
    tank.setFeedbackShare (current.shimmer);
    const auto distance = distanceVoicing (current.distance);
    diffuser.setDiffusion (shortDiffusion (character.diffusion + distance.extraDiffusion, diffuserSize, current.decaySeconds));
    diffuser.setModulation (character.modulation * plugkit::maxDiffuserModulationMs * v.modulationScale);
    shifter.setSemitones (current.shimmerSemitones);
    early.setLevel (earlyLevelScale * std::pow (10.0, character.reflectionGainDb / 20.0) * (1.0 - std::clamp (current.distance, 0.0, 1.0)));
    freeze.setFrozen (current.freeze);
    freeze.setBypassed (current.globalBypass);
    preDelay.setTarget (preDelayTarget());
    tailDelay.setTarget (tailDelayTarget());

    const auto glideTo = [snap] (plugkit::Smoother& smoother, double value)
    {
        if (snap)
            smoother.reset (value);
        else
            smoother.setTarget (value);
    };
    // Keep the last corner through fade-out. Only discard filter history after full bypass.
    const bool cut = distance.earlyHighCutHz > 0.0;
    if (cut)
    {
        earlyHighCutCoefficients = plugkit::onePole (distance.earlyHighCutHz, sampleRate);
        if (snap || (earlyHighCutMix.isSettled() && earlyHighCutMix.value() == 0.0))
        {
            for (auto& state : earlyHighCut)
                state.reset();
            earlyHighCutGain.reset (earlyHighCutCoefficients.g);
        }
        else
            earlyHighCutGain.setTarget (earlyHighCutCoefficients.g);
    }
    glideTo (earlyHighCutMix, cut ? 1.0 : 0.0);
    glideTo (lateLevel, lateLevelFor (current) * (0.5 + 0.5 * std::clamp (current.distance, 0.0, 1.0)));
    glideTo (width, current.width);
    for (std::size_t band = 0; band < current.postBands.size(); ++band)
        postEq.setSettings (band, current.postBands[band], snap);
    applyOutput (snap);
    // The ceiling only holds while the tank loses nothing and the input goes in.
    if (! infinite || current.freeze)
        glideTo (tankInput, 1.0);

    // Low Cut switched on or off jumps, with its state cleared; one that moves while on glides, in octaves.
    const bool lowCutWasOn = lowCutOn;
    lowCutOn = current.lowCutHz > 0.0;
    if (lowCutOn)
        glideTo (lowCutOctaves, octavesOf (current.lowCutHz));
    if (lowCutOn && (snap || ! lowCutWasOn))
    {
        lowCutOctaves.reset (octavesOf (current.lowCutHz));
        lowCutCoefficients = plugkit::onePole (current.lowCutHz, sampleRate);
        for (auto& state : lowCut)
            state.reset();
    }

    // Mix: dry 1 - mix and wet mix. Under Global Bypass the dry signal plays whole and the tail rings out at the
    // level it had.
    const double dry = current.globalBypass ? 1.0 : 1.0 - current.mix;
    const auto toDb = [] (double share)
    { return share <= 0.0 ? -std::numeric_limits<double>::infinity() : plugkit::gainToDecibels (share); };
    dryWet.setLevels (toDb (dry), toDb (current.mix), snap);

    applyDuckGate (snap);
    inputStage.setSettings (current.globalBypass ? plugkit::InputSettings {} : plugkit::InputSettings { current.inputGainDb, current.inputPan }, snap);

    if (snap)
    {
        tank.snap();
        diffuser.snap();
        early.snap();
        shifter.snap();
        freeze.snap();
        preDelay.jumpTo (preDelayTarget());
        tailDelay.jumpTo (tailDelayTarget());
        ducker.reset();
    }
}

void Engine::applyDuckGate (bool snap)
{
    plugkit::dynamics::DuckerSettings duck;
    // Bypassed, Duck and the Gate keep their settings and do nothing.
    const bool duckGateLive = ! current.duckGateBypass;
    duck.depthDb = duckGateLive ? current.duck * fullDuckDb : 0.0;
    ducker.setSettings (duck, snap);
    wetGate.setSettings (plugkit::dynamics::wetGateSettings (current.gateOn && duckGateLive, current.gateThresholdDb, current.gateReleaseMs,
                                                             gateHoldSeconds (current, transport.tempo()) * 1000.0, current.gateAuto),
                         plugkit::dynamics::DetectionSource::External,
                         {},
                         snap);
}

void Engine::applyOutput (bool snap)
{
    if (current.globalBypass)
        output.setSettings ({}, 0.0, snap);
    else
        output.setSettings (current.output, current.autoGain ? autoGain.correctionDb() : 0.0, snap);
}

void Engine::process (AudioBlock main, const ConstAudioBlock* sidechain)
{
    assert (main.numChannels == channels);
    // A NaN or infinite input sample plays as silence, before anything reads it: once inside the tank, one would make
    // every sample after it NaN.
    plugkit::silenceNonFinite (main);
    // Input Gain and Input Pan, before anything hears the input.
    blockInputPeak = inputStage.processAndMeasurePeak (main);
    // Auto Gain measures the input here and what Mix gives at the end, while Global Bypass is off, so the tail ringing
    // out over the dry signal under it never moves the correction.
    // An audition and its release fade must never teach Auto Gain a new correction.
    const bool measuring = ! current.globalBypass && ! current.keyListen && ! keyListen.active();
    if (measuring)
        autoGain.measureInput (ConstAudioBlock { main.channels, main.numChannels, main.numSamples });
    for (int start = 0; start < main.numSamples;)
    {
        const int length = std::min (main.numSamples - start, plugkit::runSamples - runPosition);
        std::array<float*, maxChannels> pointers {};
        for (int ch = 0; ch < main.numChannels; ++ch)
            pointers[static_cast<std::size_t> (ch)] = main.channels[ch] + start;
        std::array<const float*, 2> keyPointers {};
        ConstAudioBlock keyPiece {};
        if (sidechain != nullptr)
        {
            const int keyChannels = std::min (sidechain->numChannels, 2);
            for (int ch = 0; ch < keyChannels; ++ch)
                keyPointers[static_cast<std::size_t> (ch)] = sidechain->channels[ch] + start;
            keyPiece = { keyPointers.data(), keyChannels, length };
        }
        processPiece ({ pointers.data(), main.numChannels, length }, sidechain != nullptr && keyPiece.numChannels > 0 ? &keyPiece : nullptr);
        start += length;
    }
    if (measuring)
    {
        autoGain.measureOutput (ConstAudioBlock { main.channels, main.numChannels, main.numSamples });
        autoGainNow.store (autoGain.correctionDb(), std::memory_order_relaxed);
    }
    applyOutput (false);
    output.process (main);
}

void Engine::startRun()
{
    ducker.startRun();
    wetGate.startRun();
    if (lowCutOn && ! lowCutOctaves.isSettled())
    {
        lowCutOctaves.skip (plugkit::runSamples);
        lowCutCoefficients = plugkit::onePole (std::exp2 (lowCutOctaves.value()), sampleRate);
    }

    // Infinite's ceiling: over it, the input into the tank fades out; once the tail falls back under it, it fades in.
    if (isInfinite (current) && ! current.freeze)
    {
        const double heard = tankEnergy * lateLevel.value() * lateLevel.value();
        const double ceiling = plugkit::decibelsToGain (infiniteCeilingDb);
        if (heard > ceiling * ceiling)
            tankInput.setTarget (0.0);
        else if (heard < ceiling * ceiling * plugkit::decibelsToGain (-ceilingHysteresisDb))
            tankInput.setTarget (1.0);
    }
}

void Engine::processPiece (AudioBlock main, const ConstAudioBlock* sidechain)
{
    if (runPosition == 0)
        startRun();
    runPosition = (runPosition + main.numSamples) % plugkit::runSamples;
    const int n = main.numSamples;

    dryWet.split ({ main.channels, main.numChannels, n }, false);
    // The dry input, kept as the Input key: main becomes the wet signal below.
    std::array<const float*, maxChannels> keyPointers {};
    for (int ch = 0; ch < main.numChannels; ++ch)
    {
        auto& copy = keyCopy[static_cast<std::size_t> (ch)];
        std::copy (main.channels[ch], main.channels[ch] + n, copy.begin());
        keyPointers[static_cast<std::size_t> (ch)] = copy.data();
    }
    const ConstAudioBlock input { keyPointers.data(), main.numChannels, n };
    inputAnalysis.push (input);
    const auto source = current.keySource == KeySource::sidechain ? plugkit::dynamics::KeySource::Sidechain
                                                                   : plugkit::dynamics::KeySource::Input;
    const ConstAudioBlock* key = plugkit::dynamics::keyBlock (source, input, sidechain);

    // Both targets are whole samples. Once their crossfades have settled, the taps stay
    // fixed for the entire piece. The line still advances, including during Freeze.
    const bool fixed = preDelay.isSettled() && tailDelay.isSettled();
    const int earlyTap = static_cast<int> (preDelay.delay());
    const int lateTap = static_cast<int> (tailDelay.delay());
    const bool freezeSettled = freeze.isSettled();
    // Into the reverb: the input at Freeze's input share, through Low Cut and Pre-delay.
    for (int i = 0; i < n; ++i)
    {
        const double share = freezeSettled ? freeze.shares().input : freeze.next().input;
        std::array<double, maxChannels> into { static_cast<double> (main.channels[0][i]),
                                               static_cast<double> (main.channels[channels - 1][i]) };
        for (std::size_t c = 0; c < into.size(); ++c)
        {
            if (share != 1.0)
                into[c] *= share;
            if (lowCutOn)
                into[c] = lowCut[c].highPass (lowCutCoefficients, into[c]);
            preDelayLine.write (static_cast<int> (c), static_cast<float> (into[c]));
        }
        preDelayLine.advance();
        if (! fixed)
        {
            preDelay.next();
            tailDelay.next();
        }
        for (std::size_t c = 0; c < maxChannels; ++c)
        {
            const auto ch = static_cast<int> (c);
            reflections[c][static_cast<std::size_t> (i)] = fixed ? preDelayLine.readWhole (ch, earlyTap) : preDelay.read (preDelayLine, ch, preDelayInterpolation);
            wet[c][static_cast<std::size_t> (i)] = fixed ? preDelayLine.readWhole (ch, lateTap) : tailDelay.read (preDelayLine, ch, preDelayInterpolation);
        }
    }

    std::array<float*, maxChannels> wetPointers { wet[0].data(), wet[1].data() };
    std::array<float*, maxChannels> reflectionPointers { reflections[0].data(), reflections[1].data() };
    std::array<float*, maxChannels> tailPointers { tail[0].data(), tail[1].data() };
    const AudioBlock wetPiece { wetPointers.data(), maxChannels, n };

    // The early reflections, from the pre-delayed input, darker as Distance moves away.
    early.process ({ reflectionPointers.data(), maxChannels, n });
    if (! earlyHighCutMix.isSettled() || (earlyHighCutMix.value() > 0.0 && ! earlyHighCutGain.isSettled()))
    {
        for (std::size_t i = 0; i < static_cast<std::size_t> (n); ++i)
        {
            const double mix = earlyHighCutMix.next();
            const double g = earlyHighCutGain.next();
            const plugkit::OnePoleCoefficients coefficients { g, g / (1.0 + g) };
            for (std::size_t c = 0; c < maxChannels; ++c)
            {
                const double input = reflections[c][i];
                const double filtered = earlyHighCut[c].lowPass (coefficients, input);
                reflections[c][i] = static_cast<float> (input + mix * (filtered - input));
            }
        }
    }
    else if (earlyHighCutMix.value() > 0.0)
        for (std::size_t c = 0; c < maxChannels; ++c)
            for (std::size_t i = 0; i < static_cast<std::size_t> (n); ++i)
                reflections[c][i] = static_cast<float> (earlyHighCut[c].lowPass (earlyHighCutCoefficients, reflections[c][i]));

    // The diffused input into the tank, read Distance's onset after the early reflections, at Infinite's ceiling's share, with Shimmer's pitch shifter in its feedback.
    diffuser.process (wetPiece);
    if (! (tankInput.isSettled() && tankInput.value() == 1.0))
        for (int i = 0; i < n; ++i)
        {
            const auto share = static_cast<float> (tankInput.next());
            wet[0][static_cast<std::size_t> (i)] *= share;
            wet[1][static_cast<std::size_t> (i)] *= share;
        }
    const ConstAudioBlock tankSource { wetPointers.data(), maxChannels, n };
    const AudioBlock result { tailPointers.data(), maxChannels, n };
    if (tank.feedbackStageSilent())
        tank.process (tankSource, result, [this] (float left, float right)
        {
            const float frame[maxChannels] { left, right };
            shifter.pushFrame (frame);
        });
    else
        tank.process (tankSource, result, [this] (float& left, float& right)
        {
            float frame[maxChannels] { left, right };
            shifter.processFrame (frame);
            left = frame[0];
            right = frame[1];
        });

    // Early and late, by Distance, through the post EQ, then Width.
    // At unity Width a stereo output can take the post-EQ signal in place.
    const bool direct = channels == maxChannels && width.isSettled() && width.value() == 1.0;
    std::array<float*, maxChannels> scratch { post[0].data(), post[1].data() };
    auto* const* postPointers = direct ? main.channels : scratch.data();
    const bool levelSettled = lateLevel.isSettled();
    double energy = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const auto s = static_cast<std::size_t> (i);
        const double level = levelSettled ? lateLevel.value() : lateLevel.next();
        for (std::size_t c = 0; c < maxChannels; ++c)
        {
            const double late = static_cast<double> (tail[c][s]);
            energy += late * late;
            postPointers[c][s] = static_cast<float> (level * late + static_cast<double> (reflections[c][s]));
        }
    }
    postEq.process (postPointers, maxChannels, n);
    wetAnalysis.push (ConstAudioBlock { postPointers, maxChannels, n });

    float piecePeak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const auto s = static_cast<std::size_t> (i);
        std::array<double, maxChannels> sides { static_cast<double> (postPointers[0][s]), static_cast<double> (postPointers[1][s]) };
        for (const double side : sides)
            piecePeak = std::max (piecePeak, static_cast<float> (std::abs (side)));
        if (direct)
            continue;
        const double wide = width.next();
        if (wide != 1.0)
        {
            const float mid = plugkit::encodeMid (static_cast<float> (sides[0]), static_cast<float> (sides[1]));
            const float side = static_cast<float> (wide) * plugkit::encodeSide (static_cast<float> (sides[0]), static_cast<float> (sides[1]));
            sides = { plugkit::decodeLeft (mid, side), plugkit::decodeRight (mid, side) };
        }
        if (channels == 1)
            main.channels[0][i] = static_cast<float> (0.5 * (sides[0] + sides[1]));
        else
            for (int ch = 0; ch < channels; ++ch)
                main.channels[ch][i] = static_cast<float> (sides[static_cast<std::size_t> (ch)]);
    }
    tankEnergy += tankEnergyCoefficient * (energy / (maxChannels * n) - tankEnergy);

    // Duck and the Gate on the wet signal, one gain on both channels.
    wetGate.process (main, key);
    ducker.process (main, key);

    dryWet.sum (main);

    // Audition only at the monitor tap. The tank, gates and analysis keep running normally.
    keyListen.process (main.channels, main.numChannels, n, input.channels, input.numChannels,
                       sidechain != nullptr ? sidechain->channels : nullptr, sidechain != nullptr ? sidechain->numChannels : 0,
                       current.keySource == KeySource::sidechain, current.keyListen && ! current.globalBypass);

    // The tail tap: raised to this piece's peak, unless a reader has yet to take a higher one.
    float held = tailPeak.load (std::memory_order_relaxed);
    while (piecePeak > held && ! tailPeak.compare_exchange_weak (held, piecePeak, std::memory_order_relaxed))
    {
    }
}

} // namespace reverb1
