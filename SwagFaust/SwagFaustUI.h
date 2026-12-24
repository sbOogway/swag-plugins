#pragma once

/**
 * @file
 * @brief The colours and controls of SwagFaust's window
 */

#include <cmath>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "IControls.h"

#include "CodeEditor.h"

BEGIN_IPLUG_NAMESPACE
BEGIN_IGRAPHICS_NAMESPACE

const IColor kColorBack(255, 0x23, 0x26, 0x2E);
const IColor kColorButton(255, 0x32, 0x37, 0x42);
const IColor kColorButtonOver(255, 0x40, 0x47, 0x55);
const IColor kColorText(255, 0xD7, 0xDA, 0xE0);
const IColor kColorDark(255, 0x1B, 0x1D, 0x23);
const IColor kColorDim(255, 0x8A, 0x92, 0xA2);
const IColor kColorAccent(255, 0xFF, 0xB4, 0x54);
const IColor kColorAccentOver(255, 0xFF, 0xC6, 0x7D);
const IColor kColorError(255, 0xFF, 0x6B, 0x68);
const IColor kColorOK(255, 0x98, 0xC3, 0x79);

/** For the controls that are made from the Faust code */
inline IVStyle GetFaustStyle()
{
  return DEFAULT_STYLE
    .WithColor(kBG, COLOR_TRANSPARENT)
    .WithColor(kFG, kColorButton)
    .WithColor(kPR, kColorAccent)
    .WithColor(kFR, IColor(255, 0x4A, 0x51, 0x60))
    .WithColor(kHL, IColor(40, 255, 255, 255))
    .WithColor(kX1, kColorAccent)
    .WithDrawShadows(false)
    .WithRoundness(0.2f)
    .WithLabelText(IText(15.f, kColorText))
    .WithValueText(IText(14.f, kColorDim));
}

class FlatButton : public IControl
{
public:
  using Path = std::filesystem::path;

  FlatButton(const IRECT& bounds, const char* label, std::function<void(FlatButton&)> func, bool accent = false)
  : IControl(bounds)
  , mLabel(label)
  , mFunc(func)
  , mAccent(accent)
  {
  }

  void Draw(IGraphics& g) override
  {
    const IColor color = mAccent ? kColorAccent : kColorButton;
    const IColor over = mAccent ? kColorAccentOver : kColorButtonOver;
    g.FillRoundRect(mMouseIsOver ? over : color, mRECT, 4.f);
    g.DrawText(IText(15.f, mAccent ? kColorDark : kColorText), mLabel.Get(), mRECT);
  }

  void OnMouseUp(float x, float y, const IMouseMod& mod) override
  {
    if (mRECT.Contains(x, y))
      mFunc(*this);
  }

  /** Show a menu with the names of files */
  void ShowMenu(const std::vector<Path>& files, std::function<void(const Path&)> onChosen)
  {
    mFiles = files;
    mOnChosen = onChosen;
    mMenu.Clear();

    for (const auto& file : mFiles)
      mMenu.AddItem(file.stem().string().c_str());

    if (mFiles.empty())
      mMenu.AddItem("No examples found", -1, IPopupMenu::Item::kDisabled);

    GetUI()->CreatePopupMenu(*this, mMenu, mRECT);
  }

  void OnPopupMenuSelection(IPopupMenu* pMenu, int valIdx) override
  {
    const int idx = pMenu ? pMenu->GetChosenItemIdx() : -1;

    if (idx >= 0 && idx < static_cast<int>(mFiles.size()))
      mOnChosen(mFiles[idx]);
  }

private:
  WDL_String mLabel;
  std::function<void(FlatButton&)> mFunc;
  bool mAccent;
  IPopupMenu mMenu;
  std::vector<Path> mFiles;
  std::function<void(const Path&)> mOnChosen;
};

/** Keeps the editor's window where it belongs in the layout. Windows draws it on top of the controls */
class EditorControl : public IControl
{
public:
  EditorControl(const IRECT& bounds, CodeEditor& editor)
  : IControl(bounds)
  , mEditor(editor)
  {
    mIgnoreMouse = true;
  }

  void Draw(IGraphics& g) override {}
  void OnAttached() override { Place(); }
  void OnResize() override { Place(); }
  void OnRescale() override { Place(); }

private:
  void Place()
  {
    if (!GetUI() || !GetUI()->GetWindow())
      return;

    const float scale = GetUI()->GetTotalScale();
    auto toPixels = [scale](float x) { return static_cast<LONG>(std::lround(x * scale)); };
    mEditor.SetBounds({toPixels(mRECT.L), toPixels(mRECT.T), toPixels(mRECT.R), toPixels(mRECT.B)}, scale);
  }

  CodeEditor& mEditor;
};

/** A line of text with a coloured dot */
class StatusControl : public IControl
{
public:
  StatusControl(const IRECT& bounds, std::function<void()> onClick)
  : IControl(bounds)
  , mOnClick(onClick)
  {
  }

  void Set(const std::string& text, const IColor& color)
  {
    mText.Set(text.c_str());
    mColor = color;
    SetDirty(false);
  }

  void Draw(IGraphics& g) override
  {
    g.FillCircle(mColor, mRECT.L + 6.f, mRECT.MH(), 4.f);
    g.PathClipRegion(mRECT);
    g.DrawText(IText(14.f, kColorText, nullptr, EAlign::Near), mText.Get(), mRECT.GetReducedFromLeft(18.f));
    g.PathClipRegion();
  }

  void OnMouseDown(float x, float y, const IMouseMod& mod) override { mOnClick(); }

private:
  WDL_String mText;
  IColor mColor = kColorDim;
  std::function<void()> mOnClick;
};

END_IGRAPHICS_NAMESPACE
END_IPLUG_NAMESPACE
