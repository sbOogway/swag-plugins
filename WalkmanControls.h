#pragma once

// The worn Walkman look: chassis, knobs, WET/DRY switch, cables and oscilloscope

#include "IControl.h"
#include "ISender.h"
#include "PatchRouter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

BEGIN_IPLUG_NAMESPACE
BEGIN_IGRAPHICS_NAMESPACE

// Font IDs, loaded in SwagHumanizer.cpp
#define FONT_PRINT "Roboto-Regular"
#define FONT_LOGO "Walkman-Logo"

const IColor kColorBlue(255, 62, 88, 122);
const IColor kColorBlueDark(255, 38, 55, 80);
const IColor kColorSilver(255, 186, 188, 186);
const IColor kColorInk(255, 42, 44, 48);
const IColor kColorCream(255, 226, 216, 190);
const IColor kColorOrange(255, 240, 120, 30);
const IColor kColorGlass(255, 20, 20, 22);

/** What the oscilloscope shows at one moment. Both signals start at the same time, when the original crosses zero */
struct ScopeFrame
{
  static constexpr int kNumPoints = 512;
  std::array<float, kNumPoints> dry {};
  std::array<float, kNumPoints> wet {};
};

using ScopeSender = ISender<1, 8, ScopeFrame>;
using ScopeData = ISenderData<1, ScopeFrame>;

/** Always gives the same sequence, so that the scratches don't move when the UI is redrawn */
class WearRandom
{
public:
  explicit WearRandom(uint32_t seed) : mState(seed) {}

  float Get(float lo, float hi)
  {
    mState = mState * 1664525u + 1013904223u;
    return lo + (hi - lo) * static_cast<float>(mState >> 8) / 16777216.f;
  }

private:
  uint32_t mState;
};

inline void DrawScratches(IGraphics& g, const IRECT& r, int n, float maxLength, uint32_t seed)
{
  WearRandom rnd(seed);

  for (int i = 0; i < n; i++)
  {
    const float x = rnd.Get(r.L, r.R), y = rnd.Get(r.T, r.B);
    const float angle = rnd.Get(-0.6f, 0.5f), length = rnd.Get(4.f, maxLength);
    const float x2 = Clip(x + std::cos(angle) * length, r.L, r.R), y2 = Clip(y + std::sin(angle) * length, r.T, r.B);
    const IColor color = rnd.Get(0.f, 1.f) > 0.35f ? COLOR_WHITE : COLOR_BLACK;
    g.DrawLine(color.WithOpacity(rnd.Get(0.06f, 0.28f)), x, y, x2, y2, nullptr, rnd.Get(0.5f, 1.3f));
  }
}

inline void DrawSpecks(IGraphics& g, const IRECT& r, int n, const IColor& color, uint32_t seed)
{
  WearRandom rnd(seed);

  for (int i = 0; i < n; i++)
  {
    const float x = rnd.Get(r.L + 3.f, r.R - 3.f), y = rnd.Get(r.T + 3.f, r.B - 3.f);
    g.FillEllipse(color.WithOpacity(rnd.Get(0.08f, 0.4f)), x, y, rnd.Get(0.4f, 1.8f), rnd.Get(0.4f, 1.2f), rnd.Get(0.f, 180.f));
  }
}

inline void DrawScrew(IGraphics& g, float x, float y, float angle)
{
  g.FillCircle(COLOR_BLACK.WithOpacity(0.35f), x, y + 1.f, 5.5f);
  g.FillCircle(IColor(255, 142, 142, 138), x, y, 5.f);
  g.DrawRadialLine(kColorInk, x, y, angle, -3.8f, 3.8f, nullptr, 1.4f);
}

/** Everything that doesn't move. It is drawn once into a layer */
class WalkmanChassis final : public IControl
{
public:
  struct TitledPlate
  {
    IRECT bounds;
    const char* title; // a string literal
    float titleSize = 20.f;
  };

  WalkmanChassis(const IRECT& bounds, const IRECT& faceplate, const std::vector<TitledPlate>& plates)
  : IControl(bounds)
  , mFaceplate(faceplate)
  , mPlates(plates)
  {
    mIgnoreMouse = true;
  }

