// Vintage Voxer — tests of the JUCE-free Core: capture, the two renderers (Backverb and
// StutterVox), word detection, the lock-free clip hand-off, preview and the WAV encoder.
// Console program; exit code 0 = all checks passed.

#include "Core/CaptureRecorder.h"
#include "Core/ClipExchange.h"
#include "Core/LevelMeter.h"
#include "Core/PreviewPlayer.h"
#include "Core/Settings.h"
#include "Core/Tempo.h"
#include "Core/WavEncoder.h"
#include "DSP/BackverbRenderer.h"
#include "DSP/Segmentation.h"
#include "DSP/StutterRenderer.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        ++checks;                                                                \
        if (! (cond)) {                                                          \
            ++failures;                                                          \
            std::printf ("  FAIL line %d  %s\n", __LINE__, #cond);               \
        }                                                                        \
    } while (false)

using namespace vv;

namespace
{
    constexpr double sr = 48000.0;
    constexpr double twoPi = 6.283185307179586;

    // A fake vocal: "words" made of a few harmonics with a soft envelope, separated by
    // silence. Returns the clip; the true word boundaries go to `truth`.
    Clip makeVocal (const std::vector<std::pair<double, double>>& wordsSeconds, double totalSeconds,
                    std::vector<WordSegment>* truth = nullptr, float level = 0.5f)
    {
        Clip c;
        c.sampleRate = sr;
        c.bpm = 120.0;
        c.resize ((int) (totalSeconds * sr));

        for (const auto& [start, end] : wordsSeconds)
        {
            const int a = (int) (start * sr), b = (int) (end * sr);
            if (truth != nullptr)
                truth->push_back ({ a, b });

            for (int i = a; i < b && i < c.getNumSamples(); ++i)
            {
                const double t = (double) (i - a) / sr;
                const double len = (double) (b - a) / sr;
                const double env = std::sin (3.14159265 * t / len);
                const double f0 = 180.0 + 20.0 * std::sin (twoPi * 3.0 * t);
                double s = 0.0;
                for (int h = 1; h <= 5; ++h)
                    s += std::sin (twoPi * f0 * h * t) / h;
                c.channel[0][(std::size_t) i] = (float) (level * 0.6 * env * s);
                c.channel[1][(std::size_t) i] = (float) (level * 0.55 * env * s);
            }
        }
        return c;
    }

    bool allFinite (const Clip& c)
    {
        for (auto& ch : c.channel)
            for (float s : ch)
                if (! std::isfinite (s))
                    return false;
        return true;
    }

    float rms (const Clip& c, int from, int to)
    {
        double sum = 0.0;
        int count = 0;
        for (int i = std::max (0, from); i < std::min (to, c.getNumSamples()); ++i, ++count)
            sum += 0.5 * ((double) c.channel[0][(std::size_t) i] * c.channel[0][(std::size_t) i]
                        + (double) c.channel[1][(std::size_t) i] * c.channel[1][(std::size_t) i]);
        return count > 0 ? (float) std::sqrt (sum / count) : 0.0f;
    }

