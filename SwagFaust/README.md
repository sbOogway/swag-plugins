# SwagFaust
A stereo effect and a synth that you write in [Faust](https://faust.grame.fr) while they are running. The code is compiled to machine code, and its sliders become controls and parameters.

- **SwagFaust** is an effect: it goes in a mixer slot
- **SwagFaust Synth** is an instrument (a generator in FL Studio): notes play it

- **Compile**: Ctrl+Enter. If the code has an error, it is shown at its line and the last version that worked keeps playing
- **Channels**: in the effect, `process` can have up to 2 inputs and 1 or 2 outputs. Mono code runs on the left and right separately. Code without inputs makes sound of its own
- **Parameters**: the first 64 sliders, buttons and menus can be automated, in the order they have in the code. Adding or moving some changes which one existing automation controls
- **Saving**: the code and the controls are saved in the project, and in FL Studio presets. **Save** and **Open** use .dsp files, in `Documents\SwagFaust` at first. Libraries (.lib) in that folder can be imported
- **Examples**: they are FL Studio presets, in the plug-in's preset menu and in the browser under Plugin presets. `scripts/make-fl-presets.sh` makes them from `resources/examples` and `resources/synth-examples`
- **Limits**: no `soundfile`, and no functions from C (`ffunction`) that Faust doesn't know. Compiling can click, because the new version starts from silence

## Synth

`process` is one voice, with no inputs. Every note plays its own copy, and sets the sliders named `freq` (Hz), `gain` (from the velocity, 0 to 1) and `gate` (1 while the key is down). Those three are played by the notes, so they aren't controls.

```faust
declare options "[nvoices:8]";   // how many notes can play at once: 8 if it isn't declared, 1 for a mono synth
import("stdfaust.lib");
freq = hslider("freq", 440, 20, 20000, 0.01);
gain = hslider("gain", 0.5, 0, 1, 0.01);
gate = button("gate");
process = os.sawtooth(freq) * gain * en.adsr(0.01, 0.2, 0.7, 0.3, gate);
effect = dm.zita_light;          // optional: plays once, after all the voices
```

Other sliders are controls, and the same for every voice. `[midi:ctrl 74]` in a label lets a MIDI CC move it. Notes start exactly at their time in the block. Each voice uses CPU while it sounds, so the number of voices limits the cost.

## Editor

| Keys | |
|---|---|
| Ctrl+Enter | compile |
| Ctrl+Space | autocomplete, also after a prefix such as `fi.` |
| F12 or Ctrl+click | go to the definition, or show the documentation of a library function |
| Shift+Alt+Right / Left | select more or less, by expression |
| Ctrl+D | select the next occurrence too, to change them together |
| Ctrl+/ | comment or uncomment |
| Ctrl+F, F3 | find |

Pointing at a library function shows its documentation. Ctrl+S and the function keys go to the host.

## How it works

- `FaustCompiler`: compiles with the LLVM backend of `faust.dll`, through its C API
- `FaustEngine`: compiles in the background, and swaps the DSP of iPlug2's `IPlugFaust`. For the synth, it puts the voices in Faust's `mydsp_poly`, and the effect after them
- `CodeEditor`: [Scintilla](https://www.scintilla.org) in a child window. A hook gets the keys before the host does
- `SyntaxTree`: colours, folding and definitions from a [tree-sitter](https://tree-sitter.github.io) tree, with the [Faust grammar](https://github.com/khiner/tree-sitter-faust)
- `LibraryIndex`: reads the functions and their documentation from the Faust libraries

Scintilla 5.7.0, tree-sitter 0.27.3 and tree-sitter-faust 1.1.5 are in `third_party`, with their licenses.

The KBVerb example is [KBVerb](https://github.com/coreyker/KBVerb) by Corey Kereliuk (MIT), adapted to today's Faust libraries, with the prime numbers in the code instead of a C function, and a dry/wet mix.

## Building

Windows x64 only. It needs [Faust](https://github.com/grame-cncm/faust/releases) in `C:\Program Files\Faust` (or set `FAUST_PATH`). The VST3 includes the compiler and the libraries, so it runs without it.

`SwagFaustSynth-vst3.vcxproj` builds the synth from the same code, with `SWAG_FAUST_SYNTH` defined (see `config.h`). Its examples are in `resources/synth-examples`.

The presets are FL Studio's project format: the plug-in's state is in the records of FL's VST wrapper (event 213), laid out like the files FL Studio writes itself. `host_test` writes them, after the plug-in has compiled each example.

`tests/run.sh` (in Git Bash) builds and runs the tests. `host_test` loads the VST3s like a host that takes all the keys for itself. It plays notes on the synth, and checks every example.
