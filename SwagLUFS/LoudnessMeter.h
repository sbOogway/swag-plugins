#pragma once

// Loudness measurement after ITU-R BS.1770-4, EBU R128 and EBU Tech 3341/3342.
// LUFSDSP (SwagLUFS.dsp, compiled by faust) does the K-weighting and the true peak
// for each sample. This class adds up 100 ms steps and makes, after each step:
// - momentary loudness (400 ms) and short-term loudness (3 s)
// - integrated loudness, gated at -70 LUFS and 10 LU below the ungated level
// - loudness range (LRA): 10th to 95th percentile of the short-term values,
//   gated at -70 LUFS and 20 LU below
// Realtime safe: all memory is in the object, no allocation after construction.

#include <cmath>
#include <cstring>
#include <cstdint>
#include <algorithm>
#include "LUFSDSP.hpp"

namespace swaglufs {

static constexpr double kSilence = -200.; // shown as "-inf"

inline double EnergyToLUFS(double e) { return e > 0. ? -0.691 + 10. * std::log10(e) : kSilence; }
inline double LUFSToEnergy(double l) { return std::pow(10., (l + 0.691) / 10.); }
inline double AmpToDB(double a) { return a > 0. ? 20. * std::log10(a) : kSilence; }

// What the meter publishes after each 100 ms step
struct MeterFrame
{
  float momentary = (float) kSilence;     // LUFS
  float shortTerm = (float) kSilence;     // LUFS
  float integrated = (float) kSilence;    // LUFS, kSilence until a block passes the gates
  float range = 0.f;                      // LU
  float truePeakMax = (float) kSilence;   // dBTP, since the reset
  float samplePeakMax = (float) kSilence; // dBFS, since the reset
  float truePeakStep = (float) kSilence;  // dBTP, in this step
  float momentaryMax = (float) kSilence;  // LUFS, since the reset
  float shortTermMax = (float) kSilence;  // LUFS, since the reset
  float seconds = 0.f;                    // measured time since the reset
  int resetCount = 0;                     // changes when the meter is reset
};

class LoudnessMeter
{
public:
  static constexpr int kChunk = 256;

  void SetSampleRate(double sr)
  {
    mSampleRate = sr;
    mDSP.init((int) sr);
    mStepLength = std::max(1, (int) std::lround(sr * 0.1));
    Reset();
  }

  // Clears everything that was measured, and the filter state
  void Reset()
  {
    mDSP.instanceClear();
    std::memset(mSteps, 0, sizeof(mSteps));
    std::memset(mGateCount, 0, sizeof(mGateCount));
    std::memset(mGateEnergy, 0, sizeof(mGateEnergy));
    std::memset(mRangeCount, 0, sizeof(mRangeCount));
    mStepIndex = 0;
    mStepsDone = 0;
    mStepPosition = 0;
    mStepEnergy = 0.;
    mStepTruePeak = 0.;
    mTruePeakMax = 0.;
    mSamplePeakMax = 0.;
    mGateTotalEnergy = 0.;
    mGateTotalCount = 0;
    mRangeTotalEnergy = 0.;
    mRangeTotalCount = 0;
    mFrame = MeterFrame();
    mFrame.resetCount = ++mResetCount;
  }

  // Measures nFrames of left and right. For mono, pRight is nullptr: BS.1770 counts one channel once.
  // onStep(const MeterFrame&) is called after every 100 ms step
  template <typename Sample, typename OnStep>
  void Process(const Sample* pLeft, const Sample* pRight, int nFrames, OnStep&& onStep)
  {
    int done = 0;
    while (done < nFrames)
    {
      const int n = std::min(kChunk, nFrames - done);
      for (int i = 0; i < n; i++)
      {
        mIn[0][i] = (double) pLeft[done + i];
        mIn[1][i] = pRight ? (double) pRight[done + i] : 0.;
      }
      double* ins[2] = {mIn[0], mIn[1]};
      double* outs[3] = {mOut[0], mOut[1], mOut[2]};
      mDSP.compute(n, ins, outs);

      for (int i = 0; i < n; i++)
      {
        mStepEnergy += mOut[0][i];
        mStepTruePeak = std::max(mStepTruePeak, mOut[1][i]);
        mSamplePeakMax = std::max(mSamplePeakMax, mOut[2][i]);
        if (++mStepPosition == mStepLength)
        {
          EndStep();
          onStep(mFrame);
        }
      }
      done += n;
    }
  }

  const MeterFrame& GetFrame() const { return mFrame; }

private:
  // Histograms of block loudness, in 0.01 LU from -70 LUFS. Louder blocks go in the top bin,
  // with their real energy, so the integrated loudness stays exact
  static constexpr double kGateFloor = -70.;
  static constexpr double kBinWidth = 0.01;
  static constexpr int kNumBins = 8000; // -70 to +10 LUFS
  static constexpr int kShortTermSteps = 30;
  static constexpr int kMomentarySteps = 4;

  static int BinOf(double lufs)
  {
    const int bin = (int) std::floor((lufs - kGateFloor) / kBinWidth);
    return std::clamp(bin, 0, kNumBins - 1);
  }

  static double BinLUFS(int bin) { return kGateFloor + (bin + 0.5) * kBinWidth; }

