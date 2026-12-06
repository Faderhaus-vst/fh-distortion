// FH Distortion: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: FH Kit\I18N.md.
// Preset-Namen: Schlüssel = bisheriger deutscher Name (steht so in gespeicherten Projekten), nie ändern.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter
        { "param.type",      "Type",       "Typ" },
        { "param.drive",     "Drive",      "Drive" },
        { "param.bias",      "Bias",       "Bias" },
        { "param.tone",      "Tone",       "Tone" },
        { "param.mix",       "Mix",        "Mix" },
        { "param.spread",    "Spread",     "Spread" },
        { "param.dynamics",  "Dynamics",   "Dynamics" },
        { "param.dc",        "DC Filter",  "DC-Filter" },

        // Auswahl (Reihenfolge = gespeicherter Index)
        { "choice.type.soft",     "Soft",     "Weich" },
        { "choice.type.hard",     "Hard",     "Hart" },
        { "choice.type.fold",     "Fold",     "Falten" },
        { "choice.type.rectify",  "Rectify",  "Gleichrichten" },

        // Anzeige
        { "label.curve",     "TRANSFER CURVE",  "KENNLINIE" },

        // Werks-Presets
        { "Bass anwärmen",         "Warm Bass",           "Bass anwärmen" },
        { "Bass mit Kante",        "Edgy Bass",           "Bass mit Kante" },
        { "Fuzz-Bass",             "Fuzz Bass",           "Fuzz-Bass" },
        { "Drums anrauen",         "Roughen Drums",       "Drums anrauen" },
        { "Drumbus zerstört",      "Wrecked Drum Bus",    "Drumbus zerstört" },
        { "Synth falten",          "Folded Synth",        "Synth falten" },
        { "Metallfalte",           "Metal Fold",          "Metallfalte" },
        { "Oktave obendrauf",      "Octave on Top",       "Oktave obendrauf" },
        { "Gleichrichter extrem",  "Extreme Rectifier",   "Gleichrichter extrem" },
    };
    return table;
}
