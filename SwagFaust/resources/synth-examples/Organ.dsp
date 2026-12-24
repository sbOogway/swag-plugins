declare options "[nvoices:10]";
import("stdfaust.lib");

// Drawbars: sine waves at the harmonics of the note, with a rotating speaker after all the voices
freq = hslider("freq", 440, 20, 20000, 0.01);
gain = hslider("gain", 0.5, 0, 1, 0.01);
gate = button("gate");

bar(i, harmonic, init) = os.osc(freq * harmonic) * hslider("[%i]Bar %harmonic[style:knob]", init, 0, 1, 0.01);
bars = bar(0, 0.5, 0.8) + bar(1, 1, 1) + bar(2, 2, 0.6) + bar(3, 3, 0.4) + bar(4, 4, 0.3) + bar(5, 6, 0.1);
process = bars * en.asr(0.005, 1, 0.02, gate) * gain * 0.15;

speed = hslider("[6]Rotor speed[unit:Hz][style:knob]", 5, 0.5, 8, 0.01);
rotor = os.osc(speed);
effect = _ <: *(0.7 + 0.3 * rotor), *(0.7 - 0.3 * rotor);
