#pragma once

// The worn Walkman look: chassis, knobs, tape window, WET/DRY switch and waveform display

#include "IControl.h"
#include "ISender.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

BEGIN_IPLUG_NAMESPACE
BEGIN_IGRAPHICS_NAMESPACE

// Font IDs, loaded in SwagHumanizer.cpp
#define FONT_PRINT "Roboto-Regular"
#define FONT_LOGO "Walkman-Logo"
#define FONT_HANDWRITING "Walkman-Handwriting"

const IColor kColorBlue(255, 62, 88, 122);
const IColor kColorBlueDark(255, 38, 55, 80);
const IColor kColorSilver(255, 186, 188, 186);
const IColor kColorInk(255, 42, 44, 48);
const IColor kColorCream(255, 226, 216, 190);
const IColor kColorOrange(255, 240, 120, 30);
const IColor kColorGlass(255, 20, 20, 22);

/** One column of the waveform display: the range of the signals during kWavePeakSeconds */
struct WavePeak
{
  float dryMin = 0.f, dryMax = 0.f;
  float wetMin = 0.f, wetMax = 0.f;

  bool IsSilent() const { return std::max({-dryMin, dryMax, -wetMin, wetMax}) < 0.001f; }
};

constexpr double kWavePeakSeconds = 0.01;
using WaveSender = ISender<1, 256, WavePeak>;
using WaveData = ISenderData<1, WavePeak>;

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
  WalkmanChassis(const IRECT& bounds, const IRECT& faceplate)
  : IControl(bounds)
  , mFaceplate(faceplate)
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
    const IRECT logo(mRECT.L + 28.f, mRECT.T + 34.f, mRECT.L + 205.f, mRECT.T + 80.f);
    g.DrawText(IText(48.f, kColorSilver, FONT_LOGO, EAlign::Near, EVAlign::Middle), "SWAG", logo);
    g.DrawText(IText(20.f, kColorSilver, FONT_LOGO, EAlign::Near, EVAlign::Middle), "HUMANIZER", logo.GetVShifted(38.f));
    g.FillRect(kColorOrange.WithOpacity(0.85f), IRECT(logo.L + 1.f, logo.B + 30.f, logo.L + 128.f, logo.B + 33.f));
    DrawScratches(g, IRECT(logo.L, logo.T, logo.R - 30.f, logo.B + 34.f), 26, 40.f, 3);
    DrawSpecks(g, IRECT(logo.L, logo.T, logo.R - 30.f, logo.B + 30.f), 130, kColorBlue, 5);

    // Brushed silver faceplate behind the knobs
    g.FillRoundRect(COLOR_BLACK.WithOpacity(0.35f), mFaceplate.GetTranslated(0.f, 3.f), 8.f);
    g.PathRoundRect(mFaceplate, 8.f);
    g.PathFill(IPattern::CreateLinearGradient(mFaceplate, EDirection::Vertical, {{IColor(255, 208, 209, 205), 0.f}, {kColorSilver, 0.4f}, {IColor(255, 150, 151, 148), 1.f}}));

    WearRandom brush(1234);

    for (float y = mFaceplate.T + 3.f; y < mFaceplate.B - 3.f; y += 1.5f)
    {
      const IColor color = brush.Get(0.f, 1.f) > 0.5f ? COLOR_WHITE : COLOR_BLACK;
      g.DrawLine(color.WithOpacity(brush.Get(0.f, 0.07f)), mFaceplate.L + 4.f, y, mFaceplate.R - 4.f, y);
    }

    for (int i = 1; i < 3; i++)
    {
      const float x = mFaceplate.L + i * mFaceplate.W() / 3.f;
      g.DrawLine(COLOR_BLACK.WithOpacity(0.3f), x, mFaceplate.T + 16.f, x, mFaceplate.B - 16.f);
      g.DrawLine(COLOR_WHITE.WithOpacity(0.4f), x + 1.f, mFaceplate.T + 16.f, x + 1.f, mFaceplate.B - 16.f);
    }

    DrawScratches(g, mFaceplate.GetPadded(-4.f), 70, 80.f, 42);
    DrawSpecks(g, mFaceplate, 90, IColor(255, 110, 70, 40), 77); // rust
    g.DrawRoundRect(COLOR_BLACK.WithOpacity(0.35f), mFaceplate, 8.f);

    const IRECT screws = mFaceplate.GetPadded(-12.f);
    DrawScrew(g, screws.L, screws.T, 30.f);
    DrawScrew(g, screws.R, screws.T, 75.f);
    DrawScrew(g, screws.L, screws.B, 110.f);
    // The fourth one fell out
    g.FillCircle(COLOR_BLACK.WithOpacity(0.75f), screws.R, screws.B, 4.f);
  }

  IRECT mFaceplate;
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
    for (int i = 0; i <= 10; i++)
      g.DrawRadialLine(kColorInk.WithOpacity(0.55f), cx, cy, kAngleMin + i * (kAngleMax - kAngleMin) / 10.f, trackRadius - 2.f, trackRadius + 2.f, nullptr, 1.2f);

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
    GetParam()->GetDisplayWithLabel(value);

    if (mMouseOverValue)
      g.FillRoundRect(COLOR_WHITE.WithOpacity(0.35f), mValueBounds, 3.f);

    g.DrawText(mText, value.Get(), mValueBounds);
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

  const IRECT& GetKnobBounds() const { return mKnobBounds; }
  float GetTrackRadius() const { return mKnobBounds.W() / 2.f - 5.f; }

