#include "PluginEditor.h"

#include <cmath>

namespace
{
    const juce::Colour bgColour       { 0xff0b0d10 };
    const juce::Colour panelColour    { 0xff11141a };
    const juce::Colour panelEdge      { 0xff232833 };
    const juce::Colour textColour     { 0xffe9ebef };
    const juce::Colour dimColour      { 0xff8b92a3 };
    const juce::Colour trapAccent     { 0xff38e1ff }; // neon light blue
    const juce::Colour screamAccent   { 0xffff4a2d }; // red-orange

    juce::Font boldFont (float size)
    {
        return juce::Font (juce::FontOptions (size).withStyle ("Bold"));
    }
    juce::Font plainFont (float size)
    {
        return juce::Font (juce::FontOptions (size));
    }
}

struct WoopahVoxEditor::LookAndFeel : public juce::LookAndFeel_V4
{
    juce::Colour accent = trapAccent;

    LookAndFeel()
    {
        setColour (juce::TextButton::buttonColourId, panelColour);
        setColour (juce::TextButton::textColourOffId, textColour);
        setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        setColour (juce::ComboBox::backgroundColourId, panelColour);
        setColour (juce::ComboBox::textColourId, textColour);
        setColour (juce::ComboBox::outlineColourId, panelEdge);
        setColour (juce::ComboBox::arrowColourId, dimColour);
        setColour (juce::Label::textColourId, textColour);
        setColour (juce::Slider::textBoxTextColourId, dimColour);
        setColour (juce::Slider::textBoxBackgroundColourId,
                   juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxOutlineColourId,
                   juce::Colours::transparentBlack);
        setColour (juce::PopupMenu::backgroundColourId, panelColour);
        setColour (juce::PopupMenu::textColourId, textColour);
        setColour (juce::PopupMenu::highlightedBackgroundColourId,
                   juce::Colour (0xff232833));
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider&) override
    {
        auto bounds = juce::Rectangle<float> ((float) x, (float) y,
                                              (float) width, (float) height)
                          .reduced (5.0f);
        const float radius = std::min (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre = bounds.getCentre();
        const float angle = rotaryStartAngle
                            + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        juce::Path track;
        track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f,
                             rotaryStartAngle, rotaryEndAngle, true);
        g.setColour (juce::Colour (0xff232833));
        g.strokePath (track, juce::PathStrokeType (3.5f,
                                                   juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, radius, radius, 0.0f,
                             rotaryStartAngle, angle, true);
        g.setColour (accent);
        g.strokePath (value, juce::PathStrokeType (3.5f,
                                                   juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));

        const float bodyRadius = radius * 0.70f;
        g.setColour (juce::Colour (0xff232730));
        g.fillEllipse (centre.x - bodyRadius, centre.y - bodyRadius,
                       bodyRadius * 2.0f, bodyRadius * 2.0f);
        g.setColour (panelEdge);
        g.drawEllipse (centre.x - bodyRadius, centre.y - bodyRadius,
                       bodyRadius * 2.0f, bodyRadius * 2.0f, 1.2f);

        juce::Path pointer;
        pointer.startNewSubPath (0.0f, -bodyRadius * 0.40f);
        pointer.lineTo (0.0f, -bodyRadius * 0.82f);
        g.setColour (textColour);
        g.strokePath (pointer,
                      juce::PathStrokeType (3.0f, juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded),
                      juce::AffineTransform::rotation (angle)
                          .translated (centre.x, centre.y));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
        auto colour = backgroundColour;
        if (shouldDrawButtonAsDown) colour = colour.brighter (0.15f);
        else if (shouldDrawButtonAsHighlighted) colour = colour.brighter (0.07f);
        g.setColour (colour);
        g.fillRoundedRectangle (bounds, 4.0f);
        g.setColour (panelEdge);
        g.drawRoundedRectangle (bounds, 4.0f, 1.0f);
    }
};

juce::Colour WoopahVoxEditor::accent() const
{
    return processor.getMode() == 1 ? screamAccent : trapAccent;
}

WoopahVoxEditor::WoopahVoxEditor (WoopahVoxProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      lnf (std::make_unique<LookAndFeel>())
{
    setLookAndFeel (lnf.get());

    // ---- Module definitions -------------------------------------------------
    auto S = [] (const char* id, const char* label, const char* suffix = " %")
    {
        return ControlDef { id, label, suffix, ControlType::slider, {} };
    };
    auto C = [] (const char* id, const char* label, juce::StringArray choices)
    {
        return ControlDef { id, label, "", ControlType::choice, choices };
    };
    auto T = [] (const char* id, const char* label)
    {
        return ControlDef { id, label, "", ControlType::toggle, {} };
    };

    std::vector<ModuleDef> correction = {
        { "TUNE", "tuneOn", {
            S ("autotune", "ATTACK / AMOUNT"), S ("retune", "RETUNE SPEED"),
            S ("tolerance", "TOLERANCE"), S ("humanize", "HUMANIZE"),
            S ("pitchShift", "PITCH SHIFT", " st"),
            S ("formantShift", "FORMANT SHIFT", " st"),
            T ("retuneOn", "RETUNE") }, false },
        { "GATE", "gateOn", {
            S ("gateOpen", "OPENING", " dB"), S ("gateClose", "CLOSING", " dB"),
            S ("gateHold", "HOLD TIME", " ms") }, false },
        { "SCULPT", "sculptOn", {
            C ("sculptCurve", "TARGET",
               { "Balanced", "Bright", "Warm", "Scooped", "Aggressive" }),
            S ("sculptAmount", "EQ AMOUNT"), S ("sculptTilt", "TILT"),
            S ("sculptDyn", "DYN"), S ("sculptOutput", "OUTPUT", " dB") }, false },
        { "DE-ESSER", "deessOn", {
            S ("deessAmount", "AMOUNT"),
            C ("deessIntensity", "INTENSITY", { "Soft", "Medium", "Hard" }),
            S ("deessLow", "LOW CUT", " Hz"), S ("deessHigh", "HIGH CUT", " Hz") },
          false },
        { "EQ", "eqOn", {}, true },
        { "COMPRESSOR", "compOn", {
            C ("compType", "TYPE", { "Tube", "Stress", "Multi" }),
            S ("comp", "COMPRESSION"), S ("compRatio", "RATIO", " :1"),
            S ("compTime", "TIME"), S ("compOutput", "OUTPUT", " dB") }, false },
        { "SATURATION", "satOn", {
            C ("satType", "TYPE", { "Tape", "Tube", "Digital" }),
            S ("drive", "GAIN"), S ("satLowCut", "LOW CUT", " Hz"),
            S ("satMix", "MIX"), S ("satOutput", "OUTPUT", " dB") }, false },
    };

    std::vector<ModuleDef> harmonies;
    for (int i = 1; i <= 4; ++i)
    {
        const juce::String p = "harm" + juce::String (i);
        harmonies.push_back (
            { "VOICE " + juce::String (i), p + "On", {
                ControlDef { p + "Interval", "INTERVAL", " st",
                             ControlType::slider, {} },
                ControlDef { p + "Level", "LEVEL", " %",
                             ControlType::slider, {} },
                ControlDef { p + "Width", "WIDTH", " %",
                             ControlType::slider, {} },
                ControlDef { p + "Formant", "FORMANT", " %",
                             ControlType::slider, {} } }, false });
    }
    harmonies.push_back (
        { "GLOBAL", "harmOn", {
            S ("harmLevel", "GLOBAL LEVEL"), S ("harmWidth", "GLOBAL WIDTH"),
            S ("harmRandPitch", "RANDOMIZE PITCH"),
            S ("harmRandTime", "RANDOMIZE TIME"),
            S ("harmLowCut", "LOW CUT", " Hz"),
            S ("harmHighCut", "HIGH CUT", " Hz") }, false });

    std::vector<ModuleDef> postFx = {
        { "DELAY", "delayOn", {
            C ("delayType", "TYPE", { "Analog", "Circular", "Tape", "Digital" }),
            S ("delayTime", "TIME", " ms"), S ("delayFeedback", "FEEDBACK"),
            S ("delayMod", "MOD"), S ("delayDrive", "DRIVE"),
            S ("delayWidth", "WIDTH"), S ("delayLowCut", "LOW CUT", " Hz"),
            S ("delayHighCut", "HIGH CUT", " Hz"), S ("delayMix", "MIX"),
            S ("delayDuck", "DUCK") }, false },
        { "REVERB", "reverbOn", {
            C ("reverbType", "TYPE", { "Hall", "Plate", "Ambience" }),
            S ("reverbPredelay", "PRE-DELAY", " ms"),
            S ("reverbDecay", "DECAY"), S ("reverbSize", "SIZE"),
            S ("reverbLowCut", "LOW CUT", " Hz"),
            S ("reverbHighCut", "HIGH CUT", " Hz"), S ("reverbMix", "MIX"),
            S ("reverbDuck", "DUCK") }, false },
        { "MODULATION", "modOn", {
            C ("modType", "TYPE", { "Chorus", "Flanger", "Phaser" }),
            S ("modRate", "RATE", " Hz"), S ("modDepth", "DEPTH"),
            S ("modWidth", "WIDTH"), S ("modMix", "MIX") }, false },
        { "DOUBLER", "doublerOn", {
            S ("doublerSpread", "SPREAD"), S ("doubler", "LEVEL") }, false },
    };
    tabs = { correction, harmonies, postFx };

    // ---- Header / top strip components ---------------------------------------
    presetBox.addItemList ({ "Trap Lead", "Scream Wall", "Default" }, 1);
    presetBox.setSelectedItemIndex (0, juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        applyPreset (presetBox.getSelectedItemIndex());
    };
    addAndMakeVisible (presetBox);

    for (auto* b : { &trapButton, &screamButton })
        addAndMakeVisible (b);
    trapButton.onClick   = [this] { setMode (0); };
    screamButton.onClick = [this] { setMode (1); };

    keyBox.addItemList ({ "C", "C#", "D", "D#", "E", "F",
                          "F#", "G", "G#", "A", "A#", "B" }, 1);
    scaleBox.addItemList ({ "Chromatic", "Major", "Minor" }, 1);
    inputModeBox.addItemList ({ "Mono", "Stereo" }, 1);
    monitoringBox.addItemList ({ "Tracking", "Mixing" }, 1);
    for (auto* c : { &keyBox, &scaleBox, &inputModeBox, &monitoringBox })
        addAndMakeVisible (c);
    using ComboAtt = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    keyAtt = std::make_unique<ComboAtt> (processor.apvts, "key", keyBox);
    scaleAtt = std::make_unique<ComboAtt> (processor.apvts, "scale", scaleBox);
    inputModeAtt = std::make_unique<ComboAtt> (
        processor.apvts, "inputMode", inputModeBox);
    monitoringAtt = std::make_unique<ComboAtt> (
        processor.apvts, "monitoring", monitoringBox);

    auto makeKnob = [this] (const char* id, const char* label,
                            const char* suffix)
    {
        auto knob = std::make_unique<Knob>();
        knob->label.setText (label, juce::dontSendNotification);
        knob->label.setFont (boldFont (11.0f));
        knob->label.setColour (juce::Label::textColourId, dimColour);
        knob->label.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (knob->label);
        auto& s = knob->slider;
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
        s.setTextValueSuffix (suffix);
        s.setNumDecimalPlacesToDisplay (0);
        addAndMakeVisible (s);
        knob->attachment = std::make_unique<
            juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.apvts, id, s);
        return knob;
    };
    inputKnob   = makeKnob ("inputGain", "INPUT", " %");
    outputKnob  = makeKnob ("outputGain", "OUTPUT", " %");
    limiterKnob = makeKnob ("limiterThresh", "LIMITER", " dB");
    limiterKnob->slider.setNumDecimalPlacesToDisplay (1);

    for (int i = 0; i < 3; ++i)
    {
        tabButtons[i].onClick = [this, i] { selectTab (i); };
        addAndMakeVisible (tabButtons[i]);
    }

    setResizable (true, true);
    setResizeLimits (960, 540, 1920, 1080);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio (16.0 / 9.0);
    setSize (1280, 720);

    rebuildCards();
    rebuildDetail();
    refreshModeStyling();
    startTimerHz (20);
}

WoopahVoxEditor::~WoopahVoxEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void WoopahVoxEditor::setMode (int mode)
{
    if (auto* param = processor.apvts.getParameter ("mode"))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost ((float) mode);
        param->endChangeGesture();
    }
    refreshModeStyling();
}

