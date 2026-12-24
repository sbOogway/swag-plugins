#include "SwagLUFS.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"

using namespace swaglufs;

SwagLUFS::SwagLUFS(const InstanceInfo& info)
: iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets))
, mMeter(std::make_unique<LoudnessMeter>())
{
  GetParam(kTarget)->InitEnum("Target", 0, kNumTargets);
  for (int i = 0; i < kNumTargets; i++)
    GetParam(kTarget)->SetDisplayText(i, kTargets[i].name);
  GetParam(kResetOnPlay)->InitBool("Reset on Play", true);

  mMeter->SetSampleRate(48000.);

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() {
    return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT));
  };

  mLayoutFunc = [&](IGraphics* pGraphics) {
    pGraphics->AttachCornerResizer(EUIResizerMode::Scale, false);
    pGraphics->AttachPanelBackground(colors::kBackground);
    pGraphics->LoadFont("Roboto-Regular", ROBOTO_FN);

    const IRECT bounds = pGraphics->GetBounds().GetPadded(-14.f);
    const IRECT header = bounds.GetFromTop(34.f);

    const IVStyle style = DEFAULT_STYLE
      .WithDrawShadows(false)
      .WithRoundness(0.25f)
      .WithFrameThickness(1.f)
      .WithShowLabel(false)
      .WithColor(kBG, colors::kPanel)
      .WithColor(kFG, colors::kPanel)
      .WithColor(kPR, colors::kPanelLine)
      .WithColor(kFR, colors::kPanelLine)
      .WithColor(kHL, colors::kText.WithOpacity(0.08f))
      .WithColor(kX1, colors::kGreen)
      .WithValueText(IText(13.f, colors::kText))
      .WithLabelText(IText(13.f, colors::kText));

    pGraphics->AttachControl(new ITextControl(header.GetFromLeft(120.f), "SWAG LUFS", IText(22.f, colors::kText, nullptr, EAlign::Near)));
    pGraphics->AttachControl(new ITextControl(header.GetFromLeft(150.f).GetHShifted(124.f), "EBU R128 / BS.1770-4", IText(12.f, colors::kDim, nullptr, EAlign::Near)));

    IRECT controls = header.GetFromRight(480.f);
    pGraphics->AttachControl(new ITextControl(controls.GetFromLeft(50.f), "Target", IText(12.f, colors::kDim, nullptr, EAlign::Far)));
    pGraphics->AttachControl(new IVMenuButtonControl(controls.GetFromLeft(220.f).GetHShifted(56.f), kTarget, "", style));
    pGraphics->AttachControl(new IVToggleControl(controls.GetFromRight(190.f).GetFromLeft(116.f), kResetOnPlay, "", style, "Reset on play: off", "Reset on play"));
    pGraphics->AttachControl(new IVButtonControl(controls.GetFromRight(66.f), [this](IControl* pCaller) {
      SplashClickActionFunc(pCaller);
      SendArbitraryMsgFromUI(kMsgTagReset);
    }, "Reset", style.WithShowLabel(true).WithLabelText(IText(13.f, colors::kText)), true, false));

    auto* pDisplay = new LoudnessDisplay(bounds.GetReducedFromTop(48.f), mHistory);
    pGraphics->AttachControl(pDisplay, kCtrlTagDisplay);
    pDisplay->SetTarget(kTargets[GetParam(kTarget)->Int()].lufs);
    pDisplay->SetFrame(mLastFrame);
  };
#endif
}

void SwagLUFS::OnIdle()
{
  // The frames that the audio thread made since the last time
  MeterFrame frame;
  bool any = false;
  while (mFrames.Pop(frame))
  {
    if (frame.resetCount != mLastFrame.resetCount)
      mHistory.Clear();
    mHistory.Add(frame.shortTerm, frame.momentary);
    mLastFrame = frame;
    any = true;
  }

#if IPLUG_EDITOR
  if (IGraphics* pGraphics = GetUI())
  {
    if (auto* pDisplay = dynamic_cast<LoudnessDisplay*>(pGraphics->GetControlWithTag(kCtrlTagDisplay)))
    {
      pDisplay->SetTarget(kTargets[GetParam(kTarget)->Int()].lufs);
      if (any)
        pDisplay->SetFrame(mLastFrame);
    }
  }
#endif
}

bool SwagLUFS::OnMessage(int msgTag, int ctrlTag, int dataSize, const void* pData)
{
  if (msgTag == kMsgTagReset)
  {
    mResetRequested = true;
    return true;
  }
  return false;
}

#if IPLUG_DSP
void SwagLUFS::OnReset()
{
  // Hosts call this for other reasons too (e.g. a new block size): keep the measurement then
  if (GetSampleRate() != mMeterSampleRate)
  {
    mMeterSampleRate = GetSampleRate();
    mMeter->SetSampleRate(mMeterSampleRate);
    mFrames.Push(mMeter->GetFrame());
  }
}

void SwagLUFS::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
{
  const int nIn = NInChansConnected();
  const int nOut = NOutChansConnected();

  // The audio goes through unchanged
  for (int c = 0; c < nOut; c++)
  {
    const sample* pIn = nIn ? inputs[std::min(c, nIn - 1)] : nullptr;
    if (!pIn)
      std::fill(outputs[c], outputs[c] + nFrames, sample(0));
    else if (pIn != outputs[c])
      std::copy(pIn, pIn + nFrames, outputs[c]);
  }

  const bool playing = GetTransportIsRunning();
  bool reset = mResetRequested.exchange(false);
  if (playing && !mWasPlaying && GetParam(kResetOnPlay)->Bool())
    reset = true;
  mWasPlaying = playing;
  if (reset)
  {
    mMeter->Reset();
    mFrames.Push(mMeter->GetFrame());
  }

  if (nIn == 0)
    return;
  mMeter->Process(inputs[0], nIn > 1 ? inputs[1] : nullptr, nFrames, [this](const MeterFrame& frame) {
    mFrames.Push(frame); // if the UI thread is slow and the queue is full, the frame is lost
  });
}
#endif
