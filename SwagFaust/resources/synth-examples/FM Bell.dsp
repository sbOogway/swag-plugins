declare options "[nvoices:8]";
import("stdfaust.lib");

// Two-operator FM: a modulator changes the frequency of a carrier. Its index fades out, so the tone gets purer as it rings
freq = hslider("freq", 440, 20, 20000, 0.01);
gain = hslider("gain", 0.5, 0, 1, 0.01);
gate = button("gate");

ratio = hslider("[0]Ratio[style:knob]", 3.5, 0.5, 8, 0.01);
index = hslider("[1]Index[style:knob]", 4, 0, 12, 0.01);
decay = hslider("[2]Decay[unit:s][style:knob]", 3, 0.1, 10, 0.01);

envelope = en.ar(0.002, decay, gate);
modulator = os.osc(freq * ratio) * index * freq * envelope;
process = os.osc(freq + modulator) * envelope * gain * 0.4;
