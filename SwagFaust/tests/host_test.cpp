// A minimal VST3 host that checks the sound, the saved state and the editor of the plug-in: host_test <path of the binary in the .vst3 bundle> [synth]
#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

static int sFailures = 0;

// The names that FL Studio shows for the plug-ins (PLUG_NAME in config.h)
#define PLUG_DISPLAY_EFFECT "SwagFaust"
#define PLUG_DISPLAY_SYNTH "SwagFaust Synth"

static void Check(bool ok, const char* what)
{
  printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
  fflush(stdout);
  sFailures += !ok;
}

struct Handler : IComponentHandler
{
  int restarts = 0;
  tresult PLUGIN_API beginEdit(ParamID) override { return kResultOk; }
  tresult PLUGIN_API performEdit(ParamID, ParamValue) override { return kResultOk; }
  tresult PLUGIN_API endEdit(ParamID) override { return kResultOk; }
  tresult PLUGIN_API restartComponent(int32) override { restarts++; return kResultOk; }
  tresult PLUGIN_API queryInterface(const TUID, void** obj) override { *obj = nullptr; return kNoInterface; }
  uint32 PLUGIN_API addRef() override { return 1; }
  uint32 PLUGIN_API release() override { return 1; }
};

struct Frame : IPlugFrame
{
  tresult PLUGIN_API resizeView(IPlugView*, ViewRect*) override { return kResultOk; }
  tresult PLUGIN_API queryInterface(const TUID, void** obj) override { *obj = nullptr; return kNoInterface; }
  uint32 PLUGIN_API addRef() override { return 1; }
  uint32 PLUGIN_API release() override { return 1; }
};

/** A host that takes all the keys for itself. Only the editor's hook can get them first */
static int sKeysSeenByHost = 0;

