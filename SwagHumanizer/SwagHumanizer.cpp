#include "SwagHumanizer.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"

#include <random>

// The WET/DRY switches of the panels, which all depend on every SOLO button
static constexpr const char* kWetDryGroup = "WetDry";

SwagHumanizer::SwagHumanizer(const InstanceInfo& info)
: iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets))
, mSeed(static_cast<int>(std::random_device{}() >> 1) | 1)
{
  // Every module has the same widgets, so each of them is linked to the same parameters
  for (IPlugFaust* pModule : mModules)
  {
    pModule->SetMaxChannelCount(2, 2);
    pModule->Init();
    pModule->CreateIPlugParameters(this, 0, kPatch);
  }

  const char* patchNames[Patch::kNumNodes] = {"Cables to Drift", "Cables to Jitter", "Cables to Tubes", "Cables to Noise", "Cables to Crackle", "Cables to Dropouts", "Cables to Output"};

  for (int dst = 0; dst < Patch::kNumNodes; dst++)
    GetParam(kPatch + dst)->InitInt(patchNames[dst], Patch::Default().sources[dst], 0, Patch::kMaxMask, "", IParam::kFlagCannotAutomate);

  const char* soloNames[kNumModules] = {"Drift Solo", "Jitter Solo", "Tube Solo", "Noise Solo", "Crackle Solo", "Dropout Solo"};

  for (int module = 0; module < kNumModules; module++)
    GetParam(kSolo + module)->InitBool(soloNames[module], false);

  GetParam(kNoiseLevel)->SetDisplayText(kNoiseOff, "Off");
  GetParam(kTubeDrive)->SetDisplayText(0., "Off");
  GetParam(kDropoutDepth)->SetDisplayText(0., "Off");
  GetParam(kCrackleLevel)->SetDisplayText(kCrackleOff, "Off");
  GetParam(kSpringMix)->SetDisplayText(0., "Off");

#if IPLUG_EDITOR // http://bit.ly/2S64BDd
  mMakeGraphicsFunc = [&]() {
    return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT));
  };
  
  mLayoutFunc = [&](IGraphics* pGraphics) {
    pGraphics->AttachCornerResizer(EUIResizerMode::Scale, false);
    pGraphics->LoadFont(FONT_PRINT, ROBOTO_FN);

    // A Windows font, with a fallback for systems that don't have it
    if (!pGraphics->LoadFont(FONT_LOGO, "Arial Black", ETextStyle::Normal))
      pGraphics->LoadFont(FONT_LOGO, ROBOTO_FN);

    const IRECT bounds = pGraphics->GetBounds();
    const IRECT faceplate(20.f, 88.f, 1020.f, 330.f);
    const IRECT jitterPlate(20.f, 340.f, 562.f, 450.f);
    const IRECT noisePlate(572.f, 340.f, 1020.f, 450.f);
    const IRECT tubePlate(20.f, 460.f, 1020.f, 570.f);
    const IRECT bottomRow(20.f, 580.f, 1020.f, 690.f);
    const IRECT dropoutPlate = bottomRow.GetFromLeft(333.f);
    const IRECT cracklePlate = bottomRow.GetFromRight(333.f);
    //const IRECT springPlate = bottomRow.GetFromRight(326.f);
    pGraphics->AttachControl(new WalkmanChassis(bounds, faceplate, {{jitterPlate, "JITTER"}, {noisePlate, "NOISE"}, {tubePlate, "SATURATOR", 15.f},
                                                                    {dropoutPlate, "DROPOUTS", 15.f}, {cracklePlate, "CRACKLE", 15.f},
      //{springPlate, "SPRING", 15.f}
      }));
    pGraphics->AttachControl(new WetDrySwitch(IRECT(888.f, 14.f, 1012.f, 72.f), kDry, IText(17.f, kColorSilver.WithOpacity(0.45f), FONT_LOGO), kColorOrange, kColorCream));
    pGraphics->AttachControl(new Oscilloscope(IRECT(20.f, 700.f, 1020.f, 794.f)), kCtrlTagScope);

    auto attachKnob = [&](int column, const char* label, int paramIdx, int speedParamIdx, int amountParamIdx, int liveTag) {
      const IRECT cell = faceplate.GetGridCell(column, 1, 3).GetPadded(-8.f);
      const IRECT lfoCell = cell.GetFromBottom(86.f).GetMidHPadded(88.f);
      auto* pKnob = new WalkmanKnob(cell.GetReducedFromBottom(88.f).GetMidHPadded(75.f), paramIdx, label, 17.f, COLOR_WHITE);
      pGraphics->AttachControl(pKnob);
      pGraphics->AttachControl(new LFODot(pKnob, amountParamIdx), liveTag);
      pGraphics->AttachControl(new WalkmanKnob(lfoCell.GetGridCell(0, 1, 2), speedParamIdx, "LFO Speed", 14.f, kColorOrange));
      pGraphics->AttachControl(new WalkmanKnob(lfoCell.GetGridCell(1, 1, 2), amountParamIdx, "LFO Amount", 14.f, kColorOrange));
    };

    attachKnob(0, "DRIFT", kDrift, kDriftLFOSpeed, kDriftLFOAmount, kCtrlTagDriftLive);
    attachKnob(1, "RATE", kRate, kRateLFOSpeed, kRateLFOAmount, kCtrlTagRateLive);
    attachKnob(2, "STEREO", kStereo, kStereoLFOSpeed, kStereoLFOAmount, kCtrlTagStereoLive);

    // The small panels have a title, a row of knobs, and switches on the right
    auto attachPanelKnob = [&](const IRECT& plate, int column, const char* label, int paramIdx, int ctrlTag = kNoTag, float spacing = 70.f, float left = 120.f) {
      const IRECT cell = plate.GetReducedFromLeft(left + column * spacing).GetFromLeft(spacing).GetPadded(0.f, -8.f, 0.f, -8.f);
      auto* pKnob = new WalkmanKnob(cell, paramIdx, label, 15.f, COLOR_WHITE);
      pGraphics->AttachControl(pKnob, ctrlTag);
      return pKnob;
    };

    const IText switchText(13.f, kColorInk.WithOpacity(0.45f), FONT_PRINT);

    attachPanelKnob(jitterPlate, 0, "Center", kJitterCenter);
    attachPanelKnob(jitterPlate, 1, "Depth", kJitterDepth, kCtrlTagJitterDepth)->SetLimitParam(kJitterCenter);
    attachPanelKnob(jitterPlate, 2, "Rate", kJitterRate);
    attachPanelKnob(jitterPlate, 3, "Mix", kJitterMix);
    const IRECT jitterSwitches = jitterPlate.GetFromRight(138.f).GetPadded(0.f, -9.f, -14.f, -9.f);
    pGraphics->AttachControl(new SlideSwitch(jitterSwitches.GetGridCell(0, 2, 1).GetPadded(0.f, 0.f, 0.f, -4.f), kJitterStepped, switchText,
                                             {{"SMOOTH", kColorInk}, {"STEPPED", kColorInk}}));
    pGraphics->AttachControl(new SlideSwitch(jitterSwitches.GetGridCell(1, 2, 1).GetPadded(0.f, -2.f, 0.f, -2.f), kJitterLink, switchText,
                                             {{"L / R", kColorInk}, {"LINKED", kColorInk}}));

    attachPanelKnob(noisePlate, 0, "Level", kNoiseLevel, kNoTag, 66.f);
    attachPanelKnob(noisePlate, 1, "Fade", kNoiseFade, kNoTag, 66.f);
    attachPanelKnob(noisePlate, 2, "Width", kNoiseWidth, kNoTag, 66.f);
    pGraphics->AttachControl(new SlideSwitch(noisePlate.GetFromRight(124.f).GetPadded(0.f, 0.f, -12.f, 0.f).GetMidVPadded(21.f), kNoiseColor, switchText,
                                             {{"WHITE", kColorInk}, {"PINK", kColorInk}, {"BROWN", kColorInk}}));

    const std::pair<const char*, int> tubeKnobs[] = {{"Drive", kTubeDrive}, {"Tone", kTubeTone}, {"Sag", kTubeSag}, {"Wear", kTubeWear}, {"Mix", kTubeMix}};
    for (int i = 0; i < 5; i++)
      attachPanelKnob(tubePlate, i, tubeKnobs[i].first, tubeKnobs[i].second, kNoTag, 130.f);
    pGraphics->AttachControl(new ButtonGrid(tubePlate.GetFromRight(222.f).GetPadded(0.f, 0.f, -14.f, 0.f).GetMidVPadded(33.f), kTubeType, switchText,
                                            {"TRIODE", "PUSH-PULL", "TAPE", "TRANSFORMER"}));

    const std::tuple<const IRECT*, const char*, int> bottomKnobs[] = {
      {&dropoutPlate, "Rate", kDropoutRate}, {&dropoutPlate, "Depth", kDropoutDepth}, {&dropoutPlate, "Length", kDropoutLength},
      {&cracklePlate, "Level", kCrackleLevel}, {&cracklePlate, "Density", kCrackleDensity}, {&cracklePlate, "Pops", kCracklePops},
      //{&springPlate, "Mix", kSpringMix}, {&springPlate, "Decay", kSpringDecay}, {&springPlate, "Tone", kSpringTone}
    };
    int column = 0;
    for (auto [pPlate, label, paramIdx] : bottomKnobs)
      attachPanelKnob(*pPlate, column++ % 3, label, paramIdx, kNoTag, 70.f, 114.f);

    // Each panel can be bypassed or soloed, below its title. The main one has no title
    auto attachWetDry = [&](float x, float y, EModule module) {
      pGraphics->AttachControl(new WetDrySwitch(IRECT(x, y, x + 68.f, y + 60.f), kDryParams[module], kSolo, module, switchText, kColorInk), kNoTag, kWetDryGroup);
    };

    attachWetDry(46.f, 98.f, kModuleDrift);

    for (auto [pPlate, module] : {std::pair{&jitterPlate, kModuleJitter}, {&noisePlate, kModuleNoise}, {&tubePlate, kModuleTubes}, {&dropoutPlate, kModuleDropouts}, {&cracklePlate, kModuleCrackle}})
      attachWetDry(pPlate->L + 36.f, pPlate->T + 41.f, module);

    // Every panel has its input above its output on the left. The last one is the plug-in's output and input.
    // Attached after the panels, because the cables hang over them
    auto getSockets = [](const IRECT& plate) { return PatchCables::Sockets {plate.L + 18.f, plate.T + 35.f, plate.L + 18.f, plate.T + 83.f}; };
    const std::array<PatchCables::Sockets, Patch::kNumNodes> sockets {{ // as EModule
      {60.f, 194.f, 60.f, 258.f}, getSockets(jitterPlate), getSockets(tubePlate), getSockets(noisePlate), getSockets(cracklePlate), getSockets(dropoutPlate),
      {520.f, 624.f, 520.f, 50.f}
    }};
    pGraphics->AttachControl(new PatchCables(bounds, IRECT(470.f, 656.f, 570.f, 676.f), kPatch, sockets));

    // Oscilloscope legend
    const IRECT legend(870.f, 795.f, 1016.f, 810.f);
    pGraphics->AttachControl(new ITextControl(legend.GetFromRight(60.f), "ORIGINAL", IText(12.f, kColorCream, FONT_PRINT, EAlign::Far)));
    pGraphics->AttachControl(new ITextControl(legend.GetReducedFromRight(60.f), "OUTPUT", IText(12.f, kColorOrange, FONT_PRINT, EAlign::Far)));

    WDL_String buildInfoStr;
    GetBuildInfoStr(buildInfoStr, __DATE__, __TIME__);
    pGraphics->AttachControl(new ITextControl(IRECT(24.f, 795.f, 500.f, 810.f), buildInfoStr.Get(), IText(11.f, kColorSilver.WithOpacity(0.6f), FONT_PRINT, EAlign::Near)));
  };
