import("stdfaust.lib");

// Soft clipping, with the level matched to the drive
drive = hslider("[0]Drive[unit:dB][style:knob]", 12, 0, 40, 0.1) : ba.db2linear : si.smoo;
bias = hslider("[1]Bias[style:knob]", 0, 0, 0.5, 0.01) : si.smoo;
tone = hslider("[2]Tone[unit:Hz][scale:log][style:knob]", 8000, 500, 18000, 1) : si.smoo;
level = hslider("[3]Level[unit:dB][style:knob]", 0, -24, 12, 0.1) : ba.db2linear : si.smoo;

shape(x) = ma.tanh(x * drive + bias) - ma.tanh(bias);

process = par(i, 2, shape : /(sqrt(drive)) : fi.dcblocker : fi.lowpass(2, tone) : *(level));
