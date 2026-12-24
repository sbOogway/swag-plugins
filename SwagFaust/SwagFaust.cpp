#include "SwagFaust.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
#include "IGraphicsFaustUI.h"
#include "SwagFaustUI.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace
{
  constexpr int kStateVersion = 1;

  constexpr char kDefaultEffect[] = R"(import("stdfaust.lib");

// Ctrl+Enter compiles. The controls on the right are the sliders in the code
cutoff = hslider("[0]Cutoff[unit:Hz][scale:log][style:knob]", 2000, 20, 20000, 1) : si.smoo;
reso = hslider("[1]Resonance[style:knob]", 1, 0.5, 10, 0.01) : si.smoo;
gain = hslider("[2]Gain[unit:dB][style:knob]", 0, -24, 24, 0.1) : ba.db2linear : si.smoo;

filter = fi.resonlp(cutoff, reso, gain);

// Two inputs and two outputs, for left and right
process = par(i, 2, filter);
)";

  constexpr char kDefaultSynth[] = R"(declare options "[nvoices:8]";
import("stdfaust.lib");

// process is one voice. Every note plays its own copy, and sets its freq, gain (from the velocity) and gate
freq = hslider("freq", 440, 20, 20000, 0.01);
gain = hslider("gain", 0.5, 0, 1, 0.01);
gate = button("gate");

// The other sliders are the controls on the right. Ctrl+Enter compiles
cutoff = hslider("[0]Cutoff[unit:Hz][scale:log][style:knob]", 2500, 50, 16000, 1) : si.smoo;
detune = hslider("[1]Detune[style:knob]", 0.3, 0, 1, 0.01) : si.smoo;
release = hslider("[2]Release[unit:s][style:knob]", 0.4, 0.01, 4, 0.01);

oscs = os.sawtooth(freq * (1 + detune * 0.01)) + os.sawtooth(freq * (1 - detune * 0.01));
envelope = en.adsr(0.005, 0.3, 0.6, release, gate);
process = oscs * 0.25 * gain * envelope : fi.lowpass(2, cutoff);

// Optional: what plays after all the voices, once
effect = dm.zita_light;
)";

  constexpr const char* kDefaultCode = kIsSynth ? kDefaultSynth : kDefaultEffect;

  enum ECtrlTags
  {
    kCtrlTagBackground = 0,
    kCtrlTagCompile,
    kCtrlTagFileName,
    kCtrlTagEditor,
    kCtrlTagFaustUI,
    kCtrlTagStatus
  };

  std::string ToUTF8(const fs::path& path)
  {
    const auto str = path.u8string();
    return std::string(str.begin(), str.end());
  }

  fs::path ModuleDir()
  {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&ModuleDir), &module);
    wchar_t path[MAX_PATH * 4] = {};
    GetModuleFileNameW(module, path, MAX_PATH * 4);
    return fs::path(path).parent_path();
  }
}

SwagFaust::SwagFaust(const InstanceInfo& info)
: iplug::Plugin(info, MakeConfig(kNumParams, 0))
{
  FindFiles();

  mEditor.SetText(kDefaultCode);
  mEditor.SetLibraryIndex(&mIndex);
  mEditor.mOnCompile = [this]() { Compile(); };
  mEditor.mOnChange = [this]() {
    if (mEdited)
      return;

    mEdited = true;
#if IPLUG_EDITOR
    UpdateStatus();
#endif
  };

  mFaust.SetMaxChannelCount(kIsSynth ? 0 : 2, 2);
  mStatus = mFaust.CompileNow(kDefaultCode);
  mFaust.CreateIPlugParameters(this);
  InitUnusedParams();

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() {
    return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT));
  };

  mLayoutFunc = [&](IGraphics* pGraphics) { Layout(pGraphics); };
#endif
}

void SwagFaust::FindFiles()
{
  std::error_code ec;

  // In the bundle of the VST3, all the files are included
  const fs::path moduleDir = ModuleDir();
  fs::path dll = moduleDir / "faust.dll";
  mLibrariesDir = moduleDir.parent_path() / "Resources" / "faust";

  // The standalone app uses them from where the bundle gets them
  const fs::path faustInstall = L"C:/Program Files/Faust";

  if (!fs::exists(dll, ec))
    dll = faustInstall / "lib" / "faust.dll";

  if (!fs::exists(mLibrariesDir, ec))
    mLibrariesDir = faustInstall / "share" / "faust";

  WDL_String home;
  UserHomePath(home);
  mUserDir = fs::u8path(home.Get()) / "Documents" / "SwagFaust";

  faustjit::SetLibraryFile(dll.make_preferred().wstring());
  mFaust.SetImportDirs({ToUTF8(mLibrariesDir), ToUTF8(mUserDir)});
}