    // ---------------------------------------------------------------- tempo
    void testTempo()
    {
        CHECK (std::abs (tempo::barSeconds (120.0) - 2.0) < 1e-12);
        CHECK (tempo::noteSamples (120.0, 0.5, sr) == 48000);
        CHECK (tempo::noteSamples (120.0, 1.0 / 16.0, sr) == 6000);
        CHECK (tempo::sanitiseBpm (0.0) == tempo::defaultBpm);
        CHECK (tempo::sanitiseBpm (std::nan ("")) == tempo::defaultBpm);
        CHECK (tempo::sanitiseBpm (1000.0) == tempo::maxBpm);

        // Stutter rates: straight values and their triplets (2/3 of the straight value).
        CHECK (numStutterRates == 8);
        CHECK (stutterFractionOfBar (StutterRate::quarter) == 0.25);
        CHECK (stutterFractionOfBar (StutterRate::eighth) == 0.125);
        CHECK (stutterFractionOfBar (StutterRate::sixteenth) == 1.0 / 16.0);
        CHECK (stutterFractionOfBar (StutterRate::thirtySecond) == 1.0 / 32.0);
        for (int i = 0; i < numStutterRates; i += 2)
        {
            const auto straight = stutterFractionOfBar ((StutterRate) i);
            const auto triplet = stutterFractionOfBar ((StutterRate) (i + 1));
            CHECK (std::abs (triplet - straight * 2.0 / 3.0) < 1e-12);
            // three triplet notes fit exactly in two straight ones
            CHECK (std::abs (3.0 * triplet - 2.0 * straight) < 1e-12);
            // each rate is half the previous straight one
            if (i > 0)
                CHECK (std::abs (straight - stutterFractionOfBar ((StutterRate) (i - 2)) / 2.0) < 1e-12);
        }
        // 120 BPM, 48 kHz: a 1/8 triplet is 1/12 of a 2 s bar = 8000 samples; a quarter is 24000.
        CHECK (tempo::noteSamples (120.0, stutterFractionOfBar (StutterRate::eighthTriplet), sr) == 8000);
        CHECK (tempo::noteSamples (120.0, stutterFractionOfBar (StutterRate::quarter), sr) == 24000);

        BackverbSettings s;
        s.length = SwellLength::oneBar;
        CHECK (swellBars (s) == 1.0);
        s.length = SwellLength::quarterBar;
        CHECK (swellBars (s) == 0.25);
        s.tremolo = TremoloRate::sixteenth; // tremolo locks the length to 1/2 bar
        CHECK (swellBars (s) == 0.5);
    }

    // ---------------------------------------------------------------- recorder
    void testRecorder()
    {
        CaptureRecorder rec;
        rec.prepare (sr, 1.0);
        CHECK (rec.getState() == CaptureRecorder::State::idle);

        std::vector<float> l (512, 0.25f), r (512, -0.5f);
        rec.process (l.data(), r.data(), 512); // idle: ignored
        CHECK (rec.getRecordedSeconds() == 0.0);

        CHECK (rec.start (97.0));
        CHECK (! rec.start (97.0)); // already recording
        rec.process (l.data(), r.data(), 512);
        rec.process (l.data(), r.data(), 512);
        CHECK (rec.isRecording());

        Clip c;
        CHECK (! rec.take (c)); // not finished yet

        rec.stop();
        CHECK (rec.getState() == CaptureRecorder::State::stopping);
        rec.process (l.data(), r.data(), 512); // the audio thread acknowledges, writes nothing
        CHECK (rec.getState() == CaptureRecorder::State::finished);

        CHECK (rec.take (c));
        CHECK (c.getNumSamples() == 1024);
        CHECK (c.bpm == 97.0);
        CHECK (c.channel[0][10] == 0.25f && c.channel[1][1000] == -0.5f);
        CHECK (rec.getState() == CaptureRecorder::State::idle);

        // Fills up and finishes on its own.
        CHECK (rec.start (120.0));
        std::vector<float> big (70000, 0.1f);
        rec.process (big.data(), big.data(), 70000);
        CHECK (rec.getState() == CaptureRecorder::State::finished);
        CHECK (rec.take (c));
        CHECK (c.getNumSamples() == 48000);

        // NaN input never reaches the capture.
        CHECK (rec.start (120.0));
        std::vector<float> bad (16, std::nanf (""));
        rec.process (bad.data(), bad.data(), 16);
        rec.stop();
        rec.process (bad.data(), bad.data(), 16);
        CHECK (rec.take (c));
        CHECK (allFinite (c));
    }

    // ---------------------------------------------------------------- exchange
    struct Counted
    {
        static inline int alive = 0;
        int value = 0;
        Counted() { ++alive; }
        explicit Counted (int v) : value (v) { ++alive; }
        ~Counted() { --alive; }
    };