#endif
}

void SwagHumanizer::OnParamChange(int paramIdx)
{
  // These also depend on the SOLO buttons, so ProcessBlock() sets them
  if (paramIdx == kSpringDry || std::find(kDryParams.begin(), kDryParams.end(), paramIdx) != kDryParams.end())
    return;

  for (IPlugFaust* pModule : mModules)
    pModule->OnParamChange(paramIdx);
}

bool SwagHumanizer::IsSoloedOut(int module) const
{
  bool anySolo = false;

  for (int i = 0; i < kNumModules; i++)
    anySolo |= GetParam(kSolo + i)->Bool();

  return anySolo && !GetParam(kSolo + module)->Bool();
}

int SwagHumanizer::UnserializeState(const IByteChunk& chunk, int startPos)
{
  // Projects saved by older versions have fewer parameters. Use the defaults for the rest, which sound the same as those versions
  constexpr int size = static_cast<int>(sizeof(double));
  const int nSaved = std::clamp((chunk.Size() - startPos) / size, 0, static_cast<int>(kNumParams));

  if (nSaved == kNumParams)
    return Plugin::UnserializeState(chunk, startPos);

  IByteChunk completed;
  completed.PutBytes(chunk.GetData() + startPos, nSaved * size);

  for (int i = nSaved; i < kNumParams; i++)
  {
    const double value = GetParam(i)->GetDefault();
    completed.Put(&value);
  }

  UnserializeParams(completed, 0);
  return startPos + nSaved * size;
}

