#include "SwagHumanizer.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"

#include <random>

SwagHumanizer::SwagHumanizer(const InstanceInfo& info)
: iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets))
, mSeed(static_cast<int>(std::random_device{}() >> 1) | 1)
{
  mFaust.SetMaxChannelCount(MaxNChannels(ERoute::kInput), MaxNChannels(ERoute::kOutput));
  mFaust.Init();
  mFaust.CreateIPlugParameters(this, 0, kNumParams);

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
    const IRECT faceplate(20.f, 88.f, 740.f, 330.f);
    const IRECT jitterPlate(20.f, 340.f, 740.f, 450.f);
    pGraphics->AttachControl(new WalkmanChassis(bounds, faceplate, jitterPlate));
    pGraphics->AttachControl(new SlideSwitch(IRECT(608.f, 14.f, 732.f, 72.f), kDry, "WET", "DRY", IText(17.f, kColorSilver.WithOpacity(0.45f), FONT_LOGO), kColorOrange, kColorCream));
    pGraphics->AttachControl(new Oscilloscope(IRECT(20.f, 460.f, 740.f, 554.f)), kCtrlTagScope);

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

    const IRECT jitterKnobs = jitterPlate.GetReducedFromLeft(125.f).GetReducedFromRight(165.f).GetPadded(0.f, -8.f, 0.f, -8.f);
    auto* pDepthKnob = new WalkmanKnob(jitterKnobs.GetGridCell(1, 1, 4), kJitterDepth, "Depth", 15.f, COLOR_WHITE);
    pDepthKnob->SetLimitParam(kJitterCenter);
    pGraphics->AttachControl(new WalkmanKnob(jitterKnobs.GetGridCell(0, 1, 4), kJitterCenter, "Center", 15.f, COLOR_WHITE));
    pGraphics->AttachControl(pDepthKnob, kCtrlTagJitterDepth);
    pGraphics->AttachControl(new WalkmanKnob(jitterKnobs.GetGridCell(2, 1, 4), kJitterRate, "Rate", 15.f, COLOR_WHITE));
    pGraphics->AttachControl(new WalkmanKnob(jitterKnobs.GetGridCell(3, 1, 4), kJitterMix, "Mix", 15.f, COLOR_WHITE));

    const IRECT jitterSwitches = jitterPlate.GetFromRight(160.f).GetPadded(-8.f, -9.f, -22.f, -9.f);
    const IText switchText(13.f, kColorInk.WithOpacity(0.45f), FONT_PRINT);
    pGraphics->AttachControl(new SlideSwitch(jitterSwitches.GetGridCell(0, 2, 1).GetPadded(0.f, 0.f, 0.f, -4.f), kJitterStepped, "SMOOTH", "STEPPED", switchText, kColorInk, kColorInk));
    pGraphics->AttachControl(new SlideSwitch(jitterSwitches.GetGridCell(1, 2, 1).GetPadded(0.f, -2.f, 0.f, -2.f), kJitterLink, "L / R", "LINKED", switchText, kColorInk, kColorInk));

    // Oscilloscope legend
    const IRECT legend(590.f, 555.f, 736.f, 570.f);
    pGraphics->AttachControl(new ITextControl(legend.GetFromRight(60.f), "ORIGINAL", IText(12.f, kColorCream, FONT_PRINT, EAlign::Far)));
    pGraphics->AttachControl(new ITextControl(legend.GetReducedFromRight(60.f), "OUTPUT", IText(12.f, kColorOrange, FONT_PRINT, EAlign::Far)));

    WDL_String buildInfoStr;
    GetBuildInfoStr(buildInfoStr, __DATE__, __TIME__);
    pGraphics->AttachControl(new ITextControl(IRECT(24.f, 555.f, 500.f, 570.f), buildInfoStr.Get(), IText(11.f, kColorSilver.WithOpacity(0.6f), FONT_PRINT, EAlign::Near)));
  };
#endif
}

void SwagHumanizer::OnParamChange(int paramIdx)
{
  mFaust.OnParamChange(paramIdx);
}

void SwagHumanizer::OnParamChangeUI(int paramIdx, EParamSource source)
{
#if IPLUG_EDITOR
  // Show or hide the dots. The DSP stops sending their values when the LFO amount is 0
  if (IGraphics* pGraphics = GetUI())
  {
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

  mFaust.ProcessBlock(inputs, outputs, nFrames);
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

int SwagHumanizer::CalculateLatency() const
{
  // Each stage rounds to whole samples, like the DSP
  const double sampleRate = GetSampleRate();
  return static_cast<int>(kLatencySeconds * sampleRate + 0.5) + static_cast<int>(GetParam(kJitterCenter)->Value() * sampleRate / 1000. + 0.5);
}

void SwagHumanizer::OnReset()
{
  mFaust.SetSampleRate(GetSampleRate());
  mFaust.SetParameterValue(kFaustSeed, mSeed); // SetSampleRate() resets it
  mScopeStep = std::max(1, static_cast<int>(0.021 * GetSampleRate() / ScopeFrame::kNumPoints + 0.5)); // about 21 ms
  mScopePos = -1;
  mScopeWait = 0;
  mScopePeak = 0.f;
  mScopeArmed = false;
  mDryDelay.fill(0.f);
  SetLatency(CalculateLatency());
}
#endif
