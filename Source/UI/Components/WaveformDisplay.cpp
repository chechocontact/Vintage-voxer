#include "WaveformDisplay.h"

#include "../Theme/Palette.h"

#include <algorithm>
#include <cmath>

namespace vv::ui
{
    namespace
    {
        constexpr float labelWidth = 74.0f;
        constexpr float padding = 8.0f;
    }

    WaveformDisplay::WaveformDisplay (juce::String resultCaption, bool wordsClickable)
        : resultLabel (std::move (resultCaption)), clickable (wordsClickable)
    {
        setTitle ("Waveform");
    }

    void WaveformDisplay::setCapture (std::shared_ptr<const Clip> clip, std::shared_ptr<const std::vector<WordSegment>> newWords, int selectedWord)
    {
        capture = std::move (clip);
        words = std::move (newWords);
        selected = selectedWord;
        rebuild();
    }

    void WaveformDisplay::setResult (std::shared_ptr<const Clip> clip)
    {
        result = std::move (clip);
        rebuild();
    }

    void WaveformDisplay::setLiveState (bool recording, double seconds, double maxSeconds, float inputLevel,
                                        bool rendering, float previewProgress)
    {
        const bool changed = recording != isRecording || rendering != isRendering
                          || std::abs (progress - previewProgress) > 0.001f
                          || (recording && (std::abs (seconds - recordedSeconds) > 0.02 || std::abs (inputLevel - level) > 0.01f));

        isRecording = recording;
        isRendering = rendering;
        recordedSeconds = seconds;
        maxRecordSeconds = std::max (1.0, maxSeconds);
        level = inputLevel;
        progress = previewProgress;

        if (changed)
            repaint();
    }

    void WaveformDisplay::resized()
    {
        rebuild();
    }

    juce::Rectangle<float> WaveformDisplay::captureLane() const
    {
        auto area = getLocalBounds().toFloat().reduced (padding);
        area.removeFromLeft (labelWidth);
        return area.removeFromTop (area.getHeight() * 0.5f).reduced (0.0f, 4.0f);
    }

    juce::Rectangle<float> WaveformDisplay::resultLane() const
    {
        auto area = getLocalBounds().toFloat().reduced (padding);
        area.removeFromLeft (labelWidth);
        return area.removeFromBottom (area.getHeight() * 0.5f).reduced (0.0f, 4.0f);
    }

    WaveformDisplay::Peaks WaveformDisplay::computePeaks (const Clip* clip, int columns)
    {
        Peaks p;
        if (clip == nullptr || clip->isEmpty() || columns <= 0)
            return p;

        p.top.assign ((std::size_t) columns, 0.0f);
        p.bottom.assign ((std::size_t) columns, 0.0f);
        const int n = clip->getNumSamples();

        for (int c = 0; c < columns; ++c)
        {
            const int from = (int) ((long long) c * n / columns);
            const int to = std::max (from + 1, (int) ((long long) (c + 1) * n / columns));
            float hi = 0.0f, lo = 0.0f;
            for (int i = from; i < std::min (to, n); ++i)
            {
                const float s = 0.5f * (clip->channel[0][(std::size_t) i] + clip->channel[1][(std::size_t) i]);
                hi = std::max (hi, s);
                lo = std::min (lo, s);
            }
            p.top[(std::size_t) c] = hi;
            p.bottom[(std::size_t) c] = lo;
        }

        return p;
    }

    void WaveformDisplay::rebuild()
    {
        const int columns = std::max (1, (int) captureLane().getWidth() / 2);
        capturePeaks = computePeaks (capture.get(), columns);
        resultPeaks = computePeaks (result.get(), columns);
        repaint();
    }

