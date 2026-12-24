#pragma once

// The meter's display: the readouts, the loudness history and the bars.
// It draws the values that the plug-in gives it on the main thread.

#include <cstdio>
#include <algorithm>
#include "IControl.h"
#include "LoudnessMeter.h"

namespace swaglufs {

using namespace iplug;
using namespace igraphics;

// Loudness targets, in the order of the Target parameter
struct Target { const char* name; float lufs; };
static constexpr Target kTargets[] = {
  {"-14 LUFS: Spotify, YouTube", -14.f},
  {"-16 LUFS: Apple Music", -16.f},
  {"-23 LUFS: EBU R128", -23.f},
  {"-24 LUFS: ATSC A/85", -24.f},
  {"-11 LUFS: loud master", -11.f},
  {"-9 LUFS: very loud", -9.f},
  {"-7 LUFS: club, EDM", -7.f},
};
static constexpr int kNumTargets = sizeof(kTargets) / sizeof(kTargets[0]);
static constexpr float kTruePeakCeiling = -1.f; // dBTP, what the streaming services ask for

// Short-term and momentary loudness, one entry per 100 ms step
class LoudnessHistory
{
public:
  static constexpr int kCapacity = 10 * 60 * 10; // 10 minutes

  void Add(float shortTerm, float momentary)
  {
    mShortTerm[mHead] = shortTerm;
    mMomentary[mHead] = momentary;
    mHead = (mHead + 1) % kCapacity;
    mSize = std::min(mSize + 1, kCapacity);
  }

  void Clear() { mSize = 0; mHead = 0; }
  int Size() const { return mSize; }
  // 0 is the oldest
  float ShortTerm(int i) const { return mShortTerm[Index(i)]; }
  float Momentary(int i) const { return mMomentary[Index(i)]; }

private:
  int Index(int i) const { return (mHead - mSize + i + 2 * kCapacity) % kCapacity; }
  float mShortTerm[kCapacity] = {};
  float mMomentary[kCapacity] = {};
  int mHead = 0;
  int mSize = 0;
};

namespace colors {
  static const IColor kBackground(255, 18, 20, 25);
  static const IColor kPanel(255, 28, 31, 38);
  static const IColor kPanelLine(255, 44, 48, 58);
  static const IColor kText(255, 232, 235, 240);
  static const IColor kDim(255, 130, 137, 150);
  static const IColor kGreen(255, 61, 220, 132);
  static const IColor kOrange(255, 255, 159, 67);
  static const IColor kRed(255, 255, 84, 84);
  static const IColor kBlue(255, 95, 179, 255);
  static const IColor kViolet(255, 170, 140, 255);
}

// The colour of a loudness, by how far it is from the target
inline IColor ColorForLoudness(float lufs, float target)
{
  if (lufs <= kSilence + 1.f) return colors::kDim;
  const float d = lufs - target;
  if (d > 3.f) return colors::kRed;
  if (d > 1.f) return colors::kOrange;
  if (d < -1.f) return colors::kBlue;
  return colors::kGreen;
}

inline void FormatValue(char* str, size_t size, float value, const char* fmt = "%.1f")
{
  if (value <= kSilence + 1.f)
    std::snprintf(str, size, "-inf");
  else
    std::snprintf(str, size, fmt, value);
}

class LoudnessDisplay : public IControl
{
public:
  LoudnessDisplay(const IRECT& bounds, const LoudnessHistory& history)
  : IControl(bounds), mHistory(history)
  {
    mIgnoreMouse = true;
  }

  void SetFrame(const MeterFrame& frame) { mFrame = frame; SetDirty(false); }
  void SetTarget(float lufs) { mTarget = lufs; SetDirty(false); }

  void Draw(IGraphics& g) override
  {
    const IRECT b = mRECT;
    const IRECT left = IRECT(b.L, b.T, b.L + 262.f, b.B);
    const IRECT bars = IRECT(b.R - 118.f, b.T, b.R, b.B);
    const IRECT graph = IRECT(left.R + 12.f, b.T, bars.L - 12.f, b.B);
    DrawReadouts(g, left);
    DrawGraph(g, graph);
    DrawBars(g, bars);
  }

private:
  void DrawPanel(IGraphics& g, const IRECT& r)
  {
    g.FillRoundRect(colors::kPanel, r, 6.f);
    g.DrawRoundRect(colors::kPanelLine, r, 6.f);
  }

