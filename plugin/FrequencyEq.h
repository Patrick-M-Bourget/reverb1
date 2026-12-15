#pragma once

// The Frequency view's EQ: plugkit's EQ display and Band panel (eq1's, lifted into plugkit::ui::eq) over reverb1's post
// EQ, six Bands. Band 1 is Low Cut and Band 6 Brightness (Tone's ID): fixed Bands that move only sideways, each its own
// stage in the Engine (Low Cut's one-pole on what enters the tank, Tone the tank's high cut), drawn as one-pole cuts.
// Bands 2 to 5 are eq1's, under eq1's IDs ("band3_gain"), out of use until added (a double-click adds a Bell). The
// Analyzer shows the input (as eq1's pre-EQ) and the reverb after the post EQ (as its post-EQ), from the Engine's
// analysis taps, while the Frequency view shows; the taps are drained whatever shows.
//
// The Visualizer owns it: the display is a child of the Visualizer over its plot (a control of the Time-effect View),
// the Band panel a card floating over the display's bottom while a Band is selected.

#include "PluginProcessor.h"

#include "plugkit/ui/eq/BandEditing.h"
#include "plugkit/ui/eq/BandPanel.h"
#include "plugkit/ui/eq/BandParameters.h"
#include "plugkit/ui/eq/EqDisplay.h"
#include "plugkit/ui/eq/EqHost.h"

#include <functional>

namespace reverb1
{

class FrequencyEq final : public plugkit::ui::eq::EqHost
{
public:
    static constexpr int slots = 6, lowCutSlot = 1, brightnessSlot = 6;

    explicit FrequencyEq (PluginProcessor& processor);
    ~FrequencyEq() override;

    // The parameter ID behind a Band's field, or "" where the Band has none: Low Cut's and Tone's Frequency for Bands
    // 1 and 6, eq1's for Bands 2 to 5.
    static juce::String idOf (int slot, const juce::String& field);
    // The fixed Bands' look beyond their Frequency: one-pole cuts, as the Engine runs them.
    static plugkit::BandSettings lowCutBand();
    static plugkit::BandSettings brightnessBand();

    plugkit::ui::eq::EqDisplay& display() { return eqDisplay; }
    const plugkit::ui::eq::EqDisplay& display() const { return eqDisplay; }
    plugkit::ui::eq::BandPanel& panel() { return bandPanel; }
    // What lies between the display and the card: the window's ground under the card's slab, so the display's grid
    // and labels don't show through it. It follows the card and takes no presses.
    juce::Component& cardGround() { return ground; }
    plugkit::ui::eq::BandEditing& editing() { return bandEditing; }
    // Whether the Analyzer shows (the Frequency view is up).
    std::function<bool()> analyzerShown = [] { return false; };
    // Places the display over area (in its parent's coordinates) and the panel as a card over its bottom.
    void setBounds (juce::Rectangle<int> area);

    plugkit::ui::EditHistory& editHistory() override;
    double sampleRate() const override;
    bool isStereoPlacementAvailable() const override { return false; }
    const std::atomic<float>* globalBypass() const override;
    plugkit::ui::AnalyzerSettings analyzerSettings() const override;
    int readAnalysis (plugkit::ui::eq::Tap tap, float* destination, int maxSamples) override;
    void skipAnalysis (plugkit::ui::eq::Tap tap) override;
    int analysisCapacity() const override;

private:
    class CardGround final : public juce::Component, private juce::ComponentListener
    {
    public:
        explicit CardGround (plugkit::ui::eq::BandPanel& card);
        ~CardGround() override;
        void paint (juce::Graphics& g) override;

    private:
        void componentMovedOrResized (juce::Component&, bool, bool) override { follow(); }
        void componentVisibilityChanged (juce::Component&) override { follow(); }
        void follow();
        plugkit::ui::eq::BandPanel& card;
    };

    PluginProcessor& processor;
    plugkit::ui::eq::BandParameters bands;
    plugkit::ui::eq::BandEditing bandEditing;
    plugkit::ui::eq::EqDisplay eqDisplay;
    plugkit::ui::eq::BandPanel bandPanel;
    CardGround ground { bandPanel };
};

} // namespace reverb1