  void Draw(IGraphics& g) override
  {
    if (!g.CheckLayer(mLayer))
    {
      g.StartLayer(this, mRECT);
      DrawChassis(g);
      mLayer = g.EndLayer();
    }

    g.DrawLayer(mLayer, &mBlend);
  }

private:
  void DrawChassis(IGraphics& g)
  {
    // Painted metal body, with the paint rubbed off along the edges
    g.PathRect(mRECT);
    g.PathFill(IPattern::CreateLinearGradient(mRECT, EDirection::Vertical, {{IColor(255, 84, 112, 146), 0.f}, {kColorBlue, 0.25f}, {kColorBlueDark, 1.f}}));
    g.DrawRect(COLOR_WHITE.WithOpacity(0.25f), mRECT.GetPadded(-2.f), nullptr, 1.f);
    DrawScratches(g, mRECT, 130, 60.f, 7);
    DrawSpecks(g, mRECT, 240, COLOR_WHITE, 21);

    WearRandom rnd(99);

    for (int i = 0; i < 46; i++)
    {
      const bool side = rnd.Get(0.f, 1.f) > 0.5f;
      const float along = rnd.Get(0.f, 1.f);
      const bool farSide = rnd.Get(0.f, 1.f) > 0.5f;
      const float x = side ? (farSide ? mRECT.R : mRECT.L) : mRECT.L + along * mRECT.W();
      const float y = side ? mRECT.T + along * mRECT.H() : (farSide ? mRECT.B : mRECT.T);
      g.FillEllipse(kColorSilver.WithOpacity(rnd.Get(0.25f, 0.7f)), x, y, side ? rnd.Get(1.f, 4.f) : rnd.Get(5.f, 24.f), side ? rnd.Get(5.f, 24.f) : rnd.Get(1.f, 4.f));
    }

    // Logo
    const IRECT logo(mRECT.L + 28.f, mRECT.T + 16.f, mRECT.L + 440.f, mRECT.T + 66.f);
    g.DrawText(IText(48.f, kColorSilver, FONT_LOGO, EAlign::Near, EVAlign::Middle), "SWAG HUMANIZER", logo);
    g.FillRect(kColorOrange.WithOpacity(0.85f), IRECT(logo.L + 1.f, logo.B + 2.f, logo.R, logo.B + 5.f));
    DrawScratches(g, logo.GetPadded(0.f, 0.f, 0.f, 5.f), 50, 40.f, 3);
    DrawSpecks(g, logo, 260, kColorBlue, 5);

    DrawPlate(g, mFaceplate, 1234);
    for (int i = 1; i < 3; i++)
    {
      const float x = mFaceplate.L + i * mFaceplate.W() / 3.f;
      g.DrawLine(COLOR_BLACK.WithOpacity(0.3f), x, mFaceplate.T + 16.f, x, mFaceplate.B - 16.f);
      g.DrawLine(COLOR_WHITE.WithOpacity(0.4f), x + 1.f, mFaceplate.T + 16.f, x + 1.f, mFaceplate.B - 16.f);
    }

    const IRECT screws = mFaceplate.GetPadded(-12.f);
    DrawScrew(g, screws.L, screws.T, 30.f);
    DrawScrew(g, screws.R, screws.T, 75.f);
    DrawScrew(g, screws.L, screws.B, 110.f);
    // The fourth one fell out
    g.FillCircle(COLOR_BLACK.WithOpacity(0.75f), screws.R, screws.B, 4.f);

    uint32_t seed = 4321;

    for (const TitledPlate& plate : mPlates)
      DrawTitledPlate(g, plate, seed += 4444);
  }

  static void DrawTitledPlate(IGraphics& g, const TitledPlate& plate, uint32_t seed)
  {
    DrawPlate(g, plate.bounds, seed);
    const IRECT titleBounds = plate.bounds.GetFromLeft(126.f).GetReducedFromLeft(36.f).GetReducedFromTop(10.f).GetFromTop(28.f);
    g.DrawText(IText(plate.titleSize, kColorInk, FONT_LOGO, EAlign::Near, EVAlign::Middle), plate.title, titleBounds);
    DrawSpecks(g, titleBounds.GetMidVPadded(10.f), 50, kColorSilver, seed + 3);
  }

  /** Brushed silver metal */
  static void DrawPlate(IGraphics& g, const IRECT& r, uint32_t seed)
  {
    g.FillRoundRect(COLOR_BLACK.WithOpacity(0.35f), r.GetTranslated(0.f, 3.f), 8.f);
    g.PathRoundRect(r, 8.f);
    g.PathFill(IPattern::CreateLinearGradient(r, EDirection::Vertical, {{IColor(255, 208, 209, 205), 0.f}, {kColorSilver, 0.4f}, {IColor(255, 150, 151, 148), 1.f}}));

    WearRandom brush(seed);

    for (float y = r.T + 3.f; y < r.B - 3.f; y += 1.5f)
    {
      const IColor color = brush.Get(0.f, 1.f) > 0.5f ? COLOR_WHITE : COLOR_BLACK;
      g.DrawLine(color.WithOpacity(brush.Get(0.f, 0.07f)), r.L + 4.f, y, r.R - 4.f, y);
    }

    DrawScratches(g, r.GetPadded(-4.f), static_cast<int>(r.H() * 0.3f), 80.f, seed + 1);
    DrawSpecks(g, r, static_cast<int>(r.H() * 0.4f), IColor(255, 110, 70, 40), seed + 2); // rust
    g.DrawRoundRect(COLOR_BLACK.WithOpacity(0.35f), r, 8.f);
  }

  IRECT mFaceplate;
  std::vector<TitledPlate> mPlates;
  ILayerPtr mLayer;
};

/** A plastic knob that is turned by dragging in any direction: up or right to increase. All sizes turn at the same speed.
 * Shift or Ctrl is fine control, double click resets, and clicking the value allows typing it */
class WalkmanKnob final : public IKnobControlBase
{
public:
  static constexpr float kAngleMin = -135.f;
  static constexpr float kAngleMax = 135.f;
  static constexpr float kPixelsForFullTurn = 200.f;

  WalkmanKnob(const IRECT& bounds, int paramIdx, const char* label, float textSize, const IColor& pointerColor)
  : IKnobControlBase(bounds, paramIdx)
  , mLabel(label)
  , mPointerColor(pointerColor)
  {
    mText = IText(textSize, kColorInk, FONT_PRINT);
    mLabelBounds = bounds.GetFromTop(textSize + 2.f);
    mValueBounds = bounds.GetFromBottom(textSize + 2.f).GetMidHPadded(std::min(40.f, bounds.W() / 2.f));
    const IRECT area = bounds.GetReducedFromTop(textSize + 2.f).GetReducedFromBottom(textSize + 2.f);
    mKnobBounds = area.GetCentredInside(std::min(area.W(), area.H()));
  }

