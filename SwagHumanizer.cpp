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

    // Windows fonts, with a fallback for systems that don't have them
    if (!pGraphics->LoadFont(FONT_LOGO, "Arial Black", ETextStyle::Normal))
      pGraphics->LoadFont(FONT_LOGO, ROBOTO_FN);

    if (!pGraphics->LoadFont(FONT_HANDWRITING, "Segoe Print", ETextStyle::Normal))
      pGraphics->LoadFont(FONT_HANDWRITING, ROBOTO_FN);

    const IRECT bounds = pGraphics->GetBounds();
    const IRECT faceplate(20.f, 156.f, 740.f, 398.f);
    pGraphics->AttachControl(new WalkmanChassis(bounds, faceplate));
    pGraphics->AttachControl(new TapeWindow(IRECT(215.f, 14.f, 565.f, 146.f)), kCtrlTagTape);
    pGraphics->AttachControl(new WetDrySwitch(IRECT(600.f, 46.f, 724.f, 108.f), kDry));
    pGraphics->AttachControl(new WaveformDisplay(IRECT(20.f, 408.f, 740.f, 502.f)), kCtrlTagWaveform);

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

    // Waveform legend
    const IRECT legend(590.f, 503.f, 736.f, 518.f);
    pGraphics->AttachControl(new ITextControl(legend.GetFromRight(60.f), "ORIGINAL", IText(12.f, kColorCream, FONT_PRINT, EAlign::Far)));
    pGraphics->AttachControl(new ITextControl(legend.GetReducedFromRight(60.f), "OUTPUT", IText(12.f, kColorOrange, FONT_PRINT, EAlign::Far)));

    WDL_String buildInfoStr;
    GetBuildInfoStr(buildInfoStr, __DATE__, __TIME__);
    pGraphics->AttachControl(new ITextControl(IRECT(24.f, 503.f, 500.f, 518.f), buildInfoStr.Get(), IText(11.f, kColorSilver.WithOpacity(0.6f), FONT_PRINT, EAlign::Near)));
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
  auto addRange = [](sample** buffers, int nChans, int start, int n, float& lo, float& hi) {
    for (int c = 0; c < nChans; c++)
    {
      for (int s = start; s < start + n; s++)
      {
        lo = std::min(lo, static_cast<float>(buffers[c][s]));
        hi = std::max(hi, static_cast<float>(buffers[c][s]));
      }
    }
  };

  // Process up to the end of each waveform peak. The input is measured first, as the host may use the same buffers for the output
  for (int start = 0; start < nFrames;)
  {
    const int n = std::min(nFrames - start, mPeakFrames - mPeakPos);
    sample* ins[2] = {inputs[0] + start, inputs[1] + start};
    sample* outs[2] = {outputs[0] + start, outputs[1] + start};

    addRange(inputs, NInChansConnected(), start, n, mPeak.dryMin, mPeak.dryMax);
    mFaust.ProcessBlock(ins, outs, n);
    addRange(outputs, NOutChansConnected(), start, n, mPeak.wetMin, mPeak.wetMax);

    start += n;
    mPeakPos += n;

    if (mPeakPos == mPeakFrames)
    {
      WavePeak& delayed = mDryPeaks[mDryPeakPos];
      WaveData d;
      d.vals[0] = {delayed.dryMin, delayed.dryMax, mPeak.wetMin, mPeak.wetMax};
      mWaveSender.PushData(d);
      delayed = mPeak;
      mDryPeakPos = (mDryPeakPos + 1) % kNumLatencyPeaks;
      mPeak = {};
      mPeakPos = 0;
    }
  }
}

void SwagHumanizer::OnIdle()
{
  mWaveSender.TransmitDataToControlsWithTags(*this, {kCtrlTagTape, kCtrlTagWaveform});
}

void SwagHumanizer::OnReset()
{
  mFaust.SetSampleRate(GetSampleRate());
  mFaust.SetParameterValue(kFaustSeed, mSeed); // SetSampleRate() resets it
  mPeakFrames = std::max(1, static_cast<int>(kWavePeakSeconds * GetSampleRate() + 0.5));
  mPeakPos = 0;
  mPeak = {};
  mDryPeaks.fill({});
  SetLatency(static_cast<int>(kLatencySeconds * GetSampleRate() + 0.5));
}
#endif
