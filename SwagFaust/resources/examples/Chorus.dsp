import("stdfaust.lib");

// A delay line that moves in opposite directions on the left and right
rate = hslider("[0]Rate[unit:Hz][style:knob]", 0.6, 0.05, 5, 0.01) : si.smoo;
depth = hslider("[1]Depth[unit:ms][style:knob]", 3, 0, 8, 0.01) : si.smoo;
mix = hslider("[2]Mix[style:knob]", 0.5, 0, 1, 0.01) : si.smoo;

chorus(phase, x) = x * (1 - mix) + wet * mix
with {
  ms = 12 + depth * os.oscp(rate, phase);
  wet = x : de.fdelay4(8192, ms * ma.SR / 1000);
};

process = chorus(0), chorus(ma.PI);
