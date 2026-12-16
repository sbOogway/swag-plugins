#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "IPlugFaustGen.h"
#include "PatchRouter.h"
#include "WalkmanControls.h"

using namespace iplug;
using namespace igraphics;

const int kNumPresets = 1;

// Up to kPatch these are initialized from the widgets in SwagHumanizer.dsp, which must be in the same order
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
  kJitterCenter,
  kJitterDepth,
  kJitterRate,
  kJitterMix,
  kJitterStepped,
  kJitterLink,
  kNoiseLevel,
  kNoiseColor,
  kNoiseFade,
  kNoiseWidth,
  kTubeDrive,
  kTubeType,
  kTubeTone,
  kTubeSag,
  kTubeWear,
  kTubeMix,
  kDriftDry,
  kJitterDry,
  kNoiseDry,
  kTubeDry,
  kDropoutRate,
  kDropoutDepth,
  kDropoutLength,
  kDropoutDry,
  kCrackleLevel,
  kCrackleDensity,
  kCracklePops,
  kCrackleDry,
  kSpringMix,
  kSpringDecay,
  kSpringTone,
  kSpringDry,
  // The cables that are plugged into each module, in the order of EModule, and into the output. See Patch::sources
  kPatch,
  // One for each module, in the order of EModule
  kSolo = kPatch + Patch::kNumNodes,
  kNumParams = kSolo + kNumModules
};

// IPlugFaust sends the bargraphs in SwagHumanizer.dsp to these, in the same order
enum ECtrlTags
{
  kCtrlTagDriftLive = IPlugFaust::kDefaultCtrlTagStart,
  kCtrlTagRateLive,
  kCtrlTagStereoLive,
  // Not from a bargraph
  kCtrlTagScope,
  kCtrlTagJitterDepth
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
  int UnserializeState(const IByteChunk& chunk, int startPos) override;

private:
  // The widget after the plug-in parameters in SwagHumanizer.dsp
  static constexpr int kFaustSeed = kPatch;

  // Must match kCenter in SwagHumanizer.dsp
  static constexpr double kLatencySeconds = 0.03;
  static constexpr int kTubeLatency = 2;

  // Must match SwagHumanizer.dsp
  static constexpr double kNoiseOff = -72.;
  static constexpr double kCrackleOff = -60.;

  /** The latency of each module. For the jitter it depends on the Jitter Center parameter */
  PatchRouter::Latencies CalculateLatencies() const;
  int CalculateLatency() const { return PatchRouter::TotalLatency(CalculateLatencies()); }

  Patch GetPatch() const;

  /** Whether a module is bypassed because others are soloed */
  bool IsSoloedOut(int module) const;

  static constexpr std::array<int, kNumModules> kDryParams {kDriftDry, kJitterDry, kTubeDry, kNoiseDry, kCrackleDry, kDropoutDry}; // as EModule

  // Generated from SwagHumanizer.dsp at build time, see config/SwagHumanizer-win.props
  FAUST_BLOCK(DriftDSP, mDrift, "", 0);
  FAUST_BLOCK(JitterDSP, mJitter, "", 0);
  FAUST_BLOCK(TubesDSP, mTubes, "", 0);
  FAUST_BLOCK(NoiseDSP, mNoise, "", 0);
  FAUST_BLOCK(CrackleDSP, mCrackle, "", 0);
  FAUST_BLOCK(DropoutsDSP, mDropouts, "", 0);
  const std::array<IPlugFaust*, kNumModules> mModules {&mDrift, &mJitter, &mTubes, &mNoise, &mCrackle, &mDropouts}; // as EModule
  PatchRouter mRouter;
  int mSeed;
  int mPendingLatency = 0; // used in OnIdle() to wait until the Jitter Center knob stops moving
  int mPendingLatencyTicks = 0;

  /** Captures frames for the oscilloscope on the audio thread */
  void UpdateScope(sample** outputs, int nFrames);

  ScopeSender mScopeSender;
  ScopeData mScopeData;
  std::array<float, 32768> mDryDelay {}; // holds the latency plus a block, to line up the original with the output
  int mDryPos = 0;
  int mScopeStep = 2; // sample frames per point
  int mScopePos = -1; // sample frames since the trigger, or -1 while waiting for it
  int mScopeWait = 0; // sample frames since the last capture
  float mScopePeak = 0.f;
  bool mScopeArmed = false;
};
