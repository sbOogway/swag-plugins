declare options "[nvoices:8]";
import("stdfaust.lib");

// Karplus-Strong: a burst of noise in a delay line as long as one period, with a filter in its feedback
freq = hslider("freq", 440, 20, 20000, 0.01);
gain = hslider("gain", 0.5, 0, 1, 0.01);
gate = button("gate");

brightness = hslider("[0]Brightness[style:knob]", 0.6, 0, 1, 0.01);
sustain = hslider("[1]Sustain[style:knob]", 0.996, 0.9, 0.9999, 0.0001);

burst = no.noise * en.ar(0.001, 0.008, gate) * gain;
period = ma.SR / freq;
damping = fi.lowpass(1, 1000 + brightness * 12000) * sustain;
string = (+ : de.fdelay4(4096, period - 1)) ~ damping;
process = burst : string * 0.6 <: _, _;
