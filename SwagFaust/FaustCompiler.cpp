#include "FaustCompiler.h"

#include <windows.h>
#include <xmmintrin.h>

#include <charconv>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <process.h>

#include "faust/gui/CGlue.h"
#include "faust/gui/UI.h"

struct llvm_dsp_factory;
struct llvm_dsp;

namespace faustjit
{

namespace
{
  constexpr int kErrorBufferSize = 4096; // the size that the C API expects
  constexpr unsigned kCompilerStackSize = 64 * 1024 * 1024;
  constexpr char kSourceName[] = "SwagFaust"; // how error messages refer to the source code

  struct API
  {
    llvm_dsp_factory* (*createFactory)(const char*, const char*, int, const char**, const char*, char*, int) = nullptr;
    bool (*deleteFactory)(llvm_dsp_factory*) = nullptr;
    llvm_dsp* (*createInstance)(llvm_dsp_factory*) = nullptr;
    void (*deleteInstance)(llvm_dsp*) = nullptr;
    int (*getNumInputs)(llvm_dsp*) = nullptr;
    int (*getNumOutputs)(llvm_dsp*) = nullptr;
    void (*buildUserInterface)(llvm_dsp*, void*) = nullptr;
    int (*getSampleRate)(llvm_dsp*) = nullptr;
    void (*init)(llvm_dsp*, int) = nullptr;
    void (*instanceInit)(llvm_dsp*, int) = nullptr;
    void (*instanceConstants)(llvm_dsp*, int) = nullptr;
    void (*instanceResetUserInterface)(llvm_dsp*) = nullptr;
    void (*instanceClear)(llvm_dsp*) = nullptr;
    void (*metadata)(llvm_dsp*, MetaGlue*) = nullptr;
    void (*compute)(llvm_dsp*, int, FAUSTFLOAT**, FAUSTFLOAT**) = nullptr;

    std::string error = "The Faust compiler has not been loaded";
    bool loaded = false;
  };

  API sAPI;
  std::wstring sLibraryFile = L"faust.dll";

  // Guards sAPI while loading, and the compiler, which isn't thread safe. Other instances of the plug-in share it
  std::recursive_mutex& Mutex()
  {
    static std::recursive_mutex sMutex;
    return sMutex;
  }

  bool LoadAPI()
  {
    if (sAPI.loaded)
      return true;

    HMODULE module = LoadLibraryExW(sLibraryFile.c_str(), NULL, LOAD_WITH_ALTERED_SEARCH_PATH);

    if (!module)
    {
      sAPI.error = "Could not load faust.dll (Windows error " + std::to_string(GetLastError()) + ")";
      return false;
    }

    const char* missing = nullptr;

    auto get = [&](auto& func, const char* name) {
      func = reinterpret_cast<std::decay_t<decltype(func)>>(GetProcAddress(module, name));
      if (!func && !missing)
        missing = name;
    };

    get(sAPI.createFactory, "createCDSPFactoryFromString");
    get(sAPI.deleteFactory, "deleteCDSPFactory");
    get(sAPI.createInstance, "createCDSPInstance");
    get(sAPI.deleteInstance, "deleteCDSPInstance");
    get(sAPI.getNumInputs, "getNumInputsCDSPInstance");
    get(sAPI.getNumOutputs, "getNumOutputsCDSPInstance");
    get(sAPI.buildUserInterface, "buildUserInterfaceCDSPInstance");
    get(sAPI.getSampleRate, "getSampleRateCDSPInstance");
    get(sAPI.init, "initCDSPInstance");
    get(sAPI.instanceInit, "instanceInitCDSPInstance");
    get(sAPI.instanceConstants, "instanceConstantsCDSPInstance");
    get(sAPI.instanceResetUserInterface, "instanceResetUserInterfaceCDSPInstance");
    get(sAPI.instanceClear, "instanceClearCDSPInstance");
    get(sAPI.metadata, "metadataCDSPInstance");
    get(sAPI.compute, "computeCDSPInstance");

    if (missing)
    {
      sAPI.error = std::string("faust.dll has no LLVM backend (") + missing + " is missing)";
      return false;
    }

    sAPI.loaded = true;
    return true;
  }

  /** The range of a slider arrives as float, see UIBridge. This gives the double that was probably in the code: 0.01 instead of 0.00999999977 */
  double Widen(float value)
  {
    char text[32];
    const auto written = std::to_chars(text, text + sizeof(text), value);
    double result = value;
    std::from_chars(text, written.ptr, result);
    return result;
  }