  double WindowEnergy(int nSteps) const
  {
    double sum = 0.;
    for (int i = 0; i < nSteps; i++)
      sum += mSteps[(mStepIndex - 1 - i + kShortTermSteps) % kShortTermSteps];
    return sum / ((double) nSteps * mStepLength);
  }

  void EndStep()
  {
    mSteps[mStepIndex] = mStepEnergy;
    mStepIndex = (mStepIndex + 1) % kShortTermSteps;
    mStepsDone++;
    mTruePeakMax = std::max(mTruePeakMax, mStepTruePeak);
    mFrame.truePeakStep = (float) AmpToDB(mStepTruePeak);
    mStepEnergy = 0.;
    mStepTruePeak = 0.;
    mStepPosition = 0;

    // Until a window is full, the time before the reset counts as silence
    const double momentaryEnergy = WindowEnergy(kMomentarySteps);
    const double shortTermEnergy = WindowEnergy(kShortTermSteps);
    const double momentary = EnergyToLUFS(momentaryEnergy);
    const double shortTerm = EnergyToLUFS(shortTermEnergy);

    // Gating blocks are 400 ms long and overlap by 75%, one per step
    if (mStepsDone >= kMomentarySteps && momentary >= kGateFloor)
    {
      const int bin = BinOf(momentary);
      mGateCount[bin]++;
      mGateEnergy[bin] += momentaryEnergy;
      mGateTotalCount++;
      mGateTotalEnergy += momentaryEnergy;
    }

    // LRA uses the short-term values, 10 per second
    if (mStepsDone >= kShortTermSteps && shortTerm >= kGateFloor)
    {
      mRangeCount[BinOf(shortTerm)]++;
      mRangeTotalCount++;
      mRangeTotalEnergy += shortTermEnergy;
    }

    mFrame.momentary = (float) momentary;
    mFrame.shortTerm = (float) shortTerm;
    mFrame.integrated = (float) Integrated();
    mFrame.range = (float) Range();
    mFrame.truePeakMax = (float) AmpToDB(mTruePeakMax);
    mFrame.samplePeakMax = (float) AmpToDB(mSamplePeakMax);
    if (mStepsDone >= kMomentarySteps)
      mFrame.momentaryMax = std::max(mFrame.momentaryMax, (float) momentary);
    if (mStepsDone >= kShortTermSteps)
      mFrame.shortTermMax = std::max(mFrame.shortTermMax, (float) shortTerm);
    mFrame.seconds = (float) (mStepsDone * mStepLength / mSampleRate);
  }

  double Integrated() const
  {
    if (mGateTotalCount == 0)
      return kSilence;
    const double relativeGate = EnergyToLUFS(mGateTotalEnergy / mGateTotalCount) - 10.;
    double energy = 0.;
    uint64_t count = 0;
    for (int bin = relativeGate < kGateFloor ? 0 : BinOf(relativeGate); bin < kNumBins; bin++)
    {
      energy += mGateEnergy[bin];
      count += mGateCount[bin];
    }
    return count ? EnergyToLUFS(energy / count) : kSilence;
  }

  double Range() const
  {
    if (mRangeTotalCount == 0)
      return 0.;
    const double relativeGate = EnergyToLUFS(mRangeTotalEnergy / mRangeTotalCount) - 20.;
    const int first = relativeGate < kGateFloor ? 0 : BinOf(relativeGate);
    uint64_t count = 0;
    for (int bin = first; bin < kNumBins; bin++)
      count += mRangeCount[bin];
    if (count == 0)
      return 0.;

    // The percentiles, as the nearest rank of the sorted values
    const uint64_t rankLow = (uint64_t) std::llround(0.10 * (count - 1));
    const uint64_t rankHigh = (uint64_t) std::llround(0.95 * (count - 1));
    double low = 0., high = 0.;
    uint64_t seen = 0;
    bool foundLow = false;
    for (int bin = first; bin < kNumBins; bin++)
    {
      if (!mRangeCount[bin])
        continue;
      seen += mRangeCount[bin];
      if (!foundLow && seen > rankLow)
      {
        low = BinLUFS(bin);
        foundLow = true;
      }
      if (seen > rankHigh)
      {
        high = BinLUFS(bin);
        break;
      }
    }
    return std::max(0., high - low);
  }

  LUFSDSP mDSP;
  double mSampleRate = 48000.;
  int mStepLength = 4800;

  double mIn[2][kChunk] = {};
  double mOut[3][kChunk] = {};

  double mSteps[kShortTermSteps] = {}; // K-weighted energy of the last 30 steps
  int mStepIndex = 0;
  uint64_t mStepsDone = 0;
  int mStepPosition = 0;
  double mStepEnergy = 0.;
  double mStepTruePeak = 0.;
  double mTruePeakMax = 0.;
  double mSamplePeakMax = 0.;

  uint32_t mGateCount[kNumBins] = {};
  double mGateEnergy[kNumBins] = {};
  uint64_t mGateTotalCount = 0;
  double mGateTotalEnergy = 0.;

  uint32_t mRangeCount[kNumBins] = {};
  uint64_t mRangeTotalCount = 0;
  double mRangeTotalEnergy = 0.;

  MeterFrame mFrame;
  int mResetCount = 0;
};

} // namespace swaglufs
