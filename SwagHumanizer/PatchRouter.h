#pragma once

// The cables between the effects: which ones are plugged in (Patch), and the audio that runs through them (PatchRouter).
// This doesn't depend on iPlug2

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

enum EModule
{
  kModuleDrift = 0,
  kModuleJitter,
  kModuleTubes,
  kModuleNoise,
  kModuleCrackle,
  kModuleDropouts,
  kNumModules
};

/** Which outputs are plugged into which inputs. An output can have any number of cables, and so can an input.
 * Nodes are the modules, and kIO: the plug-in's input when it is a source, and its output when it is a destination */
struct Patch
{
  static constexpr int kIO = kNumModules;
  static constexpr int kNumNodes = kNumModules + 1;
  static constexpr int kMaxMask = (1 << kNumNodes) - 1;

  std::array<int, kNumNodes> sources {}; // for each destination, one bit for each source

  bool operator==(const Patch& other) const { return sources == other.sources; }
  bool operator!=(const Patch& other) const { return sources != other.sources; }

  bool Has(int src, int dst) const { return (sources[dst] >> src) & 1; }
  void Add(int src, int dst) { sources[dst] |= 1 << src; }
  void Remove(int src, int dst) { sources[dst] &= ~(1 << src); }

  /** All the effects in a row, in the order of EModule */
  static Patch Default()
  {
    Patch patch;

    for (int node = 0; node < kNumNodes; node++)
      patch.Add(node == 0 ? kIO : node - 1, node);

    return patch;
  }

  /** The modules that the output of a node gets to, as bits. A module is only included in its own if there is a loop */
  int Downstream(int src) const
  {
    int found = 0;

    // Each pass gets at least one cable further
    for (int pass = 0; pass < kNumModules; pass++)
    {
      for (int dst = 0; dst < kNumModules; dst++)
      {
        if (sources[dst] & (found | (1 << src)))
          found |= 1 << dst;
      }
    }

    return found;
  }

  /** Whether sound from the plug-in's input gets to this source */
  bool HasSound(int src) const { return src == kIO || ((Downstream(kIO) >> src) & 1); }

  /** Whether sound that goes into this destination gets to the plug-in's output */
  bool IsHeard(int dst) const { return dst == kIO || (sources[kIO] & (Downstream(dst) | (1 << dst))); }

  /** Whether any sound gets from the plug-in's input to its output */
  bool Connects() const { return sources[kIO] & (Downstream(kIO) | (1 << kIO)); }

  bool MakesLoop(int src, int dst) const
  {
    return src != kIO && dst != kIO && (src == dst || ((Downstream(dst) >> src) & 1));
  }

  /** Plug in a cable. If that would make a loop, the cables that bring the sound back to src are unplugged.
   * So an effect can be moved to an earlier place in the chain with one cable */
  Patch WithCable(int src, int dst) const
  {
    Patch patch = *this;

    if (src == dst && src != kIO)
      return patch;

    if (MakesLoop(src, dst))
      patch.sources[src] &= ~(Downstream(dst) | (1 << dst));

    patch.Add(src, dst);
    return patch;
  }

  /** Parameters can have any value, so leave out the cables that can't be used. The result only depends on the patch */
  Patch WithoutLoops() const
  {
    Patch patch;

    for (int dst = 0; dst < kNumNodes; dst++)
    {
      for (int src = 0; src < kNumNodes; src++)
      {
        if (Has(src, dst) && !patch.MakesLoop(src, dst))
          patch.Add(src, dst);
      }
    }

    return patch;
  }
};

/** Runs the modules in the order of the cables.
 * - Where cables meet, the average of them is used, so the volume stays about the same when the sound is split and joined
 * - Modules add latency, so the shorter of two paths is delayed to line them up. The latency of the whole is always
 *   the sum of all modules, whatever the patch is, so changing it doesn't disturb the host
 * - Changes are faded, so nothing clicks */
class PatchRouter
{
public:
  static constexpr int kMaxChunk = 256;
  using Latencies = std::array<int, kNumModules>;

