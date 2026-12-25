#include "PbPlugin.h"
#include "DistortionDsp.h"

using namespace juce;

namespace
{
    StringArray typeNames() { return { "choice.type.soft", "choice.type.hard", "choice.type.fold", "choice.type.rectify" }; }
}

/** FH Distortion: Typ, Drive, Bias, Tone, Mix - ohne Latenz. */
class DistortionProcessor : public pb::Processor
{
public:
    DistortionProcessor() : pb::Processor (createLayout()) {}

    static pb::Layout createLayout()
    {
        pb::Layout layout;
        layout.add (pb::choiceParam ("type", "param.type", typeNames(), 0));
        // Standard-Drive 6 dB: bei -18 dBFS etwa +6 dB lauter (vorher 12 dB -> +11,5 dB)
        layout.add (pb::floatParam ("drive", "param.drive", 0.0f, 48.0f, 6.0f, "dB", 0.0f, 1));
        layout.add (pb::floatParam ("bias", "param.bias", -100.0f, 100.0f, 0.0f, "%", 0.0f, 0));
        layout.add (pb::floatParam ("tone", "param.tone", -100.0f, 100.0f, 0.0f, "%", 0.0f, 0));
        layout.add (pb::percentParam ("mix", "param.mix", 1.0f));
        // seit 1.0.0-Vergleich mit der Referenz: hinten angehängt, damit gespeicherte Zustände weiter laden
        layout.add (pb::percentParam ("spread", "param.spread", 0.0f));
        layout.add (pb::percentParam ("dynamics", "param.dynamics", 0.0f));
        layout.add (pb::boolParam ("dc", "param.dc", true));
        return layout;
    }

    StringArray getEditorParameters() const override { return { "type", "drive", "bias", "tone", "spread", "dynamics", "dc", "mix" }; }
    Point<int> getEditorSize() const override { return { 820, 340 }; }
    std::unique_ptr<Component> createDisplay() override;
    Colour getPluginColour() const override { return Colour (0xFFEF4444); }
    // Werks-Presets: je Kategorie von sanft bis extrem. Nur Abweichungen vom Standard
    // (Typ Weich, Drive 6 dB, Bias 0, Tone 0, Spread 0, Dynamics 0, DC-Filter an, Mix 100 %).
    // Typ: 0 Weich, 1 Hart, 2 Falten, 3 Gleichrichten.
    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "Bass", "Bass anwärmen",      { { "drive", 4 },  { "tone", -10 } } },
            { "Bass", "Bass mit Kante",         { { "type", 1 }, { "drive", 12 }, { "tone", 20 }, { "mix", 70 } } },
            { "Bass", "Fuzz-Bass",              { { "type", 1 }, { "drive", 30 }, { "bias", 25 }, { "tone", 10 }, { "mix", 60 } } },

            { "Gitarre", "Crunch",              { { "drive", 14 }, { "tone", 15 } } },
            { "Gitarre", "Lead",                { { "type", 1 }, { "drive", 24 }, { "tone", 25 } } },
            { "Gitarre", "Fuzz",                { { "type", 1 }, { "drive", 36 }, { "bias", 30 }, { "tone", -10 } } },

            { "Drums", "Drums anrauen",         { { "drive", 8 },  { "mix", 50 } } },
            { "Drums", "Drumbus zerstört",  { { "type", 1 }, { "drive", 20 }, { "dynamics", 30 }, { "mix", 40 } } },

            { "Synth", "Synth falten",          { { "type", 2 }, { "drive", 10 } } },
            { "Synth", "Metallfalte",           { { "type", 2 }, { "drive", 24 }, { "bias", 20 }, { "spread", 40 } } },

            { "Kreativ", "Oktave obendrauf",    { { "type", 3 }, { "drive", 6 },  { "mix", 50 } } },
            { "Kreativ", "Gleichrichter extrem", { { "type", 3 }, { "drive", 24 }, { "bias", -30 }, { "tone", 30 } } },
        };
    }

    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
    }

    void resetDsp() override { dsp.reset(); }

    void processDsp (AudioBuffer<float>& buffer) override { dsp.process (buffer, currentSettings()); }

    DistortionDsp::Settings currentSettings() const
    {
        DistortionDsp::Settings s;
        s.type = (int) param ("type");
        s.driveDb = param ("drive");
        s.bias = param ("bias") / 100.0f;
        s.tone = param ("tone") / 100.0f;
        s.mix = param ("mix");
        s.spread = param ("spread");
        s.dynamics = param ("dynamics");
        s.dcFilter = param ("dc") > 0.5f;
        return s;
    }

private:
    DistortionDsp dsp;
};

/** Anzeige: die Kennlinie (Eingang -> Ausgang) mit Drive und Bias; die Diagonale zeigt "unverändert". */
class DistortionDisplay : public pb::Display, private Timer
{
public:
    explicit DistortionDisplay (DistortionProcessor& p) : processor (p) { startTimerHz (15); }

