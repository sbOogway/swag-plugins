#pragma once

#include <atomic>
#include <memory>
#include "IPlug_include_in_plug_hdr.h"
#include "IPlugQueue.h"
#include "LoudnessMeter.h"
#include "SwagLUFSUI.h"

const int kNumPresets = 1;

enum EParams
{
  kTarget = 0,
  kResetOnPlay,
  kNumParams
};

enum ECtrlTags
{
  kCtrlTagDisplay = 0
};

enum EMsgTags
{
  kMsgTagReset = 0
};

using namespace iplug;
using namespace igraphics;

class SwagLUFS final : public Plugin
{
public:
  SwagLUFS(const InstanceInfo& info);

  void OnIdle() override;
  bool OnMessage(int msgTag, int ctrlTag, int dataSize, const void* pData) override;

#if IPLUG_DSP
  void ProcessBlock(sample** inputs, sample** outputs, int nFrames) override;
  void OnReset() override;
#endif

private:
  std::unique_ptr<swaglufs::LoudnessMeter> mMeter; // about 200 KB, so not in the object
  IPlugQueue<swaglufs::MeterFrame> mFrames {512};  // audio thread -> OnIdle
  std::atomic<bool> mResetRequested {false};
  bool mWasPlaying = false;
  double mMeterSampleRate = 0.;

  // Main thread only
  swaglufs::LoudnessHistory mHistory;
  swaglufs::MeterFrame mLastFrame;
};
