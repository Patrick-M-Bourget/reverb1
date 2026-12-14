# Glossary

reverb1's own terms. The terms it shares with every plugin on plugkit (Engine, Plugin Shell, Global Bypass, Output Gain, Preset, A/B Compare, the dynamics kit's Threshold, Ratio, Transfer Curve, Gate and the rest) are defined in plugkit's GLOSSARY.md, at the `PLUGKIT_TAG` in `plugkit.conf` (`.deps/plugkit-src/GLOSSARY.md` once built). Define a term here only where reverb1 narrows or adds to one.

- **Output Gain**: plugkit's Output Gain, eq1's: from -inf to +36 dB, in the footer's Output readout and its popover.
- **Output section**: plugkit's and eq1's, last of all: Output Gain, Output Pan in its Pan Mode (L/R or M/S), Phase Invert and Auto Gain, set in the output popover the footer's Output readout opens.
- **Auto Gain**: plugkit's measured Auto Gain: the output brought back to the input's loudness, so turning the reverb up or down is heard without a loudness bias. It measures only while Global Bypass is off. Off by default.
- **Global Bypass**: plugkit's Global Bypass, under which the tail rings out (plugkit's ADR 0005). The input into the reverb fades out, the Dry signal plays whole with the Output section gliding back to where it changes nothing, and the tail already in the Reverb tank plays on over it at the Mix it had. A Freeze that holds stays held. The host's bypass plays the same way. Cmd-B, the host's bypass and the power button at the footer's far left (plugkit's FooterBypass, with "Bypassed" beside it while on) switch it.
- **Factory Preset**: a Preset bundled with the plugin, from `presets/factory/`: Default, and eleven more in five Preset Groups by job (Vocals, Drums, Instruments, Ambient, Utility), each with a "Try:" line as its Preset Hint. None holds Freeze, so each loads ringing.

## The sound (`engine/`)

The signal flow, in order: the input (each side, or a mono track on both) has the Freeze input share faded in, then Low Cut, then Pre-delay. Early Reflections play from what Pre-delay sends; the Diffuser smears it into the Reverb tank, whose Feedback stage is Shimmer's Pitch Shifter. Early Reflections and the tail sum, at their Distance levels, into the wet signal, which takes Width, then the Wet Gate and the Ducker, keyed by Key Source, before Mix sums it with the Dry signal, and the Output section (Output Gain with Auto Gain, Output Pan and Phase Invert) comes last.

- **Space**: which kind of reverb plays: Room, Chamber, Hall (the default) or Plate. Each sets the Reverb tank's shortest and longest line, the Reflection Pattern (Plate has None), and how far the Diffuser and Character's wobble reach, so Decay, Size and the rest read the same in every Space. A change of Space resizes the tank, so a tail playing jumps.
- **Decay**: plugkit's Decay, from 0.2 s to 20 s. Its top reads **Infinite**.
- **Infinite**: Decay at its top: the Reverb tank is Lossless, so the tail never falls, and new input still goes in. What is heard is held near -6 dBFS: the input into the tank fades out while the tail is louder than that, and back in once it falls 1 dB under, so a held tail never grows without bound.
- **Low Decay** / **High Decay**: plugkit's Decay multipliers below 250 Hz (x0.5 to x2) and above 4 kHz (x0.2 to x1).
- **Size**: scales the Reverb tank's lines, the Diffuser and the Reflection Size together, from 50% to 200%. Decay stays the time it reads at any Size.
- **Pre-delay**: how long the input waits before the reverb starts, 0 to 500 ms, or, with **Sync** on, a Note Value from 1/64 to 1/2 at the host's tempo (120 BPM when it gives none), up to 2 s. The Dry signal never waits.
- **Distance**: how far away the space sounds, 0% to 100%: near, the Early Reflections play at their loudest and the tail at half; far, the reflections fade out and the tail plays at its full level.
- **Tone**: a high cut on the tail, inside the Reverb tank, 1 kHz to 20 kHz; it never turns off, 20 kHz being its brightest.
- **Low Cut**: a one-pole high-pass (6 dB per octave) on what goes into the reverb, 20 Hz to 1 kHz; at 20 Hz it is off.
- **Character**: one macro, 0% to 100%, from clean to lively to chorus, as Pro-R 2's Character. It sets three things together (`characterVoicing`): how far the Reverb tank's lines wobble (none at 0%, up to 4 ms in the tank and 2 ms in the Diffuser at Hall at 100%, less in the smaller Spaces), the Diffuser's density (plugkit's Diffusion, 85% at 0% thinning to 60% at 100%, so echoes show through as it rises), and the Early Reflections' level (up to +2 dB around 60%). Its default, 30%, plays as the old Modulation 30% and Diffusion 80% did.
- **Shimmer**: how much of the tail goes back round through the Pitch Shifter, 0% to 100%, so each pass rises (or falls) by Shimmer Pitch. At 0% the tail is bit for bit as with no Shimmer.
- **Shimmer Pitch**: Shimmer's interval: -12, +7, +12 (the default), +19 or +24 semitones.
- **Freeze**: plugkit's Freeze on the Reverb tank: the input fades out and the tank turns Lossless, so the tail holds as it is, while the Dry signal plays on. It is never saved: a saved session or a Preset loads with Freeze off.
- **Width**: the wet signal's stereo width, 0% (mono) to 150%, on its Mid and Side.
- **Mix**: plugkit's Dry and Wet balance, 0% to 100%: the Dry signal at 1 less Mix and the Wet at Mix. Lock Mix keeps it while a Preset loads.
- **Duck**: plugkit's Duck Depth as a share, 0% to 100% of 24 dB, on the wet signal, keyed by Key Source.
- **Gate**: plugkit's Wet Gate on the wet signal, keyed by Key Source, with its on switch, Gate Threshold (-60 to 0 dB), Gate Hold and Gate Release (10 ms to 1 s each).
- **Key Source**: plugkit's Key Source for Duck and the Gate, chosen on the Duck & Gate card: Input (the default) or Sidechain.
- **Wet level**: the tail's level is set so that a Hall at its defaults, all wet, plays pink noise about 3 dB under the input, and stays near it across Size and Decay; Early Reflections play under it, and Distance sets the balance. Output Gain is the one control of the overall level.