    void WaveformDisplay::drawPeaks (juce::Graphics& g, const Peaks& peaks, juce::Rectangle<float> lane, juce::Colour colourToUse) const
    {
        if (peaks.top.empty())
            return;

        float maxAbs = 1.0e-6f;
        for (std::size_t i = 0; i < peaks.top.size(); ++i)
            maxAbs = std::max (maxAbs, std::max (peaks.top[i], -peaks.bottom[i]));

        const float scale = 0.92f * lane.getHeight() * 0.5f / std::max (maxAbs, 0.05f);
        const float step = lane.getWidth() / (float) peaks.top.size();
        const float mid = lane.getCentreY();

        g.setColour (colourToUse);
        for (std::size_t i = 0; i < peaks.top.size(); ++i)
        {
            const float x = lane.getX() + ((float) i + 0.5f) * step;
            const float top = mid - std::max (0.5f, peaks.top[i] * scale);
            const float bottom = mid - std::min (-0.5f, peaks.bottom[i] * scale);
            g.drawLine (x, top, x, bottom, std::max (1.0f, step * 0.8f));
        }
    }

    void WaveformDisplay::paint (juce::Graphics& g)
    {
        const auto bounds = getLocalBounds().toFloat();

        // Window: dark glass, recessed into the metal.
        g.setColour (colour::recess);
        g.fillRoundedRectangle (bounds, 5.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawRoundedRectangle (bounds.reduced (1.5f), 4.0f, 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawRoundedRectangle (bounds.reduced (0.5f), 5.0f, 1.0f);

        const auto top = captureLane();
        const auto bottom = resultLane();

        // Lane labels and centre lines.
        g.setFont (makeFont (10.5f, "Bold"));
        g.setColour (colour::creamDim);
        g.drawText ("CAPTURE", juce::Rectangle<float> (padding + 4.0f, top.getY(), labelWidth - 8.0f, top.getHeight()), juce::Justification::centredLeft, false);
        g.drawText (resultLabel, juce::Rectangle<float> (padding + 4.0f, bottom.getY(), labelWidth - 8.0f, bottom.getHeight()), juce::Justification::centredLeft, false);

        g.setColour (colour::cream.withAlpha (0.08f));
        g.drawLine (top.getX(), top.getCentreY(), top.getRight(), top.getCentreY(), 1.0f);
        g.drawLine (bottom.getX(), bottom.getCentreY(), bottom.getRight(), bottom.getCentreY(), 1.0f);
        g.setColour (colour::cream.withAlpha (0.14f));
        g.drawLine (top.getX(), bottom.getY() - 4.0f, top.getRight(), bottom.getY() - 4.0f, 1.0f);

        // ---- Capture lane
        if (isRecording)
        {
            const float fraction = (float) std::min (1.0, recordedSeconds / maxRecordSeconds);
            const auto bar = top.withHeight (6.0f).withY (top.getBottom() - 8.0f);
            g.setColour (colour::recordDim);
            g.fillRoundedRectangle (bar, 3.0f);
            g.setColour (colour::record);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * fraction), 3.0f);

            const float meter = std::clamp (level, 0.0f, 1.0f);
            const auto levelBar = top.withHeight (top.getHeight() - 18.0f).withWidth (8.0f).withX (top.getRight() - 10.0f);
            g.setColour (colour::recordDim);
            g.fillRect (levelBar);
            g.setColour (colour::amber);
            g.fillRect (levelBar.withTop (levelBar.getBottom() - levelBar.getHeight() * std::sqrt (meter)));

            g.setColour (colour::record);
            g.setFont (makeFont (18.0f, "Bold"));
            g.drawText ("REC  " + juce::String (recordedSeconds, 1) + " s", top.withTrimmedBottom (12.0f), juce::Justification::centred, false);
        }
        else if (capturePeaks.top.empty())
        {
            g.setColour (colour::creamDim.withAlpha (0.7f));
            g.setFont (makeFont (13.0f));
            g.drawText ("Press CAPTURE and play the part", top, juce::Justification::centred, false);
        }
        else
        {
            // Words (StutterVox).
            if (words != nullptr && capture != nullptr)
            {
                const float scale = top.getWidth() / (float) std::max (1, capture->getNumSamples());
                for (int w = 0; w < (int) words->size(); ++w)
                {
                    const auto& seg = (*words)[(std::size_t) w];
                    auto box = juce::Rectangle<float> (top.getX() + (float) seg.start * scale, top.getY(),
                                                       std::max (3.0f, (float) seg.length() * scale), top.getHeight());
                    const bool on = w == selected;
                    g.setColour (on ? colour::amber.withAlpha (0.22f) : colour::cream.withAlpha (w == hovered ? 0.10f : 0.04f));
                    g.fillRoundedRectangle (box, 2.0f);
                    if (on)
                    {
                        g.setColour (colour::amber);
                        g.drawRoundedRectangle (box.reduced (0.5f), 2.0f, 1.2f);
                    }

                    g.setColour (on ? colour::amber : colour::creamDim);
                    g.setFont (makeFont (9.5f, "Bold"));
                    g.drawText (juce::String (w + 1), box.withHeight (12.0f).translated (0.0f, 1.0f), juce::Justification::centred, false);
                }
            }

            drawPeaks (g, capturePeaks, top, colour::cream.withAlpha (0.75f));
        }

        // ---- Result lane
        if (isRendering && ! isRecording)
        {
            g.setColour (colour::amber.withAlpha (0.8f));
            g.setFont (makeFont (11.0f, "Bold"));
            g.drawText ("RENDERING", bottom.withTrimmedRight (6.0f).withHeight (14.0f), juce::Justification::centredRight, false);
        }

        if (resultPeaks.top.empty())
        {
            if (! isRendering)
            {
                g.setColour (colour::creamDim.withAlpha (0.5f));
                g.setFont (makeFont (12.0f));
                g.drawText (capture == nullptr ? "-" : (clickable ? "Pick a word above" : "Nothing to render"), bottom, juce::Justification::centred, false);
            }
            return;
        }

        drawPeaks (g, resultPeaks, bottom, colour::amber.withAlpha (isRendering ? 0.45f : 0.95f));

        // Marker: where the swell meets the sound / where the stutter starts.
        if (result != nullptr && result->markerSample > 0 && result->markerSample < result->getNumSamples())
        {
            const float x = bottom.getX() + bottom.getWidth() * (float) result->markerSample / (float) result->getNumSamples();
            g.setColour (colour::cream.withAlpha (0.6f));
            const float dashes[] = { 3.0f, 3.0f };
            g.drawDashedLine ({ x, bottom.getY(), x, bottom.getBottom() }, dashes, 2, 1.2f);
        }

        // Preview playhead.
        if (progress >= 0.0f)
        {
            const float x = bottom.getX() + bottom.getWidth() * std::clamp (progress, 0.0f, 1.0f);
            g.setColour (colour::cream);
            g.drawLine (x, bottom.getY() - 2.0f, x, bottom.getBottom() + 2.0f, 1.6f);
        }

        // Length readout.
        if (result != nullptr)
        {
            g.setColour (colour::creamDim);
            g.setFont (makeFont (10.5f));
            g.drawText (juce::String (result->getLengthSeconds(), 2) + " s", bottom.withTrimmedRight (4.0f).withTop (bottom.getBottom() - 14.0f),
                        juce::Justification::centredRight, false);
        }
    }