    // Schema 7a: links quadratische Kennlinie (x = Eingang, y = Ausgang), rechts Sinus vorher (weiß) und nachher (pc mit Fläche)
    void paintBackground (Graphics& g, Rectangle<float> area, const ds::AluTheme& t, Colour) override
    {
        const auto plot = curveArea (area);
        auto px = [&] (float x) { return plot.getCentreX() + x * plot.getWidth() * 0.5f; };
        auto py = [&] (float y) { return plot.getCentreY() - y * plot.getHeight() * 0.5f; };

        g.setColour (t.grid);
        g.fillRect (Rectangle<float> (plot.getX(), py (0.0f), plot.getWidth(), 1.0f));
        g.fillRect (Rectangle<float> (px (0.0f), plot.getY(), 1.0f, plot.getHeight()));
        g.setColour (t.reference.withMultipliedAlpha (3.0f));   // Diagonale = unverändert (weiß ~25 %)
        Path diagonal;
        diagonal.startNewSubPath (px (-1.0f), py (-1.0f));
        diagonal.lineTo (px (1.0f), py (1.0f));
        const float dashes[] = { 3.0f, 3.0f };
        Path dashed;
        PathStrokeType (1.0f).createDashedStroke (dashed, diagonal, dashes, 2);
        g.fillPath (dashed);

        // Trennlinie zwischen Kennlinie und Welle
        g.setColour (t.gridStrong);
        g.fillRect (Rectangle<float> (plot.getRight() + 8.0f, area.getY() + 6.0f, 1.0f, area.getHeight() - 12.0f));
        const auto wave = waveArea (area);
        g.fillRect (Rectangle<float> (wave.getX(), wave.getCentreY(), wave.getWidth(), 1.0f));

        g.setColour (t.scale);
        g.setFont (ds::alu::scaleFont());
        g.drawText (ds::alu::upper (pb::tr ("label.curve")), area.reduced (12.0f, 8.0f).withHeight (14.0f), Justification::topLeft);
    }

    void paintContent (Graphics& g, Rectangle<float> area, const ds::AluTheme& t, Colour pc) override
    {
        const auto s = processor.currentSettings();
        const float gain = Decibels::decibelsToGain (s.driveDb), b = 0.5f * s.bias;
        const auto out = [&] (float x) { return jlimit (-1.0f, 1.0f, DistortionDsp::transfer (s.type, gain * x, b)); };

        // Kennlinie
        {
            const auto plot = curveArea (area);
            auto px = [&] (float x) { return plot.getCentreX() + x * plot.getWidth() * 0.5f; };
            auto py = [&] (float y) { return plot.getCentreY() - y * plot.getHeight() * 0.5f; };
            Path curve;
            constexpr int points = 200;
            for (int i = 0; i <= points; ++i)
            {
                const float x = -1.0f + 2.0f * (float) i / points;
                i == 0 ? curve.startNewSubPath (px (x), py (out (x))) : curve.lineTo (px (x), py (out (x)));
            }
            ds::alu::strokeGlow (g, curve, pc, 2.0f, 2.2f);
        }

        // Welle: 2 Perioden Sinus vorher (weiß) und nachher (pc mit Fläche zur Nulllinie)
        {
            const auto wave = waveArea (area);
            auto wy = [&] (float y) { return wave.getCentreY() - y * wave.getHeight() * 0.5f; };
            Path before, after, fill;
            constexpr int points = 400;
            fill.startNewSubPath (wave.getX(), wy (0.0f));
            for (int i = 0; i <= points; ++i)
            {
                const float x = wave.getX() + wave.getWidth() * (float) i / points;
                const float v = std::sin (MathConstants<float>::twoPi * 2.0f * (float) i / points);
                i == 0 ? before.startNewSubPath (x, wy (v)) : before.lineTo (x, wy (v));
                i == 0 ? after.startNewSubPath (x, wy (out (v))) : after.lineTo (x, wy (out (v)));
                fill.lineTo (x, wy (out (v)));
            }
            fill.lineTo (wave.getRight(), wy (0.0f));
            fill.closeSubPath();
            g.setColour (t.reference.withMultipliedAlpha (3.0f));
            g.strokePath (before, PathStrokeType (1.5f));
            g.setColour (pc.withAlpha (0.18f));
            g.fillPath (fill);
            ds::alu::strokeGlow (g, after, pc, 2.0f, 2.2f);
        }

        // Statuszeile oben rechts (Schema 7a, Kit)
        drawStatus (g, area, pb::tr (typeNames()[s.type]) + String::fromUTF8 (" · +") + String (s.driveDb, 1) + " dB");
    }

private:
    /** Kennlinie: Quadrat links über die volle Höhe (8 px Rand). */
    static Rectangle<float> curveArea (Rectangle<float> area)
    {
        const auto r = area.reduced (8.0f, 8.0f);
        return r.withWidth (r.getHeight());
    }

    /** Welle rechts neben der Kennlinie, Platz für die Statuszeile oben. */
    static Rectangle<float> waveArea (Rectangle<float> area)
    {
        const auto curve = curveArea (area);
        return area.withLeft (curve.getRight() + 16.0f).withTrimmedRight (8.0f).reduced (0.0f, 12.0f);
    }

    void timerCallback() override { repaint(); }

    DistortionProcessor& processor;
};

std::unique_ptr<Component> DistortionProcessor::createDisplay() { return std::make_unique<DistortionDisplay> (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DistortionProcessor(); }
