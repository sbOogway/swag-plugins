#include "FaustEngine.h"

#include <algorithm>
#include <cstring>
#include <regex>

namespace
{
  constexpr int kNumChannels = 2;
  constexpr int kDefaultVoices = 8;
  constexpr int kMaxVoices = 64;

  /** The widgets that the notes play, in Faust's convention for polyphonic code */
  bool IsVoiceControl(const char* label)
  {
    for (const char* name : {"freq", "key", "gain", "vel", "velocity", "gate"})
    {
      if (!strcmp(label, name))
        return true;
    }

    return false;
  }

  struct SoundfileFinder : UI
  {
    bool found = false;
    void openTabBox(const char*) override {}
    void openHorizontalBox(const char*) override {}
    void openVerticalBox(const char*) override {}
    void closeBox() override {}
    void addButton(const char*, FAUSTFLOAT*) override {}
    void addCheckButton(const char*, FAUSTFLOAT*) override {}
    void addVerticalSlider(const char*, FAUSTFLOAT*, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT) override {}
    void addHorizontalSlider(const char*, FAUSTFLOAT*, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT) override {}
    void addNumEntry(const char*, FAUSTFLOAT*, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT) override {}
    void addHorizontalBargraph(const char*, FAUSTFLOAT*, FAUSTFLOAT, FAUSTFLOAT) override {}
    void addVerticalBargraph(const char*, FAUSTFLOAT*, FAUSTFLOAT, FAUSTFLOAT) override {}
    void addSoundfile(const char*, const char*, Soundfile**) override { found = true; }
    void declare(FAUSTFLOAT*, const char*, const char*) override {}
  };

  /** Collects the zones of the controls (not the bargraphs) that aren't played by the notes, in the order they are declared */
  struct ControlCollector : UI
  {
    std::vector<FAUSTFLOAT*> zones;
    void openTabBox(const char*) override {}
    void openHorizontalBox(const char*) override {}
    void openVerticalBox(const char*) override {}
    void closeBox() override {}
    void addButton(const char* label, FAUSTFLOAT* zone) override { Add(label, zone); }
    void addCheckButton(const char* label, FAUSTFLOAT* zone) override { Add(label, zone); }
    void addVerticalSlider(const char* label, FAUSTFLOAT* zone, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT) override { Add(label, zone); }
    void addHorizontalSlider(const char* label, FAUSTFLOAT* zone, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT) override { Add(label, zone); }
    void addNumEntry(const char* label, FAUSTFLOAT* zone, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT) override { Add(label, zone); }
    void addHorizontalBargraph(const char*, FAUSTFLOAT*, FAUSTFLOAT, FAUSTFLOAT) override {}
    void addVerticalBargraph(const char*, FAUSTFLOAT*, FAUSTFLOAT, FAUSTFLOAT) override {}
    void addSoundfile(const char*, const char*, Soundfile**) override {}
    void declare(FAUSTFLOAT*, const char*, const char*) override {}

    void Add(const char* label, FAUSTFLOAT* zone)
    {
      if (!IsVoiceControl(label))
        zones.push_back(zone);
    }
  };

  /** Passes a UI on, with all the top level boxes merged into one, so that it is like the UI of a single DSP.
   * For the voices, it leaves out the controls that the notes play, and the boxes and the panic button that Faust adds around them */
  class MergedUI : public UI
  {
  public:
    /** @param label The label of the box, or nullptr to keep the one of the first box */
    MergedUI(UI* pUI, const char* label, bool voices) : mUI(pUI), mLabel(label), mVoices(voices) {}

    /** Closes the box, if one was opened */
    void Finish()
    {
      if (mOpen)
        mUI->closeBox();
      mOpen = false;
    }

    void openTabBox(const char* label) override { Open(label, [this](const char* l) { mUI->openTabBox(l); }); }
    void openHorizontalBox(const char* label) override { Open(label, [this](const char* l) { mUI->openHorizontalBox(l); }); }
    void openVerticalBox(const char* label) override { Open(label, [this](const char* l) { mUI->openVerticalBox(l); }); }

    void closeBox() override
    {
      const EBox box = mStack.back();
      mStack.pop_back();

      if (box == EBox::Passed)
        mUI->closeBox();
    }

    void addButton(const char* label, FAUSTFLOAT* zone) override
    {
      if (Pass(label))
        mUI->addButton(label, zone);
    }

    void addCheckButton(const char* label, FAUSTFLOAT* zone) override
    {
      if (Pass(label))
        mUI->addCheckButton(label, zone);
    }

    void addVerticalSlider(const char* label, FAUSTFLOAT* zone, FAUSTFLOAT init, FAUSTFLOAT min, FAUSTFLOAT max, FAUSTFLOAT step) override
    {
      if (Pass(label))
        mUI->addVerticalSlider(label, zone, init, min, max, step);
    }

