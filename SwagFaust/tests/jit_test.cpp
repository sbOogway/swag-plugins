// Tests FaustCompiler without a plug-in: jit_test <faust.dll> <libraries folder> [folder with .dsp files to compile]
#include "../FaustCompiler.h"
#include "faust/gui/UI.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>

static int sFailures = 0;

static void Check(bool ok, const char* what)
{
  printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
  sFailures += !ok;
}

struct Zones : UI
{
  std::vector<std::pair<std::string, double*>> zones;
  void openTabBox(const char*) override {}
  void openHorizontalBox(const char*) override {}
  void openVerticalBox(const char*) override {}
  void closeBox() override {}
  double init = -1, min = -1, max = -1, step = -1; // of the last slider
  void Add(const char* l, double* z) { zones.push_back({l, z}); }
  void addButton(const char* l, double* z) override { Add(l, z); }
  void addCheckButton(const char* l, double* z) override { Add(l, z); }
  void addVerticalSlider(const char* l, double* z, double, double, double, double) override { Add(l, z); }
  void addHorizontalSlider(const char* l, double* z, double i, double a, double b, double s) override { Add(l, z); init = i; min = a; max = b; step = s; }
  void addNumEntry(const char* l, double* z, double, double, double, double) override { Add(l, z); }
  void addHorizontalBargraph(const char*, double*, double, double) override {}
  void addVerticalBargraph(const char*, double*, double, double) override {}
  void addSoundfile(const char*, const char*, Soundfile**) override {}
  void declare(double*, const char*, const char*) override {}
};

int wmain(int argc, wchar_t** argv)
{
  namespace fs = std::filesystem;
  faustjit::SetLibraryFile(argv[1]);
  const auto libs = fs::path(argv[2]).u8string();
  const std::vector<std::string> dirs {std::string(libs.begin(), libs.end())};

  const int n = 512;
  std::vector<double> inL(n), inR(n), outL(n), outR(n);
  for (int i = 0; i < n; i++) { inL[i] = std::sin(i * 0.1); inR[i] = -inL[i]; }
  double* in[] {inL.data(), inR.data()};
  double* out[] {outL.data(), outR.data()};

  auto r = faustjit::Compile("process = par(i, 2, *(hslider(\"gain\", 0.5, 0, 1, 0.01)));", dirs);
  printf("      first compile, with loading the DLL: %.0f ms %s\n", r.milliseconds, r.error.c_str());
  Check(r.pDSP != nullptr, "compiles a gain");
  if (!r.pDSP) return 1;

  std::unique_ptr<dsp> pGain(r.pDSP);
  pGain->init(48000);
  Check(pGain->getNumInputs() == 2 && pGain->getNumOutputs() == 2, "is stereo");
  pGain->compute(n, in, out);
  bool ok = true;
  for (int i = 0; i < n; i++) ok = ok && outL[i] == inL[i] * 0.5 && outR[i] == inR[i] * 0.5;
  Check(ok, "halves the signal exactly, in double precision");

  Zones zones;
  pGain->buildUserInterface(&zones);
  Check(zones.zones.size() == 1 && zones.zones[0].first == "gain", "reports its slider");
  printf("      init %g, min %g, max %g, step %g, value %g\n", zones.init, zones.min, zones.max, zones.step, *zones.zones[0].second);
  Check(zones.init == 0.5 && zones.min == 0 && zones.max == 1 && zones.step == 0.01, "reports the range of its slider");
  *zones.zones.at(0).second = 0.25;
  std::unique_ptr<dsp> pClone(pGain->clone());
  pClone->init(48000);
  pGain->compute(n, in, out);
  Check(outL[7] == inL[7] * 0.25, "follows the slider");
  pGain.reset();
  pClone->compute(n, in, out);
  Check(outL[7] == inL[7] * 0.5, "a clone outlives the original");
  pClone.reset();

  const char* reverb = "import(\"stdfaust.lib\");\nprocess = _,_ : dm.zita_light : dm.zita_light : dm.zita_light : dm.zita_light;";
  r = faustjit::Compile(reverb, dirs);
  printf("      4 reverbs compile in %.0f ms %s\n", r.milliseconds, r.error.c_str());
  if (r.pDSP)
  {
    r.pDSP->init(48000);
    const auto t = std::chrono::steady_clock::now();
    const int blocks = 48000 * 10 / n;
    for (int b = 0; b < blocks; b++) r.pDSP->compute(n, in, out);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    printf("      4 reverbs use %.2f%% of a core\n", ms / 100.);
    delete r.pDSP;
  }

  for (const char* bad : {"import(\"stdfaust.lib\");\nprocess = fi.lowpass(2, cutof);", "process = _ :\n\n;", "a = 1;\nb = 2;\nprocess = _,_ : _;", "import(\"nope.lib\");\nprocess = _;", "process = fi.nope(3);", ""})
  {
    r = faustjit::Compile(bad, dirs);
    Check(!r.pDSP && !r.error.empty(), "rejects bad code");
    printf("      line %d: [%s]\n", r.errorLine, r.error.c_str());
    delete r.pDSP;
  }

  if (argc > 3)
  {
    int total = 0, failed = 0; double slowest = 0; std::string slowestName;
    for (const auto& e : fs::recursive_directory_iterator(argv[3]))
    {
      if (e.path().extension() != ".dsp") continue;
      std::ifstream f(e.path(), std::ios::binary); std::stringstream s; s << f.rdbuf();
      auto d = dirs; d.push_back(e.path().parent_path().string());
      r = faustjit::Compile(s.str(), d);
      total++;
      if (r.milliseconds > slowest) { slowest = r.milliseconds; slowestName = e.path().filename().string(); }
      if (!r.pDSP) { failed++; printf("      %s: %s\n", e.path().filename().string().c_str(), r.error.substr(0, 200).c_str()); continue; }
      r.pDSP->init(48000);
      delete r.pDSP;
    }
    printf("      examples: %d of %d compiled, slowest %s %.0f ms\n", total - failed, total, slowestName.c_str(), slowest);
  }

  printf("%d failure(s)\n", sFailures);
  return sFailures;
}