void SwagFaust::InitUnusedParams()
{
  for (int i = mFaust.NParams(); i < kNumParams; i++)
  {
    WDL_String name;
    name.SetFormatted(32, "Unused %i", i + 1);

    // Initializing a parameter isn't thread safe, because the host may be using it. So only do it if it changes
    if (strcmp(GetParam(i)->GetName(), name.Get()) != 0)
      GetParam(i)->InitDouble(name.Get(), 0., 0., 1., 0.01);
  }
}

void SwagFaust::Compile()
{
  mEdited = false;
  mFaust.CompileInBackground(mEditor.GetText());
#if IPLUG_EDITOR
  UpdateStatus();
#endif
}

void SwagFaust::OnCompiled(const FaustEngine::Status& status)
{
  mStatus = status;

  if (status.success)
  {
    mUnusableParams.clear();
    mUnusableSource.clear();
    InitUnusedParams();
    mInformHost = true;
#if IPLUG_EDITOR
    RebuildUI();
#endif
  }

#if IPLUG_EDITOR
  UpdateStatus();
#endif
}

void SwagFaust::OnIdle()
{
  FaustEngine::Status status;

  if (mFaust.Poll(status))
    OnCompiled(status);

  // This can't be done while the host is restoring the state, so it is done here
  if (mInformHost)
  {
    mInformHost = false;
    mFaust.InformHost();
  }
}

bool SwagFaust::LoadFile(const fs::path& path)
{
  std::ifstream file(path, std::ios::binary);

  if (!file)
    return false;

  std::stringstream buffer;
  buffer << file.rdbuf();
  std::string code = buffer.str();

  if (code.compare(0, 3, "\xEF\xBB\xBF") == 0) // byte order mark
    code.erase(0, 3);

  mEditor.SetText(code);

  // Files next to it can be imported
  mFaust.SetImportDirs({ToUTF8(mLibrariesDir), ToUTF8(mUserDir), ToUTF8(path.parent_path())});
  Compile();
  return true;
}

void SwagFaust::OnParamChange(int paramIdx)
{
  mFaust.OnParamChange(paramIdx);
}

#pragma mark - State

bool SwagFaust::SerializeState(IByteChunk& chunk) const
{
  // The code that is running can be different from the text, if that was edited or has errors. The parameters belong to the former
  const bool unusable = !mUnusableParams.empty();
  chunk.Put(&kStateVersion);
  chunk.PutStr(mEditor.GetText().c_str());
  chunk.PutStr(unusable ? mUnusableSource.c_str() : mFaust.GetRunningSource().c_str());

  if (!unusable)
    return SerializeParams(chunk);

  for (const double value : mUnusableParams)
    chunk.Put(&value);

  return true;
}

int SwagFaust::UnserializeState(const IByteChunk& chunk, int startPos)
{
  int version = 0;
  int pos = chunk.Get(&version, startPos);

  if (pos < 0 || version != kStateVersion)
    return -1;

  WDL_String text, running;
  pos = chunk.GetStr(text, pos);

  if (pos >= 0)
    pos = chunk.GetStr(running, pos);

  if (pos < 0)
    return -1;

  // Hosts also restore the state for undo, so leave the editor alone if its text is the same
  if (mEditor.GetText() != text.Get())
    mEditor.SetText(text.Get());

  mEdited = strcmp(text.Get(), running.Get()) != 0;

  // The parameters can only be restored when the DSP has them, so this has to wait for the compiler
  if (mFaust.GetRunningSource() != running.Get() || !mStatus.success)
    OnCompiled(mFaust.CompileNow(running.Get()));

  if (mStatus.success)
    return UnserializeParams(chunk, pos);

  mUnusableSource = running.Get();
  mUnusableParams.resize(kNumParams);

  for (double& value : mUnusableParams)
    pos = chunk.Get(&value, pos);

  return pos;
}

#if IPLUG_EDITOR
#pragma mark - UI