    void testExchange()
    {
        CHECK (ClipExchange<Clip>::isLockFree());
        {
            ClipExchange<Counted> ex;
            CHECK (ex.acquire() == nullptr);

            ex.publish (std::make_unique<Counted> (1));
            auto* a = ex.acquire();
            CHECK (a != nullptr && a->value == 1);
            CHECK (ex.consumeChanged());
            CHECK (! ex.consumeChanged());

            // Two publishes before the audio thread looks: the first is freed at once.
            ex.publish (std::make_unique<Counted> (2));
            ex.publish (std::make_unique<Counted> (3));
            CHECK (Counted::alive == 2);

            auto* b = ex.acquire();
            CHECK (b->value == 3);
            CHECK (Counted::alive == 2); // old one waits in "retired"

            // Retired slot busy: the audio thread keeps its object until it is collected.
            ex.publish (std::make_unique<Counted> (4));
            CHECK (ex.acquire()->value == 3);
            ex.collectGarbage();
            CHECK (ex.acquire()->value == 4);
            ex.collectGarbage();
            CHECK (Counted::alive == 1);
        }
        CHECK (Counted::alive == 0);
    }

    // ---------------------------------------------------------------- segmentation
    void testSegmentation()
    {
        std::vector<WordSegment> truth;
        const auto vocal = makeVocal ({ { 0.30, 0.62 }, { 0.80, 1.10 }, { 1.35, 1.80 } }, 2.2, &truth);

        const auto onset = segmentation::findOnset (vocal);
        CHECK (onset.has_value());
        CHECK (onset && std::abs (*onset - truth[0].start) < (int) (0.04 * sr));

        const auto words = segmentation::detectWords (vocal);
        CHECK (words.size() == 3);
        for (std::size_t i = 0; i < words.size() && i < truth.size(); ++i)
        {
            CHECK (std::abs (words[i].start - truth[i].start) < (int) (0.06 * sr));
            CHECK (std::abs (words[i].end - truth[i].end) < (int) (0.08 * sr));
            if (i > 0)
                CHECK (words[i].start >= words[i - 1].end);
        }

        // Silence: no onset and no words.
        Clip silent;
        silent.sampleRate = sr;
        silent.resize (48000);
        CHECK (! segmentation::findOnset (silent).has_value());
        CHECK (segmentation::detectWords (silent).empty());

        // Very short blip is ignored as a word.
        const auto blip = makeVocal ({ { 0.5, 0.53 } }, 1.0);
        CHECK (segmentation::detectWords (blip).empty());
    }

