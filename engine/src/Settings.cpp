#include "reverb1/Settings.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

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

plugkit::NoteValue noteValueAt (int index)
{
    index = std::clamp (index, 0, noteValueCount - 1);
    return { plugkit::noteLengths[static_cast<std::size_t> (index / 3)], plugkit::noteFeels[static_cast<std::size_t> (index % 3)] };
}

int noteValueIndex (plugkit::NoteValue value)
{
    return std::clamp (3 * static_cast<int> (value.length) + static_cast<int> (value.feel), 0, noteValueCount - 1);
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

bool isInfinite (const Settings& settings) { return std::isinf (settings.decaySeconds); }

double preDelaySeconds (const Settings& settings, double bpm)
{
    const double seconds = settings.preDelaySync ? plugkit::noteSeconds (settings.preDelayNote, bpm) : settings.preDelayMs / 1000.0;
    return std::clamp (seconds, 0.0, longestPreDelaySeconds);
}

} // namespace reverb1
