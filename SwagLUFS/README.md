# SwagLUFS
A loudness meter after EBU R128 and ITU-R BS.1770-4. The audio goes through unchanged: put it last on the master.

- **Integrated**: the loudness of everything since the reset, gated at -70 LUFS and 10 LU below the ungated level. Its colour and the line below it show how far it is from the target: green within 1 LU, orange or red when louder, blue when quieter
- **Short-term / Momentary**: 3 s and 400 ms windows, also as bars and in the history (last 60 s)
- **Loudness range (LRA)**: 10th to 95th percentile of the short-term loudness (EBU Tech 3342)
- **True peak max**: 4x oversampled with the BS.1770-4 filter. Red above -1 dBTP
- **Target**: only changes the colours and the lines, not the measurement
- **Reset on play**: starts a new measurement each time the host starts playing. **Reset** does it at any time

Mono input counts as one channel (3 dB quieter than the same signal on both channels), as in BS.1770.

## How it works
- `SwagLUFS.dsp` (Faust): K-weighting, designed for the sample rate, and the true-peak filter, for each sample. `faust` compiles it to C++ (`build-win/faust/LUFSDSP.hpp`) when it changes, so the plug-in doesn't need libfaust
- `LoudnessMeter.h`: 100 ms steps, the windows, the gating and LRA with 0.01 LU histograms. No allocation on the audio thread
- `SwagLUFSUI.h`: the display

## Building
Windows x64. Needs Faust in `C:\Program Files\Faust` (or set `FAUST_PATH`). Open `SwagLUFS.sln`, or:

```bash
MSBuild SwagLUFS.sln -t:SwagLUFS-vst3 -p:Configuration=Release -p:Platform=x64
```

The VST3 is copied to `C:\Program Files\Common Files\VST3`, which FL Studio scans.

`tests/run.sh` (Git Bash) checks the meter against the EBU Tech 3341 and 3342 test signals at 44.1, 48 and 96 kHz.