    // ---------------------------------------------------------------- backverb
    void testBackverb()
    {
        const auto vocal = makeVocal ({ { 0.25, 0.70 }, { 0.85, 1.30 } }, 1.6);
        const auto onset = *segmentation::findOnset (vocal);

        for (double bpm : { 90.0, 120.0, 140.0 })
        {
            for (auto length : { SwellLength::quarterBar, SwellLength::halfBar, SwellLength::oneBar })
            {
                BackverbSettings s;
                s.length = length;
                const auto clip = backverb::render (vocal, s, bpm);
                const int expected = tempo::noteSamples (bpm, swellBars (s), sr);

                CHECK (clip.getNumSamples() == expected);
                CHECK (clip.markerSample == expected);
                CHECK (allFinite (clip));
                CHECK (clip.bpm == bpm);

                // It swells: much louder in the last quarter than in the first.
                const int q = expected / 4;
                CHECK (rms (clip, 3 * q, expected) > 3.0f * rms (clip, 0, q));
                // Level matched to the capture (peak 0.8 x the capture's peak).
                CHECK (std::abs (clip.getPeak() - 0.8f * vocal.getPeak()) < 0.02f);
            }
        }

        // Tremolo forces half a bar and chops the level.
        {
            BackverbSettings s;
            s.length = SwellLength::oneBar;
            s.tremolo = TremoloRate::eighth;
            s.depth = 1.0f;
            const auto clip = backverb::render (vocal, s, 120.0);
            CHECK (clip.getNumSamples() == 48000);

            // Halfway between pulses (1/16 before a pulse peak) the level dips hard.
            const int period = tempo::noteSamples (120.0, 1.0 / 8.0, sr);
            const int peakAt = clip.getNumSamples() - period;          // a pulse peak
            const int troughAt = peakAt - period / 2;
            const int w = 300;
            CHECK (rms (clip, troughAt - w, troughAt + w) < 0.2f * rms (clip, peakAt - w, peakAt + w));
        }

        // Width 0 is mono.
        {
            BackverbSettings s;
            s.width = 0.0f;
            const auto clip = backverb::render (vocal, s, 120.0);
            float maxDiff = 0.0f;
            for (int i = 0; i < clip.getNumSamples(); ++i)
                maxDiff = std::max (maxDiff, std::fabs (clip.channel[0][(std::size_t) i] - clip.channel[1][(std::size_t) i]));
            CHECK (maxDiff < 1e-6f);
        }

        // Tone: dark has less high-frequency energy than bright.
        {
            auto hfRatio = [] (const Clip& c)
            {
                double diff = 0.0, total = 0.0;
                for (int i = 1; i < c.getNumSamples(); ++i)
                {
                    const double d = c.channel[0][(std::size_t) i] - c.channel[0][(std::size_t) i - 1];
                    diff += d * d;
                    total += (double) c.channel[0][(std::size_t) i] * c.channel[0][(std::size_t) i];
                }
                return diff / std::max (1e-12, total);
            };
            BackverbSettings dark, bright;
            dark.tone = 0.0f;
            bright.tone = 1.0f;
            CHECK (hfRatio (backverb::render (vocal, dark, 120.0)) < 0.5 * hfRatio (backverb::render (vocal, bright, 120.0)));
        }

        // Instrument mode and every size render cleanly.
        for (float size : { 0.0f, 0.5f, 1.0f })
        {
            BackverbSettings s;
            s.mode = BackverbMode::instrument;
            s.size = size;
            const auto clip = backverb::render (vocal, s, 120.0);
            CHECK (allFinite (clip) && clip.getPeak() > 0.1f);
        }

        // With dry: swell, then the capture from its onset.
        {
            BackverbSettings s;
            s.withDry = true;
            const auto clip = backverb::render (vocal, s, 120.0);
            const int swell = tempo::noteSamples (120.0, 0.5, sr);
            CHECK (clip.markerSample == swell);
            CHECK (clip.getNumSamples() == swell + vocal.getNumSamples() - onset);
            CHECK (clip.channel[0][(std::size_t) swell + 2000] == vocal.channel[0][(std::size_t) onset + 2000]);
        }

        // Output gain.
        {
            BackverbSettings s;
            s.outputDb = -6.0f;
            const auto quiet = backverb::render (vocal, s, 120.0);
            CHECK (std::abs (quiet.getPeak() - 0.8f * vocal.getPeak() * 0.5012f) < 0.02f);
        }

        // Silence: empty clip, no crash.
        {
            Clip silent;
            silent.sampleRate = sr;
            silent.resize (24000);
            CHECK (backverb::render (silent, {}, 120.0).isEmpty());
            Clip none;
            none.sampleRate = sr;
            CHECK (backverb::render (none, {}, 120.0).isEmpty());
        }
    }