Patch SwagHumanizer::GetPatch() const
{
  Patch patch;

  for (int dst = 0; dst < Patch::kNumNodes; dst++)
    patch.sources[dst] = GetParam(kPatch + dst)->Int();

  return patch;
}

void SwagHumanizer::OnParamChangeUI(int paramIdx, EParamSource source)
{
#if IPLUG_EDITOR
  // Show or hide the dots. The DSP stops sending their values when the LFO amount is 0
  if (IGraphics* pGraphics = GetUI())
  {
    if (paramIdx >= kSolo && paramIdx < kSolo + kNumModules)
      pGraphics->ForControlInGroup(kWetDryGroup, [](IControl* pControl) { pControl->SetDirty(false); });

    // The center limits the depth, which is shown on that knob
    if (paramIdx == kJitterCenter)
    {
      if (IControl* pDepthKnob = pGraphics->GetControlWithTag(kCtrlTagJitterDepth))
        pDepthKnob->SetDirty(false);
    }

    for (auto [amountIdx, tag] : {std::pair{kDriftLFOAmount, kCtrlTagDriftLive}, {kRateLFOAmount, kCtrlTagRateLive}, {kStereoLFOAmount, kCtrlTagStereoLive}})
    {
      IControl* pDot = paramIdx == amountIdx ? pGraphics->GetControlWithTag(tag) : nullptr;

      if (pDot)
        pDot->SetDirty(false);
    }
  }
#endif
}