static void Pump(int ms)
{
  const ULONGLONG end = GetTickCount64() + ms;

  while (GetTickCount64() < end)
  {
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
    {
      if (msg.message >= WM_KEYFIRST && msg.message <= WM_KEYLAST)
      {
        sKeysSeenByHost++;
        continue;
      }
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    Sleep(1);
  }
}

struct Instance
{
  Handler handler;
  HostApplication host;
  IComponent* pComponent = nullptr;
  IAudioProcessor* pProcessor = nullptr;
  IEditController* pController = nullptr;

  Instance(IPluginFactory* pFactory)
  {
    for (int i = 0; i < pFactory->countClasses() && !pComponent; i++)
    {
      PClassInfo info;
      pFactory->getClassInfo(i, &info);
      if (!strcmp(info.category, kVstAudioEffectClass))
        pFactory->createInstance(info.cid, IComponent::iid, reinterpret_cast<void**>(&pComponent));
    }

    pComponent->initialize(&host);
    pComponent->queryInterface(IAudioProcessor::iid, reinterpret_cast<void**>(&pProcessor));
    pComponent->queryInterface(IEditController::iid, reinterpret_cast<void**>(&pController));
    pController->setComponentHandler(&handler);

    ProcessSetup setup {kRealtime, kSample32, 512, 48000.};
    pProcessor->setupProcessing(setup);
    pComponent->activateBus(kAudio, kInput, 0, true); // the synth has no inputs: then this does nothing
    pComponent->activateBus(kAudio, kOutput, 0, true);
    pComponent->activateBus(kEvent, kInput, 0, true);
    pComponent->setActive(true);
    pProcessor->setProcessing(true);
  }

  ~Instance()
  {
    pProcessor->setProcessing(false);
    pComponent->setActive(false);
    pController->setComponentHandler(nullptr);
    pController->release();
    pProcessor->release();
    pComponent->terminate();
    pComponent->release();
  }

  /** @return The level of a sine wave after the plug-in, relative to its input. NaN if any sample is. Optionally changes a parameter first */
  double Gain(double frequency, int paramID = -1, double value = 0.)
  {
    double sumIn = 0., sumOut = 0.;

    for (int block = 0; block < 100; block++)
    {
      float inL[512], inR[512], outL[512] = {}, outR[512] = {};
      for (int i = 0; i < 512; i++)
        inL[i] = inR[i] = static_cast<float>(0.25 * std::sin(6.283185307 * frequency * (block * 512 + i) / 48000.));

      float* ins[] {inL, inR};
      float* outs[] {outL, outR};
      AudioBusBuffers in, out;
      in.numChannels = out.numChannels = 2;
      in.channelBuffers32 = ins;
      out.channelBuffers32 = outs;

      ParameterChanges changes;
      if (block == 0 && paramID >= 0)
      {
        int32 index = 0;
        changes.addParameterData(static_cast<ParamID>(paramID), index)->addPoint(0, value, index);
      }

      ProcessData data;
      data.processMode = kRealtime;
      data.symbolicSampleSize = kSample32;
      data.numSamples = 512;
      data.numInputs = data.numOutputs = 1;
      data.inputs = &in;
      data.outputs = &out;
      data.inputParameterChanges = &changes;
      pProcessor->process(data);

      if (block >= 50) // after the sliders' smoothing
      {
        for (int i = 0; i < 512; i++)
        {
          sumIn += 2. * inL[i] * inL[i];
          sumOut += outL[i] * outL[i] + outR[i] * outR[i];
        }
      }
    }

    return std::sqrt(sumOut / sumIn);
  }

  struct Note
  {
    int frame; // from the start
    int pitch;
    bool on;
    double velocity = 1.;
  };

  /** Plays notes on the synth. A parameter can be changed at a frame too
   * @return The left channel. The right one has to be the same, for the code that is tested here */
  std::vector<float> Play(int nFrames, const std::vector<Note>& notes, int paramID = -1, double value = 0., int paramFrame = 0)
  {
    std::vector<float> left(nFrames), right(nFrames);

    for (int start = 0; start < nFrames; start += 512)
    {
      const int n = std::min(512, nFrames - start);
      float* outs[] {left.data() + start, right.data() + start};
      AudioBusBuffers out;
      out.numChannels = 2;
      out.channelBuffers32 = outs;

      EventList events;
      for (const Note& note : notes)
      {
        if (note.frame < start || note.frame >= start + n)
          continue;
        Event e = {};
        e.sampleOffset = note.frame - start;
        e.type = note.on ? Event::kNoteOnEvent : Event::kNoteOffEvent;
        if (note.on)
        {
          e.noteOn.pitch = static_cast<int16>(note.pitch);
          e.noteOn.velocity = static_cast<float>(note.velocity);
          e.noteOn.noteId = -1;
        }
        else
        {
          e.noteOff.pitch = static_cast<int16>(note.pitch);
          e.noteOff.noteId = -1;
        }
        events.addEvent(e);
      }

      ParameterChanges changes;
      if (paramID >= 0 && paramFrame >= start && paramFrame < start + n)
      {
        int32 index = 0;
        changes.addParameterData(static_cast<ParamID>(paramID), index)->addPoint(paramFrame - start, value, index);
      }

      ProcessData data;
      data.processMode = kRealtime;
      data.symbolicSampleSize = kSample32;
      data.numSamples = n;
      data.numInputs = 0;
      data.numOutputs = 1;
      data.outputs = &out;
      data.inputEvents = &events;
      data.inputParameterChanges = &changes;
      pProcessor->process(data);
    }

    sStereoMismatch = sStereoMismatch || left != right;
    return left;
  }

  static inline bool sStereoMismatch = false;

  /** Sets every parameter to its default, as a host would */
  void ResetParams()
  {
    ParameterChanges changes;
    for (int i = 0; i < pController->getParameterCount(); i++)
    {
      ParameterInfo info = {};
      pController->getParameterInfo(i, info);
      if (info.flags & ParameterInfo::kIsBypass)
        continue;
      int32 index = 0;
      changes.addParameterData(info.id, index)->addPoint(0, info.defaultNormalizedValue, index);
    }

    float left[64] = {}, right[64] = {};
    float* bufs[] {left, right};
    AudioBusBuffers in, out;
    in.numChannels = out.numChannels = 2;
    in.channelBuffers32 = out.channelBuffers32 = bufs;
    ProcessData data;
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = 64;
    data.numInputs = data.numOutputs = 1;
    data.inputs = &in;
    data.outputs = &out;
    data.inputParameterChanges = &changes;
    pProcessor->process(data);
  }

  std::string GetState()
  {
    MemoryStream stream;
    pComponent->getState(&stream);
    return std::string(stream.getData(), static_cast<size_t>(stream.getSize()));
  }

  bool SetState(const std::string& state)
  {
    MemoryStream stream(const_cast<char*>(state.data()), static_cast<TSize>(state.size()));
    const bool ok = pComponent->setState(&stream) == kResultOk;
    Pump(100); // the plug-in tells the host about parameter changes from a timer
    return ok;
  }

  std::string ParamName(int id)
  {
    // The order of the list is up to the plug-in: its bypass parameter is in there too
    ParameterInfo info = {};
    for (int i = 0; i < pController->getParameterCount(); i++)
    {
      pController->getParameterInfo(i, info);
      if (info.id == static_cast<ParamID>(id))
        break;
    }
    std::string name;
    for (int i = 0; i < 128 && info.title[i]; i++)
      name += static_cast<char>(info.title[i]);
    return name;
  }
};

static double Rms(const std::vector<float>& v, int from, int to)
{
  double sum = 0.;
  for (int i = from; i < to; i++)
    sum += v[i] * v[i];
  return std::sqrt(sum / (to - from));
}

/** From the rising zero crossings */
static double Frequency(const std::vector<float>& v, int from, int to)
{
  int first = -1, last = -1, n = 0;
  for (int i = from + 1; i < to; i++)
  {
    if (v[i - 1] < 0.f && v[i] >= 0.f)
    {
      if (first < 0)
        first = i;
      last = i;
      n++;
    }
  }
  return n > 1 ? (n - 1) * 48000. / (last - first) : 0.;
}

/** Makes a state as if the code had been compiled and the first parameter changed (unless that is NaN) */
static std::string WithCode(const std::string& state, const std::string& code, double firstParam)
{
  const size_t text = std::min(state.find("import("), state.find("declare ")) - sizeof(int);
  int length = 0;
  memcpy(&length, state.data() + text, sizeof(int));
  const size_t running = text + sizeof(int) + length;
  memcpy(&length, state.data() + running, sizeof(int));
  std::string params = state.substr(running + sizeof(int) + length);
  if (!std::isnan(firstParam))
    memcpy(params.data(), &firstParam, sizeof(double));

  const int newLength = static_cast<int>(code.size());
  const std::string str = std::string(reinterpret_cast<const char*>(&newLength), sizeof(int)) + code;
  return state.substr(0, text) + str + str + params;
}

static HWND FindScintilla(HWND parent)
{
  HWND found = nullptr;
  EnumChildWindows(parent, [](HWND h, LPARAM p) -> BOOL {
    wchar_t name[64];
    GetClassNameW(h, name, 64);
    if (wcscmp(name, L"Scintilla"))
      return TRUE;
    *reinterpret_cast<HWND*>(p) = h;
    return FALSE;
  }, reinterpret_cast<LPARAM>(&found));
  return found;
}

static void TestEditor(Instance& plug)
{
  WNDCLASSW wc = {};
  wc.lpfnWndProc = DefWindowProcW;
  wc.lpszClassName = L"HostTest";
  RegisterClassW(&wc);

  // Off the screen, and it never becomes the active window
  HWND window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"HostTest", L"", WS_POPUP | WS_CLIPCHILDREN, -4000, -4000, 1100, 680, nullptr, nullptr, nullptr, nullptr);
  ShowWindow(window, SW_SHOWNOACTIVATE);

  for (int round = 1; round <= 3; round++)
  {
    Frame frame;
    IPlugView* pView = plug.pController->createView(ViewType::kEditor);
    pView->setFrame(&frame);
    const bool attached = pView->attached(window, kPlatformTypeHWND) == kResultTrue;
    Pump(200);
    HWND sci = FindScintilla(window);
    Check(attached && sci, "opens the editor");

    // A picture of the editor, to look at
    static bool sShot = false;
    if (const char* shot = getenv("HOST_TEST_SHOT"); shot && !sShot && (sShot = true))
    {
      Pump(300);
      HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
      HBITMAP bitmap = CreateCompatibleBitmap(screen, 1100, 680);
      SelectObject(dc, bitmap);
      PrintWindow(window, dc, PW_RENDERFULLCONTENT);
      BITMAPINFOHEADER bi = {sizeof(bi), 1100, -680, 1, 24, BI_RGB};
      std::vector<char> pixels(((1100 * 3 + 3) & ~3) * 680);
      GetDIBits(dc, bitmap, 0, 680, pixels.data(), reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS);
      BITMAPFILEHEADER bf = {0x4D42, static_cast<DWORD>(sizeof(bf) + sizeof(bi) + pixels.size()), 0, 0, sizeof(bf) + sizeof(bi)};
      std::ofstream file(shot, std::ios::binary);
      file.write(reinterpret_cast<char*>(&bf), sizeof(bf));
      file.write(reinterpret_cast<char*>(&bi), sizeof(bi));
      file.write(pixels.data(), pixels.size());
      DeleteObject(bitmap);
      DeleteDC(dc);
      ReleaseDC(nullptr, screen);
    }

    if (sci)
    {
      const auto before = SendMessageW(sci, 2006, 0, 0); // SCI_GETLENGTH
      SendMessageW(sci, 2318, 0, 0);                     // SCI_DOCUMENTEND
      const int seen = sKeysSeenByHost;

      for (const int vk : std::vector<int> {'A', 'B', 'C', VK_BACK, VK_SPACE, VK_RETURN})
      {
        PostMessageW(sci, WM_KEYDOWN, vk, 1);
        Pump(20);
        PostMessageW(sci, WM_KEYUP, vk, static_cast<LPARAM>(0xC0000001));
        Pump(20);
      }

      const auto after = SendMessageW(sci, 2006, 0, 0);
      printf("      round %d: length %lld -> %lld, keys seen by the host: %d\n", round, (long long) before, (long long) after, sKeysSeenByHost - seen);
      Check(after == before + 4 && sKeysSeenByHost == seen, "gets the keys before a host that takes them all");

      // Autocomplete works in every editor, not only the first one
      for (const int vk : std::vector<int> {'F', 'I', VK_OEM_PERIOD, 'L'})
      {
        PostMessageW(sci, WM_KEYDOWN, vk, 1);
        Pump(20);
      }
      HWND list = nullptr;
      EnumThreadWindows(GetCurrentThreadId(), [](HWND h, LPARAM p) -> BOOL {
        wchar_t name[64];
        GetClassNameW(h, name, 64);
        if (!wcscmp(name, L"ListBoxX") && IsWindowVisible(h))
          *reinterpret_cast<HWND*>(p) = h;
        return TRUE;
      }, reinterpret_cast<LPARAM>(&list));
      Check(list != nullptr, "shows the autocomplete list");
      PostMessageW(sci, WM_KEYDOWN, VK_ESCAPE, 1);
      PostMessageW(sci, WM_KEYDOWN, VK_RETURN, 1);
      Pump(50);

      PostMessageW(sci, WM_KEYDOWN, VK_F5, 1);
      Pump(50);
      Check(sKeysSeenByHost == seen + 1, "leaves function keys to the host");
    }

    pView->removed();
    pView->release();
    Pump(50);
    Check(!FindScintilla(window), "closes the editor");
  }

  DestroyWindow(window);
}