    // ---------------------------------------------------------------- stutter
    void testStutter()
    {
        std::vector<WordSegment> truth;
        const auto vocal = makeVocal ({ { 0.20, 0.55 }, { 0.75, 1.05 } }, 1.3, &truth);
        const auto words = segmentation::detectWords (vocal);
        CHECK (words.size() == 2);

        const double bpm = 120.0;
        const int step16 = tempo::noteSamples (bpm, 1.0 / 16.0, sr);

        for (auto repeats : { StutterRepeats::two, StutterRepeats::four, StutterRepeats::eight })
        {
            for (int rateIndex = 0; rateIndex < numStutterRates; ++rateIndex)
            {
                const auto rate = (StutterRate) rateIndex;
                StutterSettings s;
                s.repeats = repeats;
                s.rate = rate;
                s.withWord = false;
                const auto clip = stutter::render (vocal, words, s, bpm);
                const int step = tempo::noteSamples (bpm, stutterFractionOfBar (rate), sr);
                CHECK (clip.getNumSamples() == repeatCount (repeats) * step);
                CHECK (clip.getNumSamples() % step == 0); // on the grid
                CHECK (allFinite (clip));
                CHECK (clip.getPeak() > 0.05f);
            }
        }

        // Each repeat starts with the start of the word.
        {
            StutterSettings s;
            s.withWord = false;
            s.gate = 1.0f;
            const auto clip = stutter::render (vocal, words, s, bpm);
            const int probe = 3000; // well past the fade-in
            for (int r = 0; r < 4; ++r)
                CHECK (std::abs (clip.channel[0][(std::size_t) (r * step16 + probe)]
                                 - vocal.channel[0][(std::size_t) (words[0].start + probe)]) < 1e-6f);
        }

        // Triplets: the repeats sit on the triplet grid (1/8T = 8000 samples here).
        {
            StutterSettings s;
            s.withWord = false;
            s.gate = 1.0f;
            s.rate = StutterRate::eighthTriplet;
            const auto clip = stutter::render (vocal, words, s, bpm);
            CHECK (clip.getNumSamples() == 4 * 8000);
            for (int r = 0; r < 4; ++r)
                CHECK (std::abs (clip.channel[0][(std::size_t) (r * 8000 + 3000)]
                                 - vocal.channel[0][(std::size_t) (words[0].start + 3000)]) < 1e-6f);
        }

        // Quarter notes: a short word leaves a gap before the next repeat.
        {
            StutterSettings s;
            s.withWord = false;
            s.gate = 1.0f;
            s.rate = StutterRate::quarter;
            const auto clip = stutter::render (vocal, words, s, bpm);
            CHECK (clip.getNumSamples() == 4 * 24000);
            CHECK (words[0].length() < 24000);
            for (int r = 0; r < 4; ++r)
            {
                CHECK (rms (clip, r * 24000 + 100, r * 24000 + 2000) > 0.02f);
                CHECK (rms (clip, r * 24000 + words[0].length() + 200, (r + 1) * 24000) < 1e-6f);
            }
        }

        // Gate: the end of each step is silent.
        {
            StutterSettings s;
            s.withWord = false;
            s.gate = 0.5f;
            const auto clip = stutter::render (vocal, words, s, bpm);
            for (int r = 0; r < 4; ++r)
                CHECK (rms (clip, r * step16 + step16 * 6 / 10, (r + 1) * step16) < 1e-6f);
        }

        // With the word: repeats then the whole word, still a whole number of steps.
        {
            StutterSettings s;
            const auto clip = stutter::render (vocal, words, s, bpm);
            CHECK (clip.getNumSamples() % step16 == 0);
            CHECK (clip.getNumSamples() >= 4 * step16 + words[0].length());
            const int at = 4 * step16 + words[0].length() / 2;
            CHECK (std::abs (clip.channel[0][(std::size_t) at] - vocal.channel[0][(std::size_t) (words[0].start + words[0].length() / 2)]) < 1e-6f);
        }

        // Fade in: the first repeat is quieter than the last.
        {
            StutterSettings s;
            s.withWord = false;
            s.shape = StutterShape::fadeIn;
            const auto clip = stutter::render (vocal, words, s, bpm);
            CHECK (rms (clip, 0, step16) < 0.3f * rms (clip, 3 * step16, 4 * step16));
            s.shape = StutterShape::fadeOut;
            const auto out = stutter::render (vocal, words, s, bpm);
            CHECK (rms (out, 3 * step16, 4 * step16) < 0.3f * rms (out, 0, step16));
        }

        // Pan: repeats alternate sides.
        {
            StutterSettings s;
            s.withWord = false;
            s.pan = 1.0f;
            const auto clip = stutter::render (vocal, words, s, bpm);
            auto channelRms = [&] (int ch, int from, int to)
            {
                double sum = 0.0;
                for (int i = from; i < to; ++i)
                    sum += (double) clip.channel[(std::size_t) ch][(std::size_t) i] * clip.channel[(std::size_t) ch][(std::size_t) i];
                return std::sqrt (sum / (to - from));
            };
            CHECK (channelRms (1, 0, step16) < 1e-6);         // first repeat: left only
            CHECK (channelRms (0, step16, 2 * step16) < 1e-6); // second: right only
            CHECK (channelRms (0, 0, step16) > 0.05);
        }

        // Effects: finite, still on the grid; Backverb adds a 1/4-bar swell in front.
        for (auto fx : { StutterEffect::phone, StutterEffect::chorus, StutterEffect::backverb })
        {
            StutterSettings s;
            s.effect = fx;
            s.amount = 1.0f;
            const auto clip = stutter::render (vocal, words, s, bpm);
            CHECK (allFinite (clip));
            CHECK (clip.getPeak() > 0.05f && clip.getPeak() < 2.0f);
            if (fx == StutterEffect::backverb)
            {
                const int swell = tempo::noteSamples (bpm, 0.25, sr);
                CHECK (clip.markerSample == swell);
                CHECK (rms (clip, swell / 2, swell) > 0.005f);
                CHECK ((clip.getNumSamples() - swell) % step16 == 0);
            }
            else
            {
                CHECK (clip.getNumSamples() % step16 == 0);
            }
        }

        // Phone narrows the band: much less low end than the dry stutter.
        {
            StutterSettings dry, phone;
            dry.withWord = phone.withWord = false;
            phone.effect = StutterEffect::phone;
            phone.amount = 1.0f;
            auto lowEnergy = [] (const Clip& c)
            {
                double sum = 0.0, lp = 0.0;
                for (float s : c.channel[0]) { lp += 0.02 * (s - lp); sum += lp * lp; }
                return sum;
            };
            CHECK (lowEnergy (stutter::render (vocal, words, phone, bpm)) < 0.3 * lowEnergy (stutter::render (vocal, words, dry, bpm)));
        }

        // Second word, output gain, bad index.
        {
            StutterSettings s;
            s.wordIndex = 1;
            s.withWord = false;
            const auto clip = stutter::render (vocal, words, s, bpm);
            CHECK (std::abs (clip.channel[0][3000] - vocal.channel[0][(std::size_t) (words[1].start + 3000)]) < 1e-6f);

            s.outputDb = -6.0f;
            const auto quiet = stutter::render (vocal, words, s, bpm);
            CHECK (std::abs (quiet.getPeak() - clip.getPeak() * 0.5012f) < 1e-3f);

            s.wordIndex = 5;
            CHECK (stutter::render (vocal, words, s, bpm).isEmpty());
            s.wordIndex = -1;
            CHECK (stutter::render (vocal, words, s, bpm).isEmpty());
            CHECK (stutter::render (vocal, {}, StutterSettings {}, bpm).isEmpty());
        }
    }