#if IPLUG_DSP
void SwagHumanizer::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
{
  constexpr int mask = static_cast<int>(std::tuple_size_v<decltype(mDryDelay)>) - 1;

  // Keep the input for the oscilloscope first, as the host may use the same buffers for the output.
  // It shows the left channel: a mix of both would partly cancel out when they drift apart
  for (int s = 0; s < nFrames; s++)
    mDryDelay[(mDryPos + s) & mask] = static_cast<float>(inputs[0][s]);

  // The index of a widget is the same as that of its parameter
  for (int module = 0; module < kNumModules; module++)
    mModules[module]->SetParameterValue(kDryParams[module], GetParam(kDryParams[module])->Bool() || IsSoloedOut(module));

  // The spring is part of the tubes module, and has a switch of its own in projects saved by older versions
  mTubes.SetParameterValue(kSpringDry, GetParam(kSpringDry)->Bool() || IsSoloedOut(kModuleTubes));

  mRouter.Process(inputs, outputs, nFrames, GetPatch(), CalculateLatencies(), GetParam(kDry)->Bool(),
                  [this](int module, sample** in, sample** out, int n) { mModules[module]->ProcessBlock(in, out, n); });
  UpdateScope(outputs, nFrames);
}

void SwagHumanizer::UpdateScope(sample** outputs, int nFrames)
{
  constexpr int mask = static_cast<int>(std::tuple_size_v<decltype(mDryDelay)>) - 1;
  const int latency = CalculateLatency();
  const int timeout = static_cast<int>(GetSampleRate() * 0.04);
  const float decay = static_cast<float>(1. - 5. / GetSampleRate());
  ScopeFrame& frame = mScopeData.vals[0];

  for (int s = 0; s < nFrames; s++)
  {
    const float dry = mDryDelay[(mDryPos + s - latency) & mask];
    mScopePeak = std::max(mScopePeak * decay, std::fabs(dry));

    if (mScopePos < 0)
    {
      // Wait for the original to rise through zero, after a clear dip so that harmonics and noise don't trigger it
      if (dry < -0.3f * mScopePeak)
        mScopeArmed = true;

      if ((mScopeArmed && dry >= 0.f) || ++mScopeWait > timeout)
        mScopePos = 0;
      else
        continue;
    }

    if (mScopePos % mScopeStep == 0)
    {
      const int point = mScopePos / mScopeStep;
      frame.dry[point] = dry;
      frame.wet[point] = static_cast<float>(outputs[0][s]);

      if (point == ScopeFrame::kNumPoints - 1)
      {
        mScopeSender.PushData(mScopeData);
        mScopePos = -1;
        mScopeWait = 0;
        mScopeArmed = false;
        continue;
      }
    }

    mScopePos++;
  }

  mDryPos = (mDryPos + nFrames) & mask;
}

