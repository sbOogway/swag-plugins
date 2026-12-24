import("stdfaust.lib");

// Code without inputs makes sound of its own. The input is not used
frequency = hslider("[0]Frequency[unit:Hz][scale:log][style:knob]", 440, 20, 20000, 0.1) : si.smoo;
level = hslider("[1]Level[unit:dB][style:knob]", -18, -60, 0, 0.1) : ba.db2linear : si.smoo;
shape = nentry("[2]Shape[style:menu{'Sine':0;'Saw':1;'Square':2;'Noise':3}]", 0, 0, 3, 1);

tone = os.osc(frequency), os.sawtooth(frequency), os.square(frequency), no.noise : ba.selectn(4, shape);
process = tone * level <: _, _;