    // ---------------------------------------------------------------- preview
    void testPreview()
    {
        Clip clip;
        clip.sampleRate = sr;
        clip.resize (1000);
        for (int i = 0; i < 1000; ++i)
            clip.channel[0][(std::size_t) i] = clip.channel[1][(std::size_t) i] = 0.5f;

        PreviewPlayer player;
        player.prepare (sr);
        std::vector<float> l (256, 0.0f), r (256, 0.0f);

        player.process (&clip, false, l.data(), r.data(), 256);
        CHECK (! player.isPlaying());
        CHECK (l[100] == 0.0f);

        player.requestPlay();
        player.process (&clip, false, l.data(), r.data(), 256);
        CHECK (player.isPlaying());
        CHECK (l[0] < 0.01f);                     // ramps in, no click
        CHECK (std::abs (l[255] - 0.5f) < 1e-4f); // full level after 5 ms (240 samples)
        CHECK (player.getProgress() > 0.2f && player.getProgress() < 0.3f);

        player.requestStop();
        std::fill (l.begin(), l.end(), 0.0f);
        player.process (&clip, false, l.data(), r.data(), 256);
        CHECK (! player.isPlaying());
        CHECK (l[0] > 0.4f && l[255] == 0.0f);    // ramps out

        // A clip at another rate plays at the right speed (half rate -> twice as long).
        Clip half = clip;
        half.sampleRate = sr / 2.0;
        player.requestPlay();
        std::fill (l.begin(), l.end(), 0.0f);
        player.process (&half, false, l.data(), r.data(), 256);
        CHECK (std::abs (player.getProgress() - 128.0f / 1000.0f) < 0.01f);

        // Loops after a gap.
        std::vector<float> big (48000, 0.0f), big2 (48000, 0.0f);
        player.process (&clip, true, big.data(), big2.data(), 48000);
        CHECK (player.isPlaying());

        // No clip: stops.
        player.process (nullptr, false, l.data(), r.data(), 256);
        CHECK (! player.isPlaying());
    }

