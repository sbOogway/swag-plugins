#pragma once

#include "IPlug_include_in_plug_hdr.h"

#include <filesystem>
#include <string>
#include <vector>

#include "CodeEditor.h"
#include "FaustEngine.h"
#include "LibraryIndex.h"

// The widgets of the Faust code are mapped to these in order. The number of parameters of a plug-in can't change while it is running
const int kNumParams = 64;

// The same code builds the effect and the synth (see config.h)
constexpr bool kIsSynth = PLUG_TYPE == 1;

using namespace iplug;
using namespace igraphics;

class SwagFaust final : public Plugin
{
public:
  SwagFaust(const InstanceInfo& info);

  void OnParamChange(int paramIdx) override;
  void OnIdle() override;
  bool SerializeState(IByteChunk& chunk) const override;
  int UnserializeState(const IByteChunk& chunk, int startPos) override;

#if IPLUG_EDITOR
  void OnUIClose() override;
#endif

#if IPLUG_DSP
  void ProcessBlock(sample** inputs, sample** outputs, int nFrames) override;
  void ProcessMidiMsg(const IMidiMsg& msg) override;
  void OnReset() override;
#endif

private:
  void FindFiles();
  void InitUnusedParams();
  void OnCompiled(const FaustEngine::Status& status);
  void Compile();
  bool LoadFile(const std::filesystem::path& path);

#if IPLUG_EDITOR
  void Layout(IGraphics* pGraphics);
  void RebuildUI();
  void UpdateStatus();
  void PromptOpen();
  void PromptSave();
#endif

  FaustEngine mFaust {kIsSynth};
  IMidiQueue mMidiQueue;
  LibraryIndex mIndex;
  CodeEditor mEditor;

  std::filesystem::path mLibrariesDir, mUserDir;
  std::filesystem::path mFile; // the .dsp file that was opened or saved last, if any
  bool mEdited = false;        // since the last compilation
  bool mInformHost = false;
  FaustEngine::Status mStatus;

  // Restored values that can't be used, because the code that they belong to doesn't compile here. They are saved again, so they aren't lost
  std::vector<double> mUnusableParams;
  std::string mUnusableSource;
};
