# SwagHumanizer
Humanizes audio with slow random pitch drift. The DSP is written in Faust (`SwagHumanizer.dsp`).

- **Drift**: how far the pitch wanders, in cents
- **Rate**: how quickly it wanders
- **Stereo**: 0% = left and right drift together, 100% = independently
- **LFO Speed / LFO Amount**: a sine LFO for each knob. The orange dot shows the value after the LFO
- **WET / DRY**: compare with the unprocessed signal, at the same latency. The large switch bypasses everything, and the small ones bypass their own panel
- **Jitter**: moves the timing randomly, earlier and later. Off while Depth is 0
  - **Center**: the lookahead, which limits how much earlier the sound can get. It adds latency
  - **Depth / Rate**: how far and how often the timing moves. Depth has no effect above Center
  - **SMOOTH / STEPPED**: tape-like wow and flutter, or jumps without pitch changes
  - **L / R / LINKED**: independent or identical jitter on the left and right
- **Tubes**: analog-style saturation, before the noise. Off while Drive is 0
  - **Drive**: from barely audible warmth to crunch. The volume stays about the same
  - **Tone**: darker to the left, brighter to the right
  - **Sag**: loud hits pull the level down, and it takes a moment to recover
  - **Wear**: how much the tubes wander, separately on the left and right
  - **Mix**: blends in the sound without saturation
  - **TRIODE / PUSH-PULL**: warm and lopsided (even harmonics), or firmer and more aggressive (odd harmonics)
- **Noise**: background noise that gets louder and quieter with the sound
  - **Level**: the loudest it gets, when the sound peaks at -12 dB or above. Off at the minimum
  - **Fade**: how long it takes to fall by 60 dB when the sound stops
  - **Width**: from mono to unrelated noise on the left and right
  - **WHITE / PINK / BROWN**: matched to sound equally loud
- **Dropouts**: damaged tape that briefly loses treble and volume, separately on the left and right. Off while Depth is 0
  - **Rate / Depth / Length**: how often, how far and how long, on average
- **Crackle**: vinyl ticks and pops that fade out with the sound. Off while Level is at the minimum
  - **Level / Density**: how loud the loudest ticks are, and how many per second
  - **Pops**: the level of the less frequent, lower pops
- **Spring**: a vintage spring reverb. Off while Mix is 0
  - **Mix**: adds reverb up to 50%, then fades out the direct sound
  - **Decay / Tone**: how long it rings, and how dark it is
- **Oscilloscope**: the output in orange over the original in cream. The original stands still, and the output slides as the pitch drifts

Drag knobs in any direction, up or right to increase. Shift is fine control, double click resets, and clicking a value lets you type it.

Building on Windows needs [Faust](https://github.com/grame-cncm/faust/releases) in `C:\Program Files\Faust` (or set `FAUST_PATH`).
