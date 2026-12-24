# Swag plug-ins

Audio plug-ins made with [iPlug2](https://github.com/iPlug2/iPlug2) and [Faust](https://faust.grame.fr), for Windows (VST3), and tried in FL Studio.

| Plug-in | |
|---|---|
| [SwagFaust](SwagFaust) | An effect and a synth that you program in Faust while they run, with a native code editor |
| [SwagHumanizer](SwagHumanizer) | Pitch drift, timing jitter, saturation, noise, dropouts, crackle and spring reverb, connected with patch cables |
| [SwagLUFS](SwagLUFS) | A loudness meter: integrated, short-term and momentary LUFS, loudness range and true peak (EBU R128) |

## Building

Windows x64 with Visual Studio 2022, and [Faust](https://github.com/grame-cncm/faust/releases) installed in `C:\Program Files\Faust`.

```bash
git clone --recursive https://github.com/sbOogway/swag-plugins.git
cd swag-plugins/iPlug2/Dependencies/IPlug
./download-iplug-sdks.sh      # in Git Bash: the VST3 and other plug-in SDKs
```

Then open a plug-in's `.sln` (e.g. `SwagLUFS/SwagLUFS.sln`) and build the `-vst3` project in Release. The VST3 is copied to `C:\Program Files\Common Files\VST3`, which FL Studio scans. See each plug-in's README for more.

`iPlug2` is a submodule, at the iPlug2 commit the plug-ins were built with.