    void addHorizontalSlider(const char* label, FAUSTFLOAT* zone, FAUSTFLOAT init, FAUSTFLOAT min, FAUSTFLOAT max, FAUSTFLOAT step) override
    {
      if (Pass(label))
        mUI->addHorizontalSlider(label, zone, init, min, max, step);
    }

    void addNumEntry(const char* label, FAUSTFLOAT* zone, FAUSTFLOAT init, FAUSTFLOAT min, FAUSTFLOAT max, FAUSTFLOAT step) override
    {
      if (Pass(label))
        mUI->addNumEntry(label, zone, init, min, max, step);
    }

    void addHorizontalBargraph(const char* label, FAUSTFLOAT* zone, FAUSTFLOAT min, FAUSTFLOAT max) override
    {
      if (Pass(label, false))
        mUI->addHorizontalBargraph(label, zone, min, max);
    }

    void addVerticalBargraph(const char* label, FAUSTFLOAT* zone, FAUSTFLOAT min, FAUSTFLOAT max) override
    {
      if (Pass(label, false))
        mUI->addVerticalBargraph(label, zone, min, max);
    }

    void addSoundfile(const char* label, const char* filename, Soundfile** sfZone) override
    {
      if (Pass(label, false))
        mUI->addSoundfile(label, filename, sfZone);
    }

    void declare(FAUSTFLOAT* zone, const char* key, const char* value) override { mUI->declare(zone, key, value); }

  private:
    enum class EBox { Passed, Merged, Left };

    template <typename F>
    void Open(const char* label, F open)
    {
      const bool topLevel = std::none_of(mStack.begin(), mStack.end(), [](EBox b) { return b != EBox::Left; });

      if (!topLevel)
      {
        open(label);
        mStack.push_back(EBox::Passed);
      }
      else if (mVoices && (!strcmp(label, "Polyphonic") || !strcmp(label, "Voices")))
      {
        mStack.push_back(EBox::Left);
      }
      else
      {
        OpenOnce(label);
        mStack.push_back(EBox::Merged);
      }
    }

    void OpenOnce(const char* label)
    {
      if (!mOpen)
        mUI->openVerticalBox(mLabel ? mLabel : label);
      mOpen = true;
    }

    bool Pass(const char* label, bool control = true)
    {
      const bool topLevel = std::none_of(mStack.begin(), mStack.end(), [](EBox b) { return b != EBox::Left; });

      if (mVoices && control && (IsVoiceControl(label) || (topLevel && !strcmp(label, "Panic"))))
        return false;

      if (topLevel)
        OpenOnce("0x00");

      return true;
    }

    UI* mUI;
    const char* mLabel;
    bool mVoices;
    bool mOpen = false;
    std::vector<EBox> mStack;
  };

  /** Leaves out the options, so that IPlugFaust doesn't make the voices polyphonic a second time */
  struct MetaWithoutOptions : Meta
  {
    Meta* pMeta = nullptr;
    void declare(const char* key, const char* value) override
    {
      if (strcmp(key, "options"))
        pMeta->declare(key, value);
    }
  };

  /** Polyphonic voices, played by MIDI notes, and an optional effect after them. It has no inputs and two outputs */
  class SynthDSP final : public ::dsp
  {
  public:
    /** Takes ownership of the voice and the effect, which may be nullptr */
    SynthDSP(::dsp* pVoice, int nVoices, ::dsp* pEffect)
    : mPoly(new mydsp_poly(pVoice, nVoices, true /* control */, true /* group */))
    , mEffect(pEffect)
    {
      // The controls of the UI are the ones of a proxy, which Faust only copies to the voices on GUI::updateAllGuis(): that goes through every
      // Faust UI in the process, and isn't for the audio thread. So this copies them. Widgets are declared in the same order in every voice
      if (nVoices > 1 && mPoly->fVoiceGroup)
      {
        ControlCollector proxy;
        mPoly->fVoiceGroup->buildUserInterface(&proxy);

        for (const auto& zone : proxy.zones)
          mControls.push_back({zone, {}});

        for (dsp_voice* pV : mPoly->fVoiceTable)
        {
          ControlCollector voice;
          pV->buildUserInterface(&voice);

          for (size_t i = 0; i < voice.zones.size() && i < mControls.size(); i++)
            mControls[i].voices.push_back(voice.zones[i]);
        }
      }

      for (auto& buffer : mMix)
        buffer.resize(kBlockSize);
    }

    ~SynthDSP() override
    {
      delete mEffect;
      delete mPoly;
    }

