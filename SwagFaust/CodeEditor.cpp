#include "CodeEditor.h"
#include "SyntaxTree.h"

#include <commctrl.h>
#include <uxtheme.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <vector>

#include "Scintilla.h"

extern "C" int Scintilla_RegisterClasses(void* hInstance);

namespace Scintilla::Internal
{
  int ResourcesRelease(bool fromDllMain) noexcept;
}

namespace
{
  constexpr wchar_t kHostClass[] = L"SwagFaustEditorHost";
  constexpr float kFontSize = 14.f; // in UI points, like the bounds
  constexpr float kFindBarHeight = 30.f;
  constexpr int kIndent = 2;

  constexpr COLORREF kBack = RGB(0x1B, 0x1D, 0x23), kLineBack = RGB(0x24, 0x27, 0x2F), kText = RGB(0xD7, 0xDA, 0xE0), kDim = RGB(0x5C, 0x63, 0x70),
                     kPopup = RGB(0x2A, 0x2E, 0x37), kError = RGB(0xFF, 0x6B, 0x68), kErrorBack = RGB(0x3A, 0x24, 0x28),
                     kSelection = RGB(0x3D, 0x4B, 0x66), kAccent = RGB(0xFF, 0xB4, 0x54);

  constexpr COLORREF kStyleColors[kNumSyntaxStyles] = {
    kText,                    // default
    RGB(0x6F, 0x7A, 0x8A),    // comment
    RGB(0x7F, 0x8C, 0x9C),    // doc
    RGB(0xD1, 0x9A, 0x66),    // number
    RGB(0x98, 0xC3, 0x79),    // string
    RGB(0xC6, 0x78, 0xDD),    // keyword
    RGB(0x56, 0xB6, 0xC2),    // builtin
    RGB(0xE0, 0x6C, 0x9F),    // widget
    RGB(0xFF, 0xD0, 0x7A),    // function
    RGB(0x61, 0xAF, 0xEF),    // call
    RGB(0xE5, 0xA0, 0x7B),    // parameter
    RGB(0x4E, 0xC9, 0xA4),    // library
    RGB(0xFF, 0xB4, 0x54),    // operator
    RGB(0x9A, 0xA2, 0xB1),    // punctuation
    RGB(0xFF, 0x7E, 0x5F),    // process
  };

  constexpr int kMarginNumbers = 0, kMarginFold = 1, kMarginSpace = 2;
  constexpr int kMarkerError = 0;
  constexpr int kErrorAnnotationStyle = 40;

  constexpr const char* kKeywords[] = {
    "abs", "acos", "asin", "atan", "atan2", "attach", "button", "case", "ceil", "checkbox", "component", "cos", "declare", "enable",
    "environment", "exp", "ffunction", "float", "floor", "fmod", "hbargraph", "hgroup", "hslider", "import", "inputs", "int", "letrec",
    "library", "log", "log10", "max", "mem", "min", "nentry", "outputs", "par", "pow", "prod", "rdtable", "remainder", "rint", "round",
    "route", "rwtable", "select2", "select3", "seq", "sin", "sqrt", "sum", "tan", "tgroup", "vbargraph", "vgroup", "vslider", "waveform", "with"};

  bool IsWordChar(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

  HINSTANCE ThisModule()
  {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&ThisModule), &module);
    return module;
  }

  bool KeyIsDown(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }

  /** Hosts may look at keys before they reach a plug-in's window, to use them as shortcuts or to play notes. This takes the keys that are typed
   * in an editor as soon as they leave the message queue. Keys that the editor has no use for still go to the host: Ctrl+S, function keys, Alt */
  class KeyboardHook
  {
  public:
    static void Add(HWND host)
    {
      sHosts.insert(host);

      if (!sHook)
        sHook = SetWindowsHookExW(WH_GETMESSAGE, Proc, nullptr, GetCurrentThreadId());
    }

    static void Remove(HWND host)
    {
      sHosts.erase(host);

      if (sHosts.empty() && sHook)
      {
        UnhookWindowsHookEx(sHook);
        sHook = nullptr;
      }
    }

  private:
    static bool IsForEditor(const MSG& msg)
    {
      if (std::none_of(sHosts.begin(), sHosts.end(), [&](HWND host) { return IsChild(host, msg.hwnd); }))
        return false;

      switch (msg.message)
      {
        case WM_KEYDOWN:
        case WM_KEYUP:
          if (msg.wParam >= VK_F1 && msg.wParam <= VK_F24)
            return msg.wParam == VK_F3 || msg.wParam == VK_F12;

          return !(msg.wParam == 'S' && KeyIsDown(VK_CONTROL));
        case WM_CHAR:
        case WM_DEADCHAR:
          return true;
        case WM_SYSKEYDOWN:
        case WM_SYSKEYUP:
          return KeyIsDown(VK_SHIFT) && (msg.wParam == VK_LEFT || msg.wParam == VK_RIGHT);
        default:
          return false;
      }
    }

    static LRESULT CALLBACK Proc(int code, WPARAM wParam, LPARAM lParam)
    {
      MSG* pMsg = reinterpret_cast<MSG*>(lParam);

      if (code == HC_ACTION && wParam == PM_REMOVE && pMsg->message >= WM_KEYFIRST && pMsg->message <= WM_KEYLAST && IsForEditor(*pMsg))
      {
        const MSG msg = *pMsg;
        pMsg->message = WM_NULL;
        pMsg->wParam = 0;
        pMsg->lParam = 0;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        return 0;
      }

      return CallNextHookEx(nullptr, code, wParam, lParam);
    }

    // Editors are used on the host's UI thread. If there is more than one, each has its own hook
    static thread_local std::set<HWND> sHosts;
    static thread_local HHOOK sHook;
  };

  thread_local std::set<HWND> KeyboardHook::sHosts;
  thread_local HHOOK KeyboardHook::sHook = nullptr;

  /** The window classes, which have to go before the host unloads the plug-in. They can't go earlier, when the last editor closes:
   * Scintilla registers the ones for lists and tips only once, so a new editor wouldn't have those. Static objects are destroyed on unloading */
  class WindowClasses
  {
  public:
    void Register(WNDPROC hostProc)
    {
      if (mRegistered)
        return;

      WNDCLASSW wc = {};
      wc.lpfnWndProc = hostProc;
      wc.hInstance = ThisModule();
      wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
      wc.lpszClassName = kHostClass;
      RegisterClassW(&wc);
      Scintilla_RegisterClasses(ThisModule());
      mRegistered = true;
    }

    ~WindowClasses()
    {
      if (mRegistered)
      {
        Scintilla::Internal::ResourcesRelease(true);
        UnregisterClassW(kHostClass, ThisModule());
      }
    }

  private:
    bool mRegistered = false;
  };

  WindowClasses sWindowClasses;
}