  void Draw(IGraphics& g) override
  {
    const float cx = mKnobBounds.MW(), cy = mKnobBounds.MH();
    const float trackRadius = GetTrackRadius();
    const float radius = trackRadius * 0.82f;
    const float angle = kAngleMin + static_cast<float>(GetValue()) * (kAngleMax - kAngleMin);

    g.DrawText(mText, mLabel.Get(), mLabelBounds);

    // Printed scale
    const double max = GetParam()->GetMax();
    const double limit = mLimitParamIdx > kNoParameter ? GetDelegate()->GetParam(mLimitParamIdx)->Value() / max : 1.;

    for (int i = 0; i <= 10; i++)
      g.DrawRadialLine(kColorInk.WithOpacity(i * 0.1 <= limit + 0.001 ? 0.55f : 0.12f), cx, cy, kAngleMin + i * (kAngleMax - kAngleMin) / 10.f, trackRadius - 2.f, trackRadius + 2.f, nullptr, 1.2f);

    // Shadow, then the ridged side, then the top
    g.FillCircle(COLOR_BLACK.WithOpacity(0.18f), cx + 1.f, cy + radius * 0.12f + 1.f, radius + 2.f);
    g.FillCircle(COLOR_BLACK.WithOpacity(0.3f), cx, cy + radius * 0.08f, radius + 1.f);
    g.FillCircle(IColor(255, 30, 31, 34), cx, cy, radius);

    const int nRidges = radius > 30.f ? 36 : 24;

    for (int i = 0; i < nRidges; i++)
      g.DrawRadialLine(COLOR_WHITE.WithOpacity(0.2f), cx, cy, angle + i * 360.f / nRidges, radius * 0.86f, radius * 0.99f, nullptr, 1.f);

    const IColor top = mMouseIsOver || mMouseDown ? IColor(255, 98, 100, 106) : IColor(255, 82, 84, 90);
    g.PathCircle(cx, cy, radius * 0.82f);
    g.PathFill(IPattern::CreateLinearGradient(cx, cy - radius, cx, cy + radius, {{top, 0.f}, {IColor(255, 40, 41, 45), 1.f}}));
    g.DrawCircle(COLOR_WHITE.WithOpacity(0.15f), cx, cy, radius * 0.82f);
    g.DrawRadialLine(mPointerColor, cx, cy, angle, radius * 0.35f, radius * 0.95f, nullptr, std::max(2.f, radius * 0.07f));

    WDL_String value;
    const char* text = GetParam()->GetDisplayText(GetParam()->Value());

    if (CStringHasContents(text))
      value.Set(text); // "Off" doesn't need a unit
    else
      GetParam()->GetDisplayWithLabel(value);

    if (mMouseOverValue)
      g.FillRoundRect(COLOR_WHITE.WithOpacity(0.35f), mValueBounds, 3.f);

    const bool limited = GetValue() > limit + 0.001;
    g.DrawText(limited ? mText.WithFGColor(IColor(255, 178, 60, 0)) : mText, value.Get(), mValueBounds);
  }

  void OnMouseDown(float x, float y, const IMouseMod& mod) override
  {
    if (mValueBounds.Contains(x, y))
      PromptUserInput(mValueBounds);
    else
      IKnobControlBase::OnMouseDown(x, y, mod);

    SetDirty(false);
  }

  void OnMouseDrag(float x, float y, float dX, float dY, const IMouseMod& mod) override
  {
    if (!mMouseDown)
      return;

    const double pixels = IsFineControl(mod, false) ? kPixelsForFullTurn * 10. : kPixelsForFullTurn;
    mMouseDragValue = Clip(mMouseDragValue + (dX - dY) / pixels, 0., 1.);
    SetValue(mMouseDragValue);
    SetDirty();
  }

  void OnMouseOver(float x, float y, const IMouseMod& mod) override
  {
    mMouseOverValue = mValueBounds.Contains(x, y);
    IKnobControlBase::OnMouseOver(x, y, mod);
    SetDirty(false);
  }

  void OnMouseOut() override
  {
    mMouseOverValue = false;
    IKnobControlBase::OnMouseOut();
    SetDirty(false);
  }

  bool IsHit(float x, float y) const override { return mKnobBounds.Contains(x, y) || mValueBounds.Contains(x, y); }

  /** Fade the part of the scale above another parameter's value, where this knob has no effect. They must have the same range */
  void SetLimitParam(int paramIdx) { mLimitParamIdx = paramIdx; }

  const IRECT& GetKnobBounds() const { return mKnobBounds; }
  float GetTrackRadius() const { return mKnobBounds.W() / 2.f - 5.f; }

private:
  WDL_String mLabel;
  IColor mPointerColor;
  IRECT mLabelBounds, mValueBounds, mKnobBounds;
  bool mMouseOverValue = false;
  int mLimitParamIdx = kNoParameter;
};

/** A dot on a knob's scale that shows the value after the LFO. Its value is sent by the DSP */
class LFODot final : public IControl
{
public:
  LFODot(const WalkmanKnob* pKnob, int amountParamIdx)
  : IControl(pKnob->GetRECT())
  , mKnob(pKnob)
  , mAmountParamIdx(amountParamIdx)
  {
    mIgnoreMouse = true;
  }

  void Draw(IGraphics& g) override
  {
    if (GetDelegate()->GetParam(mAmountParamIdx)->Value() <= 0.)
      return;

    const float angle = DegToRad(WalkmanKnob::kAngleMin + (WalkmanKnob::kAngleMax - WalkmanKnob::kAngleMin) * static_cast<float>(GetValue()) - 90.f);
    const float x = mKnob->GetKnobBounds().MW() + std::cos(angle) * mKnob->GetTrackRadius();
    const float y = mKnob->GetKnobBounds().MH() + std::sin(angle) * mKnob->GetTrackRadius();
    g.FillCircle(COLOR_BLACK.WithOpacity(0.4f), x, y + 1.f, 5.f);
    g.FillCircle(kColorOrange, x, y, 4.5f);
  }

private:
  const WalkmanKnob* mKnob;
  int mAmountParamIdx;
};

