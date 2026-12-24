import("stdfaust.lib");

// Tape-style echo: the repeats get darker
time = hslider("[0]Time[unit:ms][style:knob]", 375, 20, 1500, 1) : si.smoo;
feedback = hslider("[1]Feedback[style:knob]", 0.45, 0, 0.95, 0.01) : si.smoo;
tone = hslider("[2]Tone[unit:Hz][scale:log][style:knob]", 3500, 500, 16000, 1) : si.smoo;
mix = hslider("[3]Mix[style:knob]", 0.35, 0, 1, 0.01) : si.smoo;

echo(x) = x * (1 - mix) + wet * mix
with {
  samples = time * ma.SR / 1000;
  wet = x : (+ : de.fdelay(ma.SR * 2, samples) : fi.lowpass(1, tone)) ~ *(feedback);
};

process = par(i, 2, echo);