  /** The C API describes the user interface by calling these functions. It is compiled for float, so it passes ranges as float, although
   * the zones point to doubles in code that is compiled with -double. Faust's own CGlue.h expects both to have the same type */
  struct UIBridge
  {
    void* pUI;
    void (*openTabBox)(void*, const char*) = [](void* p, const char* label) { Get(p).openTabBox(label); };
    void (*openHorizontalBox)(void*, const char*) = [](void* p, const char* label) { Get(p).openHorizontalBox(label); };
    void (*openVerticalBox)(void*, const char*) = [](void* p, const char* label) { Get(p).openVerticalBox(label); };
    void (*closeBox)(void*) = [](void* p) { Get(p).closeBox(); };
    void (*addButton)(void*, const char*, FAUSTFLOAT*) = [](void* p, const char* label, FAUSTFLOAT* zone) { Get(p).addButton(label, zone); };
    void (*addCheckButton)(void*, const char*, FAUSTFLOAT*) = [](void* p, const char* label, FAUSTFLOAT* zone) { Get(p).addCheckButton(label, zone); };
    void (*addVerticalSlider)(void*, const char*, FAUSTFLOAT*, float, float, float, float) = [](void* p, const char* label, FAUSTFLOAT* zone, float init, float min, float max, float step) {
      Get(p).addVerticalSlider(label, zone, Widen(init), Widen(min), Widen(max), Widen(step));
    };
    void (*addHorizontalSlider)(void*, const char*, FAUSTFLOAT*, float, float, float, float) = [](void* p, const char* label, FAUSTFLOAT* zone, float init, float min, float max, float step) {
      Get(p).addHorizontalSlider(label, zone, Widen(init), Widen(min), Widen(max), Widen(step));
    };
    void (*addNumEntry)(void*, const char*, FAUSTFLOAT*, float, float, float, float) = [](void* p, const char* label, FAUSTFLOAT* zone, float init, float min, float max, float step) {
      Get(p).addNumEntry(label, zone, Widen(init), Widen(min), Widen(max), Widen(step));
    };
    void (*addHorizontalBargraph)(void*, const char*, FAUSTFLOAT*, float, float) = [](void* p, const char* label, FAUSTFLOAT* zone, float min, float max) {
      Get(p).addHorizontalBargraph(label, zone, Widen(min), Widen(max));
    };
    void (*addVerticalBargraph)(void*, const char*, FAUSTFLOAT*, float, float) = [](void* p, const char* label, FAUSTFLOAT* zone, float min, float max) {
      Get(p).addVerticalBargraph(label, zone, Widen(min), Widen(max));
    };
    void (*addSoundfile)(void*, const char*, const char*, Soundfile**) = [](void* p, const char* label, const char* url, Soundfile** zone) { Get(p).addSoundfile(label, url, zone); };
    void (*declare)(void*, FAUSTFLOAT*, const char*, const char*) = [](void* p, FAUSTFLOAT* zone, const char* key, const char* value) { Get(p).declare(zone, key, value); };

    static UI& Get(void* p) { return *static_cast<UI*>(p); }
  };

  static_assert(sizeof(UIBridge) == sizeof(UIGlue), "UIBridge must have the same members as Faust's UIGlue");

  /** The compiled code, deleted with the last DSP instance that uses it */
  using FactoryPtr = std::shared_ptr<llvm_dsp_factory>;

  class JitDSP final : public ::dsp
  {
  public:
    JitDSP(FactoryPtr pFactory, llvm_dsp* pInstance)
    : mFactory(std::move(pFactory))
    , mInstance(pInstance)
    {
    }

    ~JitDSP() override
    {
      std::lock_guard<std::recursive_mutex> lock(Mutex());
      sAPI.deleteInstance(mInstance);
      mFactory = nullptr;
    }

    int getNumInputs() override { return sAPI.getNumInputs(mInstance); }
    int getNumOutputs() override { return sAPI.getNumOutputs(mInstance); }

    void buildUserInterface(UI* pUI) override
    {
      UIBridge bridge {pUI};
      sAPI.buildUserInterface(mInstance, &bridge);
    }