/** A slide switch with two or more positions and a label above each one. A two way switch toggles when it is clicked,
 * others go to the position that was clicked */
class SlideSwitch final : public ISwitchControlBase
{
public:
  struct Position
  {
    const char* label; // a string literal
    IColor selectedColor;
    bool off = false; // grey instead of orange
  };

  SlideSwitch(const IRECT& bounds, int paramIdx, const IText& text, const std::vector<Position>& positions)
  : ISwitchControlBase(bounds, paramIdx, nullptr, static_cast<int>(positions.size()))
  , mPositions(positions)
  {
    mText = text; // its color is for the positions that aren't selected
  }

  void OnMouseDown(float x, float y, const IMouseMod& mod) override
  {
    if (mNumStates == 2)
    {
      ISwitchControlBase::OnMouseDown(x, y, mod);
      return;
    }

    const int position = Clip(static_cast<int>((x - mRECT.L) / mRECT.W() * mNumStates), 0, mNumStates - 1);
    SetValue(static_cast<double>(position) / (mNumStates - 1));
    mMouseDown = true;
    SetDirty(true);
  }

  void Draw(IGraphics& g) override { DrawSwitch(g, mRECT, mText, mPositions, GetSelectedIdx(), mMouseIsOver); }

  /** For other controls that have a slide switch in them */
  static void DrawSwitch(IGraphics& g, const IRECT& bounds, const IText& text, const std::vector<Position>& positions, int selected, bool mouseIsOver)
  {
    const int nPositions = static_cast<int>(positions.size());
    const float labelHeight = text.mSize + 3.f;
    const IRECT labels = bounds.GetFromTop(labelHeight);
    const IRECT slot = bounds.GetReducedFromTop(labelHeight + 3.f);

    for (int i = 0; i < nPositions; i++)
      g.DrawText(i == selected ? text.WithFGColor(positions[i].selectedColor) : text, positions[i].label, labels.GetGridCell(i, 1, nPositions));

    g.FillRoundRect(IColor(255, 18, 22, 30), slot, 6.f);
    g.DrawRoundRect(COLOR_WHITE.WithOpacity(0.2f), slot, 6.f);

    const IRECT thumb = slot.GetGridCell(selected, 1, nPositions).GetPadded(-3.f);
    const bool off = positions[selected].off;
    const IColor top = off ? (mouseIsOver ? IColor(255, 180, 182, 184) : IColor(255, 150, 152, 154)) : (mouseIsOver ? IColor(255, 255, 150, 70) : kColorOrange);
    const IColor bottom = off ? IColor(255, 92, 94, 98) : IColor(255, 176, 78, 14);
    g.PathRoundRect(thumb, 4.f);
    g.PathFill(IPattern::CreateLinearGradient(thumb, EDirection::Vertical, {{top, 0.f}, {bottom, 1.f}}));

    for (int i = -2; i <= 2; i++)
    {
      g.DrawLine(COLOR_BLACK.WithOpacity(0.4f), thumb.MW() + i * 6.f, thumb.T + 4.f, thumb.MW() + i * 6.f, thumb.B - 4.f, nullptr, 1.5f);
      g.DrawLine(COLOR_WHITE.WithOpacity(0.25f), thumb.MW() + i * 6.f + 1.5f, thumb.T + 4.f, thumb.MW() + i * 6.f + 1.5f, thumb.B - 4.f);
    }

    DrawScratches(g, thumb, 6, 14.f, 13);
  }

private:
  std::vector<Position> mPositions;
};

/** Two rows of buttons, for a parameter with too many options for a SlideSwitch. The selected one is orange */
class ButtonGrid final : public ISwitchControlBase
{
public:
  ButtonGrid(const IRECT& bounds, int paramIdx, const IText& text, const std::vector<const char*>& labels)
  : ISwitchControlBase(bounds, paramIdx, nullptr, static_cast<int>(labels.size()))
  , mLabels(labels)
  {
    mText = text;
    mDblAsSingleClick = true;
  }

  void OnMouseDown(float x, float y, const IMouseMod& mod) override
  {
    for (int i = 0; i < mNumStates; i++)
    {
      if (GetButton(i).Contains(x, y))
      {
        SetValue(static_cast<double>(i) / (mNumStates - 1));
        SetDirty(true);
        return;
      }
    }
  }

  void Draw(IGraphics& g) override
  {
    for (int i = 0; i < mNumStates; i++)
    {
      const IRECT button = GetButton(i);
      const bool selected = i == GetSelectedIdx();
      const IColor top = selected ? kColorOrange : IColor(255, 44, 50, 62);
      const IColor bottom = selected ? IColor(255, 206, 98, 24) : IColor(255, 18, 22, 30);
      g.PathRoundRect(button, 4.f);
      g.PathFill(IPattern::CreateLinearGradient(button, EDirection::Vertical, {{top, 0.f}, {bottom, 1.f}}));
      g.DrawRoundRect(COLOR_WHITE.WithOpacity(mMouseIsOver && !selected ? 0.35f : 0.2f), button, 4.f);
      g.DrawText(mText.WithFGColor(selected ? kColorInk : kColorCream), mLabels[i], button);
    }
  }

private:
  IRECT GetButton(int i) const { return mRECT.GetGridCell(i, 2, (mNumStates + 1) / 2).GetPadded(-3.f); }

  std::vector<const char*> mLabels; // string literals
};

/** A WET/DRY switch, with a SOLO button below it if it belongs to an effect. While any effect is soloed the others are bypassed,
 * and their switches turn grey but keep their position */