void WoopahVoxEditor::refreshModeStyling()
{
    const int mode = processor.getMode();
    lnf->accent = accent();
    lnf->setColour (juce::Slider::trackColourId, accent());
    lnf->setColour (juce::Slider::thumbColourId, juce::Colours::white);
    lnf->setColour (juce::Slider::backgroundColourId,
                    juce::Colour (0xff232833));
    trapButton.setColour (juce::TextButton::buttonColourId,
                          mode == 0 ? trapAccent : panelColour);
    trapButton.setColour (juce::TextButton::textColourOffId,
                          mode == 0 ? juce::Colours::black : textColour);
    screamButton.setColour (juce::TextButton::buttonColourId,
                            mode == 1 ? screamAccent : panelColour);
    screamButton.setColour (juce::TextButton::textColourOffId,
                            mode == 1 ? juce::Colours::black : textColour);
    for (int i = 0; i < 3; ++i)
    {
        tabButtons[i].setColour (juce::TextButton::buttonColourId,
                                 juce::Colours::transparentBlack);
        tabButtons[i].setColour (juce::TextButton::textColourOffId,
                                 i == currentTab ? accent() : dimColour);
    }
    for (size_t i = 0; i < cards.size(); ++i)
    {
        const auto& mod = tabs[(size_t) currentTab][i];
        juce::String primaryId;
        for (const auto& c : mod.controls)
            if (c.type == ControlType::slider) { primaryId = c.id; break; }
        if (mod.isEq) primaryId = "presence";
        if (primaryId.isNotEmpty())
            cards[i]->select.setButtonText (
                mod.name + "\n"
                + juce::String (juce::roundToInt (
                      processor.raw (primaryId.toRawUTF8()))) + "%");
        const bool selected = (int) i == currentModule;
        cards[i]->select.setColour (juce::TextButton::buttonColourId,
                                    selected ? juce::Colour (0xff232730)
                                             : panelColour);
        cards[i]->select.setColour (juce::TextButton::textColourOffId,
                                    selected ? accent() : textColour);
        const bool on = cards[i]->powerId.isEmpty()
                        || processor.raw (cards[i]->powerId.toRawUTF8()) > 0.5f;
        cards[i]->power.setButtonText (on ? "ON" : "OFF");
        cards[i]->power.setColour (juce::TextButton::buttonColourId,
                                   on ? accent() : juce::Colour (0xff232833));
        cards[i]->power.setColour (juce::TextButton::textColourOffId,
                                   on ? juce::Colours::black : dimColour);
    }
    currentMode = mode;
}

