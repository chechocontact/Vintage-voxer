#include "PluginEditor.h"

#include "Core/ParameterIds.h"
#include "UI/Components/LevelSlider.h"
#include "UI/Components/TransportButton.h"
#include "UI/Modules/VoxSection.h"
#include "UI/Theme/Palette.h"
#include "UI/Theme/Textures.h"
#include "UI/Theme/VintageLookAndFeel.h"

#include <cmath>
#include <utility>

namespace
{
    using namespace vv::ui;
    using vv::Section;
    namespace id = vv::param;

    // "V1.0" (shown without the patch number while it is 0).
    juce::String versionLabel()
    {
        auto parts = juce::StringArray::fromTokens (JucePlugin_VersionString, ".", "");
        if (parts.size() >= 3 && parts[2] == "0")
            parts.remove (2);

        return "V" + parts.joinIntoString (".");
    }

    // Three-line "hamburger" button (as in Vintage Maker).
    class MenuButton : public juce::Button
    {
    public:
        MenuButton() : juce::Button ("menu") { setTitle ("Menu"); }

        void paintButton (juce::Graphics& g, bool highlighted, bool down) override
        {
            const auto area = getLocalBounds().toFloat().reduced (0.5f);
            g.setGradientFill (juce::ColourGradient (down ? colour::recess : juce::Colour (0xff2f3236), 0.0f, area.getY(),
                                                     colour::recess, 0.0f, area.getBottom(), false));
            g.fillRoundedRectangle (area, 4.0f);
            g.setColour (highlighted ? colour::cream : colour::creamDim);
            g.drawRoundedRectangle (area, 4.0f, 1.2f);

            g.setColour (colour::cream);
            for (int i = -1; i <= 1; ++i)
                g.fillRoundedRectangle (juce::Rectangle<float> (area.getWidth() * 0.48f, 2.5f)
                                            .withCentre (area.getCentre().translated (0.0f, (float) i * 8.0f)), 1.2f);
        }
    };

    // Small engraved read-out window (tempo in the header, status at the bottom).
    void paintWindow (juce::Graphics& g, juce::Rectangle<float> area)
    {
        g.setColour (colour::recess);
        g.fillRoundedRectangle (area, 4.0f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawRoundedRectangle (area.reduced (1.5f), 3.0f, 1.5f);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawRoundedRectangle (area.reduced (0.5f), 4.0f, 1.0f);
    }

    void paintScrews (juce::Graphics& g, juce::Rectangle<float> area)
    {
        const juce::Point<float> corners[] { { area.getX() + 9.0f, area.getY() + 9.0f }, { area.getRight() - 9.0f, area.getY() + 9.0f },
                                             { area.getX() + 9.0f, area.getBottom() - 9.0f }, { area.getRight() - 9.0f, area.getBottom() - 9.0f } };
        int index = 0;
        for (auto c : corners)
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff8f9295), c.x - 3.0f, c.y - 3.0f,
                                                     juce::Colour (0xff2a2b2d), c.x + 3.0f, c.y + 3.0f, false));
            g.fillEllipse (c.x - 4.0f, c.y - 4.0f, 8.0f, 8.0f);
            g.setColour (juce::Colours::black.withAlpha (0.7f));
            const float a = 0.4f + 1.1f * (float) index++;
            g.drawLine (c.x - 3.0f * std::cos (a), c.y - 3.0f * std::sin (a), c.x + 3.0f * std::cos (a), c.y + 3.0f * std::sin (a), 1.2f);
        }
    }
}

