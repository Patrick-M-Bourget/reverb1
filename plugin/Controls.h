#pragma once

// The editor's readouts. Its colours are Staple's tokens (Freeze's ice is tokens::colour::freeze, the tail's and the
// handles' amber curveMain, Duck and the Gate's red dynRange, as delay1's and gate1's), and its controls are the suite's, from plugkit's Staple (LabelledKnob, HeroControl,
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

// reverb1's layout, as delay1's: a hero control's column in the main row. The room inside the slab around its controls
// is the slab's own (ControlSlab::paddingTop, paddingSide, paddingBottom).
constexpr int heroWidth = 144;

} // namespace reverb1
