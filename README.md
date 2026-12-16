# SwagHumanizer
Humanizes audio with slow random pitch drift. The DSP is written in Faust (`SwagHumanizer.dsp`).

- **Drift**: how far the pitch wanders, in cents
- **Rate**: how quickly it wanders
- **Stereo**: 0% = left and right drift together, 100% = independently

Building on Windows needs [Faust](https://github.com/grame-cncm/faust/releases) in `C:\Program Files\Faust` (or set `FAUST_PATH`).