    int getNumInputs() override { return 0; }
    int getNumOutputs() override { return kNumChannels; }

    void buildUserInterface(UI* pUI) override
    {
      // The MIDI UI has to get them as they are: that's how the voices find it
      if (dynamic_cast<midi_interface*>(pUI))
      {
        mPoly->buildUserInterface(pUI);
        if (mEffect)
          mEffect->buildUserInterface(pUI);
        return;
      }

      if (mEffect)
        pUI->openVerticalBox("0x00");

      MergedUI voices(pUI, mEffect ? "Synth" : nullptr, true);
      mPoly->buildUserInterface(&voices);
      voices.Finish();

      if (mEffect)
      {
        MergedUI effect(pUI, "Effect", false);
        mEffect->buildUserInterface(&effect);
        effect.Finish();
        pUI->closeBox();
      }
    }

    int getSampleRate() override { return mPoly->getSampleRate(); }

    void init(int sampleRate) override
    {
      mPoly->init(sampleRate);
      if (mEffect)
        mEffect->init(sampleRate);
    }

    void instanceInit(int sampleRate) override
    {
      mPoly->instanceInit(sampleRate);
      if (mEffect)
        mEffect->instanceInit(sampleRate);
    }

    void instanceConstants(int sampleRate) override
    {
      mPoly->instanceConstants(sampleRate);
      if (mEffect)
        mEffect->instanceConstants(sampleRate);
    }

    void instanceResetUserInterface() override
    {
      mPoly->instanceResetUserInterface();
      if (mEffect)
        mEffect->instanceResetUserInterface();
    }

    void instanceClear() override
    {
      mPoly->instanceClear();
      if (mEffect)
        mEffect->instanceClear();
    }

    ::dsp* clone() override { return nullptr; } // not used

    void metadata(Meta* pMeta) override
    {
      MetaWithoutOptions meta;
      meta.pMeta = pMeta;
      mPoly->metadata(&meta);
    }

    void compute(int count, FAUSTFLOAT** inputs, FAUSTFLOAT** outputs) override
    {
      for (auto& control : mControls)
      {
        const FAUSTFLOAT value = *control.proxy;
        for (FAUSTFLOAT* pZone : control.voices)
          *pZone = value;
      }

      for (int pos = 0; pos < count; pos += kBlockSize)
      {
        const int n = std::min(kBlockSize, count - pos);
        FAUSTFLOAT* outs[kNumChannels] = {outputs[0] + pos, outputs[1] + pos};

        if (!mEffect)
        {
          mPoly->compute(n, nullptr, outs);
          continue;
        }

        FAUSTFLOAT* mix[kNumChannels] = {mMix[0].data(), mMix[1].data()};
        mPoly->compute(n, nullptr, mix);
        mEffect->compute(n, mix, outs);
      }
    }

  private:
    static constexpr int kBlockSize = 512;

    struct Control
    {
      FAUSTFLOAT* proxy;
      std::vector<FAUSTFLOAT*> voices;
    };

    mydsp_poly* mPoly;
    ::dsp* mEffect;
    std::vector<Control> mControls;
    std::vector<FAUSTFLOAT> mMix[kNumChannels];
  };

  void Fail(faustjit::Result& result, const std::string& error)
  {
    delete result.pDSP;
    result.pDSP = nullptr;
    result.error = error;
  }

  /** Compile a definition, and fit it to two channels: mono code runs on both, or gets both mixed
   * @param minInputs, maxInputs The number of inputs it can have */
  faustjit::Result CompileStereo(const std::string& source, const std::vector<std::string>& importDirs, const std::string& name,
                                 int minInputs, int maxInputs, const std::string& channelError)
  {
    auto result = faustjit::Compile(source, importDirs, name);

    if (!result.pDSP)
      return result;

    const int nInputs = result.pDSP->getNumInputs();
    const int nOutputs = result.pDSP->getNumOutputs();

    if (nInputs < minInputs || nInputs > maxInputs || nOutputs < 1 || nOutputs > kNumChannels)
    {
      Fail(result, name + " has " + std::to_string(nInputs) + " input" + (nInputs == 1 ? "" : "s") + " and " + std::to_string(nOutputs) +
                   " output" + (nOutputs == 1 ? "" : "s") + ". " + channelError);
      return result;
    }

    SoundfileFinder finder;
    result.pDSP->buildUserInterface(&finder);

    if (finder.found)
    {
      Fail(result, "soundfile isn't supported in this plug-in");
      return result;
    }

    std::string adapter;

    if (nInputs == 1 && nOutputs == 1)
      adapter = name + ", " + name;
    else if (nOutputs == 1)
      adapter = name + " <: _, _";
    else if (nInputs == 1)
      adapter = "_, _ :> *(0.5) : " + name;

    if (adapter.empty())
      return result;

    // The sliders in both copies are the same ones to Faust, so they are shared
    auto stereo = faustjit::Compile(source + "\nswagFaustStereo = " + adapter + ";\n", importDirs, "swagFaustStereo");
    stereo.milliseconds += result.milliseconds;
    delete result.pDSP;
    return stereo;
  }