private:
  WDL_String mLabel;
  IColor mPointerColor;
  IRECT mLabelBounds, mValueBounds, mKnobBounds;
  bool mMouseOverValue = false;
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

/** The cassette behind a cracked window. The reels turn while there is sound, and speed up and slow down with the
 * pitch drift, exaggerated because a few cents wouldn't be visible. Its value is the pitch sent by the DSP, 0.5 = in tune */
class TapeWindow final : public IControl
{
public:
  static constexpr double kCentsRange = 100.; // must match the range of Pitch Live in SwagHumanizer.dsp

  TapeWindow(const IRECT& bounds)
  : IControl(bounds)
  {
    mIgnoreMouse = true;
    SetValue(0.5);
  }

  void OnMsgFromDelegate(int msgTag, int dataSize, const void* pData) override
  {
    if (msgTag != WaveSender::kUpdateMessage || dataSize != sizeof(WaveData))
      return;

    const auto* pWave = static_cast<const WaveData*>(pData);

    // Coast to a stop when the sound ends
    const float target = pWave->vals[0].IsSilent() ? 0.f : 1.f;
    mMotor += (target - mMotor) * 0.03f;

    if (mMotor < 0.005f)
      return;

    const float cents = static_cast<float>((GetValue() - 0.5) * kCentsRange);
    const float speed = mMotor * Clip(1.f + cents / 15.f, 0.15f, 2.2f);
    mLeftAngle = std::fmod(mLeftAngle + speed * 1.2f, 360.f);
    mRightAngle = std::fmod(mRightAngle + speed * 1.9f, 360.f); // less tape on it, so it turns faster
    SetDirty(false);
  }

  void Draw(IGraphics& g) override
  {
    const IRECT glass = mRECT.GetPadded(-6.f);
    g.FillRoundRect(IColor(255, 24, 30, 40), mRECT, 10.f);
    g.DrawRoundRect(COLOR_WHITE.WithOpacity(0.2f), mRECT.GetPadded(-1.f), 10.f);
    g.FillRoundRect(kColorGlass, glass, 6.f);

    // Cassette shell and its paper label
    const IRECT shell = glass.GetPadded(-4.f);
    g.FillRoundRect(IColor(255, 52, 49, 46), shell, 5.f);
    const IRECT paper = shell.GetPadded(-6.f).GetFromTop(34.f);
    g.FillRoundRect(kColorCream, paper, 3.f);
    g.FillRect(kColorOrange.WithOpacity(0.75f), paper.GetFromBottom(5.f));
    g.DrawText(IText(19.f, IColor(255, 40, 50, 110), FONT_HANDWRITING, EAlign::Near, EVAlign::Middle), "swag humanizer", paper.GetReducedFromLeft(34.f).GetReducedFromBottom(4.f));
    g.DrawText(IText(22.f, kColorInk, FONT_LOGO, EAlign::Center, EVAlign::Middle), "A", paper.GetFromLeft(32.f).GetReducedFromBottom(4.f));
    g.FillEllipse(IColor(255, 120, 80, 40).WithOpacity(0.22f), paper.R - 46.f, paper.MH() - 2.f, 17.f, 10.f); // coffee
    DrawScratches(g, paper, 10, 30.f, 11);

    // Reels
    const IRECT reels = shell.GetReducedFromTop(44.f).GetReducedFromBottom(5.f).GetMidHPadded(120.f);
    g.FillRoundRect(IColor(255, 26, 24, 23), reels, 6.f);
    const float cy = reels.MH();
    const float leftX = reels.L + 48.f, rightX = reels.R - 48.f;
    const float wobble = static_cast<float>(GetValue() - 0.5) * 6.f;
    g.DrawLine(IColor(255, 74, 46, 32), leftX, reels.B - 3.f, rightX, reels.B - 3.f + wobble, nullptr, 2.f);
    DrawReel(g, leftX, cy, 25.f, mLeftAngle);
    DrawReel(g, rightX, cy, 18.f, mRightAngle);

    // Glare and crack
    float glareX[4] = {glass.L + 50.f, glass.L + 92.f, glass.L + 46.f, glass.L + 4.f};
    float glareY[4] = {glass.T, glass.T, glass.B, glass.B};
    g.FillConvexPolygon(COLOR_WHITE.WithOpacity(0.06f), glareX, glareY, 4);
    DrawCrack(g, glass);
  }

private:
  static void DrawReel(IGraphics& g, float cx, float cy, float tapeRadius, float angle)
  {
    g.FillCircle(IColor(255, 74, 46, 32), cx, cy, tapeRadius);

    for (float r = 14.f; r < tapeRadius; r += 3.f)
      g.DrawCircle(COLOR_BLACK.WithOpacity(0.25f), cx, cy, r);

    g.FillCircle(IColor(255, 214, 208, 194), cx, cy, 12.f);
    g.FillCircle(IColor(255, 22, 22, 24), cx, cy, 8.f);

    for (int i = 0; i < 6; i++)
      g.DrawRadialLine(IColor(255, 214, 208, 194), cx, cy, angle + i * 60.f, 4.5f, 9.f, nullptr, 2.4f);
  }

