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
    pGraphics->AttachPanelBackground(COLOR_GRAY);
    pGraphics->LoadFont("Roboto-Regular", ROBOTO_FN);
    const IRECT bounds = pGraphics->GetBounds().GetPadded(-10.f);
    const IRECT knobs = bounds.GetReducedFromTop(60.f).GetReducedFromBottom(20.f);
    const IVStyle style = DEFAULT_STYLE.WithDrawShadows(false).WithLabelText(IText(18.f)).WithValueText(IText(16.f));
    pGraphics->AttachControl(new ITextControl(bounds.GetFromTop(50.f), "Swag Humanizer", IText(36.f)));
    pGraphics->AttachControl(new IVKnobControl(knobs.GetGridCell(0, 1, 3).GetPadded(-10.f), kDrift, "Drift", style, true));
    pGraphics->AttachControl(new IVKnobControl(knobs.GetGridCell(1, 1, 3).GetPadded(-10.f), kRate, "Rate", style, true));
    pGraphics->AttachControl(new IVKnobControl(knobs.GetGridCell(2, 1, 3).GetPadded(-10.f), kStereo, "Stereo", style, true));
    WDL_String buildInfoStr;
    GetBuildInfoStr(buildInfoStr, __DATE__, __TIME__);
    pGraphics->AttachControl(new ITextControl(bounds.GetFromBottom(20.f), buildInfoStr.Get(), DEFAULT_TEXT.WithAlign(EAlign::Near)));
  };
#endif
}

void SwagHumanizer::OnParamChange(int paramIdx)
{
  mFaust.OnParamChange(paramIdx);
}

#if IPLUG_DSP
void SwagHumanizer::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
{
  mFaust.ProcessBlock(inputs, outputs, nFrames);
}

void SwagHumanizer::OnReset()
{
  mFaust.SetSampleRate(GetSampleRate());
  mFaust.SetParameterValue(kFaustSeed, mSeed); // SetSampleRate() resets it
  SetLatency(static_cast<int>(kLatencySeconds * GetSampleRate() + 0.5));
}
#endif