void WoopahVoxEditor::applyPreset (int preset)
{
    // Values are real parameter values (%, dB, choice index, 0/1...).
    std::map<juce::String, float> values;
    if (preset == 0) // Trap Lead
    {
        values = { { "mode", 0 }, { "autotune", 85 }, { "retune", 70 },
                   { "inputGain", 50 }, { "comp", 55 }, { "drive", 20 },
                   { "presence", 60 }, { "doubler", 35 }, { "delayMix", 30 },
                   { "reverbMix", 40 }, { "outputGain", 65 },
                   { "sculptCurve", 0 }, { "compType", 0 }, { "satType", 0 },
                   { "harm1On", 0 }, { "modOn", 0 }, { "gateOpen", -48 } };
    }
    else if (preset == 1) // Scream Wall
    {
        values = { { "mode", 1 }, { "autotune", 25 }, { "retune", 30 },
                   { "inputGain", 65 }, { "comp", 85 }, { "drive", 80 },
                   { "presence", 75 }, { "doubler", 55 }, { "delayMix", 20 },
                   { "reverbMix", 35 }, { "outputGain", 70 },
                   { "sculptCurve", 4 }, { "compType", 1 }, { "satType", 1 },
                   { "harmOn", 1 }, { "harm1On", 1 }, { "harm1Interval", -12 },
                   { "harm1Level", 35 }, { "modOn", 0 }, { "gateOpen", -42 } };
    }
    else // Default
    {
        values = { { "mode", 0 }, { "autotune", 50 }, { "retune", 50 },
                   { "inputGain", 50 }, { "comp", 40 }, { "drive", 10 },
                   { "presence", 50 }, { "doubler", 20 }, { "delayMix", 15 },
                   { "reverbMix", 20 }, { "outputGain", 50 },
                   { "sculptCurve", 0 }, { "compType", 0 }, { "satType", 0 },
                   { "harm1On", 0 }, { "modOn", 0 }, { "gateOpen", -48 } };
    }

    for (const auto& [id, value] : values)
        if (auto* param = processor.apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
    refreshModeStyling();
    repaint();
}

void WoopahVoxEditor::selectTab (int tab)
{
    currentTab = tab;
    currentModule = 0;
    rebuildCards();
    rebuildDetail();
    refreshModeStyling();
    resized();
    repaint();
}

void WoopahVoxEditor::selectModule (int module)
{
    currentModule = module;
    rebuildDetail();
    refreshModeStyling();
    resized();
    repaint();
}

void WoopahVoxEditor::rebuildCards()
{
    cards.clear();
    const auto& modules = tabs[(size_t) currentTab];
    for (size_t i = 0; i < modules.size(); ++i)
    {
        auto card = std::make_unique<Card>();
        card->powerId = modules[i].powerId;
        card->select.setButtonText (modules[i].name);
        card->select.onClick = [this, i] { selectModule ((int) i); };
        addAndMakeVisible (card->select);
        card->power.setButtonText ("ON");
        const juce::String powerId = modules[i].powerId;
        card->power.onClick = [this, powerId]
        {
            if (auto* param = processor.apvts.getParameter (powerId))
            {
                const bool on = processor.raw (powerId.toRawUTF8()) > 0.5f;
                param->beginChangeGesture();
                param->setValueNotifyingHost (on ? 0.0f : 1.0f);
                param->endChangeGesture();
            }
            refreshModeStyling();
        };
        addAndMakeVisible (card->power);
        cards.push_back (std::move (card));
    }
}

void WoopahVoxEditor::rebuildDetail()
{
    detailControls.clear();
    eqBandButtons.clear();

    const auto& module = tabs[(size_t) currentTab][(size_t) currentModule];
    std::vector<ControlDef> defs = module.controls;

    if (module.isEq)
    {
        static const char* bandIds[6] = { "eqLow", "eqPeak1", "eqPeak2",
                                          "eqPeak3", "eqPeak4", "eqHigh" };
        static const char* bandNames[6] = { "LOW SHELF", "PEAK 1", "PEAK 2",
                                            "PEAK 3", "PEAK 4", "HIGH SHELF" };
        for (int b = 0; b < 6; ++b)
        {
            auto button = std::make_unique<juce::TextButton> (bandNames[b]);
            button->onClick = [this, b]
            {
                currentEqBand = b;
                rebuildDetail();
                resized();
                repaint();
            };
            addAndMakeVisible (*button);
            eqBandButtons.push_back (std::move (button));
        }
        const juce::String base = bandIds[currentEqBand];
        defs = {
            { base + "Freq", "FREQUENCY", " Hz", ControlType::slider, {} },
            { base + "Gain", "GAIN", " dB", ControlType::slider, {} },
            { base + "Q", "Q", "", ControlType::slider, {} },
            { "eqHighCut", "HIGH CUT", " Hz", ControlType::slider, {} },
            { "eqGainScale", "GAIN SCALE", " %", ControlType::slider, {} },
            { "presence", "PRESENCE", " %", ControlType::slider, {} },
            { "eqOutput", "OUTPUT", " dB", ControlType::slider, {} },
        };
    }

    for (const auto& def : defs)
    {
        auto control = std::make_unique<DetailControl>();
        control->type = def.type;
        control->label.setText (def.label, juce::dontSendNotification);
        control->label.setFont (boldFont (11.0f));
        control->label.setColour (juce::Label::textColourId, dimColour);
        control->label.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (control->label);

        if (def.type == ControlType::slider)
        {
            auto& s = control->slider;
            s.setSliderStyle (juce::Slider::LinearHorizontal);
            s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 84, 16);
            s.setTextValueSuffix (def.suffix);
            s.setNumDecimalPlacesToDisplay (
                def.suffix == " Hz" || def.suffix == " ms"
                || def.suffix == " st" || def.suffix == " %" ? 0 : 1);
            addAndMakeVisible (s);
            control->sliderAtt = std::make_unique<
                juce::AudioProcessorValueTreeState::SliderAttachment> (
                processor.apvts, def.id, s);
        }
        else if (def.type == ControlType::choice)
        {
            control->combo.addItemList (def.choices, 1);
            addAndMakeVisible (control->combo);
            control->comboAtt = std::make_unique<
                juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
                processor.apvts, def.id, control->combo);
        }
        else
        {
            control->toggle.setButtonText (def.label);
            control->toggle.setClickingTogglesState (true);
            addAndMakeVisible (control->toggle);
            control->buttonAtt = std::make_unique<
                juce::AudioProcessorValueTreeState::ButtonAttachment> (
                processor.apvts, def.id, control->toggle);
        }
        detailControls.push_back (std::move (control));
    }
}