    int getSampleRate() override { return sAPI.getSampleRate(mInstance); }
    void init(int sampleRate) override { sAPI.init(mInstance, sampleRate); }
    void instanceInit(int sampleRate) override { sAPI.instanceInit(mInstance, sampleRate); }
    void instanceConstants(int sampleRate) override { sAPI.instanceConstants(mInstance, sampleRate); }
    void instanceResetUserInterface() override { sAPI.instanceResetUserInterface(mInstance); }
    void instanceClear() override { sAPI.instanceClear(mInstance); }

    ::dsp* clone() override
    {
      std::lock_guard<std::recursive_mutex> lock(Mutex());
      return new JitDSP(mFactory, sAPI.createInstance(mFactory.get()));
    }

    void metadata(Meta* pMeta) override
    {
      MetaGlue glue;
      buildMetaGlue(&glue, pMeta);
      sAPI.metadata(mInstance, &glue);
    }

    void compute(int count, FAUSTFLOAT** inputs, FAUSTFLOAT** outputs) override { sAPI.compute(mInstance, count, inputs, outputs); }

  private:
    FactoryPtr mFactory;
    llvm_dsp* mInstance;
  };

  /** Messages look like "SwagFaust:3 : ERROR : ..." */
  int FindErrorLine(const std::string& error)
  {
    const std::string prefix = kSourceName;

    for (size_t pos = error.find(prefix); pos != std::string::npos; pos = error.find(prefix, pos + 1))
    {
      const char* p = error.c_str() + pos + prefix.size();

      if (strncmp(p, ".dsp", 4) == 0)
        p += 4;

      while (*p == ' ' || *p == ':')
        p++;

      if (const int line = atoi(p); line > 0)
        return line;
    }

    return 0;
  }

  struct Job
  {
    const std::string& source;
    const std::vector<std::string>& importDirs;
    const std::string& processName;
    Result result;
  };

  void Run(Job& job)
  {
    std::lock_guard<std::recursive_mutex> lock(Mutex());
    const auto start = std::chrono::steady_clock::now();
    Result& result = job.result;

    if (!LoadAPI())
    {
      result.error = sAPI.error;
      return;
    }

    std::vector<const char*> argv { "-double", "-pn", job.processName.c_str() };

    for (const auto& dir : job.importDirs)
    {
      argv.push_back("-I");
      argv.push_back(dir.c_str());
    }

    const int argc = static_cast<int>(argv.size());
    argv.push_back(nullptr);

    std::vector<char> error(kErrorBufferSize + 1, '\0');

    // An empty target means this machine, and -1 the highest optimization level
    FactoryPtr pFactory(sAPI.createFactory(kSourceName, job.source.c_str(), argc, argv.data(), "", error.data(), -1),
                        [](llvm_dsp_factory* p) { if (p) sAPI.deleteFactory(p); });

    if (pFactory)
    {
      if (llvm_dsp* pInstance = sAPI.createInstance(pFactory.get()))
        result.pDSP = new JitDSP(pFactory, pInstance);
      else
        result.error = "Could not create the DSP";
    }
    else
    {
      result.error = error[0] ? error.data() : "Unknown error";
      result.errorLine = FindErrorLine(result.error);
    }

    result.milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  }

  unsigned __stdcall ThreadProc(void* pJob)
  {
    Run(*static_cast<Job*>(pJob));
    return 0;
  }
}

void SetLibraryFile(const std::wstring& dllPath)
{
  std::lock_guard<std::recursive_mutex> lock(Mutex());
  sLibraryFile = dllPath;
}

Result Compile(const std::string& source, const std::vector<std::string>& importDirs, const std::string& processName)
{
  Job job {source, importDirs, processName, {}};

  // Not std::thread, because its stack size can't be set
  const auto thread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, kCompilerStackSize, ThreadProc, &job, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr));

  if (!thread)
  {
    job.result.error = "Could not start the compiler thread";
    return job.result;
  }

  WaitForSingleObject(thread, INFINITE);
  CloseHandle(thread);
  return job.result;
}

ScopedFloatEnv::ScopedFloatEnv()
: mPrev(_mm_getcsr())
{
  _mm_setcsr((mPrev & ~_MM_EXCEPT_MASK) | _MM_MASK_MASK | _MM_FLUSH_ZERO_ON | 0x0040 /* denormals are zero */);
}

ScopedFloatEnv::~ScopedFloatEnv()
{
  _mm_setcsr(mPrev & ~_MM_EXCEPT_MASK);
}

} // namespace faustjit