void SwagFaust::Layout(IGraphics* pGraphics)
{
  const IRECT bounds = pGraphics->GetBounds();
  const IRECT toolbar = bounds.GetFromTop(44.f).GetPadded(-8.f);
  const IRECT statusBar = bounds.GetFromBottom(28.f).GetHPadded(-12.f);
  const IRECT main = bounds.GetReducedFromTop(44.f).GetReducedFromBottom(28.f);
  const IRECT editor = main.GetReducedFromRight(main.W() * 0.4f);
  const IRECT faustUI = main.GetFromRight(main.W() * 0.4f).GetPadded(-10.f);
  const IRECT compile = toolbar.GetFromRight(190.f);
  const IRECT fileName = toolbar.GetReducedFromLeft(204.f).GetReducedFromRight(200.f);

  if (pGraphics->NControls()) // the window has been resized
  {
    const std::pair<int, IRECT> rects[] = {{kCtrlTagBackground, bounds}, {kCtrlTagCompile, compile}, {kCtrlTagFileName, fileName},
                                           {kCtrlTagEditor, editor}, {kCtrlTagFaustUI, faustUI}, {kCtrlTagStatus, statusBar}};

    for (const auto& r : rects)
    {
      if (IControl* pControl = pGraphics->GetControlWithTag(r.first))
        pControl->SetTargetAndDrawRECTs(r.second);
    }

    return;
  }

  if (mIndex.GetLibraries().empty())
    mIndex.Load(mLibrariesDir);

  pGraphics->AttachCornerResizer(EUIResizerMode::Size, true, COLOR_TRANSLUCENT, kColorAccent, kColorAccent);
  pGraphics->LoadFont("Roboto-Regular", ROBOTO_FN);
  pGraphics->EnableTooltips(true);
  pGraphics->AttachControl(new IPanelControl(bounds, kColorBack), kCtrlTagBackground);

  auto getButton = [&toolbar](int idx) { return toolbar.GetFromLeft(90.f).GetHShifted(idx * 98.f); };

  pGraphics->AttachControl(new FlatButton(getButton(0), "Open", [this](FlatButton&) { PromptOpen(); }));
  pGraphics->AttachControl(new FlatButton(getButton(1), "Save", [this](FlatButton&) { PromptSave(); }));
  pGraphics->AttachControl(new FlatButton(compile, "Compile (Ctrl+Enter)", [this](FlatButton&) { Compile(); }, true), kCtrlTagCompile);
  pGraphics->AttachControl(new ITextControl(fileName, ToUTF8(mFile.filename()).c_str(), IText(15.f, kColorDim, nullptr, EAlign::Near)), kCtrlTagFileName);

  mEditor.Open(static_cast<HWND>(pGraphics->GetWindow()));
  pGraphics->AttachControl(new EditorControl(editor, mEditor), kCtrlTagEditor);

  IGraphicsFaustUI builder(mFaust, GetFaustStyle());

  if (IControl* pControl = builder.CreateControl(faustUI))
    pGraphics->AttachControl(pControl, kCtrlTagFaustUI);
  else
    pGraphics->AttachControl(new ITextControl(faustUI, "Sliders in the code appear here", IText(16.f, kColorDim)), kCtrlTagFaustUI);

  pGraphics->AttachControl(new StatusControl(statusBar, [this]() {
    if (!mStatus.success && mStatus.errorLine > 0)
      mEditor.GoToLine(mStatus.errorLine);
  }), kCtrlTagStatus);

  UpdateStatus();
}

void SwagFaust::RebuildUI()
{
  // The editor's window isn't one of the controls, so it stays open and keeps its undo history
  if (IGraphics* pGraphics = GetUI())
  {
    pGraphics->RemoveAllControls();
    Layout(pGraphics);
    SendCurrentParamValuesFromDelegate();
  }
}