  static void DrawCrack(IGraphics& g, const IRECT& r)
  {
    // Fractions of the window, starting at the point of impact
    static const float branches[4][5][2] = {
      {{0.86f, 0.42f}, {0.80f, 0.30f}, {0.79f, 0.17f}, {0.73f, 0.08f}, {0.72f, 0.f}},
      {{0.86f, 0.42f}, {0.93f, 0.36f}, {0.95f, 0.25f}, {0.98f, 0.21f}, {1.f, 0.12f}},
      {{0.86f, 0.42f}, {0.84f, 0.58f}, {0.88f, 0.71f}, {0.86f, 0.86f}, {0.89f, 1.f}},
      {{0.86f, 0.42f}, {0.75f, 0.50f}, {0.69f, 0.47f}, {0.62f, 0.56f}, {0.57f, 0.55f}}};

    for (int pass = 0; pass < 2; pass++)
    {
      const float offset = pass == 0 ? 1.f : 0.f;

      for (const auto& branch : branches)
      {
        g.PathMoveTo(r.L + branch[0][0] * r.W() + offset, r.T + branch[0][1] * r.H() + offset);

        for (int i = 1; i < 5; i++)
          g.PathLineTo(r.L + branch[i][0] * r.W() + offset, r.T + branch[i][1] * r.H() + offset);

        g.PathStroke(pass == 0 ? COLOR_BLACK.WithOpacity(0.6f) : COLOR_WHITE.WithOpacity(0.55f), 1.f);
      }
    }
  }

  float mMotor = 0.f;
  float mLeftAngle = 10.f;
  float mRightAngle = 35.f;
};

/** A slide switch between the processed and the original sound */
class WetDrySwitch final : public ISwitchControlBase
{
public:
  WetDrySwitch(const IRECT& bounds, int paramIdx)
  : ISwitchControlBase(bounds, paramIdx)
  {
  }

  void Draw(IGraphics& g) override
  {
    const bool dry = GetValue() > 0.5;
    const IRECT labels = mRECT.GetFromTop(20.f);
    const IRECT slot = mRECT.GetReducedFromTop(24.f);
    const IColor off = kColorSilver.WithOpacity(0.45f);
    g.DrawText(IText(17.f, dry ? off : kColorOrange, FONT_LOGO), "WET", labels.GetGridCell(0, 1, 2));
    g.DrawText(IText(17.f, dry ? kColorCream : off, FONT_LOGO), "DRY", labels.GetGridCell(1, 1, 2));

    g.FillRoundRect(IColor(255, 18, 22, 30), slot, 6.f);
    g.DrawRoundRect(COLOR_WHITE.WithOpacity(0.2f), slot, 6.f);

    const IRECT thumb = slot.GetGridCell(dry ? 1 : 0, 1, 2).GetPadded(-3.f);
    g.PathRoundRect(thumb, 4.f);
    g.PathFill(IPattern::CreateLinearGradient(thumb, EDirection::Vertical, {{mMouseIsOver ? IColor(255, 255, 150, 70) : kColorOrange, 0.f}, {IColor(255, 176, 78, 14), 1.f}}));

    for (int i = -2; i <= 2; i++)
    {
      g.DrawLine(COLOR_BLACK.WithOpacity(0.4f), thumb.MW() + i * 6.f, thumb.T + 5.f, thumb.MW() + i * 6.f, thumb.B - 5.f, nullptr, 1.5f);
      g.DrawLine(COLOR_WHITE.WithOpacity(0.25f), thumb.MW() + i * 6.f + 1.5f, thumb.T + 5.f, thumb.MW() + i * 6.f + 1.5f, thumb.B - 5.f);
    }

    DrawScratches(g, thumb, 6, 14.f, 13);
  }
};