  PatchRouter()
  {
    for (auto& node : mHistory)
      for (auto& channel : node)
        channel.resize(kHistorySize, 0.);
  }

  /** Silence, with the patch already plugged in */
  void Reset(double sampleRate, const Patch& patch, bool dry)
  {
    mGainStep = 1. / std::max(1., 0.01 * sampleRate);
    mDelayStep = 1. / std::max(1., 0.02 * sampleRate);

    for (auto& node : mHistory)
      for (auto& channel : node)
        std::fill(channel.begin(), channel.end(), 0.);

    UsePatch(patch.WithoutLoops());

    for (auto& destination : mCables)
    {
      for (Cable& cable : destination)
      {
        cable = {cable.target, cable.target};
      }
    }

    const double dryGain = dry ? 1. : 0.;
    mDry = {dryGain, dryGain};
  }

  /** @param processModule called as (int module, double** inputs, double** outputs, int nFrames), with at most kMaxChunk frames.
   * The plug-in's inputs and outputs can be the same buffers */
  template <typename F>
  void Process(double* const* inputs, double* const* outputs, int nFrames, const Patch& patch, const Latencies& latencies, bool dry, F&& processModule)
  {
    const Patch wanted = patch.WithoutLoops();
    mDry.target = dry ? 1. : 0.;

    for (int start = 0; start < nFrames; start += kMaxChunk)
    {
      const int n = std::min(nFrames - start, kMaxChunk);
      UpdatePatch(wanted);
      UpdateArrivals(latencies);

      for (int c = 0; c < 2; c++)
        Record(Patch::kIO, c, inputs[c] + start, n);

      double in[2][kMaxChunk], out[2][kMaxChunk];
      double* pIn[2] = {in[0], in[1]};
      double* pOut[2] = {out[0], out[1]};

      for (int module : mOrder)
      {
        Mix(module, mArrival[module], latencies, in, n);
        processModule(module, pIn, pOut, n);

        for (int c = 0; c < 2; c++)
          Record(module, c, out[c], n);
      }

      const int total = TotalLatency(latencies);
      Mix(Patch::kIO, total, latencies, in, n);

      // The dry signal has the same latency, so that switching only changes the effect
      for (int s = 0; s < n; s++)
      {
        const double wetGain = 1. - Move(mDry.gain, mDry.target, s);
        in[0][s] *= wetGain;
        in[1][s] *= wetGain;
      }

      AddCable(mDry, Patch::kIO, total, in, n);

      for (int c = 0; c < 2; c++)
        std::copy(in[c], in[c] + n, outputs[c] + start);

      mPos = (mPos + n) & kHistoryMask;
    }
  }

  static int TotalLatency(const Latencies& latencies)
  {
    int total = 0;

    for (int latency : latencies)
      total += latency;

    return total;
  }

private:
  // Enough for the total latency and a chunk at 384 kHz
  static constexpr int kHistorySize = 32768;
  static constexpr int kHistoryMask = kHistorySize - 1;

  struct Cable
  {
    double gain = 0., target = 0.;
    int delay = 0, lastDelay = 0;
    double delayFade = 1.; // from lastDelay to delay
  };

  /** The gain after a number of sample frames */
  double Move(double gain, double target, int nFrames) const
  {
    const double distance = mGainStep * nFrames;
    return gain < target ? std::min(target, gain + distance) : std::max(target, gain - distance);
  }

  /** The order of the modules depends on the patch, so first fade out the cables that are unplugged, and then plug in the new ones */
  void UpdatePatch(const Patch& wanted)
  {
    if (wanted == mPatch)
    {
      if (mUnplugging)
        UsePatch(wanted); // it changed back

      return;
    }

    mUnplugging = false;

    for (int dst = 0; dst < Patch::kNumNodes; dst++)
    {
      for (int src = 0; src < Patch::kNumNodes; src++)
      {
        Cable& cable = mCables[dst][src];

        if (!wanted.Has(src, dst))
        {
          cable.target = 0.;
          mUnplugging |= cable.gain > 0.;
        }
      }
    }

    if (!mUnplugging)
      UsePatch(wanted);
  }

