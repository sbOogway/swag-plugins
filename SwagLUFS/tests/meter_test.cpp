// Checks LoudnessMeter against test signals from EBU Tech 3341 and 3342.
// Build and run: tests/run.sh
#include <cstdio>
#include <vector>
#include <cmath>
#include <memory>
#include "LoudnessMeter.h"

using namespace swaglufs;

static int gFailures = 0;

static void Check(const char* name, double value, double expected, double tolerance)
{
  const bool ok = std::fabs(value - expected) <= tolerance;
  if (!ok)
    gFailures++;
  std::printf("%s %-52s %8.2f (expected %.2f +- %.2f)\n", ok ? "ok  " : "FAIL", name, value, expected, tolerance);
}

struct Segment { double seconds; double dbfsLeft; double dbfsRight; double freq; };

// Plays stereo sines in segments, in blocks of 512 like a host, and returns the last frame
static MeterFrame Run(double sr, const std::vector<Segment>& segments, double phase = 0.)
{
  auto pMeter = std::make_unique<LoudnessMeter>();
  pMeter->SetSampleRate(sr);
  std::vector<double> left, right;
  double t = 0.;
  for (const Segment& seg : segments)
  {
    const long n = std::lround(seg.seconds * sr);
    const double aL = seg.dbfsLeft <= -200. ? 0. : std::pow(10., seg.dbfsLeft / 20.);
    const double aR = seg.dbfsRight <= -200. ? 0. : std::pow(10., seg.dbfsRight / 20.);
    for (long i = 0; i < n; i++, t += 1.)
    {
      const double s = std::sin(2. * M_PI * seg.freq * t / sr + phase);
      left.push_back(aL * s);
      right.push_back(aR * s);
    }
  }
  for (size_t pos = 0; pos < left.size(); pos += 512)
  {
    const int n = (int) std::min<size_t>(512, left.size() - pos);
    pMeter->Process(left.data() + pos, right.data() + pos, n, [](const MeterFrame&) {});
  }
  return pMeter->GetFrame();
}

int main()
{
  for (double sr : {44100., 48000., 96000.})
  {
    char name[128];
    auto label = [&](const char* text) { std::snprintf(name, sizeof(name), "%s @ %g Hz", text, sr); return name; };

    // Tech 3341 case 1 and 2: 1 kHz stereo sine at -23 and -33 dBFS
    MeterFrame f = Run(sr, {{20., -23., -23., 1000.}});
    Check(label("3341-1 integrated"), f.integrated, -23., 0.1);
    Check(label("3341-1 momentary"), f.momentary, -23., 0.1);
    Check(label("3341-1 short-term"), f.shortTerm, -23., 0.1);
    f = Run(sr, {{20., -33., -33., 1000.}});
    Check(label("3341-2 integrated"), f.integrated, -33., 0.1);

    // Case 3 to 5: the gates
    f = Run(sr, {{10., -36., -36., 1000.}, {60., -23., -23., 1000.}, {10., -36., -36., 1000.}});
    Check(label("3341-3 relative gate"), f.integrated, -23., 0.1);
    f = Run(sr, {{10., -72., -72., 1000.}, {10., -36., -36., 1000.}, {60., -23., -23., 1000.},
                 {10., -36., -36., 1000.}, {10., -72., -72., 1000.}});
    Check(label("3341-4 absolute gate"), f.integrated, -23., 0.1);
    f = Run(sr, {{20., -26., -26., 1000.}, {20.1, -20., -20., 1000.}, {20., -26., -26., 1000.}});
    Check(label("3341-5 integrated"), f.integrated, -23., 0.1);

    // One channel only: 3 dB quieter
    f = Run(sr, {{10., -20., -300., 1000.}});
    Check(label("left only, -20 dBFS sine"), f.integrated, -23.01, 0.1);

    // Silence
    f = Run(sr, {{5., -300., -300., 1000.}});
    Check(label("silence integrated"), f.integrated, kSilence, 0.);

    // Tech 3342 case 1 to 4: loudness range
    f = Run(sr, {{20., -20., -20., 1000.}, {20., -30., -30., 1000.}});
    Check(label("3342-1 LRA"), f.range, 10., 1.);
    f = Run(sr, {{20., -20., -20., 1000.}, {20., -15., -15., 1000.}});
    Check(label("3342-2 LRA"), f.range, 5., 1.);
    f = Run(sr, {{20., -40., -40., 1000.}, {20., -20., -20., 1000.}});
    Check(label("3342-3 LRA"), f.range, 20., 1.);
    f = Run(sr, {{20., -50., -50., 1000.}, {20., -35., -35., 1000.}, {20., -20., -20., 1000.},
                 {20., -35., -35., 1000.}, {20., -50., -50., 1000.}});
    Check(label("3342-4 LRA"), f.range, 15., 1.);
  }

  // True peak: a sine at a quarter of the sample rate, sampled 45 degrees off its peaks,
  // has samples at -3 dB of its real peak
  MeterFrame f = Run(48000., {{2., -6., -6., 12000.}}, M_PI / 4.);
  Check("sample peak, fs/4 sine at -6 dBFS, 45 deg", f.samplePeakMax, -9.01, 0.05);
  Check("true peak, fs/4 sine at -6 dBFS, 45 deg", f.truePeakMax, -6., 0.5);
  f = Run(48000., {{2., 0., 0., 997.}});
  Check("true peak, 997 Hz sine at 0 dBFS", f.truePeakMax, 0., 0.2);

  std::printf(gFailures ? "\n%d FAILED\n" : "\nall passed\n", gFailures);
  return gFailures ? 1 : 0;
}
