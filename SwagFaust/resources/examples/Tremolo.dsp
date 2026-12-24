import("stdfaust.lib");

// Volume or panning, modulated by an oscillator
rate = hslider("[0]Rate[unit:Hz][style:knob]", 4, 0.1, 20, 0.01) : si.smoo;
depth = hslider("[1]Depth[style:knob]", 0.6, 0, 1, 0.01) : si.smoo;
mode = nentry("[2]Mode[style:radio{'Tremolo':0;'Auto-pan':1}]", 0, 0, 1, 1);

lfo(phase) = 1 - depth * (0.5 + 0.5 * os.oscp(rate, phase));

process = *(lfo(0)), *(lfo(mode * ma.PI));
