# SwagHumanizer
Humanizes audio with slow random pitch drift. The DSP is written in Faust (`SwagHumanizer.dsp`).

- **Drift**: how far the pitch wanders, in cents
- **Rate**: how quickly it wanders
- **Stereo**: 0% = left and right drift together, 100% = independently
- **LFO Speed / LFO Amount**: a sine LFO for each knob. The orange dot shows the value after the LFO
- **WET / DRY**: compare with the unprocessed signal, at the same latency
- **Waveform**: the last 4 seconds, output in orange over the original in cream

Drag knobs in any direction, up or right to increase. Shift is fine control, double click resets, and clicking a value lets you type it.

Building on Windows needs [Faust](https://github.com/grame-cncm/faust/releases) in `C:\Program Files\Faust` (or set `FAUST_PATH`).
