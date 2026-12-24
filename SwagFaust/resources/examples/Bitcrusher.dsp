import("stdfaust.lib");

// Lowers the sample rate and the number of bits
rate = hslider("[0]Rate[unit:Hz][scale:log][style:knob]", 8000, 200, 48000, 1);
bits = hslider("[1]Bits[style:knob]", 8, 1, 16, 0.1) : si.smoo;
mix = hslider("[2]Mix[style:knob]", 1, 0, 1, 0.01) : si.smoo;

steps = pow(2, bits - 1);

crush(x) = x * (1 - mix) + wet * mix
with {
  wet = x : ba.downSample(rate) : *(steps) : rint : /(steps);
};

process = par(i, 2, crush);