class WetDrySwitch final : public IControl
{
public:
  /** Without a SOLO button */
  WetDrySwitch(const IRECT& bounds, int dryParamIdx, const IText& text, const IColor& wetColor, const IColor& dryColor)
  : IControl(bounds, dryParamIdx)
  , mSwitchBounds(bounds)
  , mWetColor(wetColor)
  , mDryColor(dryColor)
  {
    mText = text; // its color is for the position that isn't selected
    mDblAsSingleClick = true;
  }

  /** @param firstSoloParamIdx The solo parameter of the first module. The others follow in the order of EModule */
  WetDrySwitch(const IRECT& bounds, int dryParamIdx, int firstSoloParamIdx, EModule module, const IText& text, const IColor& color)
  : IControl(bounds, {dryParamIdx, firstSoloParamIdx + module})
  , mSwitchBounds(bounds.GetReducedFromBottom(kSoloHeight + 5.f))
  , mSoloBounds(bounds.GetFromBottom(kSoloHeight))
  , mWetColor(color)
  , mDryColor(color)
  , mFirstSoloParamIdx(firstSoloParamIdx)
  {
    mText = text;
    mDblAsSingleClick = true;
  }

  void Draw(IGraphics& g) override
  {
    const bool bypassed = HasSolo() && !IsOn(kSolo) && IsAnySoloed();
    SlideSwitch::DrawSwitch(g, mSwitchBounds, mText, {{"WET", bypassed ? mText.mFGColor : mWetColor, bypassed}, {"DRY", mDryColor, true}},
                            IsOn(kDry) ? 1 : 0, mMouseOverVal == kDry);

    if (!HasSolo())
      return;

    const bool on = IsOn(kSolo), over = mMouseOverVal == kSolo;
    const IColor lit = over ? IColor(255, 255, 222, 110) : IColor(255, 244, 200, 60);
    g.FillRoundRect(on ? lit : COLOR_BLACK.WithOpacity(over ? 0.25f : 0.12f), mSoloBounds, 4.f);
    g.DrawRoundRect(COLOR_BLACK.WithOpacity(on ? 0.6f : 0.35f), mSoloBounds, 4.f);
    g.DrawText(mText.WithFGColor(kColorInk.WithOpacity(on ? 1.f : 0.65f)), "SOLO", mSoloBounds);
  }

  void OnMouseDown(float x, float y, const IMouseMod& mod) override
  {
    const int valIdx = GetValIdxForPos(x, y);

    if (valIdx > kNoValIdx)
      SetValueFromUserInput(IsOn(valIdx) ? 0. : 1., valIdx);
  }

  void OnMouseOver(float x, float y, const IMouseMod& mod) override
  {
    SetMouseOverVal(GetValIdxForPos(x, y));
    IControl::OnMouseOver(x, y, mod);
  }

  void OnMouseOut() override
  {
    SetMouseOverVal(kNoValIdx);
    IControl::OnMouseOut();
  }

  int GetValIdxForPos(float x, float y) const override
  {
    if (mSwitchBounds.Contains(x, y))
      return kDry;

    return HasSolo() && mSoloBounds.Contains(x, y) ? kSolo : kNoValIdx;
  }

private:
  enum EVals { kDry = 0, kSolo };
  static constexpr float kSoloHeight = 17.f;

  bool HasSolo() const { return NVals() > 1; }
  bool IsOn(int valIdx) const { return GetValue(valIdx) > 0.5; }

  bool IsAnySoloed()
  {
    for (int module = 0; module < kNumModules; module++)
    {
      if (GetDelegate()->GetParam(mFirstSoloParamIdx + module)->Bool())
        return true;
    }

    return false;
  }

  void SetMouseOverVal(int valIdx)
  {
    if (valIdx != mMouseOverVal)
    {
      mMouseOverVal = valIdx;
      SetDirty(false);
    }
  }

  IRECT mSwitchBounds, mSoloBounds;
  IColor mWetColor, mDryColor;
  int mFirstSoloParamIdx = kNoParameter;
  int mMouseOverVal = kNoValIdx;
};

/** The sockets on the panels, and the cables between them. This is on top of everything, but only takes the mouse where it is needed.
 * Drag from a jack to another to plug in a cable, and drag the end of a cable to move it, or drop it anywhere else to unplug it.
 * Double click a jack to unplug everything from it. There is one value for each destination, which is a mask of the sources */
class PatchCables final : public IControl
{
public:
  /** The centers of the jacks of a node. For Patch::kIO, "in" is the plug-in's output and "out" is its input */
  struct Sockets
  {
    float inX, inY, outX, outY;
  };

  PatchCables(const IRECT& bounds, const IRECT& resetBounds, int firstParamIdx, const std::array<Sockets, Patch::kNumNodes>& sockets)
  : IControl(bounds, {firstParamIdx, firstParamIdx + 1, firstParamIdx + 2, firstParamIdx + 3, firstParamIdx + 4, firstParamIdx + 5, firstParamIdx + 6})
  , mResetBounds(resetBounds)
  , mSockets(sockets)
  {
    static_assert(Patch::kNumNodes == 7, "One parameter for each destination");
  }

