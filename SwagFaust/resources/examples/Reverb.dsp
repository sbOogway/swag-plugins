import("stdfaust.lib");

// Zita reverb, from the Faust libraries
decay = hslider("[0]Decay[unit:s][style:knob]", 3, 0.2, 12, 0.1);
damping = hslider("[1]Damping[unit:Hz][scale:log][style:knob]", 6000, 1500, 20000, 1);
predelay = hslider("[2]Pre-delay[unit:ms][style:knob]", 20, 0, 100, 1);
mix = hslider("[3]Mix[style:knob]", 0.3, 0, 1, 0.01) : si.smoo;

reverb = re.zita_rev1_stereo(predelay, 200, damping, decay, decay * 0.7, 192000);

process = _,_ <: (*(1 - mix), *(1 - mix)), (reverb : *(mix), *(mix)) :> _,_;