struct CodeEditor::Impl
{
  CodeEditor& mOwner;
  HWND mHost = nullptr;
  HWND mSci = nullptr;
  HWND mFindEdit = nullptr;
  HFONT mFindFont = nullptr;
  HBRUSH mPopupBrush = CreateSolidBrush(kPopup);
  SciFnDirect mDirect = nullptr;
  sptr_t mDirectPtr = 0;
  SyntaxTree mTree;
  bool mTreeDirty = true;
  bool mSettingText = false;
  bool mIgnoreChar = false;
  float mScale = 0.f;
  std::string mText; // while the window is closed
  const LibraryIndex* mIndex = nullptr;
  std::vector<SyntaxTree::Range> mSelectionHistory;

  explicit Impl(CodeEditor& owner)
  : mOwner(owner)
  {
  }

  ~Impl()
  {
    if (mFindFont)
      DeleteObject(mFindFont);

    DeleteObject(mPopupBrush);
  }

  sptr_t Send(unsigned int msg, uptr_t wParam = 0, sptr_t lParam = 0) const { return mDirect(mDirectPtr, msg, wParam, lParam); }
  sptr_t SendStr(unsigned int msg, uptr_t wParam, const char* str) const { return Send(msg, wParam, reinterpret_cast<sptr_t>(str)); }

  int Px(float points) const { return static_cast<int>(std::lround(points * mScale)); }

#pragma mark - Windows

  bool Open(HWND parent)
  {
    const HINSTANCE instance = ThisModule();

    sWindowClasses.Register(HostProc);

    mScale = 0.f;
    mHost = CreateWindowExW(0, kHostClass, L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 10, 10, parent, nullptr, instance, this);

    if (!mHost)
      return false;

    mSci = CreateWindowExW(0, L"Scintilla", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_TABSTOP, 0, 0, 10, 10, mHost, nullptr, instance, nullptr);

    if (!mSci)
    {
      DestroyWindow(mHost);
      return false;
    }

    mDirect = reinterpret_cast<SciFnDirect>(SendMessageW(mSci, SCI_GETDIRECTFUNCTION, 0, 0));
    mDirectPtr = SendMessageW(mSci, SCI_GETDIRECTPOINTER, 0, 0);
    SetWindowSubclass(mSci, SciProc, 1, reinterpret_cast<DWORD_PTR>(this));

    mFindEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, mHost, nullptr, instance, nullptr);
    SendMessageW(mFindEdit, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Find   (Enter: next, Shift+Enter: previous, Esc: close)"));
    SetWindowSubclass(mFindEdit, FindProc, 1, reinterpret_cast<DWORD_PTR>(this));

    // Dark scrollbars
    SetWindowTheme(mSci, L"DarkMode_Explorer", nullptr);

    KeyboardHook::Add(mHost);
    Setup();
    SetText(std::string(mText));
    return true;
  }

  void OnDestroyed()
  {
    KeyboardHook::Remove(mHost);
    mHost = mSci = mFindEdit = nullptr;
    mDirect = nullptr;
  }

