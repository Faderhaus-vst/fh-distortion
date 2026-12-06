#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

/** DSP von FH Distortion: Typ (Weich/Hart/Falten/Gleichrichten), Drive, Bias, Tone (Kippfilter), Mix,
    Spread (L/R-Drive), Dynamics (Eingangsdynamik zurückgeben), DC-Filter.
    Ohne Latenz, ohne Oversampling; alle Regler geglättet, Typwechsel wird überblendet. */
class DistortionDsp
{
public:
    enum Type { soft = 0, hard, fold, rectify, numTypes };

    struct Settings
    {
        int type = soft;
        float driveDb = 6.0f;    // 0..48 dB
        float bias = 0.0f;       // -1..1 (Versatz vor der Kennlinie -> gerade Obertöne)
        float tone = 0.0f;       // -1 (dunkel) .. +1 (hell), Kippfilter um 1 kHz, +-6 dB
        float mix = 1.0f;        // 0..1
        float spread = 0.0f;     // 0..1: links bis +6 dB, rechts bis -6 dB Drive
        float dynamics = 0.0f;   // 0..1: Ausgang folgt der Hüllkurve des Eingangs
        bool dcFilter = true;    // Hochpass 5 Hz gegen Gleichanteil
    };

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    /** Verarbeitet den Block an Ort und Stelle. Einstellungen werden pro Block übernommen und geglättet. */
    void process (juce::AudioBuffer<float>&, const Settings&);

    /** Kennlinie ohne Gleichanteil: shape(x + bias) - shape(bias). Stille bleibt damit exakt still. Auch für die Anzeige. */
    static float transfer (int type, float x, float bias) noexcept { return shape (type, x + bias) - shape (type, bias); }

    static float shape (int type, float x) noexcept
    {
        switch (type)
        {
            case hard:    return juce::jlimit (-1.0f, 1.0f, x);
            case fold:    return std::sin (x);
            case rectify: return std::abs (std::tanh (x));
            default:      return std::tanh (x);
        }
    }

private:
    double sampleRate = 44100.0;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> drive { 1.0f };
    juce::SmoothedValue<float> bias { 0.0f }, tone { 0.0f }, mix { 1.0f }, typeFade { 1.0f };
    juce::SmoothedValue<float> spread { 0.0f }, dynamics { 0.0f }, dcAmount { 1.0f };
    int currentType = soft, previousType = soft;
    float toneCoeff = 0.0f, dcCoeff = 0.0f, envCoeff = 0.0f;
    float toneState[2] {}, dcState[2] {}, envIn[2] {}, envWet[2] {};
    bool firstBlock = true;
};