    // ---------------------------------------------------------------- wav
    void testWav()
    {
        Clip clip;
        clip.sampleRate = 44100.0;
        clip.resize (3);
        clip.channel[0] = { 0.0f, 1.0f, -1.0f };
        clip.channel[1] = { 0.5f, 2.0f, std::nanf ("") };

        const auto bytes = encodeWav24 (clip);
        CHECK (bytes.size() == 44 + 3 * 2 * 3);
        CHECK (bytes[0] == 'R' && bytes[8] == 'W' && bytes[36] == 'd');
        auto u32 = [&] (int at) { return (unsigned) bytes[at] | (unsigned) bytes[at + 1] << 8 | (unsigned) bytes[at + 2] << 16 | (unsigned) bytes[at + 3] << 24; };
        CHECK (u32 (24) == 44100);
        CHECK (u32 (40) == 18);
        CHECK (bytes[34] == 24);
        auto s24 = [&] (int frame, int ch)
        {
            const int at = 44 + (frame * 2 + ch) * 3;
            int v = bytes[at] | bytes[at + 1] << 8 | bytes[at + 2] << 16;
            if (v & 0x800000) v -= 0x1000000;
            return v;
        };
        CHECK (s24 (0, 0) == 0);
        CHECK (s24 (1, 0) == 8388607);
        CHECK (s24 (2, 0) == -8388607);
        CHECK (s24 (0, 1) == 4194304);
        CHECK (s24 (1, 1) == 8388607); // clipped
        CHECK (s24 (2, 1) == 0);       // NaN -> silence
    }

    void testMeter()
    {
        LevelMeter m;
        m.prepare (sr);
        std::vector<float> a (64, 0.5f), b (64, std::nanf (""));
        const float* chans[2] = { a.data(), b.data() };
        m.process (chans, 2, 64);
        CHECK (std::abs (m.getPeak (0) - 0.5f) < 1e-6f);
        CHECK (m.getPeak (1) == 0.0f);
    }
}

int main()
{
    testTempo();
    testRecorder();
    testExchange();
    testSegmentation();
    testBackverb();
    testStutter();
    testPreview();
    testWav();
    testMeter();

    std::printf ("CoreTests: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