  void UsePatch(const Patch& patch)
  {
    mPatch = patch;
    mUnplugging = false;

    // A module can run once everything that is plugged into it has
    int done = 1 << Patch::kIO;

    for (int& next : mOrder)
    {
      for (int module = 0; module < kNumModules; module++)
      {
        if (!((done >> module) & 1) && (patch.sources[module] & ~done) == 0)
        {
          next = module;
          done |= 1 << module;
          break;
        }
      }
    }

    // Cables without sound don't count, or they would make the others quieter
    for (int dst = 0; dst < Patch::kNumNodes; dst++)
    {
      int count = 0;

      for (int src = 0; src < Patch::kNumNodes; src++)
        count += patch.Has(src, dst) && patch.HasSound(src);

      for (int src = 0; src < Patch::kNumNodes; src++)
        mCables[dst][src].target = patch.Has(src, dst) && patch.HasSound(src) ? 1. / count : 0.;
    }
  }

  /** How late the sound is at the input of each module: as late as the latest cable */
  void UpdateArrivals(const Latencies& latencies)
  {
    for (int module : mOrder)
    {
      mArrival[module] = 0;

      for (int src = 0; src < Patch::kNumNodes; src++)
      {
        if (mPatch.Has(src, module) && mPatch.HasSound(src))
          mArrival[module] = std::max(mArrival[module], OutputTime(src, latencies));
      }
    }
  }

  int OutputTime(int src, const Latencies& latencies) const { return src == Patch::kIO ? 0 : mArrival[src] + latencies[src]; }

  void Record(int src, int channel, const double* samples, int n)
  {
    for (int s = 0; s < n; s++)
      mHistory[src][channel][(mPos + s) & kHistoryMask] = samples[s];
  }

  void Mix(int dst, int time, const Latencies& latencies, double (&mix)[2][kMaxChunk], int n)
  {
    for (auto& channel : mix)
      std::fill(channel, channel + n, 0.);

    for (int src = 0; src < Patch::kNumNodes; src++)
      AddCable(mCables[dst][src], src, time - OutputTime(src, latencies), mix, n);
  }

  void AddCable(Cable& cable, int src, int delay, double (&mix)[2][kMaxChunk], int n)
  {
    delay = std::clamp(delay, 0, kHistorySize - kMaxChunk);

    if (cable.gain == 0.)
    {
      cable.delay = delay; // nothing to fade
      cable.delayFade = 1.;

      if (cable.target == 0.)
        return;
    }
    else if (cable.delayFade >= 1. && cable.delay != delay)
    {
      cable.lastDelay = cable.delay;
      cable.delay = delay;
      cable.delayFade = 0.;
    }

    for (int c = 0; c < 2; c++)
    {
      const std::vector<double>& history = mHistory[src][c];

      for (int s = 0; s < n; s++)
      {
        double x = history[(mPos + s - cable.delay) & kHistoryMask];

        if (cable.delayFade < 1.)
        {
          const double last = history[(mPos + s - cable.lastDelay) & kHistoryMask];
          x = last + std::min(1., cable.delayFade + s * mDelayStep) * (x - last);
        }

        mix[c][s] += Move(cable.gain, cable.target, s) * x;
      }
    }

    cable.gain = Move(cable.gain, cable.target, n);
    cable.delayFade = std::min(1., cable.delayFade + n * mDelayStep);
  }

  Patch mPatch; // what is playing, which lags behind the parameters while cables fade out
  bool mUnplugging = false;
  std::array<int, kNumModules> mOrder {};
  std::array<int, kNumModules> mArrival {};
  std::array<std::array<Cable, Patch::kNumNodes>, Patch::kNumNodes> mCables; // [dst][src]
  Cable mDry;
  std::array<std::array<std::vector<double>, 2>, Patch::kNumNodes> mHistory; // the latest output of each source
  int mPos = 0;
  double mGainStep = 1.;
  double mDelayStep = 1.;
};
