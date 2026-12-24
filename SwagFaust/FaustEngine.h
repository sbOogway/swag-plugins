#pragma once

/**
 * @file
 * @brief Runs Faust code that is compiled while the plug-in is running
 */

#include <atomic>
#include <string>
#include <thread>
#include <vector>

#include "IPlugFaust.h"
#include "FaustCompiler.h"

/** An IPlugFaust (which maps the widgets to parameters and runs the DSP) that gets its DSP from the LLVM compiler.
 * All the methods except ProcessBlock() must be called on the main thread */
class FaustEngine final : public iplug::IPlugFaust
{
public:
  struct Status
  {
    bool success = false;
    std::string error;
    int errorLine = 0;
    double milliseconds = 0.;
  };

  /** What a compilation makes. The DSPs are owned by whoever has it */
  struct Compiled
  {
    faustjit::Result result; // the effect, or the voice of a synth
    ::dsp* pEffect = nullptr; // what a synth does after its voices, if anything
    int nVoices = 0;
    void Delete();
  };

  /** @param synth If true, the code is a voice that MIDI notes play, with an optional effect after the voices, and it has no inputs */
  explicit FaustEngine(bool synth);
  ~FaustEngine() override;

  void Init() override {}

  void SetImportDirs(const std::vector<std::string>& dirs) { mImportDirs = dirs; }

  /** Compile, and replace the DSP if that succeeds. If it fails, the previous one keeps running */
  Status CompileNow(const std::string& source);

  /** Start compiling in the background. If it is already compiling, it continues with this source code when it is done */
  void CompileInBackground(const std::string& source);

  bool IsCompiling() const { return mThread.joinable(); }

  /** Call this regularly. When a compilation in the background has finished, it replaces the DSP like CompileNow()
   * @return \c true if one has finished, with its result in \p status */
  bool Poll(Status& status);

  /** Tells the host about changes to the parameters, if there were any */
  void InformHost() { InformHostIfParamsChanged(); }

  /** The source code of the DSP that is running */
  const std::string& GetRunningSource() const { return mRunningSource; }

private:
  static Compiled CompileFor(bool synth, const std::string& source, const std::vector<std::string>& importDirs);
  Status Use(Compiled&& compiled, const std::string& source);

  bool mSynth;

  std::vector<std::string> mImportDirs;
  std::string mRunningSource;

  std::thread mThread;
  std::atomic<bool> mThreadDone {false};
  Compiled mThreadResult;
  std::string mThreadSource;
  std::string mNextSource;
  bool mHasNext = false;
};