/** Every example compiles, and works */
template <typename F>
static void TestExamples(Instance& plug, const std::string& state, const std::filesystem::path& dir, F works)
{
  int n = 0;
  for (const auto& entry : std::filesystem::directory_iterator(dir))
  {
    std::ifstream file(entry.path(), std::ios::binary);
    const std::string code((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    // If the code doesn't compile, the plug-in keeps the code before it, so that is one without controls
    plug.SetState(WithCode(state, "process = 0;", NAN)); // works in the effect and the synth
    plug.SetState(WithCode(state, code, NAN));
    const bool compiled = plug.ParamName(0) != "Unused 1";
    const bool ok = compiled && works();
    printf("      %s %s\n", ok ? "ok  " : "FAIL", entry.path().filename().string().c_str());
    sFailures += !ok;
    n++;
  }
  Check(n > 0, "has examples");
}

static void TestEffect(IPluginFactory* pFactory, const std::filesystem::path& examples)
{
  const ULONGLONG start = GetTickCount64();
  Instance a(pFactory);
  printf("      created in %llu ms\n", GetTickCount64() - start);

  printf("      parameters: %s, %s, %s, %s\n", a.ParamName(0).c_str(), a.ParamName(1).c_str(), a.ParamName(2).c_str(), a.ParamName(3).c_str());
  Check(a.ParamName(0) == "Cutoff" && a.ParamName(2) == "Gain", "has the parameters of the default code");
  const double low = a.Gain(200.), high = a.Gain(15000.);
  printf("      default filter: %.3f at 200 Hz, %.4f at 15 kHz\n", low, high);
  Check(low > 0.95 && low < 1.1 && high < 0.05, "filters");
  Check(a.Gain(15000., 0, 1.) > 5. * high, "the cutoff can be automated");

  const std::string state = a.GetState();
  const std::string gainCode = "import(\"stdfaust.lib\");\nprocess = *(hslider(\"level\", 0.25, 0, 1, 0.01));"; // mono

  Instance b(pFactory);
  Check(b.SetState(WithCode(state, gainCode, 0.5)), "restores a state");
  Check(b.ParamName(0) == "level" && b.ParamName(1) == "Unused 2", "has the parameters of the restored code");
  Check(std::abs(b.Gain(1000.) - 0.5) < 1e-3, "restores the parameter values, and runs mono code on both channels");
  Check(b.handler.restarts > 0, "tells the host that the parameters changed");
  Check(std::abs(b.Gain(1000., 0, 0.75) - 0.75) < 1e-3, "the restored parameter can be automated");

  const std::string broken = WithCode(state, "import(\"not_here.lib\");\nprocess = par(i, 2, foo);", 0.123);
  b.SetState(broken);
  Check(b.GetState() == broken, "keeps a state that doesn't compile as it is");
  Check(!std::isnan(b.Gain(1000.)), "and still works");
  b.SetState(WithCode(state, gainCode, 0.5));
  Check(std::abs(b.Gain(1000.) - 0.5) < 1e-3, "recovers from it");

  // Code without inputs makes sound of its own
  b.SetState(WithCode(state, "import(\"stdfaust.lib\");\nprocess = os.osc(440) * 0.1;", NAN));
  Check(std::abs(b.Gain(1000.) - 0.4) < 0.01, "runs code without inputs");

  TestExamples(b, state, examples, [&b]() { const double g = b.Gain(1000.); return !std::isnan(g) && g < 100.; });

  b.SetState(WithCode(state, gainCode, 0.5));
  TestEditor(b);
  Check(std::abs(b.Gain(1000.) - 0.5) < 1e-3, "sounds the same after that");
}

static void TestSynth(IPluginFactory* pFactory, const std::filesystem::path& examples)
{
  Instance a(pFactory);
  std::string names;
  for (int i = 0; i < 12; i++)
    names += a.ParamName(i) + (i < 11 ? ", " : "");
  printf("      parameters: %s\n", names.c_str());
  Check(a.ParamName(0) == "Cutoff" && a.ParamName(1) == "Detune" && a.ParamName(2) == "Release", "has the parameters of the default code");
  Check(names.find("freq") == std::string::npos && names.find("gate") == std::string::npos && names.find("gain") == std::string::npos &&
        names.find("Panic") == std::string::npos, "the notes' controls aren't parameters");

  Check(Rms(a.Play(48000, {}), 0, 48000) < 1e-6, "is silent without notes");
  if (getenv("HOST_TEST_SHOT"))
    TestEditor(a);
  auto out = a.Play(48000, {{0, 60, true}, {24000, 60, false}});
  printf("      default synth: %.3f while the note plays\n", Rms(out, 4800, 24000));
  Check(Rms(out, 4800, 24000) > 0.02, "plays a note");

  const std::string state = a.GetState();
  const std::string sine = R"(declare options "[nvoices:4]";
import("stdfaust.lib");
level = hslider("[0]level", 1, 0, 1, 0.01);
freq = hslider("freq", 440, 20, 20000, 0.01);
gain = hslider("gain", 0.5, 0, 1, 0.01);
gate = button("gate");
process = os.osc(freq) * gain * level * en.asr(0.001, 1, 0.002, gate);
)";

  Instance b(pFactory);
  Check(b.SetState(WithCode(state, sine, 0.5)), "restores a state");
  Instance::sStereoMismatch = false; // the reverb of the default code is stereo
  Check(b.ParamName(0) == "level" && b.ParamName(1) == "Unused 2", "has the parameters of the restored code");

  out = b.Play(24000, {{0, 69, true}});
  const double single = Rms(out, 2400, 24000);
  printf("      A4: %.2f Hz, level %.4f\n", Frequency(out, 2400, 24000), single);
  Check(std::abs(Frequency(out, 2400, 24000) - 440.) < 1., "plays the note's frequency");
  Check(std::abs(single - 0.5 / std::sqrt(2.)) < 0.005, "the velocity and the restored parameter reach the voice");

  out = b.Play(24000, {{0, 69, false}});
  Check(Rms(out, 2400, 24000) < 1e-5, "stops the note");

  out = b.Play(48000, {{0, 69, true}, {0, 76, true}, {24000, 69, false}, {24000, 76, false}});
  printf("      two notes: level %.4f\n", Rms(out, 2400, 24000));
  Check(std::abs(Rms(out, 2400, 24000) / single - std::sqrt(2.)) < 0.05, "plays two notes at once");
  Check(Rms(out, 26400, 48000) < 1e-5, "and stops both");

  out = b.Play(24000, {{0, 69, true, 0.5}, {12000, 69, false}}, 0, 0.25, 6000);
  printf("      half velocity: %.4f, then the level parameter at 0.25: %.4f\n", Rms(out, 2400, 6000), Rms(out, 7200, 12000));
  Check(std::abs(Rms(out, 2400, 6000) - single * 0.5) < 0.01, "plays softer notes softer");
  Check(std::abs(Rms(out, 7200, 12000) - single * 0.25) < 0.01, "a parameter that is automated reaches every voice");

  out = b.Play(1024, {{300, 69, true}, {1000, 69, false}}, 0, 0.5, 0);
  int first = -1;
  for (int i = 0; i < 1024 && first < 0; i++)
    if (out[i] != 0.f)
      first = i;
  printf("      the note at frame 300 starts at frame %d\n", first);
  Check(first == 300 || first == 301, "plays notes exactly in time");
  b.Play(24000, {});

  std::vector<Instance::Note> many;
  for (int i = 0; i < 8; i++)
    many.push_back({i * 100, 60 + i, true});
  for (int i = 0; i < 8; i++)
    many.push_back({20000, 60 + i, false});
  out = b.Play(24000, many);
  Check(!std::isnan(Rms(out, 0, 24000)) && Rms(out, 2400, 20000) > single, "plays more notes than it has voices");

  b.SetState(WithCode(state, std::string(sine) + "effect = *(0.5);\n", 1.));
  out = b.Play(24000, {{0, 69, true}, {12000, 69, false}});
  Check(std::abs(Rms(out, 2400, 12000) - single) < 0.01, "has an effect after the voices");

  const std::string broken = WithCode(state, std::string(sine) + "effect = no_such_thing;\n", 0.5);
  b.SetState(broken);
  Check(b.GetState() == broken, "keeps a state that doesn't compile as it is");
  b.SetState(WithCode(state, "import(\"stdfaust.lib\");\nprocess = _ * 2;\n", 0.5));
  Check(b.ParamName(0) == "level", "doesn't accept a voice with inputs");
  b.SetState(WithCode(state, sine, 0.5));
  Check(std::abs(Rms(b.Play(24000, {{0, 69, true}, {12000, 69, false}}), 2400, 12000) - single) < 0.01, "recovers from that");

  Check(!Instance::sStereoMismatch, "plays mono voices on both channels");

  TestExamples(b, state, examples, [&b]() {
    auto played = b.Play(48000, {{0, 48, true}, {0, 60, true}, {24000, 48, false}, {24000, 60, false}});
    const double level = Rms(played, 0, 24000);
    b.Play(96000, {}); // until it is quiet
    return level > 1e-3 && level < 2.;
  });

  b.SetState(WithCode(state, sine, 0.5));
  TestEditor(b);
  Check(std::abs(Rms(b.Play(24000, {{0, 69, true}, {12000, 69, false}}), 2400, 12000) - single) < 0.01, "sounds the same after that");
}

#pragma mark - FL Studio presets

/** Writes FL Studio presets (.fst), with the state of the plug-in after it has compiled each example.
 * The format is FL's project format: a header and events. The plug-in is in event 213, as the records of FL's plug-in wrapper.
 * This is what FL Studio writes itself (from its plug-in database entries and projects), without the window and mixer settings */
namespace fst
{
  void Event(std::string& out, uint8_t id, const std::string& data)
  {
    out += static_cast<char>(id);
    size_t size = data.size(); // id >= 192: the size is a variable length number
    do
    {
      uint8_t b = size & 0x7F;
      size >>= 7;
      out += static_cast<char>(b | (size ? 0x80 : 0));
    } while (size);
    out += data;
  }

  std::string Utf16(const std::string& str)
  {
    std::string out;
    for (const char c : str + '\0')
      out += std::string {c, '\0'};
    return out;
  }

  template <typename T>
  std::string Bytes(T value)
  {
    return std::string(reinterpret_cast<const char*>(&value), sizeof(T));
  }

  void Record(std::string& out, uint32_t id, const std::string& data)
  {
    out += Bytes(id) + Bytes(static_cast<uint64_t>(data.size())) + data;
  }

  std::string Hex(const char* hex)
  {
    std::string out;
    for (; hex[0] && hex[1]; hex += 2)
      out += static_cast<char>(std::stoi(std::string(hex, 2), nullptr, 16));
    return out;
  }

  std::string Preset(bool synth, const PClassInfo& info, const std::string& vendor, const std::string& bundleName, const std::string& displayName,
                     const std::string& path, const std::string& state)
  {
    std::string vst3;
    Record(vst3, 0x01, Hex("01") + std::string(63, '\0'));
    Record(vst3, 0x03, state);   // the component's state
    Record(vst3, 0x02, "");      // the controller's (iPlug2 has none)

    std::string wrapper = Bytes<uint32_t>(10);
    Record(wrapper, 0x01, Hex("ffffffffffffffff0c0000000000000000000000"));
    Record(wrapper, 0x02, Hex("00ffffffffffffffff087d5000000000000100000000000000"));
    Record(wrapper, 0x1e, Hex("01000000010000000000000000000000"));
    Record(wrapper, 0x1f, Hex("000000000100000000000000"));
    Record(wrapper, 0x20, Hex("000000000100000000000000"));
    Record(wrapper, 0x32, Hex(synth ? "08000000000000000000000000000000" : "07000000000000000000000000000000")); // generator or effect
    Record(wrapper, 0x34, std::string(info.cid, sizeof(TUID)));
    Record(wrapper, 0x36, bundleName); // what FL Studio writes there
    Record(wrapper, 0x37, path);
    Record(wrapper, 0x38, vendor);
    Record(wrapper, 0x35, Bytes<uint32_t>(1) + vst3);

    std::string events;
    Event(events, 199, std::string("11.5.5") + '\0');
    events += Hex("1c03");
    Event(events, 201, Utf16("Fruity Wrapper"));
    Event(events, 212, Hex(synth ? "0000000000000000020000000000000010" : "0000000000000000020000000000000000") + std::string(35, '\0'));
    Event(events, 203, Utf16(displayName));
    Event(events, 213, wrapper);

    return "FLhd" + Bytes<uint32_t>(6) + Hex("300002003000") + "FLdt" + Bytes<uint32_t>(static_cast<uint32_t>(events.size())) + events;
  }
}

/** host_test <binary> presets <examples folder> <output folder> [synth] */
static int MakePresets(IPluginFactory* pFactory, const std::filesystem::path& binary, const std::filesystem::path& examples, const std::filesystem::path& outDir, bool synth)
{
  PFactoryInfo factoryInfo;
  pFactory->getFactoryInfo(&factoryInfo);
  PClassInfo info;
  for (int i = 0; i < pFactory->countClasses(); i++)
  {
    pFactory->getClassInfo(i, &info);
    if (!strcmp(info.category, kVstAudioEffectClass))
      break;
  }

  // Where FL Studio finds the plug-in when it is installed
  const std::string name = binary.stem().string();
  char common[MAX_PATH] = {};
  GetEnvironmentVariableA("CommonProgramW6432", common, MAX_PATH);
  const std::string path = std::string(common) + "\\VST3\\" + name + ".vst3\\Contents\\x86_64-win\\" + name + ".vst3";

  Instance plug(pFactory);
  const std::string state = plug.GetState();
  std::filesystem::create_directories(outDir);
  int n = 0;

  for (const auto& entry : std::filesystem::directory_iterator(examples))
  {
    std::ifstream file(entry.path(), std::ios::binary);
    const std::string code((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    plug.SetState(WithCode(state, "process = 0;", NAN)); // without controls, so a failed compilation is noticed
    plug.SetState(WithCode(state, code, NAN));

    if (plug.ParamName(0) == "Unused 1")
    {
      printf("FAIL  %s doesn't compile\n", entry.path().filename().string().c_str());
      return 1;
    }

    plug.ResetParams();
    const std::string preset = fst::Preset(synth, info, factoryInfo.vendor, name, synth ? PLUG_DISPLAY_SYNTH : PLUG_DISPLAY_EFFECT, path, plug.GetState());
    std::ofstream out(outDir / (entry.path().stem().string() + ".fst"), std::ios::binary);
    out.write(preset.data(), static_cast<std::streamsize>(preset.size()));
    printf("      %s\n", (outDir / (entry.path().stem().string() + ".fst")).string().c_str());
    n++;
  }

  return n > 0 ? 0 : 1;
}

int main(int argc, char** argv)
{
  // Like hosts that are written in Delphi, which FL Studio is: division by zero etc. raise exceptions on the main thread
  _controlfp_s(nullptr, 0, 0);
  unsigned int control = 0;
  _controlfp_s(&control, _MCW_EM & ~(_EM_ZERODIVIDE | _EM_INVALID | _EM_OVERFLOW), _MCW_EM);

  OleInitialize(nullptr);

  const bool presets = argc > 4 && !strcmp(argv[2], "presets");
  const bool synth = (argc > 2 && !strcmp(argv[2], "synth")) || (presets && argc > 5 && !strcmp(argv[5], "synth"));
  // The examples are in the source folder: build-win/tests/host_test.exe -> resources
  wchar_t exe[MAX_PATH] = {};
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  const auto examples = std::filesystem::path(exe).parent_path().parent_path().parent_path() / "resources" / (synth ? "synth-examples" : "examples");

  for (int load = 1; load <= 2; load++) // hosts unload plug-ins and load them again
  {
    HMODULE module = LoadLibraryExA(argv[1], nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    Check(module != nullptr, "loads");
    if (!module)
      return 1;

    if (auto init = reinterpret_cast<bool (*)()>(GetProcAddress(module, "InitDll")))
      init();

    IPluginFactory* pFactory = reinterpret_cast<IPluginFactory* (*)()>(GetProcAddress(module, "GetPluginFactory"))();

    if (presets)
    {
      const int result = MakePresets(pFactory, argv[1], argv[3], argv[4], synth);
      pFactory->release();
      return result;
    }

    if (synth)
      TestSynth(pFactory, examples);
    else
      TestEffect(pFactory, examples);

    pFactory->release();

    if (auto exit = reinterpret_cast<bool (*)()>(GetProcAddress(module, "ExitDll")))
      exit();

    FreeLibrary(module);
    Pump(50);
  }

  printf("%d failure(s)\n", sFailures);
  return sFailures;
}
