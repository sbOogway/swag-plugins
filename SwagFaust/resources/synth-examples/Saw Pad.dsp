declare options "[nvoices:12]";
import("stdfaust.lib");

// Three detuned saws, a slow filter envelope and a reverb on all the voices
freq = hslider("freq", 440, 20, 20000, 0.01);
gain = hslider("gain", 0.5, 0, 1, 0.01);
gate = button("gate");

cutoff = hslider("[0]Cutoff[unit:Hz][scale:log][style:knob]", 1200, 50, 12000, 1) : si.smoo;
amount = hslider("[1]Filter envelope[style:knob]", 2, 0, 4, 0.01);
detune = hslider("[2]Detune[style:knob]", 0.5, 0, 1, 0.01) : si.smoo;
attack = hslider("[3]Attack[unit:s][style:knob]", 0.6, 0.001, 4, 0.001);
release = hslider("[4]Release[unit:s][style:knob]", 1.5, 0.01, 6, 0.01);

saws = sum(i, 3, os.sawtooth(freq * (1 + (i - 1) * detune * 0.008))) / 3;
envelope = en.adsr(attack, 0.5, 0.8, release, gate);
filterEnv = en.adsr(attack * 1.5, 1.5, 0.3, release, gate);
process = saws * envelope * gain * 0.4 : fi.resonlp(min(cutoff * (1 + amount * filterEnv), 18000), 1.5, 1);

effect = dm.zita_light;
