#pragma once

/**
 * @file
 * @brief Compiles Faust code to machine code at runtime, with the LLVM backend of faust.dll
 *
 * faust.dll is built with the dynamic C++ runtime and the plug-in with the static one, so only its plain C API is used, and no C++ objects,
 * memory or exceptions cross between them. It is loaded the first time something is compiled, and never unloaded: LLVM keeps global state.
 */

// The type of the audio buffers and parameters. It must match iplug::sample, so the code is compiled with -double
#ifndef FAUSTFLOAT
  #define FAUSTFLOAT double
#endif

#include <string>
#include <vector>

#include "faust/dsp/dsp.h"

namespace faustjit
{

struct Result
{
  ::dsp* pDSP = nullptr; // owned by the caller. nullptr if it failed
  std::string error;     // the compiler's message, if it failed
  int errorLine = 0;     // 1-based line in the source code, or 0 if unknown (or if the error is in a library)
  double milliseconds = 0.;
};

/** Set the path of faust.dll. Call it before the first Compile() */
void SetLibraryFile(const std::wstring& dllPath);

/** Compile Faust source code. Compilations are serialized, and run on a thread of their own, with a known stack and floating point state,
 * because hosts may have floating point exceptions enabled on theirs. This waits for the result, so don't call it on the audio thread.
 * @param source The Faust code
 * @param importDirs UTF-8 paths that are searched for imported files
 * @param processName The definition to compile */
Result Compile(const std::string& source, const std::vector<std::string>& importDirs, const std::string& processName = "process");

/** Masks floating point exceptions and flushes denormals to zero while in scope, for calling DSP code on a thread that belongs to the host */
class ScopedFloatEnv
{
public:
  ScopedFloatEnv();
  ~ScopedFloatEnv();
private:
  unsigned int mPrev;
};

} // namespace faustjit
