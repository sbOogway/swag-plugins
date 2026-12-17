# SwagHumanizer
Humanizes audio with slow random pitch drift. The DSP is written in Faust (`SwagHumanizer.dsp`), and the cables between the effects are in `PatchRouter.h`.

- **Drift**: how far the pitch wanders, in cents
- **Rate**: how quickly it wanders
- **Stereo**: 0% = left and right drift together, 100% = independently
- **LFO Speed / LFO Amount**: a sine LFO for each knob. The orange dot shows the value after the LFO
- **WET / DRY**: compare with the unprocessed signal, at the same latency. The large switch bypasses everything, and the small ones bypass their own panel
- **SOLO**: bypasses all the panels that aren't soloed. A panel that is set to DRY stays dry. The cables stay as they are
- **Jitter**: moves the timing randomly, earlier and later. Off while Depth is 0
  - **Center**: the lookahead, which limits how much earlier the sound can get. It adds latency
  - **Depth / Rate**: how far and how often the timing moves. Depth has no effect above Center
  - **SMOOTH / STEPPED**: tape-like wow and flutter, or jumps without pitch changes
  - **L / R / LINKED**: independent or identical jitter on the left and right
- **Saturator**: analog-style saturation, before the noise. Off while Drive is 0. The parameters are called Tube in the host
  - **Drive**: from barely audible warmth to crunch. The volume stays about the same
  - **Tone**: darker to the left, brighter to the right
  - **Sag**: loud hits pull the level down, and it takes a moment to recover. On the transformer it's how much magnetism lingers, so loud bass smears into what follows
  - **Wear**: how much the tubes, or the magnetism of the others, wander, separately on the left and right. Worn tape also loses treble unevenly
  - **Mix**: blends in the sound without saturation
  - **TRIODE / PUSH-PULL**: warm and lopsided (even harmonics), or firmer and more aggressive (odd harmonics)
  - **TAPE**: a cassette. Treble softens first, loud sounds are compressed, and Drive brings in a fuller low end and darker highs
  - **TRANSFORMER**: thickens the bass, while mids and highs stay cleaner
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
- **Cables**: the order of the effects. Drag a cable from a jack to another. Every panel has an IN and an OUT jack, and the plug-in's own INPUT and OUTPUT are on the body
  - **Split**: drag more than one cable from the same output. Where cables meet, the average of them is used, so the volume stays about the same
  - **Unplug**: drag the end of a cable away, or double click a jack to unplug everything from it. **RESET CABLES** puts all the effects in a row again
  - There is no feedback: a cable that would make a loop replaces the ones that cause it. They fade while you drag
  - Effects that aren't connected from INPUT to OUTPUT are silent. Their cables are faded
  - Parallel effects are lined up in time. The latency is the same for every patch
- **Oscilloscope**: the output in orange over the original in cream. The original stands still, and the output slides as the pitch drifts

Drag knobs in any direction, up or right to increase. Shift is fine control, double click resets, and clicking a value lets you type it.

Building on Windows needs [Faust](https://github.com/grame-cncm/faust/releases) in `C:\Program Files\Faust` (or set `FAUST_PATH`).
