#include "reverb1/Settings.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>

namespace reverb1
{

const char* spaceName (Space space)
{
    switch (space)
    {
        case Space::room: return "Room";
        case Space::chamber: return "Chamber";
        case Space::hall: return "Hall";
        case Space::plate: return "Plate";
    }
    return "";
}

const char* keySourceName (KeySource source)
{
    switch (source)
    {
        case KeySource::input: return "Input";
        case KeySource::sidechain: return "Sidechain";
    }
    return "";
}

int shimmerIntervalIndex (int semitones)
{
    int nearest = 0;
    for (int i = 1; i < static_cast<int> (shimmerIntervals.size()); ++i)
        if (std::abs (shimmerIntervals[static_cast<std::size_t> (i)] - semitones)
            < std::abs (shimmerIntervals[static_cast<std::size_t> (nearest)] - semitones))
            nearest = i;
    return nearest;
}

SpaceVoicing voicing (Space space)
{
    using plugkit::ReflectionPattern;
    switch (space)
    {
        // Short lines that build quickly, close reflections, little movement.
        case Space::room: return { ReflectionPattern::Room, 0.011, 0.037, 0.5, 0.35, 0.9 };
        // Medium lines, even reflections, dense and smooth with little colour.
        case Space::chamber: return { ReflectionPattern::Chamber, 0.019, 0.053, 0.7, 0.5, 0.7 };
        // plugkit's hall-sized lines, wide late reflections, a slow bloom with a gentle chorus.
        case Space::hall: return { ReflectionPattern::Hall, 0.029, 0.083, 1.0, 1.0, 0.5 };
        // No reflections: short lines behind a tight diffuser, dense from the first moment.
        case Space::plate: return { ReflectionPattern::None, 0.0071, 0.031, 0.35, 0.6, 1.1 };
    }
    return voicing (Space::hall);
}

SpaceVoicing voicing (Space space, double morph)
{
    const double t = std::clamp (morph, 0.0, 1.0);
    auto v = voicing (space);
    if (t <= 0.0 || space == Space::plate)
        return v;
    const auto next = voicing (static_cast<Space> (static_cast<int> (space) + 1));
    const auto even = [t] (double a, double b) { return a + t * (b - a); };
    const auto heard = [t] (double a, double b) { return a * std::pow (b / a, t); };
    v.shortestLineSeconds = heard (v.shortestLineSeconds, next.shortestLineSeconds);
    v.longestLineSeconds = heard (v.longestLineSeconds, next.longestLineSeconds);
    v.diffuserScale = heard (v.diffuserScale, next.diffuserScale);
    v.modulationScale = even (v.modulationScale, next.modulationScale);
    v.modulationHz = even (v.modulationHz, next.modulationHz);
    v.blendToward = next.reflections;
    v.blendWeight = t;
    return v;
}

DistanceVoicing distanceVoicing (double distance)
{
    const double d = std::clamp (distance, 0.0, 1.0);
    if (d <= 0.0)
        return { 0.0, 0.0, 0.0 };
    return { maxTailOnsetMs * d, 12000.0 * std::pow (5000.0 / 12000.0, d), maxExtraDiffusion * d };
}

double brightnessDecayFactor (double toneHz)
{
    const auto& range = parameterRanges::toneHz;
    // Off (0, which only the Engine's own tests ask for) is its brightest.
    if (toneHz <= 0.0)
        return 1.0;
    const double hz = std::clamp (toneHz, range.low, range.high);
    return 1.0 - 0.5 * std::log (range.high / hz) / std::log (range.high / range.low);
}

double effectiveHighDecay (const Settings& settings) { return settings.highDecay * brightnessDecayFactor (settings.toneHz); }

std::pair<double, double> tankCrossovers (const Settings& settings)
{
    namespace ranges = parameterRanges;
    const double low = std::clamp (settings.lowDecayHz, ranges::lowDecayHz.low, ranges::lowDecayHz.high);
    const double high = std::clamp (settings.highDecayHz, ranges::highDecayHz.low, ranges::highDecayHz.high);
    return { low, std::max (high, low * ranges::minCrossoverRatio) };
}

CharacterVoicing characterVoicing (double character)
{
    struct Point
    {
        double at;
        CharacterVoicing voicing;
    };
    static constexpr Point points[] = { { 0.0, { 0.0, 0.85, 0.0 } },
                                        { 0.3, { 0.3, 0.8, 0.0 } },
                                        { 0.6, { 0.55, 0.72, 2.0 } },
                                        { 1.0, { 1.0, 0.6, 1.0 } } };
    const double c = std::clamp (character, 0.0, 1.0);
    for (size_t i = 1; i < std::size (points); ++i)
        if (c <= points[i].at)
        {
            const auto& a = points[i - 1];
            const auto& b = points[i];
            const double t = (c - a.at) / (b.at - a.at);
            const auto mix = [t] (double from, double to) { return from + (to - from) * t; };
            return { mix (a.voicing.modulation, b.voicing.modulation), mix (a.voicing.diffusion, b.voicing.diffusion),
                     mix (a.voicing.reflectionGainDb, b.voicing.reflectionGainDb) };
        }
    return points[std::size (points) - 1].voicing;
}

bool isInfinite (const Settings& settings) { return std::isinf (settings.decaySeconds); }

double gateHoldSeconds (const Settings& settings, double bpm)
{
    const auto& range = parameterRanges::gateHoldMs;
    const double ms = settings.gateHoldSync ? plugkit::noteSeconds (settings.gateHoldNote, bpm) * 1000.0 : settings.gateHoldMs;
    return std::clamp (ms, range.low, range.high) / 1000.0;
}

double preDelaySeconds (const Settings& settings, double bpm)
{
    const double seconds = settings.preDelaySync ? plugkit::noteSeconds (settings.preDelayNote, bpm) : settings.preDelayMs / 1000.0;
    return std::clamp (seconds, 0.0, longestPreDelaySeconds);
}

} // namespace reverb1