  faustjit::Result CompileEffect(const std::string& source, const std::vector<std::string>& importDirs)
  {
    return CompileStereo(source, importDirs, "process", 0, kNumChannels, "An effect can have up to 2 inputs, and 1 or 2 outputs");
  }

  FaustEngine::Compiled CompileSynth(const std::string& source, const std::vector<std::string>& importDirs)
  {
    FaustEngine::Compiled compiled;
    compiled.result = CompileStereo(source, importDirs, "process", 0, 0,
                                    "In a synth, process is one voice: it has no inputs, and 1 or 2 outputs. Put what processes all the voices in effect");

    if (!compiled.result.pDSP)
      return compiled;

    bool midi = false, midiSync = false;
    int nVoices = 0;
    MidiMeta::analyse(compiled.result.pDSP, midi, midiSync, nVoices);
    compiled.nVoices = nVoices > 0 ? std::min(nVoices, kMaxVoices) : kDefaultVoices;

    // An effect after the voices is optional, so it is only compiled if it is defined
    static const std::regex hasEffect(R"((^|\n)[ \t]*effect[ \t]*=)");

    if (std::regex_search(source, hasEffect))
    {
      auto effect = CompileStereo(source, importDirs, "effect", 1, kNumChannels, "The effect on the voices has 1 or 2 inputs, and 1 or 2 outputs");
      compiled.result.milliseconds += effect.milliseconds;
      compiled.pEffect = effect.pDSP;

      if (!effect.pDSP)
      {
        Fail(compiled.result, effect.error);
        compiled.result.errorLine = effect.errorLine;
      }
    }

    return compiled;
  }
}

FaustEngine::FaustEngine(bool synth)
: IPlugFaust(synth ? "SwagFaust Synth" : "SwagFaust")
, mSynth(synth)
{
}

FaustEngine::~FaustEngine()
{
  if (mThread.joinable())
    mThread.join();

  mThreadResult.Delete();
}

FaustEngine::Compiled FaustEngine::CompileFor(bool synth, const std::string& source, const std::vector<std::string>& importDirs)
{
  if (synth)
    return CompileSynth(source, importDirs);

  Compiled compiled;
  compiled.result = CompileEffect(source, importDirs);
  return compiled;
}

void FaustEngine::Compiled::Delete()
{
  delete result.pDSP;
  delete pEffect;
  result.pDSP = pEffect = nullptr;
}

FaustEngine::Status FaustEngine::Use(Compiled&& compiled, const std::string& source)
{
  faustjit::Result& result = compiled.result;
  Status status {result.pDSP != nullptr, result.error, result.errorLine, result.milliseconds};

  if (result.pDSP)
  {
    faustjit::ScopedFloatEnv floatEnv;

    // Faust's polyphony registers objects in a list of its own that isn't thread safe, so it is made here on the main thread
    ::dsp* pDSP = mSynth ? new SynthDSP(result.pDSP, compiled.nVoices, compiled.pEffect) : result.pDSP;
    result.pDSP = compiled.pEffect = nullptr;
    SetDSP(pDSP); // takes ownership
    mRunningSource = source;
  }

  return status;
}

FaustEngine::Status FaustEngine::CompileNow(const std::string& source)
{
  // What is being compiled in the background is out of date now
  if (mThread.joinable())
  {
    mThread.join();
    mThreadResult.Delete();
  }

  mHasNext = false;
  return Use(CompileFor(mSynth, source, mImportDirs), source);
}

void FaustEngine::CompileInBackground(const std::string& source)
{
  if (mThread.joinable())
  {
    mNextSource = source;
    mHasNext = true;
    return;
  }

  mThreadSource = source;
  mThreadDone = false;
  mThread = std::thread([this, dirs = mImportDirs, synth = mSynth]() {
    mThreadResult = CompileFor(synth, mThreadSource, dirs);
    mThreadDone = true;
  });
}

bool FaustEngine::Poll(Status& status)
{
  if (!mThread.joinable() || !mThreadDone)
    return false;

  mThread.join();
  Compiled result = mThreadResult;
  mThreadResult = {};

  if (mHasNext)
  {
    result.Delete();
    mHasNext = false;
    CompileInBackground(mNextSource);
    return false;
  }

  status = Use(std::move(result), mThreadSource);
  return true;
}