// Everything lives in a fixed design space (designWidth x designHeight) that the
// editor scales to the window.
class VintageVoxerEditor::Content final : public juce::Component
{
public:
    explicit Content (VintageVoxerAudioProcessor& p)
        : processor (p),
          wood (createWoodTexture (designWidth, designHeight)),
          metal (createBrushedMetalTexture (designWidth, designHeight))
    {
        setLookAndFeel (&lookAndFeel);
        setOpaque (true);

        auto& state = p.getState();

        // ---- 01 BACKVERB
        {
            VoxConfig config;
            config.section.number = "01";
            config.section.title = "Backverb";
            config.section.mixId = id::bvOutput;
            config.section.mixCaption = "Output";
            config.section.knobDiameter = 60;
            config.switchId = id::bvWithDry;
            config.switchText = "+ DRY";
            config.resultCaption = "SWELL";
            backverb = std::make_unique<VoxSection> (state, config, &metal);
        }
        backverb->addGroup ("Mode");
        backverb->addChoice (id::bvMode, "Source");
        backverb->addGroup ("Swell");
        backverb->addChoice (id::bvLength, "Length");
        backverb->addKnob (id::bvSize, "Size");
        backverb->addKnob (id::bvTone, "Tone");
        backverb->addKnob (id::bvWidth, "Width");
        backverb->addGroup ("Tremolo");
        backverb->addChoice (id::bvTremolo, "Rate");
        backverb->addKnob (id::bvDepth, "Depth");
        wire (*backverb, Section::backverb);
        addAndMakeVisible (*backverb);

        // ---- 02 STUTTERVOX
        {
            VoxConfig config;
            config.section.number = "02";
            config.section.title = "StutterVox";
            config.section.mixId = id::svOutput;
            config.section.mixCaption = "Output";
            config.section.knobDiameter = 60;
            config.switchId = id::svWithWord;
            config.switchText = "+ WORD";
            config.resultCaption = "STUTTER";
            config.wordKeys = true;
            stutter = std::make_unique<VoxSection> (state, config, &metal);
        }
        stutter->addGroup ("Stutter");
        stutter->addChoice (id::svRepeats, "Repeats");
        stutter->addChoice (id::svRate, "Rate", 2);
        stutter->addKnob (id::svGate, "Gate");
        stutter->addGroup ("Shape");
        stutter->addChoice (id::svShape, "Fade");
        stutter->addKnob (id::svPan, "Pan");
        stutter->addGroup ("Effect");
        stutter->addChoice (id::svEffect, "Type");
        stutter->addKnob (id::svAmount, "Amount");
        wire (*stutter, Section::stutter);
        stutter->onWordStep = [this] (int delta) { processor.stepWord (delta); };
        stutter->getDisplay().onWordClicked = [this] (int word) { processor.selectWord (word); };
        addAndMakeVisible (*stutter);

        // ---- bottom plate
        muteSwitch.setClickingTogglesState (true);
        addAndMakeVisible (muteSwitch);
        muteAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, id::monitorMute, muteSwitch);

        outputLevel = std::make_unique<LevelSlider> (state, id::outputGain, "OUT", p.getOutputMeter());
        addAndMakeVisible (*outputLevel);

        addAndMakeVisible (menuButton);
        menuButton.onClick = [this] { showMainMenu(); };

