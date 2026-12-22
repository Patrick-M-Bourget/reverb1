#include "PluginEditor.h"

#include "Parameters.h"

namespace reverb1
{

namespace
{
plugkit::ui::OutputPopover::Options outputPopoverOptions()
{
    plugkit::ui::OutputPopover::Options options;
    options.autoGainTooltip = "Auto Gain: brings the output back to the input's loudness, so the reverb is heard without a loudness bias";
    return options;
}

plugkit::ui::PluginFooter::Config footerConfig (PluginProcessor& p)
{
    return plugkit::ui::PluginFooter::Config::standardOutput (p.parameterState(), parameters::globalBypassId, outputPopoverOptions(),
                                                               [&p] { return p.autoGainDb(); });
}
} // namespace

Footer::Footer (PluginProcessor& p)
    : PluginFooter (p, p.parameterState(), p.session(), footerConfig (p)),
      key (*p.parameterState().getParameter (parameters::keySourceId), p.session().editHistory(), "Key", plugkit::ui::FooterSelector::sidechainKey (p))
{
    plugkit::ui::WetGateBinding::helpKey (key.chip());
    addLeft (key);
}

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "reverb1", parameters::globalBypassId }), bodyComponent (p), footerComponent (p)
{
    open (bodyComponent, footerComponent);
}

} // namespace reverb1
