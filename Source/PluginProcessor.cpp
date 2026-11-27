#include "PluginProcessor.h"

#include "Core/ParameterIds.h"
#include "Core/Tempo.h"
#include "Core/WavEncoder.h"
#include "DSP/Segmentation.h"
#include "Plugin/Parameters.h"
#include "PluginEditor.h"

#include <cmath>

namespace
{
    using vv::Section;
    namespace id = vv::param;

    constexpr double renderDebounceSeconds = 0.08;
    constexpr const char* stateTag = "VintageVoxer";
    constexpr int stateVersion = 1;

    constexpr std::size_t slot (Section s) noexcept { return (std::size_t) s; }
    constexpr Section other (Section s) noexcept { return s == Section::backverb ? Section::stutter : Section::backverb; }

    const char* sectionName (Section s) noexcept { return s == Section::backverb ? "Backverb" : "StutterVox"; }

    juce::String bpmText (double bpm)
    {
        const bool whole = std::abs (bpm - std::round (bpm)) < 0.05;
        return (whole ? juce::String (juce::roundToInt (bpm)) : juce::String (bpm, 1)) + " BPM";
    }
}

VintageVoxerAudioProcessor::VintageVoxerAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "PARAMS", vv::parameters::createLayout())
{
    lastBackverb = vv::parameters::readBackverb (state);
    lastStutter = vv::parameters::readStutter (state);
    status = "Press CAPTURE and play your vocal or instrument.";
    startTimerHz (30);
}

VintageVoxerAudioProcessor::~VintageVoxerAudioProcessor()
{
    stopTimer();
}

// ---------------------------------------------------------------------------
// Audio
// ---------------------------------------------------------------------------

bool VintageVoxerAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    const auto& in = layouts.getMainInputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return in == out;
}

void VintageVoxerAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    prepared.store (false, std::memory_order_release);

    // A capture in progress belongs to the old sample rate: it is dropped.
    for (auto& r : recorders)
        r.prepare (sampleRate, maxCaptureSeconds);

    for (auto& p : players)
        p.prepare (sampleRate);

    for (auto& s : scratch)
        s.assign ((std::size_t) juce::jmax (512, samplesPerBlock), 0.0f);

    inputGain.prepare (sampleRate, 0.02);
    inputGain.setCurrentAndTarget (1.0f);
    outputGain.prepare (sampleRate, 0.03);
    outputGain.setCurrentAndTarget (vv::decibelsToGain (state.getRawParameterValue (id::outputGain)->load()));
    outputMeter.prepare (sampleRate);

    prepared.store (true, std::memory_order_release);
}

void VintageVoxerAudioProcessor::releaseResources()
{
}

void VintageVoxerAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numInputs = getTotalNumInputChannels();
    const int numOutputs = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    for (int ch = numInputs; ch < numOutputs; ++ch)
        buffer.clear (ch, 0, numSamples);

    if (auto* hostPlayHead = getPlayHead())
        if (auto position = hostPlayHead->getPosition())
            if (auto bpm = position->getBpm())
                hostBpm.store (vv::tempo::sanitiseBpm (*bpm), std::memory_order_relaxed);

    const int numChannels = juce::jmin (buffer.getNumChannels(), 2);
    if (numChannels == 0 || numSamples == 0 || ! prepared.load (std::memory_order_acquire))
        return;

    float* left = buffer.getWritePointer (0);
    float* right = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;

    // 1. Capture (the input as it arrives, before anything else).
    for (auto& r : recorders)
        r.process (left, right != nullptr ? right : left, numSamples);

    // 2. Monitor: the input passes through, muted while a preview plays (if asked).
    const bool anyPreview = players[0].isPlaying() || players[1].isPlaying();
    const bool mute = state.getRawParameterValue (id::monitorMute)->load (std::memory_order_relaxed) > 0.5f;
    inputGain.setTarget (mute && anyPreview ? 0.0f : 1.0f);

    if (inputGain.isSmoothing() || inputGain.getTarget() < 1.0f)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float g = inputGain.getNext();
            left[i] *= g;
            if (right != nullptr)
                right[i] *= g;
        }
    }

    // 3. Previews (one section at a time; each player is silent when stopped).
    std::array<vv::Clip*, vv::numSections> clips {};
    std::array<bool, vv::numSections> changed {};
    for (std::size_t s = 0; s < vv::numSections; ++s)
    {
        clips[s] = exchanges[s].acquire();
        changed[s] = exchanges[s].consumeChanged();
    }

    const int chunkMax = (int) scratch[0].size();
    for (int start = 0; start < numSamples; start += chunkMax)
    {
        const int n = juce::jmin (chunkMax, numSamples - start);
        std::fill (scratch[0].begin(), scratch[0].begin() + n, 0.0f);
        std::fill (scratch[1].begin(), scratch[1].begin() + n, 0.0f);

        for (std::size_t s = 0; s < vv::numSections; ++s)
        {
            players[s].process (clips[s], changed[s], scratch[0].data(), scratch[1].data(), n);
            changed[s] = false;
        }

        for (int i = 0; i < n; ++i)
        {
            if (right != nullptr)
            {
                left[start + i] += scratch[0][(std::size_t) i];
                right[start + i] += scratch[1][(std::size_t) i];
            }
            else
            {
                left[start + i] += 0.5f * (scratch[0][(std::size_t) i] + scratch[1][(std::size_t) i]);
            }
        }
    }

    // 4. Master output.
    outputGain.setTarget (vv::decibelsToGain (state.getRawParameterValue (id::outputGain)->load (std::memory_order_relaxed)));
    for (int i = 0; i < numSamples; ++i)
    {
        const float g = outputGain.getNext();
        left[i] *= g;
        if (right != nullptr)
            right[i] *= g;
    }

    const float* meterChannels[2] = { left, right != nullptr ? right : left };
    outputMeter.process (meterChannels, 2, numSamples);
}

// ---------------------------------------------------------------------------
// Message thread
// ---------------------------------------------------------------------------

void VintageVoxerAudioProcessor::toggleCapture (Section s)
{
    auto& recorder = recorders[slot (s)];

    if (recorder.isRecording())
    {
        recorder.stop();
        setStatus (juce::String (sectionName (s)) + ": capture stopped.");
        return;
    }

    // One section at a time: stop everything else first.
    recorders[slot (other (s))].cancel();
    for (auto& p : players)
        p.requestStop();

    if (recorder.start (getHostBpm()))
        setStatus (juce::String (sectionName (s)) + ": recording - play the part now, then press STOP.");
    else
        setStatus ("Capture is not ready yet - start playback in the DAW once, then try again.");
}

void VintageVoxerAudioProcessor::togglePreview (Section s)
{
    auto& player = players[slot (s)];

    if (player.isPlaying())
    {
        player.requestStop();
        return;
    }

    if (results[slot (s)] == nullptr || results[slot (s)]->isEmpty())
    {
        setStatus (juce::String (sectionName (s)) + ": nothing to preview yet - CAPTURE first.");
        return;
    }

    players[slot (other (s))].requestStop();
    player.requestPlay();
}

void VintageVoxerAudioProcessor::selectWord (int newIndex)
{
    const int count = words != nullptr ? (int) words->size() : 0;
    if (count == 0)
        return;

    newIndex = juce::jlimit (0, count - 1, newIndex);
    if (newIndex != selectedWord)
    {
        selectedWord = newIndex;
        markChanged();
        setStatus ("StutterVox: word " + juce::String (selectedWord + 1) + " of " + juce::String (count) + " selected.");
    }
}

void VintageVoxerAudioProcessor::stepWord (int delta)
{
    selectWord (selectedWord + delta);
}

