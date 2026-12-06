#include "DistortionDsp.h"

void DistortionDsp::prepare (double sr, int, int)
{
    sampleRate = sr;
    for (auto* v : { &bias, &tone, &mix, &typeFade, &spread, &dynamics, &dcAmount })
        v->reset (sr, 0.02);
    drive.reset (sr, 0.02);

    // Kippfilter: TPT-Einpol-Tiefpass bei 1 kHz trennt tief/hoch (Nullstelle bei Nyquist -> saubere Trennung)
    const double g = std::tan (juce::MathConstants<double>::pi * 1000.0 / sr);
    toneCoeff = (float) (g / (1.0 + g));
    // Gleichspannungsfilter: Tiefpass 5 Hz wird abgezogen (abschaltbar, weich überblendet)
    dcCoeff = (float) std::exp (-juce::MathConstants<double>::twoPi * 5.0 / sr);
    // Hüllkurven für Dynamics: Einpol auf |x|, Zeitkonstante 10 ms
    envCoeff = (float) std::exp (-1.0 / (0.01 * sr));
    reset();
}

void DistortionDsp::reset()
{
    for (int ch = 0; ch < 2; ++ch)
        toneState[ch] = dcState[ch] = envIn[ch] = envWet[ch] = 0.0f;
    firstBlock = true;
}

void DistortionDsp::process (juce::AudioBuffer<float>& buffer, const Settings& s)
{
    const int type = juce::jlimit (0, numTypes - 1, s.type);
    drive.setTargetValue (juce::Decibels::decibelsToGain (juce::jlimit (0.0f, 48.0f, s.driveDb)));
    bias.setTargetValue (juce::jlimit (-1.0f, 1.0f, s.bias));
    tone.setTargetValue (juce::jlimit (-1.0f, 1.0f, s.tone));
    mix.setTargetValue (juce::jlimit (0.0f, 1.0f, s.mix));
    spread.setTargetValue (juce::jlimit (0.0f, 1.0f, s.spread));
    dynamics.setTargetValue (juce::jlimit (0.0f, 1.0f, s.dynamics));
    dcAmount.setTargetValue (s.dcFilter ? 1.0f : 0.0f);

    if (firstBlock)   // beim Laden nicht von den Startwerten hergleiten
    {
        for (auto* v : { &bias, &tone, &mix, &spread, &dynamics, &dcAmount })
            v->setCurrentAndTargetValue (v->getTargetValue());
        drive.setCurrentAndTargetValue (drive.getTargetValue());
        currentType = previousType = type;
        typeFade.setCurrentAndTargetValue (1.0f);
        firstBlock = false;
    }
    else if (type != currentType)
    {
        // Typwechsel: vom (evtl. gerade überblendeten) alten Typ neu überblenden
        previousType = currentType;
        currentType = type;
        typeFade.setCurrentAndTargetValue (0.0f);
        typeFade.setTargetValue (1.0f);
    }

    const int numCh = juce::jmin (2, buffer.getNumChannels());
    const int n = buffer.getNumSamples();

    for (int i = 0; i < n; ++i)
    {
        const float g = drive.getNextValue(), b = 0.5f * bias.getNextValue(), t = tone.getNextValue(), m = mix.getNextValue();
        const float fade = typeFade.getNextValue(), sp = spread.getNextValue(), dyn = dynamics.getNextValue(), dc = dcAmount.getNextValue();
        const float lowGain = juce::Decibels::decibelsToGain (-6.0f * t), highGain = juce::Decibels::decibelsToGain (6.0f * t);
        // Spread: links mehr, rechts weniger Drive (bis +-6 dB) -> Mono wird stereo
        const float spreadGain = juce::Decibels::decibelsToGain (6.0f * sp);

        for (int ch = 0; ch < numCh; ++ch)
        {
            const float in = buffer.getSample (ch, i);
            const float gc = numCh == 2 ? (ch == 0 ? g * spreadGain : g / spreadGain) : g;
            float y = transfer (currentType, gc * in, b);
            if (fade < 1.0f)
                y = fade * y + (1.0f - fade) * transfer (previousType, gc * in, b);

            // Gleichanteil entfernen (Gleichrichten und Bias erzeugen welchen)
            dcState[ch] = y + dcCoeff * (dcState[ch] - y);
            const float hp = y - dc * dcState[ch];

            // Tone: tief und hoch gegenläufig, bei 0 exakt neutral
            const float v = toneCoeff * (hp - toneState[ch]);
            const float low = v + toneState[ch];
            toneState[ch] = low + v;
            float wet = low * lowGain + (hp - low) * highGain;

            // Dynamics: Hüllkurve des Eingangs zurückgeben (100 % = Ausgang folgt dem Eingangspegel)
            envIn[ch] = std::abs (in) + envCoeff * (envIn[ch] - std::abs (in));
            envWet[ch] = std::abs (wet) + envCoeff * (envWet[ch] - std::abs (wet));
            if (dyn > 0.0f)
            {
                const float ratio = (envIn[ch] + 1.0e-6f) / (envWet[ch] + 1.0e-6f);
                wet *= std::pow (juce::jlimit (1.0e-4f, 4.0f, ratio), dyn);   // leiser bis -80 dB, lauter höchstens +12 dB
            }

            buffer.setSample (ch, i, (1.0f - m) * in + m * wet);
        }
    }

    for (int ch = 0; ch < 2; ++ch)   // Denormale vermeiden
        for (auto* st : { &dcState[ch], &toneState[ch], &envIn[ch], &envWet[ch] })
            if (std::abs (*st) < 1.0e-20f) *st = 0.0f;
}