    int WaveformDisplay::wordAt (juce::Point<float> position) const
    {
        if (! clickable || words == nullptr || capture == nullptr || ! captureLane().contains (position))
            return -1;

        const auto lane = captureLane();
        const double sample = (double) (position.x - lane.getX()) / (double) lane.getWidth() * (double) capture->getNumSamples();

        int nearest = -1;
        double best = 1.0e30;
        for (int w = 0; w < (int) words->size(); ++w)
        {
            const auto& seg = (*words)[(std::size_t) w];
            if (sample >= seg.start && sample < seg.end)
                return w;

            const double d = std::min (std::abs (sample - seg.start), std::abs (sample - seg.end));
            if (d < best)
            {
                best = d;
                nearest = w;
            }
        }

        // Near a word (within 4 % of the lane) still counts: small words are hard to hit.
        return best < 0.04 * capture->getNumSamples() ? nearest : -1;
    }

    void WaveformDisplay::mouseDown (const juce::MouseEvent& e)
    {
        const int w = wordAt (e.position);
        if (w >= 0 && onWordClicked)
            onWordClicked (w);
    }

    void WaveformDisplay::mouseMove (const juce::MouseEvent& e)
    {
        const int w = wordAt (e.position);
        if (w != hovered)
        {
            hovered = w;
            setMouseCursor (w >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void WaveformDisplay::mouseExit (const juce::MouseEvent&)
    {
        if (hovered != -1)
        {
            hovered = -1;
            repaint();
        }
    }
}