        refresh();
    }

    ~Content() override
    {
        setLookAndFeel (nullptr);
    }

    // Timer (30 Hz).
    void refresh()
    {
        const float blink = (float) std::fmod (juce::Time::getMillisecondCounterHiRes() * 0.001 * 1.6, 1.0);

        if (processor.getChangeCount() != seenChange)
        {
            seenChange = processor.getChangeCount();
            backverb->getDisplay().setCapture (processor.getCapture (Section::backverb), nullptr, 0);
            backverb->getDisplay().setResult (processor.getResult (Section::backverb));
            stutter->getDisplay().setCapture (processor.getCapture (Section::stutter), processor.getWords(), processor.getSelectedWord());
            stutter->getDisplay().setResult (processor.getResult (Section::stutter));
            repaint (statusArea);
        }

        for (auto [section, s] : { std::pair { backverb.get(), Section::backverb }, std::pair { stutter.get(), Section::stutter } })
        {
            const auto result = processor.getResult (s);
            const bool hasResult = result != nullptr && ! result->isEmpty();
            section->updateTransport (processor.isCapturing (s), processor.isPreviewing (s), hasResult, blink);
            section->getDisplay().setLiveState (processor.isCapturing (s), processor.getCaptureSeconds (s),
                                                processor.getMaxCaptureSeconds(), processor.getCaptureLevel (s),
                                                processor.isRendering (s), processor.getPreviewProgress (s));
        }

        const double bpm = processor.getHostBpm();
        if (std::abs (bpm - shownBpm) > 0.005)
        {
            shownBpm = bpm;
            repaint (tempoArea);
        }

        outputLevel->refresh();
    }

    void resized() override
    {
        constexpr int margin = 14;
        constexpr int gap = 8;
        constexpr int headerHeight = 54;
        constexpr int bottomHeight = 84;

        menuButton.setBounds (margin, margin + 4, 46, 46);
        tempoArea = { designWidth - margin - 230, margin + 8, 230, 38 };

        const int top = margin + headerHeight + gap;
        bottomPlate = { margin, designHeight - margin - bottomHeight, designWidth - 2 * margin, bottomHeight };
        const int sectionHeight = bottomPlate.getY() - gap - top;
        const int columnWidth = (designWidth - 2 * margin - gap) / 2;

        backverb->setBounds (margin, top, columnWidth, sectionHeight);
        stutter->setBounds (margin + columnWidth + gap, top, columnWidth, sectionHeight);

        // Bottom plate: status window | MUTE IN | OUT level.
        auto plate = bottomPlate.reduced (20, 16);
        outputLevel->setBounds (plate.removeFromRight (300).withSizeKeepingCentre (300, 46));
        plate.removeFromRight (20);
        muteSwitch.setBounds (plate.removeFromRight (150).withSizeKeepingCentre (150, 50));
        plate.removeFromRight (20);
        statusArea = plate.withSizeKeepingCentre (plate.getWidth(), 44);
    }

    void paint (juce::Graphics& g) override
    {
        g.drawImageAt (wood, 0, 0);

        const juce::DropShadow shadow (juce::Colours::black.withAlpha (0.6f), 12, { 0, 5 });
        shadow.drawForRectangle (g, backverb->getBounds());
        shadow.drawForRectangle (g, stutter->getBounds());
        shadow.drawForRectangle (g, bottomPlate);

        // Bottom metal plate.
        {
            juce::Graphics::ScopedSaveState saved (g);
            juce::Path outline;
            outline.addRoundedRectangle (bottomPlate.toFloat(), 6.0f);
            g.reduceClipRegion (outline);
            g.drawImage (metal, bottomPlate.getX(), bottomPlate.getY(), bottomPlate.getWidth(), bottomPlate.getHeight(),
                         bottomPlate.getX(), bottomPlate.getY(), bottomPlate.getWidth(), bottomPlate.getHeight());
        }
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawRoundedRectangle (bottomPlate.toFloat().reduced (1.5f), 5.0f, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (bottomPlate.toFloat().reduced (0.5f), 6.0f, 1.5f);
        paintScrews (g, bottomPlate.toFloat());

        // Status window.
        paintWindow (g, statusArea.toFloat());
        g.setColour (colour::creamDim);
        g.setFont (makeFont (10.5f, "Bold"));
        g.drawText ("STATUS", statusArea.withWidth (70).withTrimmedLeft (12), juce::Justification::centredLeft, false);
        g.setColour (colour::amber);
        g.setFont (makeFont (13.5f));
        g.drawFittedText (processor.getStatus(), statusArea.withTrimmedLeft (78).withTrimmedRight (12), juce::Justification::centredLeft, 2, 0.9f);

        // Tempo window (top right): the stutter grid and the swell length follow it.
        paintWindow (g, tempoArea.toFloat());
        g.setColour (colour::creamDim);
        g.setFont (makeFont (10.5f, "Bold"));
        g.drawText ("HOST TEMPO", tempoArea.withTrimmedLeft (12), juce::Justification::centredLeft, false);
        g.setColour (colour::amber);
        g.setFont (makeFont (18.0f, "Bold"));
        g.drawText (juce::String (shownBpm, 1) + " BPM", tempoArea.withTrimmedRight (12), juce::Justification::centredRight, false);

        // Engraved title.
        const auto titleArea = juce::Rectangle<int> (76, 10, 360, 62);
        g.setFont (makeTitleFont (38.0f));
        g.setColour (juce::Colours::black.withAlpha (0.65f));
        g.drawText ("Vintage Voxer", titleArea.translated (2, 2), juce::Justification::centredLeft, false);
        g.setColour (colour::cream);
        g.drawText ("Vintage Voxer", titleArea, juce::Justification::centredLeft, false);

        const float titleWidth = juce::GlyphArrangement::getStringWidth (makeTitleFont (38.0f), "Vintage Voxer");
        const auto versionArea = juce::Rectangle<int> (76 + (int) titleWidth + 10, 36, 70, 20);
        g.setFont (makeFont (12.5f, "Bold"));
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawText (versionLabel(), versionArea.translated (1, 1), juce::Justification::centredLeft, false);
        g.setColour (colour::cream.withAlpha (0.60f));
        g.drawText (versionLabel(), versionArea, juce::Justification::centredLeft, false);

        // Subtitle, engraved into the wood.
        const auto subtitle = juce::Rectangle<int> (versionArea.getRight() + 16, 30, 420, 26);
        g.setFont (makeFont (13.0f, "Bold"));
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawText ("REVERSE SWELLS  -  ON-BEAT VOCAL STUTTERS", subtitle.translated (1, 1), juce::Justification::centredLeft, false);
        g.setColour (colour::cream.withAlpha (0.45f));
        g.drawText ("REVERSE SWELLS  -  ON-BEAT VOCAL STUTTERS", subtitle, juce::Justification::centredLeft, false);
    }

private:
    void wire (VoxSection& section, Section s)
    {
        section.onCapture = [this, s] { processor.toggleCapture (s); };
        section.onPreview = [this, s] { processor.togglePreview (s); };
        section.getDragTile().onPrepareFile = [this, s] { return processor.exportResult (s); };
    }

    void showMainMenu()
    {
        juce::PopupMenu menu;
        menu.addItem (1, "Open exports folder");
        menu.addSeparator();
        menu.addItem (2, "Reset all parameters");
        menu.addSeparator();
        menu.addItem (3, "About Vintage Voxer " + versionLabel());

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuButton),
                            [safe = juce::Component::SafePointer<Content> (this)] (int result)
                            {
                                if (safe == nullptr)
                                    return;

                                switch (result)
                                {
                                    case 1: safe->openExportFolder(); break;
                                    case 2: safe->resetParameters(); break;
                                    case 3: safe->showAbout(); break;
                                    default: break;
                                }
                            });
    }

    void openExportFolder()
    {
        const auto folder = VintageVoxerAudioProcessor::getExportFolder();
        folder.createDirectory();
        folder.startAsProcess();
    }

    void resetParameters()
    {
        for (auto* parameter : processor.getParameters())
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (parameter->getDefaultValue());
            parameter->endChangeGesture();
        }
    }

    void showAbout()
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::InfoIcon)
                                          .withTitle ("Vintage Voxer")
                                          .withMessage ("Vintage Voxer " + versionLabel()
                                                        + "\n\n01 Backverb - reverse reverb swells\n02 StutterVox - on-beat vocal stutters"
                                                          "\n\nCapture, shape, preview, drag to the DAW.\nVST3 for Windows 64-bit.")
                                          .withButton ("OK", 1)
                                          .withAssociatedComponent (this),
                                      nullptr);
    }

    VintageVoxerAudioProcessor& processor;

    VintageLookAndFeel lookAndFeel;
    juce::Image wood, metal;

    std::unique_ptr<VoxSection> backverb, stutter;
    std::unique_ptr<LevelSlider> outputLevel;
    TransportButton muteSwitch { "MUTE IN", TransportButton::Lamp::amber };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAttachment;
    MenuButton menuButton;

    juce::Rectangle<int> bottomPlate, statusArea, tempoArea;
    std::uint64_t seenChange = 0;
    double shownBpm = 0.0;
};