  void DrawReadouts(IGraphics& g, const IRECT& r)
  {
    char str[64];
    const IRECT top = r.GetFromTop(150.f);
    DrawPanel(g, top);

    // Integrated loudness, the main number
    const IColor color = ColorForLoudness(mFrame.integrated, mTarget);
    g.DrawText(IText(13.f, colors::kDim, nullptr, EAlign::Near), "INTEGRATED", top.GetPadded(-14.f).GetFromTop(16.f));
    FormatValue(str, sizeof(str), mFrame.integrated);
    g.DrawText(IText(62.f, color, nullptr, EAlign::Near), str, IRECT(top.L + 12.f, top.T + 28.f, top.R - 70.f, top.T + 96.f));
    g.DrawText(IText(18.f, colors::kDim, nullptr, EAlign::Far), "LUFS", IRECT(top.R - 70.f, top.T + 64.f, top.R - 14.f, top.T + 90.f));

    // How far from the target
    if (mFrame.integrated > kSilence + 1.f)
    {
      const float d = mFrame.integrated - mTarget;
      const char* advice = std::fabs(d) <= 1.f ? "on target" : (d > 0.f ? "louder than the target" : "quieter than the target");
      std::snprintf(str, sizeof(str), "%+.1f LU  %s", d, advice);
    }
    else
      std::snprintf(str, sizeof(str), "play something to measure");
    g.DrawText(IText(14.f, color, nullptr, EAlign::Near), str, IRECT(top.L + 14.f, top.T + 104.f, top.R - 14.f, top.T + 122.f));

    const int seconds = (int) mFrame.seconds;
    std::snprintf(str, sizeof(str), "measured %d:%02d   |   target %.0f LUFS", seconds / 60, seconds % 60, mTarget);
    g.DrawText(IText(12.f, colors::kDim, nullptr, EAlign::Near), str, IRECT(top.L + 14.f, top.T + 124.f, top.R - 14.f, top.T + 142.f));

    // Tiles: 2 columns, 3 rows
    const IRECT tiles = IRECT(r.L, top.B + 10.f, r.R, r.B);
    const bool tpOver = mFrame.truePeakMax > kTruePeakCeiling;
    struct Tile { const char* label; float value; const char* unit; IColor color; };
    const Tile items[6] = {
      {"SHORT-TERM", mFrame.shortTerm, "LUFS", ColorForLoudness(mFrame.shortTerm, mTarget)},
      {"MOMENTARY", mFrame.momentary, "LUFS", ColorForLoudness(mFrame.momentary, mTarget)},
      {"LOUDNESS RANGE", mFrame.range, "LU", colors::kText},
      {"TRUE PEAK MAX", mFrame.truePeakMax, "dBTP", tpOver ? colors::kRed : colors::kText},
      {"SHORT-TERM MAX", mFrame.shortTermMax, "LUFS", colors::kText},
      {"SAMPLE PEAK MAX", mFrame.samplePeakMax, "dBFS", mFrame.samplePeakMax > -0.1f ? colors::kRed : colors::kText},
    };
    for (int i = 0; i < 6; i++)
    {
      const IRECT tile = tiles.GetGridCell(i / 2, i % 2, 3, 2).GetPadded(i % 2 ? -5.f : 0.f, -5.f, i % 2 ? 0.f : -5.f, -5.f);
      DrawPanel(g, tile);
      const IRECT inner = tile.GetPadded(-10.f);
      g.DrawText(IText(11.f, colors::kDim, nullptr, EAlign::Near, EVAlign::Top), items[i].label, inner);
      FormatValue(str, sizeof(str), items[i].value);
      g.DrawText(IText(26.f, items[i].color, nullptr, EAlign::Near, EVAlign::Bottom), str, inner);
      g.DrawText(IText(11.f, colors::kDim, nullptr, EAlign::Far, EVAlign::Bottom), items[i].unit, inner.GetVShifted(-3.f));
    }
  }

  // The scale of the graph and the bars
  static constexpr float kScaleTop = 0.f;
  static constexpr float kScaleBottom = -48.f;

  static float ToY(const IRECT& r, float lufs)
  {
    const float v = std::clamp((lufs - kScaleBottom) / (kScaleTop - kScaleBottom), 0.f, 1.f);
    return r.B - v * r.H();
  }