void WoopahVoxEditor::layoutDetail()
{
    auto area = detailRect.reduced (14, 8);
    area.removeFromTop (22); // module title painted here

    if (! eqBandButtons.empty())
    {
        auto row = area.removeFromTop (30);
        const int w = row.getWidth() / (int) eqBandButtons.size();
        for (size_t i = 0; i < eqBandButtons.size(); ++i)
        {
            auto cell = row.removeFromLeft (w).reduced (3, 2);
            eqBandButtons[i]->setBounds (cell);
            const bool selected = (int) i == currentEqBand;
            eqBandButtons[i]->setColour (juce::TextButton::buttonColourId,
                                         selected ? accent() : panelColour);
            eqBandButtons[i]->setColour (juce::TextButton::textColourOffId,
                                         selected ? juce::Colours::black
                                                  : textColour);
        }
    }

    const int count = (int) detailControls.size();
    if (count == 0)
        return;
    const int cols = count > 5 ? 2 : 1;
    const int rows = (count + cols - 1) / cols;
    const int cellW = area.getWidth() / cols;
    const int cellH = area.getHeight() / rows;

    for (int i = 0; i < count; ++i)
    {
        juce::Rectangle<int> cell (area.getX() + (i / rows) * cellW,
                                   area.getY() + (i % rows) * cellH,
                                   cellW, cellH);
        cell = cell.reduced (10, 2);
        auto& control = *detailControls[(size_t) i];
        control.label.setJustificationType (juce::Justification::centredLeft);
        control.label.setBounds (cell.removeFromLeft (170));
        if (control.type == ControlType::slider)
            control.slider.setBounds (cell);
        else if (control.type == ControlType::choice)
            control.combo.setBounds (
                cell.withSizeKeepingCentre (std::min (cell.getWidth(), 220), 28));
        else
            control.toggle.setBounds (
                cell.withSizeKeepingCentre (std::min (cell.getWidth(), 160), 30));
    }
}