## The editor (`plugin/`)

The window, top to bottom: plugkit's header with the preset bar (and Lock Mix); the visualizer, with the Output Meter at its right and Freeze on its top bar; the strip, one thin row on the control slab in Pro-R 2's compact layout (Pre-delay with Sync above it, Character, Shimmer, Distance | the Decay wheel | Tone, Low Cut, Width, Mix); the footer (Global Bypass, the Output readout, which opens the output popover, and UI Scale); and plugkit's help strip under it, which says what the control under the pointer does. Each knob has its name under it, as eq1's; its value shows in its Knob Readout while the pointer is over it or it is dragged.

- **View**: what the visualizer draws, picked on plugkit's View Switch in its top-left corner: **Tail**, **Room** or **Field**. It is saved with the session, in no Preset or A/B side and no undo step, and loading a Preset never changes it.
- **Tail**: the view of time after your input, left to right: your input as a faint grey picture, Pre-delay as the gap, the Early Reflections as ticks, and the tail as a warm band for the lows (Decay times Low Decay) with a paler band for the highs (Decay times High Decay) inside it, falling to -60 dB. Its handles set Pre-delay, Tone and Decay, and a handle on each band's lower edge (LOWS, HIGHS) stretches that band sideways: Low Decay and High Decay. With the Gate on it shows where the gate closes.
- **Room**: the view of the Space as a room in perspective (or, for Plate, a hanging sheet), with your sound, the listener, the Early Reflections as rays off its walls and the tail as a haze. Its handles set Size (the back corner) and Distance (the listener).
- **Field**: plugkit's stereo floor (Field), depth being time after your input: the Early Reflections land as pixel clusters, the tail as a haze. Its handles set Pre-delay (the first reflection), Decay (the haze's far edge) and Width (the arrows at its edges).
- **Span**: how much time Tail and Field show: 1, 2, 5, 10 or 20 s, the shortest that fits the tail. It eases to a new one and holds while a handle is dragged.
- **State Light**: plugkit's light beside the View Switch: RINGING, or FROZEN while Freeze holds, when the view turns ice blue.
- **Freeze button**: a compact pill with the freeze icon on the visualizer's top bar, after the View Switch and the State Light, lit ice blue while Freeze holds. It stays put as the State Light's word changes.
- **Decay wheel**: plugkit's Wheel in the middle of the strip: Decay, its time and the Space's name always in its face; Size as the satellite knob on its upper-right rim; the Space as a dot per choice round its upper left, a click picking one.
- **Duck & Gate**: Duck on Mix's ring; while Duck is up or the Gate is on, plugkit's SectionIcons fade in over Mix: X puts Duck to 0 and the Gate off (one undo step), power is **Duck & Gate Bypass** (they keep their settings and apply none), and » opens the **Duck & Gate card** over the display above Mix: the Gate's threshold fader over the key's level, its on switch, the Key choice, and Gate Release with Gate Hold on its ring. Whether the card is open stays while the editor closes and opens again, and is never saved.