void SwagFaust::UpdateStatus()
{
  IGraphics* pGraphics = GetUI();
  IControl* pControl = pGraphics ? pGraphics->GetControlWithTag(kCtrlTagStatus) : nullptr;

  if (!pControl)
    return;

  auto* pStatus = static_cast<StatusControl*>(pControl);

  if (mFaust.IsCompiling())
  {
    pStatus->Set("Compiling...", kColorAccent);
    return;
  }

  if (mStatus.success)
  {
    WDL_String text;
    text.SetFormatted(256, "Compiled in %.0f ms, %i control%s%s", mStatus.milliseconds, mFaust.NParams(), mFaust.NParams() == 1 ? "" : "s",
                      mEdited ? ". Edited since then: Ctrl+Enter compiles" : "");

    if (mFaust.NParams() > kNumParams)
      text.AppendFormatted(256, ". Only the first %i can be used", kNumParams);

    pStatus->Set(text.Get(), mEdited ? kColorAccent : kColorOK);

    if (!mEdited)
      mEditor.ClearError();

    return;
  }

  // "SwagFaust:3 : ERROR : undefined symbol : x" -> "undefined symbol : x"
  std::string message = mStatus.error;

  if (const size_t pos = message.find("ERROR : "); pos != std::string::npos)
    message = message.substr(pos + 8);

  while (!message.empty() && isspace(static_cast<unsigned char>(message.back())))
    message.pop_back();

  if (!mEdited)
  {
    if (mStatus.errorLine > 0)
      mEditor.ShowError(mStatus.errorLine, message);
    else
      mEditor.ClearError();
  }

  std::replace(message.begin(), message.end(), '\n', ' ');

  if (mStatus.errorLine > 0)
    message = "Line " + std::to_string(mStatus.errorLine) + ": " + message;

  pStatus->Set(message, kColorError);
}

void SwagFaust::PromptOpen()
{
  WDL_String fileName, path(ToUTF8(mFile.empty() ? mUserDir : mFile.parent_path()).c_str());
  GetUI()->PromptForFile(fileName, path, EFileAction::Open, "dsp");

  if (!fileName.GetLength())
    return;

  const fs::path previous = mFile;
  mFile = fs::u8path(fileName.Get());

  if (!LoadFile(mFile))
    mFile = previous;
}

void SwagFaust::PromptSave()
{
  std::error_code ec;

  if (mFile.empty())
    fs::create_directories(mUserDir, ec);

  WDL_String fileName(mFile.empty() ? (kIsSynth ? "synth.dsp" : "effect.dsp") : ToUTF8(mFile.filename()).c_str());
  WDL_String path(ToUTF8(mFile.empty() ? mUserDir : mFile.parent_path()).c_str());
  GetUI()->PromptForFile(fileName, path, EFileAction::Save, "dsp");

  if (!fileName.GetLength())
    return;

  const fs::path target = fs::u8path(fileName.Get());
  const std::string text = mEditor.GetText();
  std::ofstream file(target, std::ios::binary);
  file.write(text.data(), static_cast<std::streamsize>(text.size()));
  file.close();

  if (file)
  {
    mFile = target;

    if (IControl* pControl = GetUI()->GetControlWithTag(kCtrlTagFileName))
      static_cast<ITextControl*>(pControl)->SetStr(ToUTF8(mFile.filename()).c_str());
  }
  else if (IControl* pControl = GetUI()->GetControlWithTag(kCtrlTagStatus))
  {
    static_cast<StatusControl*>(pControl)->Set(std::string("Could not save ") + fileName.Get(), kColorError);
  }
}

void SwagFaust::OnUIClose()
{
  mEditor.Close();
  Plugin::OnUIClose();
}
#endif

#if IPLUG_DSP
void SwagFaust::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
{
  faustjit::ScopedFloatEnv floatEnv;

  if (!kIsSynth)
  {
    mFaust.ProcessBlock(inputs, outputs, nFrames);
    return;
  }

  // The block is split where notes start and end, so that they play exactly in time
  for (int pos = 0; pos < nFrames;)
  {
    while (!mMidiQueue.Empty() && mMidiQueue.Peek().mOffset <= pos)
    {
      mFaust.ProcessMidiMsg(mMidiQueue.Peek());
      mMidiQueue.Remove();
    }

    const int end = mMidiQueue.Empty() ? nFrames : std::min(nFrames, mMidiQueue.Peek().mOffset);
    sample* outs[] = {outputs[0] + pos, outputs[1] + pos};
    mFaust.ProcessBlock(outs, outs, end - pos); // the synth has no inputs
    pos = end;
  }

  mMidiQueue.Flush(nFrames);
}

void SwagFaust::ProcessMidiMsg(const IMidiMsg& msg)
{
  mMidiQueue.Add(msg);
}

void SwagFaust::OnReset()
{
  faustjit::ScopedFloatEnv floatEnv;
  mMidiQueue.Resize(GetBlockSize());
  mMidiQueue.Clear();
  mFaust.SetSampleRate(GetSampleRate());
}
#endif