void SwagHumanizer::OnIdle()
{
  mScopeSender.TransmitDataToControlsWithTags(*this, {kCtrlTagScope});

  // Hosts may restart the audio when the latency changes, so wait until the Jitter Center has been still for a moment
  const int latency = CalculateLatency();

  if (latency != mPendingLatency)
  {
    mPendingLatency = latency;
    mPendingLatencyTicks = 0;
  }
  else if (latency != GetLatency() && ++mPendingLatencyTicks * IDLE_TIMER_RATE >= 300)
  {
    SetLatency(latency);
  }
}

PatchRouter::Latencies SwagHumanizer::CalculateLatencies() const
{
  // Each module rounds to whole samples, like the DSP
  const double sampleRate = GetSampleRate();
  PatchRouter::Latencies latencies {};
  latencies[kModuleDrift] = static_cast<int>(kLatencySeconds * sampleRate + 0.5);
  latencies[kModuleJitter] = static_cast<int>(GetParam(kJitterCenter)->Value() * sampleRate / 1000. + 0.5);
  latencies[kModuleTubes] = kTubeLatency;
  return latencies;
}

void SwagHumanizer::OnReset()
{
  for (IPlugFaust* pModule : mModules)
  {
    pModule->SetSampleRate(GetSampleRate());
    pModule->SetParameterValue(kFaustSeed, mSeed); // SetSampleRate() resets it
  }

  mRouter.Reset(GetSampleRate(), GetPatch(), GetParam(kDry)->Bool());
  mScopeStep = std::max(1, static_cast<int>(0.021 * GetSampleRate() / ScopeFrame::kNumPoints + 0.5)); // about 21 ms
  mScopePos = -1;
  mScopeWait = 0;
  mScopePeak = 0.f;
  mScopeArmed = false;
  mDryDelay.fill(0.f);
  SetLatency(CalculateLatency());
}
#endif