  void Draw(IGraphics& g) override
  {
    const bool dragging = mDrag.active;
    const Patch shown = dragging ? PatchAfterDrag() : GetPatch();

    for (int node = 0; node < Patch::kNumNodes; node++)
    {
      DrawJack(g, {node, false}, node == Patch::kIO ? "OUTPUT" : "IN");
      DrawJack(g, {node, true}, node == Patch::kIO ? "INPUT" : "OUT");
    }

    g.FillRoundRect(COLOR_BLACK.WithOpacity(mMouseOverReset ? 0.5f : 0.25f), mResetBounds, 4.f);
    g.DrawRoundRect(kColorSilver.WithOpacity(0.5f), mResetBounds, 4.f);
    g.DrawText(IText(12.f, kColorSilver, FONT_PRINT), "RESET CABLES", mResetBounds);

    for (int dst = 0; dst < Patch::kNumNodes; dst++)
    {
      for (int src = 0; src < Patch::kNumNodes; src++)
      {
        if (shown.Has(src, dst))
          DrawCable(g, GetCurve(src, dst), src, shown.HasSound(src) && shown.IsHeard(dst) ? 0.45f : 0.2f);
        else if (dragging && mDrag.patch.Has(src, dst))
          DrawCable(g, GetCurve(src, dst), src, 0.08f); // will be unplugged
      }
    }

    if (dragging && !mDrag.target.IsValid())
    {
      float x, y;
      GetJackPosition(mDrag.from, x, y);
      const IRECT area = mRECT.GetPadded(-6.f);
      DrawCable(g, Curve::Hanging(x, y, Clip(mDrag.x, area.L, area.R), Clip(mDrag.y, area.T, area.B), 0.f, mRECT.B), mDrag.from.isOutput ? mDrag.from.node : -1, 1.f);
    }
  }

  /** Cables hang over the other controls, which go first. The jacks and the button don't */
  bool IsHit(float x, float y) const override
  {
    if (mResetBounds.Contains(x, y) || FindJack(x, y, kJackReach).IsValid())
      return true;

    int src = -1, dst = -1;
    FindCable(GetPatch(), x, y, src, dst);

    if (src < 0)
      return false;

    const IGraphics* pGraphics = GetUI();

    for (int i = 0; i < pGraphics->NControls(); i++)
    {
      IControl* pControl = const_cast<IGraphics*>(pGraphics)->GetControl(i);

      if (pControl != this && !pControl->GetIgnoreMouse() && !pControl->IsHidden() && pControl->IsHit(x, y))
        return false;
    }

    return true;
  }

  void OnMouseDown(float x, float y, const IMouseMod& mod) override
  {
    if (mResetBounds.Contains(x, y))
    {
      SetPatch(Patch::Default());
      return;
    }

    const Patch patch = GetPatch();
    Jack jack = FindJack(x, y, kJackReach);

    // An input jack with a cable: take the end out. A cable can be grabbed anywhere too, which is handy where several meet
    int src = -1, dst = -1;

    if (jack.IsValid() && !jack.isOutput)
    {
      dst = jack.node;

      for (int i = 0; i < Patch::kNumNodes; i++)
      {
        if (patch.Has(i, dst))
          src = i; // the last one is on top
      }
    }
    else if (!jack.IsValid())
    {
      FindCable(patch, x, y, src, dst);

      if (src < 0)
        return;
    }

    mDrag = {};
    mDrag.active = true;
    mDrag.patch = patch;
    mDrag.x = x;
    mDrag.y = y;
    mDrag.from = jack;

    if (src >= 0)
    {
      mDrag.patch.Remove(src, dst);
      mDrag.from = {src, true};
    }

    // Clicking a cable or jack without moving changes nothing
    mDrag.target = src >= 0 ? Jack {dst, false} : Jack {};
    mDrag.startX = x;
    mDrag.startY = y;
    SetDirty(false);
  }

  void OnMouseDrag(float x, float y, float dX, float dY, const IMouseMod& mod) override
  {
    if (!mDrag.active)
      return;

    MoveDrag(x, y);
    SetDirty(false);
  }

  void OnMouseUp(float x, float y, const IMouseMod& mod) override
  {
    if (!mDrag.active)
      return;

    MoveDrag(x, y);
    mDrag.active = false;
    SetPatch(PatchAfterDrag());
    SetDirty(false);
  }

  void OnMouseDblClick(float x, float y, const IMouseMod& mod) override
  {
    const Jack jack = FindJack(x, y, kJackReach);

    if (!jack.IsValid())
      return;

    Patch patch = GetPatch();

    for (int other = 0; other < Patch::kNumNodes; other++)
      jack.isOutput ? patch.Remove(jack.node, other) : patch.Remove(other, jack.node);

    // Unlike a click, IGraphics doesn't tell the host that this is a change by the user
    for (int dst = 0; dst < Patch::kNumNodes; dst++)
    {
      if (patch.sources[dst] != GetMask(dst))
        SetNonNormalizedValueFromUserInput(dst, patch.sources[dst]);
    }
  }

  void OnMouseOver(float x, float y, const IMouseMod& mod) override
  {
    const Jack jack = FindJack(x, y, kJackReach);
    const bool overReset = mResetBounds.Contains(x, y);

    if (!(jack == mMouseOverJack) || overReset != mMouseOverReset)
    {
      mMouseOverJack = jack;
      mMouseOverReset = overReset;
      SetDirty(false);
    }

    IControl::OnMouseOver(x, y, mod);
  }

  void OnMouseOut() override
  {
    mMouseOverJack = {};
    mMouseOverReset = false;
    IControl::OnMouseOut();
    SetDirty(false);
  }

private:
  static constexpr float kJackReach = 13.f;
  static constexpr float kDropReach = 22.f;

  struct Jack
  {
    int node = -1;
    bool isOutput = false; // where sound comes out, so INPUT has one

    bool IsValid() const { return node >= 0; }
    bool operator==(const Jack& other) const { return node == other.node && isOutput == other.isOutput; }
  };

