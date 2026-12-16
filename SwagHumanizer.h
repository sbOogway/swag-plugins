#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "IPlugFaustGen.h"

const int kNumPresets = 1;

// Initialized from the widgets in SwagHumanizer.dsp, which must be in the same order
enum EParams
{
  kDrift = 0,
  kRate,
  kStereo,
  kNumParams
};

using namespace iplug;
using namespace igraphics;

class SwagHumanizer final : public Plugin
{
public:
  SwagHumanizer(const InstanceInfo& info);

#if IPLUG_DSP // http://bit.ly/2S64BDd
  void ProcessBlock(sample** inputs, sample** outputs, int nFrames) override;
  void OnReset() override;
#endif
  void OnParamChange(int paramIdx) override;

private:
  // The widget after the plug-in parameters in SwagHumanizer.dsp
  static constexpr int kFaustSeed = kNumParams;

  // Must match kCenter in SwagHumanizer.dsp
  static constexpr double kLatencySeconds = 0.03;

  // Generated from SwagHumanizer.dsp at build time, see config/SwagHumanizer-win.props
  FAUST_BLOCK(HumanizerDSP, mFaust, "", 0);
  int mSeed;
};