  void DrawGraph(IGraphics& g, const IRECT& panel)
  {
    DrawPanel(g, panel);
    const IRECT title = panel.GetPadded(-12.f).GetFromTop(16.f);
    g.DrawText(IText(13.f, colors::kDim, nullptr, EAlign::Near), "SHORT-TERM HISTORY", title);
    g.DrawText(IText(11.f, colors::kViolet, nullptr, EAlign::Far), "momentary", title);
    g.DrawText(IText(11.f, colors::kText, nullptr, EAlign::Far), "short-term     ", title.GetHShifted(-60.f));

    const IRECT r = IRECT(panel.L + 34.f, panel.T + 36.f, panel.R - 10.f, panel.B - 26.f);

    // Target band and grid
    g.FillRect(colors::kGreen.WithOpacity(0.10f), IRECT(r.L, ToY(r, mTarget + 1.f), r.R, ToY(r, mTarget - 1.f)));
    char str[32];
    for (float l = kScaleTop; l >= kScaleBottom; l -= 6.f)
    {
      const float y = ToY(r, l);
      g.DrawLine(colors::kPanelLine, r.L, y, r.R, y);
      std::snprintf(str, sizeof(str), "%.0f", l);
      g.DrawText(IText(10.f, colors::kDim, nullptr, EAlign::Far), str, IRECT(panel.L, y - 6.f, r.L - 6.f, y + 6.f));
    }
    g.DrawDottedLine(colors::kGreen, r.L, ToY(r, mTarget), r.R, ToY(r, mTarget), nullptr, 1.f, 4.f);

    // Time axis: the last kSeconds
    static constexpr int kSeconds = 60;
    static constexpr int kSteps = kSeconds * 10;
    for (int s = 0; s <= kSeconds; s += 10)
    {
      const float x = r.R - r.W() * s / kSeconds;
      g.DrawLine(colors::kPanelLine.WithOpacity(0.5f), x, r.T, x, r.B);
      std::snprintf(str, sizeof(str), s ? "-%ds" : "now", s);
      g.DrawText(IText(10.f, colors::kDim, nullptr, s == kSeconds ? EAlign::Near : EAlign::Center), str, IRECT(x - 20.f, r.B + 6.f, x + 20.f, r.B + 20.f));
    }

    const int n = mHistory.Size();
    const int first = std::max(0, n - kSteps);
    auto xOf = [&](int i) { return r.R - r.W() * (float) (n - 1 - i) / (float) (kSteps - 1); };
    if (n - first >= 2)
    {
      for (int pass = 0; pass < 2; pass++) // momentary first, behind
      {
        bool drawing = false;
        for (int i = first; i < n; i++)
        {
          const float v = pass ? mHistory.ShortTerm(i) : mHistory.Momentary(i);
          if (v < kScaleBottom - 20.f) // silence: a gap
          {
            drawing = false;
            continue;
          }
          const float x = xOf(i), y = ToY(r, v);
          if (drawing) g.PathLineTo(x, y);
          else g.PathMoveTo(x, y);
          drawing = true;
        }
        g.PathStroke(pass ? colors::kText : colors::kViolet.WithOpacity(0.55f), pass ? 2.f : 1.f);
      }
    }

    // The integrated loudness so far
    if (mFrame.integrated > kSilence + 1.f)
    {
      const float y = ToY(r, mFrame.integrated);
      const IColor c = ColorForLoudness(mFrame.integrated, mTarget);
      g.DrawLine(c, r.L, y, r.R, y, nullptr, 1.5f);
      FormatValue(str, sizeof(str), mFrame.integrated, "I %.1f");
      g.DrawText(IText(10.f, c, nullptr, EAlign::Near), str, IRECT(r.L + 4.f, y - 14.f, r.L + 80.f, y - 2.f));
    }
  }

  void DrawBars(IGraphics& g, const IRECT& panel)
  {
    DrawPanel(g, panel);
    const IRECT r = IRECT(panel.L + 10.f, panel.T + 36.f, panel.R - 10.f, panel.B - 26.f);
    struct Bar { const char* label; float value; float max; bool peak; };
    const Bar items[3] = {
      {"M", mFrame.momentary, mFrame.momentaryMax, false},
      {"S", mFrame.shortTerm, mFrame.shortTermMax, false},
      {"TP", mFrame.truePeakStep, mFrame.truePeakMax, true},
    };
    for (int i = 0; i < 3; i++)
    {
      const IRECT col = r.GetGridCell(0, i, 1, 3).GetHPadded(-4.f);
      g.DrawText(IText(12.f, colors::kDim), items[i].label, IRECT(col.L, panel.T + 12.f, col.R, panel.T + 28.f));
      g.FillRoundRect(colors::kBackground, col, 3.f);
      const float v = items[i].value;
      if (v > kScaleBottom)
      {
        const IColor c = items[i].peak ? (v > kTruePeakCeiling ? colors::kRed : colors::kBlue) : ColorForLoudness(v, mTarget);
        g.FillRoundRect(c, IRECT(col.L, ToY(col, v), col.R, col.B), 3.f);
      }
      if (items[i].max > kScaleBottom)
      {
        const float y = ToY(col, items[i].max);
        g.DrawLine(colors::kText, col.L, y, col.R, y, nullptr, 2.f);
      }
      char str[16];
      FormatValue(str, sizeof(str), v);
      g.DrawText(IText(10.f, colors::kText), str, IRECT(col.L - 4.f, r.B + 6.f, col.R + 4.f, r.B + 20.f));
    }
    // Target and ceiling marks
    const float yT = ToY(r, mTarget);
    g.DrawDottedLine(colors::kGreen, r.L, yT, r.L + r.W() * 2.f / 3.f, yT, nullptr, 1.f, 3.f);
    const float yC = ToY(r, kTruePeakCeiling);
    g.DrawDottedLine(colors::kRed, r.L + r.W() * 2.f / 3.f, yC, r.R, yC, nullptr, 1.f, 3.f);
  }

  const LoudnessHistory& mHistory;
  MeterFrame mFrame;
  float mTarget = -14.f;
};

} // namespace swaglufs
