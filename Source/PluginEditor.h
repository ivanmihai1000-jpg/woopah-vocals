#pragma once

#include "PluginProcessor.h"

class WoopahVoxEditor : public juce::AudioProcessorEditor,
                        private juce::Timer
{
public:
    explicit WoopahVoxEditor (WoopahVoxProcessor&);
    ~WoopahVoxEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setMode (int mode);
    void refreshModeStyling();
    void applyPreset (int preset);
    void selectTab (int tab);
    void selectModule (int module);
    void rebuildCards();
    void rebuildDetail();
    void layoutDetail();
    juce::Colour accent() const;

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    enum class ControlType { slider, choice, toggle };
    struct ControlDef
    {
        juce::String id, label, suffix;
        ControlType type = ControlType::slider;
        juce::StringArray choices;
    };
    struct ModuleDef
    {
        juce::String name;
        juce::String powerId; // may be empty
        std::vector<ControlDef> controls;
        bool isEq = false;
    };

    struct Card
    {
        juce::TextButton select;
        juce::TextButton power;
        juce::String powerId;
    };

    struct DetailControl
    {
        juce::Label label;
        juce::Slider slider;
        juce::ComboBox combo;
        juce::TextButton toggle;
        ControlType type = ControlType::slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sliderAtt;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboAtt;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> buttonAtt;
    };

    WoopahVoxProcessor& processor;
    struct LookAndFeel;
    std::unique_ptr<LookAndFeel> lnf;

    // Header / top strip
    juce::ComboBox presetBox;
    juce::TextButton trapButton { "TRAP / CLEAN" };
    juce::TextButton screamButton { "SCREAM" };
    juce::ComboBox keyBox, scaleBox, inputModeBox, monitoringBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
        keyAtt, scaleAtt, inputModeAtt, monitoringAtt;
    std::unique_ptr<Knob> inputKnob, outputKnob, limiterKnob;

    // Tabs
    juce::TextButton tabButtons[3] = { juce::TextButton ("CORRECTION"),
                                       juce::TextButton ("HARMONIES"),
                                       juce::TextButton ("POST FX") };

    std::vector<std::vector<ModuleDef>> tabs;
    int currentTab = 0;
    int currentModule = 0;
    int currentEqBand = 2;
    int currentMode = -1;

    std::vector<std::unique_ptr<Card>> cards;
    std::vector<std::unique_ptr<DetailControl>> detailControls;
    std::vector<std::unique_ptr<juce::TextButton>> eqBandButtons;

    // Paint/layout rectangles.
    juce::Rectangle<int> headerRect, topRect, tabsRect, spectrumRect,
                         detailRect, cardsRect, inputMeterRect, outputMeterRect;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WoopahVoxEditor)
};
