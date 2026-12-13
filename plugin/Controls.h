#pragma once

// The editor's readouts and colours. Its controls are the suite's, from plugkit's Staple (LabelledKnob, HeroControl,
// PillButton, SegmentedSwitch and ControlSlab), as delay1's and gate1's are.

#include "reverb1/Settings.h"
#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/ControlSlab.h"
#include "plugkit/ui/staple/controls/HeroControl.h"
#include "plugkit/ui/staple/controls/LabelledKnob.h"
#include "plugkit/ui/staple/controls/PillButton.h"
#include "plugkit/ui/staple/controls/SegmentedSwitch.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace reverb1
{

// The editor's colours, each one of Staple's tokens: Freeze's ice, which tints the visualizer and lights the Freeze
// button; the amber of the tail, the handles and the group captions; and Duck and the Gate's red, Staple's Dynamic
// Range red as delay1's Duck & Gate and gate1's Gate Threshold readouts.
namespace palette
{
inline const juce::Colour ice = staple::tokens::colour::freeze;
inline const juce::Colour amber = staple::tokens::colour::curveMain;
inline const juce::Colour duckRed = staple::tokens::colour::dynRange;
} // namespace palette

// A parameter's value as the controls read it, by the host parameter's ID, written by plugkit's ValueText in eq1's
// style: "2.40 s" or "Infinite" (Decay), "20 ms" or "1/16" (Pre-delay, its Note Value), "25%", "7.00 kHz", "Off" (Low
// Cut at its bottom, Tone at its top), "×1.2" (Low Decay, High Decay), "−30.0 dB" (Gate Threshold), "250 ms", "+12 st"
// (Shimmer Pitch).
juce::String readoutText (const juce::String& parameterId, double plain);
// Decay's seconds as the readouts write them, as every time is ("900 ms", "2.40 s", "12.0 s"), or "Infinite".
juce::String decayReadout (double seconds);

// The suite's control row, as every plugin draws it (plugkit's staple/controls).
using staple::ControlSlab;
using staple::HeroControl;
using staple::LabelledKnob;
using staple::PillButton;
using staple::SegmentedSwitch;

// reverb1's layout, as delay1's: a hero control's column in the main row, and the room inside the slab around its
// controls.
constexpr int heroWidth = 144;
constexpr int slabPaddingTop = 14, slabPaddingSide = 18, slabPaddingBottom = 12;

} // namespace reverb1
