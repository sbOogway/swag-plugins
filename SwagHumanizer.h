#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "IPlugFaustGen.h"
#include "WalkmanControls.h"

using namespace iplug;
using namespace igraphics;

const int kNumPresets = 1;

// Initialized from the widgets in SwagHumanizer.dsp, which must be in the same order
enum EParams
{
  kDrift = 0,
  kRate,
  kStereo,
  kDriftLFOSpeed,
  kDriftLFOAmount,
  kRateLFOSpeed,
  kRateLFOAmount,
  kStereoLFOSpeed,
  kStereoLFOAmount,
  kDry,
  kNumParams
};

// IPlugFaust sends the bargraphs in SwagHumanizer.dsp to these, in the same order
enum ECtrlTags
{
  kCtrlTagDriftLive = IPlugFaust::kDefaultCtrlTagStart,
  kCtrlTagRateLive,
  kCtrlTagStereoLive,
  kCtrlTagTape, // Pitch Live
  // Not from a bargraph
  kCtrlTagWaveform
};

class SwagHumanizer final : public Plugin
{
public:
  SwagHumanizer(const InstanceInfo& info);

#if IPLUG_DSP // http://bit.ly/2S64BDd
  void ProcessBlock(sample** inputs, sample** outputs, int nFrames) override;
  void OnReset() override;
  void OnIdle() override;
#endif
  void OnParamChange(int paramIdx) override;
  void OnParamChangeUI(int paramIdx, EParamSource source) override;

private:
  // The widget after the plug-in parameters in SwagHumanizer.dsp
  static constexpr int kFaustSeed = kNumParams;

  // Must match kCenter in SwagHumanizer.dsp
  static constexpr double kLatencySeconds = 0.03;

  // Generated from SwagHumanizer.dsp at build time, see config/SwagHumanizer-win.props
  FAUST_BLOCK(HumanizerDSP, mFaust, "", 0);
  int mSeed;

  // Waveform display. The dry peaks are delayed by the latency, to line up with the output
  static constexpr int kNumLatencyPeaks = static_cast<int>(kLatencySeconds / kWavePeakSeconds + 0.5);
  WaveSender mWaveSender;
  WavePeak mPeak;
  std::array<WavePeak, kNumLatencyPeaks> mDryPeaks;
  int mDryPeakPos = 0;
  int mPeakFrames = 480;
  int mPeakPos = 0;
};