  struct Drag
  {
    bool active = false;
    bool moved = false;
    Patch patch;  // without the cable that is being dragged
    Jack from;    // the end that stays plugged in
    Jack target;  // the jack under the mouse
    float x = 0.f, y = 0.f, startX = 0.f, startY = 0.f;
  };

  /** A cable hanging between two points, as a cubic Bezier curve */
  struct Curve
  {
    float x1, y1, x2, y2, c1x, c1y, c2x, c2y;

    static Curve Hanging(float x1, float y1, float x2, float y2, float extraSag, float bottom)
    {
      const float sag = std::min(18.f + std::hypot(x2 - x1, y2 - y1) * 0.12f, 70.f) + extraSag;
      const float side = std::fabs(x2 - x1) < 40.f ? 16.f + extraSag : 0.f; // a vertical cable bulges, to stay off the jacks between
      const float lowest = bottom - 8.f;
      return {x1, y1, x2, y2, x1 + (x2 - x1) * 0.12f - side, std::min(y1 + sag, lowest), x2 - (x2 - x1) * 0.12f - side, std::min(y2 + sag, lowest)};
    }

    void GetPoint(float t, float& x, float& y) const
    {
      const float u = 1.f - t;
      x = u * u * u * x1 + 3.f * u * u * t * c1x + 3.f * u * t * t * c2x + t * t * t * x2;
      y = u * u * u * y1 + 3.f * u * u * t * c1y + 3.f * u * t * t * c2y + t * t * t * y2;
    }
  };

  int GetMask(int dst) const { return static_cast<int>(GetParam(dst)->FromNormalized(GetValue(dst)) + 0.5); }

  Patch GetPatch() const
  {
    Patch patch;

    for (int dst = 0; dst < Patch::kNumNodes; dst++)
      patch.sources[dst] = GetMask(dst);

    return patch.WithoutLoops();
  }

  /** Only during a click or drag, when IGraphics has told the host that the user is changing the parameters */
  void SetPatch(const Patch& patch)
  {
    for (int dst = 0; dst < Patch::kNumNodes; dst++)
      SetValueFromUserInput(GetParam(dst)->ToNormalized(patch.sources[dst]), dst);
  }

  void MoveDrag(float x, float y)
  {
    mDrag.x = x;
    mDrag.y = y;
    mDrag.moved |= std::hypot(x - mDrag.startX, y - mDrag.startY) > 4.f;

    if (mDrag.moved)
    {
      const Jack jack = FindJack(x, y, kDropReach, !mDrag.from.isOutput);
      const bool ownJack = jack.node == mDrag.from.node && jack.node != Patch::kIO;
      mDrag.target = ownJack ? Jack {} : jack;
    }
  }

  Patch PatchAfterDrag() const
  {
    if (!mDrag.target.IsValid())
      return mDrag.patch;

    return mDrag.from.isOutput ? mDrag.patch.WithCable(mDrag.from.node, mDrag.target.node) : mDrag.patch.WithCable(mDrag.target.node, mDrag.from.node);
  }

  void GetJackPosition(const Jack& jack, float& x, float& y) const
  {
    const Sockets& sockets = mSockets[jack.node];
    x = jack.isOutput ? sockets.outX : sockets.inX;
    y = jack.isOutput ? sockets.outY : sockets.inY;
  }

  Curve GetCurve(int src, int dst) const
  {
    float x1, y1, x2, y2;
    GetJackPosition({src, true}, x1, y1);
    GetJackPosition({dst, false}, x2, y2);
    return Curve::Hanging(x1, y1, x2, y2, static_cast<float>((src * 5) % 7), mRECT.B); // so that they don't cover each other
  }

  Jack FindJack(float x, float y, float reach) const
  {
    const Jack out = FindJack(x, y, reach, true);
    return out.IsValid() ? out : FindJack(x, y, reach, false);
  }

  Jack FindJack(float x, float y, float reach, bool isOutput) const
  {
    for (int node = 0; node < Patch::kNumNodes; node++)
    {
      float jackX, jackY;
      GetJackPosition({node, isOutput}, jackX, jackY);

      if (std::hypot(x - jackX, y - jackY) <= reach)
        return {node, isOutput};
    }

    return {};
  }

  void FindCable(const Patch& patch, float x, float y, int& foundSrc, int& foundDst) const
  {
    float nearest = 6.f;

    for (int dst = 0; dst < Patch::kNumNodes; dst++)
    {
      for (int src = 0; src < Patch::kNumNodes; src++)
      {
        if (!patch.Has(src, dst))
          continue;

        const Curve curve = GetCurve(src, dst);

        for (int i = 0; i <= 200; i++)
        {
          float curveX, curveY;
          curve.GetPoint(i / 200.f, curveX, curveY);
          const float distance = std::hypot(x - curveX, y - curveY);

          if (distance < nearest)
          {
            nearest = distance;
            foundSrc = src;
            foundDst = dst;
          }
        }
      }
    }
  }

  void DrawJack(IGraphics& g, const Jack& jack, const char* label) const
  {
    float x, y;
    GetJackPosition(jack, x, y);

    // The plug-in's own jacks are on the blue body
    const IText text(12.f, jack.node == Patch::kIO ? kColorSilver : kColorInk, jack.node == Patch::kIO ? FONT_LOGO : FONT_PRINT);
    g.DrawText(text, label, IRECT(x - 40.f, y - 26.f, x + 40.f, y - 12.f));

    const bool target = mDrag.active && mDrag.target == jack;

    if (target || (!mDrag.active && mMouseOverJack == jack))
      g.FillCircle(kColorOrange.WithOpacity(0.6f), x, y, 13.f);

    g.FillCircle(COLOR_BLACK.WithOpacity(0.3f), x, y + 1.f, 10.f);
    g.FillCircle(IColor(255, 146, 147, 144), x, y, 9.f);
    g.DrawCircle(COLOR_WHITE.WithOpacity(0.5f), x, y, 8.5f);
    g.FillCircle(IColor(255, 20, 21, 24), x, y, 5.f);
  }