bool VintageVoxerAudioProcessor::isCapturing (Section s) const noexcept { return recorders[slot (s)].isRecording(); }
double VintageVoxerAudioProcessor::getCaptureSeconds (Section s) const noexcept { return recorders[slot (s)].getRecordedSeconds(); }
float VintageVoxerAudioProcessor::getCaptureLevel (Section s) const noexcept { return recorders[slot (s)].getLivePeak(); }
bool VintageVoxerAudioProcessor::isPreviewing (Section s) const noexcept { return players[slot (s)].isPlaying(); }
float VintageVoxerAudioProcessor::getPreviewProgress (Section s) const noexcept { return players[slot (s)].getProgress(); }
bool VintageVoxerAudioProcessor::isRendering (Section s) const { return dirty[slot (s)] || worker.isBusy (s); }

void VintageVoxerAudioProcessor::setStatus (const juce::String& text)
{
    if (status != text)
    {
        status = text;
        markChanged();
    }
}

void VintageVoxerAudioProcessor::timerCallback()
{
    takeFinishedCaptures();
    scheduleRenders();
    collectRenders();

    for (auto& e : exchanges)
        e.collectGarbage();
}

void VintageVoxerAudioProcessor::takeFinishedCaptures()
{
    for (const auto s : { Section::backverb, Section::stutter })
    {
        auto clip = std::make_shared<vv::Clip>();
        if (! recorders[slot (s)].take (*clip))
            continue;

        const bool silent = ! vv::segmentation::findOnset (*clip).has_value();
        if (silent)
        {
            setStatus (juce::String (sectionName (s)) + ": nothing was heard. Play the track while CAPTURE is on.");
            continue;
        }

        captures[slot (s)] = clip;

        if (s == Section::stutter)
        {
            words = std::make_shared<const std::vector<vv::WordSegment>> (vv::segmentation::detectWords (*clip));
            selectedWord = 0;
        }

        juce::String text = juce::String (sectionName (s)) + ": captured " + juce::String (clip->getLengthSeconds(), 1)
                            + " s at " + bpmText (clip->bpm) + ".";
        if (s == Section::stutter)
            text << " " << (int) words->size() << " word(s) found - click one, then PREVIEW.";
        else
            text << " Shape the swell, then PREVIEW or drag it into the DAW.";

        setStatus (text);
        dirty[slot (s)] = true;
        dirtySince[slot (s)] = 0.0; // render at once
        markChanged();
    }
}

void VintageVoxerAudioProcessor::scheduleRenders()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const double bpm = getHostBpm();

    const auto bv = vv::parameters::readBackverb (state);
    auto sv = vv::parameters::readStutter (state);
    sv.wordIndex = selectedWord;
    const bool tempoChanged = std::abs (bpm - lastBpm) > 0.01;

    if (! (bv == lastBackverb) || tempoChanged)
    {
        lastBackverb = bv;
        dirty[slot (Section::backverb)] = true;
        dirtySince[slot (Section::backverb)] = now;
    }

    if (! (sv == lastStutter) || tempoChanged)
    {
        lastStutter = sv;
        dirty[slot (Section::stutter)] = true;
        dirtySince[slot (Section::stutter)] = now;
    }

    lastBpm = bpm;

    for (const auto s : { Section::backverb, Section::stutter })
    {
        const auto i = slot (s);
        if (! dirty[i] || now - dirtySince[i] < renderDebounceSeconds)
            continue;

        dirty[i] = false;
        if (captures[i] == nullptr)
            continue;

        vv::RenderWorker::Job job;
        job.section = s;
        job.generation = ++generation[i];
        job.capture = captures[i];
        job.words = words;
        job.backverb = lastBackverb;
        job.stutter = lastStutter;
        job.bpm = bpm;
        worker.submit (std::move (job));
    }
}

void VintageVoxerAudioProcessor::collectRenders()
{
    for (auto& result : worker.collect())
    {
        const auto i = slot (result.section);
        if (result.generation != generation[i] || result.clip == nullptr)
            continue; // a newer render is on its way

        results[i] = result.clip;
        resultGeneration[i] = result.generation;
        exchanges[i].publish (std::make_unique<vv::Clip> (*result.clip)); // the audio thread's own copy
        markChanged();

        if (result.clip->isEmpty() && result.section == Section::stutter)
            setStatus ("StutterVox: no word to stutter - capture a vocal with clear words.");
    }
}

