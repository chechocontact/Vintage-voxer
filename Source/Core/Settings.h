#pragma once

namespace vv
{
    // The two sections of Vintage Voxer. They never share audio: each has its own
    // capture, its own render and its own preview.
    enum class Section : int { backverb = 0, stutter = 1 };
    inline constexpr int numSections = 2;

    // ---- Backverb -----------------------------------------------------------------

    enum class BackverbMode : int { vocal, instrument };
    enum class SwellLength : int { quarterBar, halfBar, oneBar };
    enum class TremoloRate : int { off, eighth, sixteenth, thirtySecond };

    struct BackverbSettings
    {
        BackverbMode mode = BackverbMode::vocal;
        SwellLength length = SwellLength::halfBar;
        float size = 0.6f;       // 0..1
        float tone = 0.5f;       // 0 = dark, 1 = bright
        float width = 0.5f;      // 0 = mono, 0.5 = natural, 1 = extra wide
        TremoloRate tremolo = TremoloRate::off;
        float depth = 0.5f;      // tremolo depth 0..1
        float outputDb = 0.0f;
        bool withDry = false;    // the exported clip continues with the captured sound

        bool operator== (const BackverbSettings&) const = default;
    };

    // Length of the swell in bars. Any tremolo rate locks it to half a bar (as in Backverb).
    inline double swellBars (const BackverbSettings& s) noexcept
    {
        if (s.tremolo != TremoloRate::off)
            return 0.5;

        switch (s.length)
        {
            case SwellLength::quarterBar: return 0.25;
            case SwellLength::oneBar: return 1.0;
            case SwellLength::halfBar: break;
        }
        return 0.5;
    }

    inline double tremoloFractionOfBar (TremoloRate rate) noexcept
    {
        switch (rate)
        {
            case TremoloRate::eighth: return 1.0 / 8.0;
            case TremoloRate::sixteenth: return 1.0 / 16.0;
            case TremoloRate::thirtySecond: return 1.0 / 32.0;
            case TremoloRate::off: break;
        }
        return 0.0;
    }

    // ---- StutterVox -----------------------------------------------------------------

    enum class StutterRepeats : int { two, four, eight };
    // Straight and triplet values interleaved, so the 2-column selector shows
    // straight on the left and triplets on the right.
    enum class StutterRate : int
    {
        quarter, quarterTriplet,
        eighth, eighthTriplet,
        sixteenth, sixteenthTriplet,
        thirtySecond, thirtySecondTriplet
    };
    inline constexpr int numStutterRates = 8;
    enum class StutterShape : int { off, fadeIn, fadeOut };
    enum class StutterEffect : int { none, phone, chorus, backverb };

    struct StutterSettings
    {
        StutterRepeats repeats = StutterRepeats::four;
        StutterRate rate = StutterRate::sixteenth;
        float gate = 0.85f;      // length of each repeat, relative to the step (0.25..1)
        StutterShape shape = StutterShape::off;
        float pan = 0.0f;        // 0 = centre, 1 = repeats alternate hard left / right
        StutterEffect effect = StutterEffect::none;
        float amount = 0.5f;     // effect amount 0..1
        float outputDb = 0.0f;
        bool withWord = true;    // the full word plays after the repeats
        int wordIndex = 0;       // which word of the capture (not a host parameter)

        bool operator== (const StutterSettings&) const = default;
    };

    inline int repeatCount (StutterRepeats r) noexcept
    {
        return r == StutterRepeats::two ? 2 : (r == StutterRepeats::eight ? 8 : 4);
    }

    // Length of one step as a fraction of a 4/4 bar. A triplet note is 2/3 of the straight one.
    inline double stutterFractionOfBar (StutterRate r) noexcept
    {
        constexpr double straight[] = { 1.0 / 4.0, 1.0 / 8.0, 1.0 / 16.0, 1.0 / 32.0 };
        const int index = (int) r;
        const double base = straight[(index / 2) % 4];
        return (index % 2 == 1) ? base * 2.0 / 3.0 : base;
    }
}