  /** @param src The color. -1 is for a cable that isn't plugged into an output yet */
  static void DrawCable(IGraphics& g, const Curve& curve, int src, float opacity)
  {
    static const IColor kColors[Patch::kNumNodes] = {kColorOrange, IColor(255, 40, 150, 160), IColor(255, 196, 52, 44), IColor(255, 232, 190, 60),
                                                     IColor(255, 92, 150, 72), IColor(255, 128, 84, 160), kColorCream};
    const IColor color = src < 0 ? kColorSilver : kColors[src];

    auto stroke = [&](float offsetY, const IColor& strokeColor, float thickness) {
      IStrokeOptions options;
      options.mCapOption = ELineCap::Round;
      g.PathMoveTo(curve.x1, curve.y1 + offsetY);
      g.PathCubicBezierTo(curve.c1x, curve.c1y + offsetY, curve.c2x, curve.c2y + offsetY, curve.x2, curve.y2 + offsetY);
      g.PathStroke(strokeColor.WithOpacity(strokeColor.A / 255.f * opacity), thickness, options);
    };

    stroke(2.f, COLOR_BLACK.WithOpacity(0.25f), 6.f);
    stroke(0.f, kColorInk.WithOpacity(0.5f), 6.f); // it shows through the color
    stroke(0.f, color, 4.f);

    // The plugs cover nothing but the jacks, so they can be more solid
    const float plugOpacity = std::min(1.f, opacity * 2.f);

    for (auto [x, y] : {std::pair {curve.x1, curve.y1}, {curve.x2, curve.y2}})
    {
      g.FillCircle(kColorInk.WithOpacity(plugOpacity), x, y, 6.5f);
      g.FillCircle(color.WithOpacity(plugOpacity), x, y, 5.f);
    }
  }

  IRECT mResetBounds;
  std::array<Sockets, Patch::kNumNodes> mSockets;
  Drag mDrag;
  Jack mMouseOverJack;
  bool mMouseOverReset = false;
};

/** An oscilloscope with the output in orange over the original sound in cream. It is triggered by the original,
 * so that one stands still while the output slides sideways and stretches as the pitch drifts */
class Oscilloscope final : public IControl
{
public:
  Oscilloscope(const IRECT& bounds)
  : IControl(bounds)
  {
    mIgnoreMouse = true;
  }

  void OnMsgFromDelegate(int msgTag, int dataSize, const void* pData) override
  {
    if (msgTag != ScopeSender::kUpdateMessage || dataSize != sizeof(ScopeData))
      return;

    mFrame = static_cast<const ScopeData*>(pData)->vals[0];

    float peak = 0.f;

    for (int i = 0; i < ScopeFrame::kNumPoints; i++)
      peak = std::max({peak, std::fabs(mFrame.dry[i]), std::fabs(mFrame.wet[i])});

    // Once a flat line is shown there is nothing to redraw
    const bool silent = peak < 0.001f;

    if (silent && mSilent)
      return;

    mSilent = silent;

    // Zoom in on quiet sounds, up to 12 dB. Zoom out at once, and in slowly
    const float zoom = 1.f / std::max(peak, 0.25f);
    mZoom = zoom < mZoom ? zoom : mZoom + (zoom - mZoom) * 0.03f;
    SetDirty(false);
  }

  void Draw(IGraphics& g) override
  {
    g.FillRoundRect(IColor(255, 24, 30, 40), mRECT, 8.f);
    const IRECT glass = mRECT.GetPadded(-5.f);
    g.FillRoundRect(kColorGlass, glass, 5.f);

    for (int i = 1; i < 10; i++)
      g.DrawLine(COLOR_WHITE.WithOpacity(0.06f), glass.L + i * glass.W() / 10.f, glass.T, glass.L + i * glass.W() / 10.f, glass.B);

    g.DrawLine(COLOR_WHITE.WithOpacity(0.12f), glass.L, glass.MH(), glass.R, glass.MH());

    const IRECT area = glass.GetPadded(-5.f);
    DrawTrace(g, area, mFrame.dry, kColorCream.WithOpacity(0.5f), 1.5f);
    DrawTrace(g, area, mFrame.wet, kColorOrange.WithOpacity(0.2f), 6.f); // glow
    DrawTrace(g, area, mFrame.wet, kColorOrange, 2.f);

    DrawScratches(g, glass, 22, 70.f, 64);
    g.DrawRoundRect(COLOR_WHITE.WithOpacity(0.2f), mRECT.GetPadded(-1.f), 8.f);
  }

private:
  void DrawTrace(IGraphics& g, const IRECT& r, const std::array<float, ScopeFrame::kNumPoints>& points, const IColor& color, float thickness) const
  {
    for (int i = 0; i < ScopeFrame::kNumPoints; i++)
    {
      const float x = r.L + i * r.W() / (ScopeFrame::kNumPoints - 1);
      const float y = Clip(r.MH() - points[i] * mZoom * r.H() / 2.f, r.T, r.B);
      i == 0 ? g.PathMoveTo(x, y) : g.PathLineTo(x, y);
    }

    IStrokeOptions options;
    options.mJoinOption = ELineJoin::Bevel;
    g.PathStroke(color, thickness, options);
  }

  ScopeFrame mFrame;
  float mZoom = 1.f;
  bool mSilent = true;
};

END_IGRAPHICS_NAMESPACE
END_IPLUG_NAMESPACE