// ---------------------------------------------------------------------------
// Export
// ---------------------------------------------------------------------------

juce::File VintageVoxerAudioProcessor::getExportFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
        .getChildFile ("Vintage Voxer")
        .getChildFile ("Exports");
}

juce::File VintageVoxerAudioProcessor::exportResult (Section s)
{
    const auto i = slot (s);
    const auto clip = results[i];
    if (clip == nullptr || clip->isEmpty())
    {
        setStatus (juce::String (sectionName (s)) + ": nothing to drag yet - CAPTURE first.");
        return {};
    }

    // Same result as last time: drag the same file again instead of writing a new one.
    if (exportedGeneration[i] == resultGeneration[i] && exportedFile[i].existsAsFile())
        return exportedFile[i];

    juce::String name;
    if (s == Section::backverb)
    {
        const char* lengths[] = { "1-4 bar", "1-2 bar", "1 bar" };
        const auto bars = vv::swellBars (lastBackverb);
        name << "Backverb " << (bars < 0.3 ? lengths[0] : (bars < 0.75 ? lengths[1] : lengths[2]));
        if (lastBackverb.withDry)
            name << " +dry";
    }
    else
    {
        name << "StutterVox " << vv::repeatCount (lastStutter.repeats) << "x "
             << juce::String (id::svRateChoices[(int) lastStutter.rate]).replaceCharacter ('/', '-');
    }

    name << " " << juce::roundToInt (clip->bpm) << "bpm " << juce::Time::getCurrentTime().formatted ("%H%M%S");

    const auto folder = getExportFolder();
    if (! folder.createDirectory())
    {
        setStatus ("Could not create the export folder: " + folder.getFullPathName());
        return {};
    }

    const auto file = folder.getNonexistentChildFile (juce::File::createLegalFileName (name), ".wav", false);
    const auto bytes = vv::encodeWav24 (*clip);

    if (! file.replaceWithData (bytes.data(), bytes.size()))
    {
        setStatus ("Could not write " + file.getFullPathName());
        return {};
    }

    exportedFile[i] = file;
    exportedGeneration[i] = resultGeneration[i];

    juce::String text;
    text << sectionName (s) << ": " << file.getFileName() << " ready - drop it ";
    if (s == Section::backverb && clip->markerSample > 0)
        text << "so it ENDS where the sound starts" << (lastBackverb.withDry ? " (or over the original part)." : ".");
    else if (clip->markerSample > 0)
        text << "1/4 bar before the beat the stutter should land on.";
    else
        text << "on the beat.";
    setStatus (text);

    return file;
}

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------

void VintageVoxerAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // Hosts may call this from any thread: only the APVTS (thread-safe copy) and an int.
    juce::XmlElement root (stateTag);
    root.setAttribute ("version", stateVersion);
    root.setAttribute ("word", selectedWord);

    if (auto params = state.copyState().createXml())
        root.addChildElement (params.release());

    copyXmlToBinary (root, destData);
}

void VintageVoxerAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (stateTag) || xml->getIntAttribute ("version", 0) > stateVersion)
        return;

    if (auto* params = xml->getChildByName (state.state.getType()))
    {
        auto tree = juce::ValueTree::fromXml (*params);
        const int word = xml->getIntAttribute ("word", 0);

        auto apply = [this, tree, word, weakAlive = std::weak_ptr<bool> (alive)]
        {
            if (weakAlive.expired())
                return; // the plugin was deleted before the message thread got here

            state.replaceState (tree);
            selectedWord = juce::jmax (0, word);
        };

        if (juce::MessageManager::getInstance()->isThisTheMessageThread())
            apply();
        else
            juce::MessageManager::callAsync (apply);
    }
}

juce::AudioProcessorEditor* VintageVoxerAudioProcessor::createEditor()
{
    return new VintageVoxerEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VintageVoxerAudioProcessor();
}
