import("stdfaust.lib");

// Stereo compressor with a meter for the gain reduction
ratio = hslider("[0]Ratio[style:knob]", 4, 1, 20, 0.1);
threshold = hslider("[1]Threshold[unit:dB][style:knob]", -20, -60, 0, 0.1);
attack = hslider("[2]Attack[unit:ms][scale:log][style:knob]", 10, 0.1, 100, 0.1) / 1000;
release = hslider("[3]Release[unit:ms][scale:log][style:knob]", 120, 10, 1000, 1) / 1000;
makeup = hslider("[4]Makeup[unit:dB][style:knob]", 0, 0, 24, 0.1) : ba.db2linear : si.smoo;

reduction = co.compression_gain_mono(ratio, threshold, attack, release);
meter = ba.linear2db : *(-1) : hbargraph("[5]Reduction[unit:dB]", 0, 24);

process(l, r) = l * gain, r * gain
with {
  g = reduction(max(abs(l), abs(r)));
  gain = attach(g, meter(g)) * makeup;
};