void WoopahVoxEditor::timerCallback()
{
    refreshModeStyling(); // automation / power states
    repaint();            // meters + spectrum
}

void WoopahVoxEditor::paint (juce::Graphics& g)
{
    g.fillAll (bgColour);
    const auto acc = accent();

    auto panel = [&] (juce::Rectangle<int> rect)
    {
        g.setColour (panelColour);
        g.fillRoundedRectangle (rect.toFloat(), 5.0f);
        g.setColour (panelEdge);
        g.drawRoundedRectangle (rect.toFloat().reduced (0.5f), 5.0f, 1.0f);
    };

    panel (headerRect);
    panel (topRect);
    panel (spectrumRect);
    panel (detailRect);

    // Header: W logo mark (accent-coloured) + name left, brand right.
    {
        // Geometric waveform W, same polyline as brand/woopah-w.svg
        // (viewBox 120x64), recoloured to the current accent at draw time.
        static const float pts[7][2] = { { 4, 8 }, { 28, 56 }, { 46, 18 },
                                         { 60, 44 }, { 74, 18 }, { 92, 56 },
                                         { 116, 8 } };
        const float logoW = 44.0f, logoH = logoW * 64.0f / 120.0f;
        const float ox = (float) headerRect.getX() + 16.0f;
        const float oy = (float) headerRect.getCentreY() - logoH * 0.5f;
        juce::Path wPath;
        for (int i = 0; i < 7; ++i)
        {
            const float px = ox + pts[i][0] / 120.0f * logoW;
            const float py = oy + pts[i][1] / 64.0f * logoH;
            if (i == 0) wPath.startNewSubPath (px, py);
            else wPath.lineTo (px, py);
        }
        g.setColour (acc);
        g.strokePath (wPath, juce::PathStrokeType (
            3.0f, juce::PathStrokeType::curved,
            juce::PathStrokeType::rounded));
    }
    g.setFont (boldFont (26.0f));
    g.setColour (textColour);
    const juce::String woopah = "W O O P A H";
    const int woopahW = juce::GlyphArrangement::getStringWidthInt (
        g.getCurrentFont(), woopah);
    g.drawText (woopah, headerRect.getX() + 72, headerRect.getY() + 4,
                200, 34, juce::Justification::centredLeft);
    g.setColour (acc);
    g.drawText ("V O X", headerRect.getX() + 72 + woopahW + 7,
                headerRect.getY() + 4, 100, 34,
                juce::Justification::centredLeft);
    g.setColour (dimColour);
    g.setFont (boldFont (10.0f));
    g.drawText ("VOCAL CHAIN  ·  METALCORE / TRAP",
                headerRect.getX() + 73, headerRect.getBottom() - 17,
                320, 14, juce::Justification::centredLeft);
    g.drawText ("WOOPAH AUDIO", headerRect.getRight() - 218,
                headerRect.getY() + 8, 200, 16,
                juce::Justification::centredRight);
    g.setFont (plainFont (10.0f));
    g.drawText (processor.getMode() == 1 ? "SCREAM CHARACTER"
                                         : "TRAP / CLEAN CHARACTER",
                headerRect.getRight() - 218, headerRect.getBottom() - 22,
                200, 14, juce::Justification::centredRight);

    // Top strip captions.
    g.setColour (dimColour);
    g.setFont (boldFont (10.0f));
    g.drawText ("ROOT / SCALE  ·  A4 = 440 Hz",
                topRect.getCentreX() - 170, topRect.getBottom() - 16,
                340, 13, juce::Justification::centred);

    // Meters.
    auto meter = [&] (juce::Rectangle<int> rect, float level)
    {
        g.setColour (juce::Colour (0xff232730));
        g.fillRoundedRectangle (rect.toFloat(), 3.0f);
        const float db = juce::Decibels::gainToDecibels (
            std::max (level, 1.0e-5f));
        const float norm = juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
        auto filled = rect.toFloat();
        filled.setHeight (filled.getHeight() * norm);
        filled.setY (rect.getBottom() - filled.getHeight());
        g.setColour (db > -3.0f ? juce::Colour (0xffff4a2d) : acc);
        g.fillRoundedRectangle (filled, 3.0f);
    };
    meter (inputMeterRect, processor.inputLevel.load());
    meter (outputMeterRect, processor.outputLevel.load());

    // ---- Spectrum / EQ curve display ---------------------------------------
    {
        auto area = spectrumRect.reduced (16, 12);
        area.removeFromBottom (16); // frequency labels
        const float x0 = (float) area.getX();
        const float x1 = (float) area.getRight();
        const float yMid = (float) area.getCentreY();
        const float yScale = (float) area.getHeight() * 0.5f / 18.0f; // +/-18 dB

        auto freqToX = [&] (float freq)
        {
            const float t = std::log10 (freq / 20.0f) / 3.0f; // 20 Hz..20 kHz
            return x0 + t * (x1 - x0);
        };

        // Grid.
        g.setColour (juce::Colour (0xff232730));
        for (float db = -12.0f; db <= 12.0f; db += 6.0f)
            g.drawHorizontalLine ((int) (yMid - db * yScale), x0, x1);
        g.setFont (plainFont (10.0f));
        const struct { float f; const char* label; } freqs[] = {
            { 20, "20Hz" }, { 50, "50" }, { 100, "100" }, { 200, "200" },
            { 500, "500" }, { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" },
            { 10000, "10k" }, { 20000, "20kHz" },
        };
        for (const auto& fr : freqs)
        {
            const float x = freqToX (fr.f);
            g.setColour (juce::Colour (0xff232730));
            g.drawVerticalLine ((int) x, (float) area.getY(),
                                (float) area.getBottom());
            g.setColour (dimColour);
            g.drawText (fr.label, (int) x - 24, area.getBottom() + 2,
                        48, 13, juce::Justification::centred);
        }

        // Level-driven analyser bars (stylised).
        const float level = juce::jlimit (
            0.0f, 1.0f, processor.outputLevel.load() * 1.4f);
        if (level > 0.01f)
        {
            g.setColour (acc.withAlpha (0.10f));
            const int bars = 72;
            const float barW = (x1 - x0) / (float) bars;
            for (int i = 0; i < bars; ++i)
            {
                const float t = (float) i / (float) bars;
                const float shape = std::exp (-std::pow (t - 0.45f, 2.0f) * 6.0f)
                                    + 0.35f * std::exp (-std::pow (t - 0.75f, 2.0f) * 14.0f);
                const float wobble = 0.75f + 0.25f
                    * std::sin ((float) juce::Time::getMillisecondCounter()
                                * 0.004f + (float) i * 1.37f);
                const float h = (float) area.getHeight()
                                * level * shape * wobble * 0.85f;
                g.fillRect (x0 + i * barW + 1.0f,
                            (float) area.getBottom() - h,
                            barW - 2.0f, h);
            }
        }

        // EQ curve from the EQ bands + presence.
        static const char* bandIds[6] = { "eqLow", "eqPeak1", "eqPeak2",
                                          "eqPeak3", "eqPeak4", "eqHigh" };
        const float gainScale = processor.raw ("eqGainScale") / 100.0f;
        juce::Path curve;
        const int points = 160;
        for (int i = 0; i <= points; ++i)
        {
            const float t = (float) i / (float) points;
            const float freq = 20.0f * std::pow (1000.0f, t);
            float gainDb = 0.0f;
            if (processor.raw ("eqOn") > 0.5f)
            {
                for (const char* id : bandIds)
                {
                    const float f0 = processor.raw (
                        (juce::String (id) + "Freq").toRawUTF8());
                    const float bandGain = processor.raw (
                        (juce::String (id) + "Gain").toRawUTF8()) * gainScale;
                    const float q = processor.raw (
                        (juce::String (id) + "Q").toRawUTF8());
                    const float oct = std::log2 (freq / std::max (f0, 20.0f));
                    const float sigma = 0.9f / std::max (q, 0.3f);
                    gainDb += bandGain
                              * std::exp (-(oct * oct) / (2.0f * sigma * sigma));
                }
                const float presenceDb =
                    (processor.raw ("presence") - 50.0f) / 50.0f * 12.0f
                    + (processor.getMode() == 1 ? 3.0f : 1.0f);
                const float oct = std::log2 (freq / 4200.0f);
                gainDb += presenceDb * std::exp (-(oct * oct) / 1.62f);
            }
            const float x = x0 + t * (x1 - x0);
            const float y = yMid - juce::jlimit (-18.0f, 18.0f, gainDb) * yScale;
            if (i == 0) curve.startNewSubPath (x, y);
            else curve.lineTo (x, y);
        }
        juce::Path fill = curve;
        fill.lineTo (x1, yMid);
        fill.lineTo (x0, yMid);
        fill.closeSubPath();
        g.setColour (acc.withAlpha (0.08f));
        g.fillPath (fill);
        g.setColour (acc.withAlpha (0.18f));
        g.strokePath (curve, juce::PathStrokeType (3.0f));
        g.setColour (acc);
        g.strokePath (curve, juce::PathStrokeType (2.2f));

        // Root / scale readout.
        {
            static const char* roots[12] = { "C", "C#", "D", "D#", "E", "F",
                                             "F#", "G", "G#", "A", "A#", "B" };
            static const char* scales[3] = { "CHROMATIC", "MAJOR", "MINOR" };
            const int rootIdx = juce::jlimit (
                0, 11, (int) processor.raw ("key"));
            const int scaleIdx = juce::jlimit (
                0, 2, (int) processor.raw ("scale"));
            g.setColour (textColour);
            g.setFont (plainFont (20.0f));
            g.drawText (juce::String (roots[rootIdx]) + "  "
                            + scales[scaleIdx],
                        area.getCentreX() - 200, area.getY() + 2,
                        400, 24, juce::Justification::centred);
        }

        // EQ band nodes on the curve.
        if (processor.raw ("eqOn") > 0.5f)
        {
            for (const char* id : bandIds)
            {
                const float f0 = processor.raw (
                    (juce::String (id) + "Freq").toRawUTF8());
                const float bandGain = processor.raw (
                    (juce::String (id) + "Gain").toRawUTF8()) * gainScale;
                const float nx = freqToX (juce::jlimit (20.0f, 20000.0f, f0));
                const float ny = yMid - juce::jlimit (-18.0f, 18.0f, bandGain)
                                        * yScale;
                g.setColour (acc);
                g.fillEllipse (nx - 4.0f, ny - 4.0f, 8.0f, 8.0f);
                g.setColour (juce::Colours::white);
                g.fillEllipse (nx - 2.0f, ny - 2.0f, 4.0f, 4.0f);
            }
        }

        // Correction readout.
        const float cents = processor.correctionCents.load();
        g.setColour (dimColour);
        g.setFont (boldFont (11.0f));
        g.drawText ("CORRECTION  " + juce::String (cents >= 0 ? "+" : "")
                        + juce::String (juce::roundToInt (cents)) + " cents",
                    area.getRight() - 220, area.getY() + 2,
                    220, 15, juce::Justification::centredRight);
    }

    // Tab underline.
    {
        const int tabW = tabsRect.getWidth() / 3;
        g.setColour (acc);
        g.fillRect (tabsRect.getX() + currentTab * tabW + tabW / 4,
                    tabsRect.getBottom() - 2, tabW / 2, 2);
    }

    // Detail panel title.
    const auto& module = tabs[(size_t) currentTab][(size_t) currentModule];
    g.setColour (acc);
    g.setFont (boldFont (14.0f));
    g.drawText (module.name, detailRect.getX() + 16, detailRect.getY() + 7,
                300, 18, juce::Justification::centredLeft);
}

void WoopahVoxEditor::resized()
{
    const int w = getWidth();
    const int h = getHeight();
    const int margin = 14;
    const float scale = (float) w / 1280.0f;
    auto scaled = [scale] (int v) { return juce::roundToInt ((float) v * scale); };

    int y = margin;
    headerRect = { margin, y, w - margin * 2, scaled (52) };
    y = headerRect.getBottom() + scaled (8);
    topRect = { margin, y, w - margin * 2, scaled (92) };
    y = topRect.getBottom() + scaled (8);
    tabsRect = { margin, y, w - margin * 2, scaled (36) };
    y = tabsRect.getBottom() + scaled (8);
    spectrumRect = { margin, y, w - margin * 2, scaled (158) };
    y = spectrumRect.getBottom() + scaled (8);
    detailRect = { margin, y, w - margin * 2, scaled (186) };
    y = detailRect.getBottom() + scaled (8);
    cardsRect = { margin, y, w - margin * 2,
                  std::max (scaled (70), h - margin - y) };

    // Header components.
    presetBox.setBounds (headerRect.getCentreX() - scaled (130),
                         headerRect.getY() + scaled (11),
                         scaled (260), scaled (30));

    // Top strip: input (left), mode + root/scale (centre), output (right).
    {
        auto area = topRect.reduced (scaled (12), scaled (6));
        auto left = area.removeFromLeft (scaled (250));
        auto right = area.removeFromRight (scaled (300));

        auto placeKnob = [&] (Knob& knob, juce::Rectangle<int> cell)
        {
            knob.label.setBounds (cell.removeFromTop (scaled (16)));
            knob.slider.setBounds (cell);
        };
        auto inputCell = left.removeFromLeft (scaled (96));
        inputMeterRect = left.removeFromLeft (scaled (14))
                             .reduced (2, scaled (18));
        placeKnob (*inputKnob, inputCell);
        inputModeBox.setBounds (left.removeFromLeft (scaled (110))
                                    .withSizeKeepingCentre (scaled (104),
                                                            scaled (28)));

        auto limiterCell = right.removeFromLeft (scaled (88));
        placeKnob (*limiterKnob, limiterCell);
        auto outputCell = right.removeFromLeft (scaled (96));
        outputMeterRect = right.removeFromLeft (scaled (14))
                              .reduced (2, scaled (18));
        placeKnob (*outputKnob, outputCell);
        monitoringBox.setBounds (right.withSizeKeepingCentre (scaled (92),
                                                              scaled (28)));

        auto centre = area.reduced (scaled (10), 0);
        auto modeRow = centre.removeFromTop (scaled (42));
        const int modeW = modeRow.getWidth() / 2;
        trapButton.setBounds (modeRow.removeFromLeft (modeW).reduced (2));
        screamButton.setBounds (modeRow.reduced (2));
        centre.removeFromBottom (scaled (16)); // caption painted
        const int comboW = centre.getWidth() / 2;
        keyBox.setBounds (centre.removeFromLeft (comboW)
                              .withSizeKeepingCentre (scaled (150), scaled (28)));
        scaleBox.setBounds (centre.withSizeKeepingCentre (scaled (170),
                                                          scaled (28)));
    }

    // Tabs.
    {
        auto area = tabsRect;
        const int tabW = area.getWidth() / 3;
        for (int i = 0; i < 3; ++i)
            tabButtons[i].setBounds (area.removeFromLeft (tabW).reduced (2));
    }

    layoutDetail();

    // Module cards.
    if (! cards.empty())
    {
        auto area = cardsRect;
        const int cardW = area.getWidth() / (int) cards.size();
        for (size_t i = 0; i < cards.size(); ++i)
        {
            auto cell = area.removeFromLeft (cardW).reduced (scaled (4));
            cards[i]->power.setBounds (cell.getRight() - scaled (52),
                                       cell.getY() + scaled (6),
                                       scaled (46), scaled (22));
            cards[i]->select.setBounds (cell);
            cards[i]->power.toFront (false);
        }
    }
}