/** The last few seconds of the output in orange, over the original sound in cream */
class WaveformDisplay final : public IControl
{
public:
  static constexpr int kNumPeaks = 400; // * kWavePeakSeconds = 4 s

  WaveformDisplay(const IRECT& bounds)
  : IControl(bounds)
  {
    mIgnoreMouse = true;
  }

  void OnMsgFromDelegate(int msgTag, int dataSize, const void* pData) override
  {
    if (msgTag != WaveSender::kUpdateMessage || dataSize != sizeof(WaveData))
      return;

    const WavePeak& peak = static_cast<const WaveData*>(pData)->vals[0];
    mNumSilent = peak.IsSilent() ? mNumSilent + 1 : 0;

    // Once the display is empty there is nothing to redraw
    if (mNumSilent > kNumPeaks)
    {
      mNumSilent = kNumPeaks + 1;
      return;
    }

    mPeaks[mWritePos] = peak;
    mWritePos = (mWritePos + 1) % kNumPeaks;
    SetDirty(false);
  }

  void Draw(IGraphics& g) override
  {
    g.FillRoundRect(IColor(255, 24, 30, 40), mRECT, 8.f);
    const IRECT glass = mRECT.GetPadded(-5.f);
    g.FillRoundRect(kColorGlass, glass, 5.f);

    for (int i = 1; i < 4; i++)
      g.DrawLine(COLOR_WHITE.WithOpacity(0.07f), glass.L + i * glass.W() / 4.f, glass.T, glass.L + i * glass.W() / 4.f, glass.B);

    // Zoom in on quiet sounds, up to 12 dB
    float loudest = 0.25f;

    for (const WavePeak& p : mPeaks)
      loudest = std::max({loudest, -p.dryMin, p.dryMax, -p.wetMin, p.wetMax});

    mZoom += (1.f / loudest - mZoom) * 0.1f;

    const IRECT area = glass.GetPadded(-4.f);
    DrawWave(g, area, kColorCream.WithOpacity(0.4f), &WavePeak::dryMin, &WavePeak::dryMax);
    DrawWave(g, area, kColorOrange.WithOpacity(0.7f), &WavePeak::wetMin, &WavePeak::wetMax);

    DrawScratches(g, glass, 22, 70.f, 64);
    g.DrawRoundRect(COLOR_WHITE.WithOpacity(0.2f), mRECT.GetPadded(-1.f), 8.f);
  }

private:
  void DrawWave(IGraphics& g, const IRECT& r, const IColor& color, float WavePeak::* pMin, float WavePeak::* pMax) const
  {
    const float scale = mZoom * r.H() / 2.f;
    const float dx = r.W() / (kNumPeaks - 1);
    auto yFor = [&](float v) { return Clip(r.MH() - v * scale, r.T, r.B); };

    // Along the top from the oldest to the newest, and back along the bottom. Always at least a thin line
    for (int i = 0; i < kNumPeaks; i++)
    {
      const float x = r.L + i * dx, y = yFor(mPeaks[(mWritePos + i) % kNumPeaks].*pMax) - 0.5f;
      i == 0 ? g.PathMoveTo(x, y) : g.PathLineTo(x, y);
    }

    for (int i = kNumPeaks - 1; i >= 0; i--)
      g.PathLineTo(r.L + i * dx, yFor(mPeaks[(mWritePos + i) % kNumPeaks].*pMin) + 0.5f);

    g.PathClose();
    g.PathFill(color);
  }

  std::array<WavePeak, kNumPeaks> mPeaks {};
  int mWritePos = 0;
  int mNumSilent = kNumPeaks + 1;
  float mZoom = 1.f;
};

END_IGRAPHICS_NAMESPACE
END_IPLUG_NAMESPACE
