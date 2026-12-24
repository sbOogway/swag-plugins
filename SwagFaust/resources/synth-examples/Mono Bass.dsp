declare options "[nvoices:1]";
import("stdfaust.lib");

// One voice: a new note takes over the one that is playing. A square and a sub octave through a resonant filter
freq = hslider("freq", 110, 20, 20000, 0.01) : si.smooth(ba.tau2pole(glide));
gain = hslider("gain", 0.5, 0, 1, 0.01);
gate = button("gate");

glide = hslider("[0]Glide[unit:s][style:knob]", 0.04, 0, 0.5, 0.001);
cutoff = hslider("[1]Cutoff[unit:Hz][scale:log][style:knob]", 400, 40, 8000, 1) : si.smoo;
resonance = hslider("[2]Resonance[style:knob]", 4, 0.7, 12, 0.01) : si.smoo;
amount = hslider("[3]Envelope[style:knob]", 3, 0, 8, 0.01);

envelope = en.adsr(0.002, 0.25, 0.4, 0.08, gate);
oscs = os.square(freq) * 0.5 + os.osc(freq / 2) * 0.5;
process = oscs * envelope * gain * 0.6 : fi.resonlp(min(cutoff * (1 + amount * envelope), 16000), resonance, 0.5);