  static LRESULT CALLBACK HostProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
  {
    if (msg == WM_NCCREATE)
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams));

    if (auto* pThis = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA)))
    {
      switch (msg)
      {
        case WM_NOTIFY:
          if (pThis->mDirect && reinterpret_cast<NMHDR*>(lParam)->hwndFrom == pThis->mSci)
            pThis->OnNotify(*reinterpret_cast<SCNotification*>(lParam));
          return 0;
        case WM_SIZE:
          pThis->Layout();
          return 0;
        case WM_ERASEBKGND:
        {
          RECT r;
          GetClientRect(hwnd, &r);
          FillRect(reinterpret_cast<HDC>(wParam), &r, pThis->mPopupBrush);
          return 1;
        }
        case WM_CTLCOLOREDIT:
          SetTextColor(reinterpret_cast<HDC>(wParam), kText);
          SetBkColor(reinterpret_cast<HDC>(wParam), kPopup);
          return reinterpret_cast<LRESULT>(pThis->mPopupBrush);
        case WM_COMMAND:
          if (pThis->mDirect && reinterpret_cast<HWND>(lParam) == pThis->mFindEdit && HIWORD(wParam) == EN_CHANGE)
            pThis->Find(true, true);
          return 0;
        case WM_DESTROY:
          // Keep the text for the next time the window is opened. The children still exist
          pThis->mText = pThis->GetText();
          pThis->mDirect = nullptr;
          return 0;
        case WM_NCDESTROY:
          SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
          pThis->OnDestroyed();
          break;
        default:
          break;
      }
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
  }

  static LRESULT CALLBACK SciProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data)
  {
    auto* pThis = reinterpret_cast<Impl*>(data);

    switch (msg)
    {
      case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, SciProc, id);
        break;
      case WM_GETDLGCODE:
        return DLGC_WANTALLKEYS;
      case WM_KEYDOWN:
      case WM_SYSKEYDOWN:
        pThis->mIgnoreChar = pThis->OnKey(static_cast<int>(wParam));
        if (pThis->mIgnoreChar)
          return 0;
        break;
      case WM_CHAR:
        // Scintilla would insert the control characters of shortcuts that it doesn't know. It handles Enter, Tab and Backspace as keys
        if (pThis->mIgnoreChar || wParam < 32)
          return 0;
        break;
      case WM_LBUTTONDOWN:
        if (KeyIsDown(VK_CONTROL) && !KeyIsDown(VK_MENU))
        {
          SetFocus(hwnd);
          const sptr_t pos = pThis->Send(SCI_POSITIONFROMPOINTCLOSE, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));

          if (pos >= 0 && pThis->GoToDefinition(pos))
            return 0;
        }
        break;
      default:
        break;
    }

    return DefSubclassProc(hwnd, msg, wParam, lParam);
  }

  static LRESULT CALLBACK FindProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data)
  {
    auto* pThis = reinterpret_cast<Impl*>(data);

    switch (msg)
    {
      case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, FindProc, id);
        break;
      case WM_GETDLGCODE:
        return DLGC_WANTALLKEYS;
      case WM_KEYDOWN:
        if (wParam == VK_RETURN || wParam == VK_F3)
        {
          pThis->Find(!KeyIsDown(VK_SHIFT), false);
          return 0;
        }
        if (wParam == VK_ESCAPE)
        {
          pThis->ShowFindBar(false);
          return 0;
        }
        break;
      case WM_CHAR:
        if (wParam == VK_RETURN || wParam == VK_ESCAPE) // these would beep
          return 0;
        break;
      default:
        break;
    }

    return DefSubclassProc(hwnd, msg, wParam, lParam);
  }

  bool FindBarIsVisible() const { return (GetWindowLongW(mFindEdit, GWL_STYLE) & WS_VISIBLE) != 0; }

  void Layout()
  {
    if (!mSci || !mFindEdit)
      return;

    RECT r;
    GetClientRect(mHost, &r);
    const int w = r.right, h = r.bottom, pad = Px(6.f);
    const int findHeight = FindBarIsVisible() ? Px(kFindBarHeight) : 0;
    MoveWindow(mSci, 0, 0, w, std::max(0, h - findHeight), TRUE);
    MoveWindow(mFindEdit, pad, h - findHeight + pad, std::max(0, w - 2 * pad), std::max(0, findHeight - pad), TRUE);
  }

  void SetScale(float scale)
  {
    if (scale == mScale || !mSci)
      return;

    mScale = scale;

    // Scintilla converts font sizes from points with the DPI of its window, which isn't the scale of the plug-in's UI
    const UINT dpi = GetDpiForWindow(mSci);
    const int size = static_cast<int>(std::lround(kFontSize * scale * 72.f / (dpi ? dpi : 96) * SC_FONT_SIZE_MULTIPLIER));

    for (int style = 0; style <= STYLE_MAX; style++)
      Send(SCI_STYLESETSIZEFRACTIONAL, style, style == STYLE_LINENUMBER ? size * 85 / 100 : size);

    Send(SCI_SETMARGINWIDTHN, kMarginNumbers, SendStr(SCI_TEXTWIDTH, STYLE_LINENUMBER, "9999") + Px(6.f));
    Send(SCI_SETMARGINWIDTHN, kMarginFold, Px(14.f));
    Send(SCI_SETMARGINWIDTHN, kMarginSpace, Px(4.f));
    Send(SCI_SETCARETWIDTH, std::max(1, Px(1.5f)));
    Send(SCI_SETEXTRAASCENT, Px(1.5f));
    Send(SCI_SETEXTRADESCENT, Px(1.5f));

    if (mFindFont)
      DeleteObject(mFindFont);

    mFindFont = CreateFontW(-Px(kFontSize), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    SendMessageW(mFindEdit, WM_SETFONT, reinterpret_cast<WPARAM>(mFindFont), TRUE);
    Layout();
  }

  static const char* FontName()
  {
    // Windows 11 has Cascadia Mono
    HDC dc = GetDC(nullptr);
    bool found = false;
    EnumFontFamiliesW(dc, L"Cascadia Mono", [](const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM pFound) -> int {
      *reinterpret_cast<bool*>(pFound) = true;
      return 0;
    }, reinterpret_cast<LPARAM>(&found));
    ReleaseDC(nullptr, dc);
    return found ? "Cascadia Mono" : "Consolas";
  }

  void SetElementColor(int element, COLORREF color) { Send(SCI_SETELEMENTCOLOUR, element, static_cast<sptr_t>(0xFF000000u | color)); }

  void Setup()
  {
    Send(SCI_SETCODEPAGE, SC_CP_UTF8);
    Send(SCI_SETTECHNOLOGY, SC_TECHNOLOGY_DIRECTWRITE);
    Send(SCI_SETMODEVENTMASK, SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT);

    Send(SCI_STYLESETFORE, STYLE_DEFAULT, kText);
    Send(SCI_STYLESETBACK, STYLE_DEFAULT, kBack);
    SendStr(SCI_STYLESETFONT, STYLE_DEFAULT, FontName());
    Send(SCI_STYLECLEARALL);

    for (int i = 0; i < kNumSyntaxStyles; i++)
      Send(SCI_STYLESETFORE, i, kStyleColors[i]);

    Send(SCI_STYLESETITALIC, kStyleComment, 1);
    Send(SCI_STYLESETBOLD, kStyleProcess, 1);
    Send(SCI_STYLESETFORE, STYLE_LINENUMBER, kDim);
    Send(SCI_STYLESETBACK, STYLE_LINENUMBER, kBack);
    Send(SCI_STYLESETFORE, STYLE_BRACELIGHT, kAccent);
    Send(SCI_STYLESETBACK, STYLE_BRACELIGHT, kSelection);
    Send(SCI_STYLESETFORE, kErrorAnnotationStyle, kError);
    Send(SCI_STYLESETBACK, kErrorAnnotationStyle, kErrorBack);
    Send(SCI_CALLTIPSETFORE, kText);
    Send(SCI_CALLTIPSETBACK, kPopup);
    Send(SCI_CALLTIPSETFOREHLT, kAccent);

    Send(SCI_SETCARETFORE, kAccent);
    SetElementColor(SC_ELEMENT_CARET_LINE_BACK, kLineBack);
    SetElementColor(SC_ELEMENT_SELECTION_BACK, kSelection);
    SetElementColor(SC_ELEMENT_SELECTION_ADDITIONAL_BACK, kSelection);
    SetElementColor(SC_ELEMENT_SELECTION_INACTIVE_BACK, RGB(0x30, 0x37, 0x46));
    SetElementColor(SC_ELEMENT_LIST, kText);
    SetElementColor(SC_ELEMENT_LIST_BACK, kPopup);
    SetElementColor(SC_ELEMENT_LIST_SELECTED, RGB(0xFF, 0xFF, 0xFF));
    SetElementColor(SC_ELEMENT_LIST_SELECTED_BACK, kSelection);

    Send(SCI_SETTABWIDTH, kIndent);
    Send(SCI_SETINDENT, kIndent);
    Send(SCI_SETUSETABS, 0);
    Send(SCI_SETTABINDENTS, 1);
    Send(SCI_SETBACKSPACEUNINDENTS, 1);
    Send(SCI_SETEOLMODE, SC_EOL_LF);
    Send(SCI_SETSCROLLWIDTH, 1);
    Send(SCI_SETSCROLLWIDTHTRACKING, 1);
    Send(SCI_SETMULTIPLESELECTION, 1);
    Send(SCI_SETADDITIONALSELECTIONTYPING, 1);
    Send(SCI_SETMULTIPASTE, SC_MULTIPASTE_EACH);
    Send(SCI_SETMOUSEDWELLTIME, 500);

    Send(SCI_SETMARGINTYPEN, kMarginNumbers, SC_MARGIN_NUMBER);
    Send(SCI_SETMARGINTYPEN, kMarginFold, SC_MARGIN_SYMBOL);
    Send(SCI_SETMARGINMASKN, kMarginFold, SC_MASK_FOLDERS);
    Send(SCI_SETMARGINSENSITIVEN, kMarginFold, 1);
    Send(SCI_SETMARGINTYPEN, kMarginSpace, SC_MARGIN_BACK);
    Send(SCI_SETMARGINMASKN, kMarginSpace, 0);
    Send(SCI_SETFOLDMARGINCOLOUR, 1, kBack);
    Send(SCI_SETFOLDMARGINHICOLOUR, 1, kBack);
    Send(SCI_SETAUTOMATICFOLD, SC_AUTOMATICFOLD_SHOW | SC_AUTOMATICFOLD_CLICK | SC_AUTOMATICFOLD_CHANGE);
    Send(SCI_SETFOLDFLAGS, SC_FOLDFLAG_LINEAFTER_CONTRACTED);

    constexpr int kFoldMarkers[][2] = {{SC_MARKNUM_FOLDER, SC_MARK_ARROW}, {SC_MARKNUM_FOLDEROPEN, SC_MARK_ARROWDOWN}, {SC_MARKNUM_FOLDEREND, SC_MARK_ARROW},
                                       {SC_MARKNUM_FOLDEROPENMID, SC_MARK_ARROWDOWN}, {SC_MARKNUM_FOLDERSUB, SC_MARK_EMPTY}, {SC_MARKNUM_FOLDERTAIL, SC_MARK_EMPTY},
                                       {SC_MARKNUM_FOLDERMIDTAIL, SC_MARK_EMPTY}};

    for (const auto& marker : kFoldMarkers)
    {
      Send(SCI_MARKERDEFINE, marker[0], marker[1]);
      Send(SCI_MARKERSETFORE, marker[0], kDim);
      Send(SCI_MARKERSETBACK, marker[0], kDim);
    }

    Send(SCI_MARKERDEFINE, kMarkerError, SC_MARK_BACKGROUND);
    Send(SCI_MARKERSETBACK, kMarkerError, kErrorBack);
    Send(SCI_ANNOTATIONSETVISIBLE, ANNOTATION_STANDARD);

    Send(SCI_AUTOCSETIGNORECASE, 1);
    Send(SCI_AUTOCSETORDER, SC_ORDER_PERFORMSORT);
    Send(SCI_AUTOCSETMAXHEIGHT, 12);
    Send(SCI_AUTOCSETDROPRESTOFWORD, 1);

    Send(SCI_CLEARCMDKEY, 'D' + (SCMOD_CTRL << 16));
  }

#pragma mark - Text

  std::string GetText() const
  {
    if (!mDirect)
      return mText;

    return GetRange(0, Send(SCI_GETLENGTH));
  }

  std::string GetRange(sptr_t start, sptr_t end) const
  {
    if (end <= start)
      return "";

    std::string text(static_cast<size_t>(end - start) + 1, '\0');
    Sci_TextRangeFull range {{start, end}, text.data()};
    Send(SCI_GETTEXTRANGEFULL, 0, reinterpret_cast<sptr_t>(&range));
    text.resize(static_cast<size_t>(end - start));
    return text;
  }

  void SetText(const std::string& text)
  {
    mText = text;

    if (!mDirect)
      return;

    mSettingText = true;
    ClearError();
    Send(SCI_CLEARALL);
    Send(SCI_APPENDTEXT, text.size(), reinterpret_cast<sptr_t>(text.data()));
    Send(SCI_CONVERTEOLS, SC_EOL_LF);
    Send(SCI_EMPTYUNDOBUFFER);
    Send(SCI_GOTOPOS, 0);
    mSettingText = false;
  }

  const char* TextPointer() const { return reinterpret_cast<const char*>(Send(SCI_GETCHARACTERPOINTER)); }

  void UpdateTree()
  {
    if (mTreeDirty)
    {
      mTree.Parse(TextPointer(), static_cast<uint32_t>(Send(SCI_GETLENGTH)));
      mTreeDirty = false;
    }
  }

  void Restyle()
  {
    UpdateTree();
    const auto styles = mTree.GetStyles(static_cast<uint32_t>(Send(SCI_GETLENGTH)));
    Send(SCI_STARTSTYLING, 0);
    Send(SCI_SETSTYLINGEX, styles.size(), reinterpret_cast<sptr_t>(styles.data()));

    const auto folds = mTree.GetFolds(static_cast<int>(Send(SCI_GETLINECOUNT)));

    for (size_t i = 0; i < folds.size(); i++)
    {
      const sptr_t level = (SC_FOLDLEVELBASE + folds[i].level) | (folds[i].header ? SC_FOLDLEVELHEADERFLAG : 0);

      if (Send(SCI_GETFOLDLEVEL, i) != level)
        Send(SCI_SETFOLDLEVEL, i, level);
    }
  }

  void OnModified(const SCNotification& n)
  {
    const sptr_t line = Send(SCI_LINEFROMPOSITION, n.position);
    const TSPoint start {static_cast<uint32_t>(line), static_cast<uint32_t>(n.position - Send(SCI_POSITIONFROMLINE, line))};

    // Where the inserted or deleted text ends
    TSPoint end = start;

    for (Sci_Position i = 0; i < n.length; i++)
    {
      if (n.text && n.text[i] == '\n')
        end = {end.row + 1, 0};
      else
        end.column++;
    }

    const auto pos = static_cast<uint32_t>(n.position);
    const auto length = static_cast<uint32_t>(n.length);

    if (n.modificationType & SC_MOD_INSERTTEXT)
      mTree.Edit({pos, pos, pos + length, start, start, end});
    else
      mTree.Edit({pos, pos + length, pos, start, end, start});

    mTreeDirty = true;

    if (!mSettingText && mOwner.mOnChange)
      mOwner.mOnChange();
  }

#pragma mark - Errors

  void ClearError()
  {
    if (mDirect)
    {
      Send(SCI_ANNOTATIONCLEARALL);
      Send(SCI_MARKERDELETEALL, kMarkerError);
    }
  }

  void ShowError(int line, const std::string& message)
  {
    if (!mDirect)
      return;

    ClearError();
    const int index = std::clamp(line - 1, 0, static_cast<int>(Send(SCI_GETLINECOUNT)) - 1);
    Send(SCI_MARKERADD, index, kMarkerError);
    SendStr(SCI_ANNOTATIONSETTEXT, index, message.c_str());
    Send(SCI_ANNOTATIONSETSTYLE, index, kErrorAnnotationStyle);
    Send(SCI_ENSUREVISIBLE, index);
  }

  void GoToLine(int line)
  {
    if (mDirect)
    {
      Send(SCI_ENSUREVISIBLE, line - 1);
      Send(SCI_GOTOLINE, line - 1);
      SetFocus(mSci);
    }
  }

#pragma mark - Notifications

  void OnNotify(const SCNotification& n)
  {
    switch (n.nmhdr.code)
    {
      case SCN_STYLENEEDED: Restyle(); break;
      case SCN_MODIFIED: OnModified(n); break;
      case SCN_CHARADDED: OnCharAdded(n.ch); break;
      case SCN_UPDATEUI: HighlightBraces(); break;
      case SCN_DWELLSTART:
        if (n.position >= 0 && GetForegroundWindow() == GetAncestor(mHost, GA_ROOT))
          ShowDocumentation(n.position, n.position);
        break;
      case SCN_DWELLEND: Send(SCI_CALLTIPCANCEL); break;
      default: break;
    }
  }

  int CharAt(sptr_t pos) const { return static_cast<int>(Send(SCI_GETCHARAT, pos)) & 0xFF; }

  bool IsCodeAt(sptr_t pos) const
  {
    const sptr_t style = Send(SCI_GETSTYLEAT, pos);
    return style != kStyleComment && style != kStyleString && style != kStyleDoc;
  }

  void OnCharAdded(int ch)
  {
    const sptr_t pos = Send(SCI_GETCURRENTPOS);

    // Scintilla keeps the list open if there is a name that still matches, and then Enter would choose that instead of starting a new line
    if (!IsWordChar(ch))
      Send(SCI_AUTOCCANCEL);

    if (ch == '\n')
    {
      // Keep the indentation, and indent after an opening bracket
      const sptr_t line = Send(SCI_LINEFROMPOSITION, pos);
      sptr_t indent = line > 0 ? Send(SCI_GETLINEINDENTATION, line - 1) : 0;
      sptr_t last = pos - 2;

      while (last >= 0 && (CharAt(last) == ' ' || CharAt(last) == '\t'))
        last--;

      if (last >= 0 && (CharAt(last) == '{' || CharAt(last) == '('))
        indent += kIndent;

      Send(SCI_SETLINEINDENTATION, line, indent);
      Send(SCI_GOTOPOS, Send(SCI_GETLINEINDENTPOSITION, line));
    }
    else if (ch == '}')
    {
      // If it is the first thing on its line, line it up with the line that has the opening bracket
      const sptr_t line = Send(SCI_LINEFROMPOSITION, pos);
      const sptr_t match = Send(SCI_BRACEMATCH, pos - 1, 0);

      if (match >= 0 && Send(SCI_GETLINEINDENTPOSITION, line) == pos - 1)
      {
        Send(SCI_SETLINEINDENTATION, line, Send(SCI_GETLINEINDENTATION, Send(SCI_LINEFROMPOSITION, match)));
        Send(SCI_GOTOPOS, Send(SCI_GETLINEINDENTPOSITION, line) + 1);
      }
    }
    else if (ch == '.' || IsWordChar(ch))
    {
      if (!Send(SCI_AUTOCACTIVE))
        Complete(false);
    }
    else if (ch == '(')
    {
      ShowDocumentation(pos - 2, pos);
    }
  }

  void HighlightBraces()
  {
    const sptr_t pos = Send(SCI_GETCURRENTPOS);

    for (const sptr_t p : {pos - 1, pos})
    {
      if (p >= 0 && CharAt(p) != 0 && strchr("()[]{}", CharAt(p)))
      {
        const sptr_t match = Send(SCI_BRACEMATCH, p, 0);

        if (match >= 0)
        {
          Send(SCI_BRACEHIGHLIGHT, p, match);
          return;
        }
      }
    }

    Send(SCI_BRACEHIGHLIGHT, static_cast<uptr_t>(INVALID_POSITION), INVALID_POSITION);
  }

#pragma mark - Autocomplete

  /** The word at a position, and the library prefix in front of it: "fi" and "lowpass" in fi.lowpass */
  void GetWordAt(sptr_t pos, std::string& prefix, std::string& word, sptr_t& start) const
  {
    sptr_t end = pos;
    start = pos;

    while (start > 0 && IsWordChar(CharAt(start - 1)))
      start--;

    while (end < Send(SCI_GETLENGTH) && IsWordChar(CharAt(end)))
      end++;

    word = GetRange(start, end);
    prefix.clear();

    if (start > 0 && CharAt(start - 1) == '.')
    {
      sptr_t prefixStart = start - 1;

      while (prefixStart > 0 && IsWordChar(CharAt(prefixStart - 1)))
        prefixStart--;

      prefix = GetRange(prefixStart, start - 1);
    }
  }

  void Complete(bool force)
  {
    const sptr_t pos = Send(SCI_GETCURRENTPOS);
    std::string prefix, word;
    sptr_t start = 0;
    GetWordAt(pos, prefix, word, start);
    const sptr_t typed = pos - start;

    // The character that was typed last isn't styled yet, but the one before it is
    if (!force && pos > 1 && !IsCodeAt(pos - 2))
      return;

    std::string list;

    auto add = [&list](const std::string& name) {
      if (!list.empty())
        list += ' ';
      list += name;
    };

    if (!prefix.empty())
    {
      if (!mIndex)
        return;

      for (const auto& f : mIndex->GetFunctions(prefix))
        add(f.name);
    }
    else
    {
      if (!force && (typed < 2 || (word[0] >= '0' && word[0] <= '9')))
        return;

      UpdateTree();
      std::set<std::string> names(std::begin(kKeywords), std::end(kKeywords));

      for (const auto& name : mTree.GetDefinedNames(TextPointer()))
      {
        if (name != word) // the tree may already have what is being typed
          names.insert(name);
      }

      if (mIndex)
      {
        for (const auto& library : mIndex->GetLibraries())
          names.insert(library.first);
      }

      for (const auto& name : names)
        add(name);
    }

    if (!list.empty())
      SendStr(SCI_AUTOCSHOW, typed, list.c_str());
  }

  void ShowDocumentation(sptr_t pos, sptr_t showAt)
  {
    if (!mIndex || pos < 0)
      return;

    std::string prefix, word;
    sptr_t start = 0;
    GetWordAt(pos, prefix, word, start);
    const auto* pFunction = prefix.empty() ? nullptr : mIndex->Find(prefix, word);

    if (!pFunction)
      return;

    const std::string title = pFunction->usage.empty() ? pFunction->name : pFunction->usage;
    const std::string tip = title + (pFunction->doc.empty() ? "" : "\n\n" + pFunction->doc);
    SendStr(SCI_CALLTIPSHOW, showAt, tip.c_str());
    Send(SCI_CALLTIPSETHLT, 0, title.size());
  }

#pragma mark - Commands

  /** @return true if the key was used */
  bool OnKey(int vk)
  {
    const bool ctrl = KeyIsDown(VK_CONTROL), shift = KeyIsDown(VK_SHIFT), alt = KeyIsDown(VK_MENU);

    if (alt && shift && !ctrl && (vk == VK_RIGHT || vk == VK_LEFT))
    {
      vk == VK_RIGHT ? ExpandSelection() : ShrinkSelection();
      return true;
    }

    if (vk != VK_SHIFT && vk != VK_MENU && vk != VK_CONTROL)
      mSelectionHistory.clear();

    if (!ctrl && !alt)
    {
      switch (vk)
      {
        case VK_F12: GoToDefinition(Send(SCI_GETCURRENTPOS)); return true;
        case VK_F3: Find(!shift, false); return true;
        case VK_ESCAPE:
          if (!FindBarIsVisible() || Send(SCI_AUTOCACTIVE) || Send(SCI_CALLTIPACTIVE))
            return false;
          ShowFindBar(false);
          return true;
        default: return false;
      }
    }

    if (!ctrl || alt) // AltGr is Ctrl+Alt
      return false;

    switch (vk)
    {
      case VK_RETURN:
        Send(SCI_AUTOCCANCEL);
        if (mOwner.mOnCompile)
          mOwner.mOnCompile();
        return true;
      case VK_SPACE: Complete(true); return true;
      case 'F': ShowFindBar(true); return true;
      case 'D': SelectNextOccurrence(); return true;
      default: break;
    }

    // The key with the slash, which depends on the keyboard layout
    if (vk == VK_DIVIDE || vk == (VkKeyScanW(L'/') & 0xFF))
    {
      ToggleComment();
      return true;
    }

    return false;
  }

  void SelectNextOccurrence()
  {
    if (Send(SCI_GETSELECTIONEMPTY))
    {
      const sptr_t pos = Send(SCI_GETCURRENTPOS);
      Send(SCI_SETSEL, Send(SCI_WORDSTARTPOSITION, pos, 1), Send(SCI_WORDENDPOSITION, pos, 1));
    }
    else
    {
      Send(SCI_TARGETWHOLEDOCUMENT);
      Send(SCI_SETSEARCHFLAGS, SCFIND_MATCHCASE | SCFIND_WHOLEWORD);
      Send(SCI_MULTIPLESELECTADDNEXT);
    }
  }

  void ToggleComment()
  {
    const sptr_t first = Send(SCI_LINEFROMPOSITION, Send(SCI_GETSELECTIONSTART));
    sptr_t last = Send(SCI_LINEFROMPOSITION, Send(SCI_GETSELECTIONEND));

    if (last > first && Send(SCI_GETSELECTIONEND) == Send(SCI_POSITIONFROMLINE, last))
      last--;

    auto textStart = [this](sptr_t line) { return Send(SCI_GETLINEINDENTPOSITION, line); };
    auto isEmpty = [&](sptr_t line) { return textStart(line) == Send(SCI_GETLINEENDPOSITION, line); };
    auto isComment = [&](sptr_t line) { return CharAt(textStart(line)) == '/' && CharAt(textStart(line) + 1) == '/'; };

    bool uncomment = true;

    for (sptr_t line = first; line <= last; line++)
      uncomment = uncomment && (isEmpty(line) || isComment(line));

    Send(SCI_BEGINUNDOACTION);

    for (sptr_t line = first; line <= last; line++)
    {
      if (isEmpty(line))
        continue;

      if (uncomment)
        Send(SCI_DELETERANGE, textStart(line), CharAt(textStart(line) + 2) == ' ' ? 3 : 2);
      else
        SendStr(SCI_INSERTTEXT, textStart(line), "// ");
    }

    Send(SCI_ENDUNDOACTION);
  }

  void ExpandSelection()
  {
    UpdateTree();
    const SyntaxTree::Range current {static_cast<uint32_t>(Send(SCI_GETSELECTIONSTART)), static_cast<uint32_t>(Send(SCI_GETSELECTIONEND))};
    const auto next = mTree.Expand(current);

    if (next != current)
    {
      mSelectionHistory.push_back(current);
      Send(SCI_SETSELECTION, next.second, next.first);
    }
  }

  void ShrinkSelection()
  {
    if (!mSelectionHistory.empty())
    {
      const auto previous = mSelectionHistory.back();
      mSelectionHistory.pop_back();
      Send(SCI_SETSELECTION, previous.second, previous.first);
    }
  }

  bool GoToDefinition(sptr_t pos)
  {
    std::string prefix, word;
    sptr_t start = 0;
    GetWordAt(pos, prefix, word, start);

    if (word.empty())
      return false;

    if (!prefix.empty())
    {
      ShowDocumentation(pos, pos);
      return true;
    }

    UpdateTree();
    const auto range = mTree.FindDefinition(TextPointer(), word, static_cast<uint32_t>(start));

    if (range.second == 0)
      return false;

    Send(SCI_ENSUREVISIBLE, Send(SCI_LINEFROMPOSITION, range.first));
    Send(SCI_SETSEL, range.first, range.second);
    return true;
  }

  void ShowFindBar(bool show)
  {
    ShowWindow(mFindEdit, show ? SW_SHOW : SW_HIDE);
    Layout();
    InvalidateRect(mHost, nullptr, TRUE);

    if (show)
    {
      SetFocus(mFindEdit);
      SendMessageW(mFindEdit, EM_SETSEL, 0, -1);
    }
    else
    {
      SetFocus(mSci);
    }
  }

  void Find(bool forward, bool incremental)
  {
    wchar_t wide[256] = {};
    char text[1024] = {};
    GetWindowTextW(mFindEdit, wide, 256);
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, text, sizeof(text), nullptr, nullptr);

    if (!text[0])
      return;

    const sptr_t length = Send(SCI_GETLENGTH);
    const sptr_t selStart = Send(SCI_GETSELECTIONSTART);
    const sptr_t from = (forward && !incremental) ? Send(SCI_GETSELECTIONEND) : selStart;

    auto search = [&](sptr_t start, sptr_t end) {
      Send(SCI_SETSEARCHFLAGS, 0);
      Send(SCI_SETTARGETRANGE, start, end);
      return SendStr(SCI_SEARCHINTARGET, strlen(text), text) >= 0;
    };

    // Wraps around at the end
    if (search(from, forward ? length : 0) || (forward ? search(0, length) : search(length, 0)))
    {
      const sptr_t start = Send(SCI_GETTARGETSTART), end = Send(SCI_GETTARGETEND);
      Send(SCI_ENSUREVISIBLE, Send(SCI_LINEFROMPOSITION, start));
      Send(SCI_SETSEL, start, end);
    }
  }
};

CodeEditor::CodeEditor()
: mImpl(std::make_unique<Impl>(*this))
{
}

CodeEditor::~CodeEditor()
{
  Close();
}

bool CodeEditor::Open(HWND parent) { return IsOpen() || mImpl->Open(parent); }

void CodeEditor::Close()
{
  if (mImpl->mHost)
    DestroyWindow(mImpl->mHost);
}

bool CodeEditor::IsOpen() const { return mImpl->mDirect != nullptr; }

void CodeEditor::SetBounds(const RECT& bounds, float scale)
{
  if (!IsOpen())
    return;

  mImpl->SetScale(scale);
  SetWindowPos(mImpl->mHost, HWND_TOP, bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void CodeEditor::SetText(const std::string& text) { mImpl->SetText(text); }
std::string CodeEditor::GetText() const { return mImpl->GetText(); }
void CodeEditor::ShowError(int line, const std::string& message) { mImpl->ShowError(line, message); }
void CodeEditor::ClearError() { mImpl->ClearError(); }
void CodeEditor::GoToLine(int line) { mImpl->GoToLine(line); }
void CodeEditor::SetLibraryIndex(const LibraryIndex* pIndex) { mImpl->mIndex = pIndex; }
