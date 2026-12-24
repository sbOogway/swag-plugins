declare options "[nvoices:4]";
import("stdfaust.lib");

// A sine that falls in pitch, with a click at the start. The note doesn't change it: every key plays the same drum
gain = hslider("gain", 0.8, 0, 1, 0.01);
gate = button("gate");

tune = hslider("[0]Tune[unit:Hz][style:knob]", 50, 30, 120, 0.1);
punch = hslider("[1]Punch[style:knob]", 4, 1, 10, 0.01);
decay = hslider("[2]Decay[unit:s][style:knob]", 0.5, 0.05, 2, 0.01);

trigger = gate; // en.ar starts when it goes up, and ends by itself
pitch = en.ar(0.0005, 0.06, trigger) * tune * punch + tune;
body = os.osc(pitch) * en.ar(0.001, decay, trigger);
click = no.noise * en.ar(0.0001, 0.004, trigger) * 0.3;
process = (body + click) * gain : ma.tanh;
