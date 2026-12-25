// Messprogramm für FH Distortion - läuft im Release-CI, Release nur wenn alles grün ist.
#include "DistortionDsp.h"
#include "PbTest.h"

using namespace pbtest;

int main()
{
    Report r ("FH Distortion");
    constexpr double sr = 48000.0;

    auto make = [&] { auto d = std::make_unique<DistortionDsp>(); d->prepare (sr, 512, 2); return d; };
    auto settings = [] (int type, float driveDb, float bias = 0.0f)
    {
        DistortionDsp::Settings s;
        s.type = type;
        s.driveDb = driveDb;
        s.bias = bias;
        return s;
    };
    // Pegel einer Harmonischen von 1 kHz relativ zur Grundwelle (dB), gemessen ab 0,25 s
    auto harmonicDb = [&] (const Buffer& b, int k)
    {
        return toDb (magnitudeAt (b, 1000.0 * k, sr, 0, 12000, 36000)) - toDb (magnitudeAt (b, 1000.0, sr, 0, 12000, 36000));
    };

    // Hart, 0 dB Drive, leiser Sinus: unverändert (Pegel, Latenz 0)
    {
        auto x = sine (1000.0, 1.0, sr, 0.5f);
        make()->process (x, settings (DistortionDsp::hard, 0.0f));
        const float level = toDb (magnitudeAt (x, 1000.0, sr, 0, 12000, 36000));
        r.check (near (level, -6.02f, 0.05f) && harmonicDb (x, 3) < -80.0f,
                 "Hart, 0 dB, Sinus unter der Grenze: unverändert (" + fmt (level) + " dB, soll -6,02)");

        auto imp = impulse (4096, 100);
        make()->process (imp, settings (DistortionDsp::hard, 0.0f));
        r.check (indexOfPeak (imp) == 100, "Latenz 0 Samples");
    }

    // Hart, +12 dB: Spitze an der Grenze 0 dBFS
    {
        auto x = sine (1000.0, 1.0, sr, 0.5f);
        make()->process (x, settings (DistortionDsp::hard, 12.0f));
        const float p = peakDb (x, 12000, 24000);
        r.check (near (p, 0.0f, 0.2f), "Hart, +12 dB: Spitze " + fmt (p) + " dBFS (soll 0)");
    }

    // Weich ohne Bias: nur ungerade Obertöne; mit Bias kommen gerade dazu
    {
        auto x = sine (1000.0, 1.0, sr, 0.5f);
        make()->process (x, settings (DistortionDsp::soft, 12.0f));
        const float h2 = harmonicDb (x, 2), h3 = harmonicDb (x, 3);
        r.check (h3 > -20.0f && h2 < -80.0f, "Weich, Bias 0: 3. Oberton " + fmt (h3, 1) + " dB, 2. " + fmt (h2, 1) + " dB (soll fehlen)");

        auto y = sine (1000.0, 1.0, sr, 0.5f);
        make()->process (y, settings (DistortionDsp::soft, 12.0f, 0.5f));
        const float b2 = harmonicDb (y, 2);
        r.check (b2 > -30.0f, "Weich, Bias 50 %: 2. Oberton " + fmt (b2, 1) + " dB (soll > -30)");
    }

    // Gleichrichten: Oktave nach oben (2 kHz stärker als 1 kHz), kein Gleichanteil
    {
        auto x = sine (1000.0, 1.0, sr, 0.5f);
        make()->process (x, settings (DistortionDsp::rectify, 6.0f));
        float mean = 0.0f;
        for (int i = 24000; i < 48000; ++i)
            mean += x.getSample (0, i) / 24000.0f;
        const float octave = toDb (magnitudeAt (x, 2000.0, sr, 0, 12000, 36000));
        const float fundamental = toDb (magnitudeAt (x, 1000.0, sr, 0, 12000, 36000));
        r.check (octave > -20.0f && fundamental < octave - 40.0f && std::abs (mean) < 0.005f,
                 "Gleichrichten: Oktave (2 kHz) " + fmt (octave, 1) + " dB, Grundwelle " + fmt (fundamental, 1)
                     + " dB, Gleichanteil " + fmt (mean, 4));
    }

    // Falten bei +48 dB bleibt in +-1 (+ wenig Überschwinger des Gleichspannungsfilters)
    {
        auto x = noise (1.0, sr, 1.0f);
        make()->process (x, settings (DistortionDsp::fold, 48.0f, 1.0f));
        r.check (allFinite (x) && peak (x) < 2.1f, "Falten, +48 dB, Bias 100 %: endlich, Spitze " + fmt (peak (x)));
    }

    // Tone +100 %: Höhen +6 dB, Tiefen -6 dB (im linearen Bereich)
    {
        Buffer x (2, 48000);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 48000; ++i)
                x.setSample (ch, i, 0.1f * (float) (std::sin (juce::MathConstants<double>::twoPi * 50.0 * i / sr)
                                                    + std::sin (juce::MathConstants<double>::twoPi * 15000.0 * i / sr)));
        auto s = settings (DistortionDsp::hard, 0.0f);
        s.tone = 1.0f;
        make()->process (x, s);
        const float lo = toDb (magnitudeAt (x, 50.0, sr, 0, 9600, 38400)) + 20.0f;
        const float hi = toDb (magnitudeAt (x, 15000.0, sr, 0, 9600, 38400)) + 20.0f;
        r.check (near (lo, -6.0f, 0.5f) && near (hi, 6.0f, 0.5f), "Tone +100 %: 50 Hz " + fmt (lo, 1) + " dB, 15 kHz " + fmt (hi, 1) + " dB (soll -6 / +6)");
    }

    // Typwechsel (Weich -> Gleichrichten im Wellental) wird überblendet: kein Sprung
    {
        auto dsp = make();
        auto x = sine (100.0, 0.2, sr, 0.5f);
        Buffer first (x.getArrayOfWritePointers(), 2, 0, 5160), second (x.getArrayOfWritePointers(), 2, 5160, x.getNumSamples() - 5160);
        dsp->process (first, settings (DistortionDsp::soft, 0.0f));
        dsp->process (second, settings (DistortionDsp::rectify, 0.0f));
        r.check (maxStep (x) < 0.02f, "Typwechsel ohne Sprung (größter Schritt " + fmt (maxStep (x), 4) + ")");
    }

    // Mix 0: unverändert
    {
        auto x = noise (0.5, sr, 0.5f);
        const auto original = x;
        auto s = settings (DistortionDsp::fold, 30.0f, 0.3f);
        s.mix = 0.0f;
        make()->process (x, s);
        float diff = 0.0f;
        for (int i = 0; i < x.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (x.getSample (1, i) - original.getSample (1, i)));
        r.check (diff < 1.0e-7f, "Mix 0 %: Signal unverändert");
    }

    // Stille bleibt still - jeder Typ, mit Bias
    {
        float worst = 0.0f;
        for (int type = 0; type < DistortionDsp::numTypes; ++type)
        {
            auto q = silence (0.5, sr);
            make()->process (q, settings (type, 48.0f, -0.7f));
            worst = juce::jmax (worst, peak (q));
        }
        r.check (worst < 1.0e-6f, "Stille bleibt still (alle Typen, Bias -70 %, +48 dB)");
    }

    // Pegel mit Standardwerten: 1 kHz bei -18 dBFS wird höchstens so viel lauter wie bei der Referenz (+5,6 dB)
    {
        const float in = juce::Decibels::decibelsToGain (-18.0f);
        auto x = sine (1000.0, 1.0, sr, in);
        make()->process (x, DistortionDsp::Settings {});
        const float gain = toDb (magnitudeAt (x, 1000.0, sr, 0, 12000, 36000)) + 18.0f;
        r.check (gain > 4.0f && gain < 6.5f, "Standardwerte, -18 dBFS: " + fmt (gain, 1) + " dB lauter (Referenz +5,6, vorher +11,5)");
    }

    // Spread: Mono wird stereo (links stärker verzerrt), bei 0 % bleiben beide Kanäle gleich
    {
        auto a = sine (1000.0, 1.0, sr, 0.3f), b = a;
        make()->process (a, settings (DistortionDsp::soft, 12.0f));
        auto s = settings (DistortionDsp::soft, 12.0f);
        s.spread = 1.0f;
        make()->process (b, s);
        auto h3 = [&] (const Buffer& buf, int ch)
        {
            return toDb (magnitudeAt (buf, 3000.0, sr, ch, 12000, 36000)) - toDb (magnitudeAt (buf, 1000.0, sr, ch, 12000, 36000));
        };
        r.check (std::abs (h3 (a, 0) - h3 (a, 1)) < 0.01f && h3 (b, 0) > h3 (b, 1) + 6.0f,
                 "Spread 100 %: 3. Oberton links " + fmt (h3 (b, 0), 1) + " dB, rechts " + fmt (h3 (b, 1), 1) + " dB");
    }

    // Dynamics 100 %: Sprung -40 -> -10 dBFS bleibt am Ausgang ein Sprung von 30 dB (ohne: stark verdichtet)
    {
        auto run = [&] (float dyn)
        {
            Buffer x (2, 96000);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 96000; ++i)
                    x.setSample (ch, i, (i < 48000 ? 0.01f : 0.316f) * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / sr));
            auto s = settings (DistortionDsp::hard, 36.0f);
            s.dynamics = dyn;
            make()->process (x, s);
            return rmsDb (x, 60000, 30000) - rmsDb (x, 12000, 30000);
        };
        const float with = run (1.0f), without = run (0.0f);
        r.check (near (with, 30.0f, 1.5f) && without < 15.0f,
                 "Dynamics 100 %: Sprung 30 dB bleibt " + fmt (with, 1) + " dB (ohne Dynamics " + fmt (without, 1) + " dB)");
    }

    // DC-Filter aus: Gleichrichten behält seinen Gleichanteil
    {
        auto x = sine (1000.0, 1.0, sr, 0.5f);
        auto s = settings (DistortionDsp::rectify, 6.0f);
        s.dcFilter = false;
        make()->process (x, s);
        float mean = 0.0f;
        for (int i = 24000; i < 48000; ++i)
            mean += x.getSample (0, i) / 24000.0f;
        r.check (mean > 0.3f, "DC-Filter aus: Gleichanteil bleibt (" + fmt (mean, 3) + ")");
    }

    return r.finish();
}