VintageVoxerEditor::VintageVoxerEditor (VintageVoxerAudioProcessor& p)
    : juce::AudioProcessorEditor (p), content (std::make_unique<Content> (p))
{
    addAndMakeVisible (*content);

    setResizable (true, false);
    // Opens at 62 % of the design space (about 843 x 476); the user can still resize.
    constexpr double initialScale = 0.62;
    setResizeLimits ((int) (vv::ui::designWidth * 0.45), (int) (vv::ui::designHeight * 0.45),
                     vv::ui::designWidth * 2, vv::ui::designHeight * 2);
    getConstrainer()->setFixedAspectRatio ((double) vv::ui::designWidth / (double) vv::ui::designHeight);
    setSize ((int) (vv::ui::designWidth * initialScale), (int) (vv::ui::designHeight * initialScale));

    startTimerHz (30);
}

VintageVoxerEditor::~VintageVoxerEditor()
{
    stopTimer();
}

void VintageVoxerEditor::resized()
{
    const float scale = (float) getWidth() / (float) vv::ui::designWidth;
    content->setTransform (juce::AffineTransform::scale (scale));
    content->setBounds (0, 0, vv::ui::designWidth, vv::ui::designHeight);
}

void VintageVoxerEditor::timerCallback()
{
    content->refresh();
}
