// Humanizer: slow random pitch drift, like a player or singer who is never exactly in tune.
//
// The audio is read from a delay line whose length wanders around kCenter. A changing delay is a
// pitch shift (ratio = 1 - d(delay)/dt), so there are no grains or crossfades as in a pitch shifter.
// The pitch always averages out to the original: it drifts around the note, it doesn't transpose it.
//
// It is followed by a jitter stage, which moves the timing randomly, earlier and later.

declare name "SwagHumanizer";
declare options "[midi:off]";

import("stdfaust.lib");

// The order of these matches EParams in SwagHumanizer.h
drift        = hslider("[00]Drift [unit:cents]", 8, 0, kMaxDrift, 0.1);
rate         = hslider("[01]Rate [unit:Hz][scale:log]", 1.5, kMinRate, kMaxRate, 0.01);
stereo       = hslider("[02]Stereo [unit:%]", 0, 0, 100, 1);
driftSpeed   = hslider("[03]Drift LFO Speed [unit:Hz][scale:log]", 0.25, 0.05, 5, 0.01);
driftAmount  = hslider("[04]Drift LFO Amount [unit:%]", 0, 0, 100, 1);
rateSpeed    = hslider("[05]Rate LFO Speed [unit:Hz][scale:log]", 0.25, 0.05, 5, 0.01);
rateAmount   = hslider("[06]Rate LFO Amount [unit:%]", 0, 0, 100, 1);
stereoSpeed  = hslider("[07]Stereo LFO Speed [unit:Hz][scale:log]", 0.25, 0.05, 5, 0.01);
stereoAmount = hslider("[08]Stereo LFO Amount [unit:%]", 0, 0, 100, 1);
dry          = checkbox("[09]Dry");
// Jitter. Sound can only be moved earlier because all of it is delayed by the center, so that limits the depth
jitterCenter  = hslider("[10]Jitter Center [unit:ms]", 5, 1, 20, 0.1);
jitterDepth   = hslider("[11]Jitter Depth [unit:ms]", 0, 0, 20, 0.01);
jitterRate    = hslider("[12]Jitter Rate [unit:Hz][scale:log]", 3, 0.1, 20, 0.01);
jitterMix     = hslider("[13]Jitter Mix [unit:%]", 100, 0, 100, 1) / 100;
jitterStepped = checkbox("[14]Jitter Stepped"); // off: smooth wow and flutter, on: sample and hold
jitterLink    = checkbox("[15]Jitter Link");    // on: the same jitter on the left and right
// Not a plug-in parameter: set from C++, so that every instance drifts differently
seed         = nentry("[16]Seed [hidden:1]", 1, 1, 2147483647, 1);

// The modulated knob positions, for the UI. The order matches ECtrlTags in SwagHumanizer.h
driftLive  = hbargraph("[17]Drift Live", 0, 1);
rateLive   = hbargraph("[18]Rate Live", 0, 1);
stereoLive = hbargraph("[19]Stereo Live", 0, 1);

kMaxDrift = 25;
kMinRate = 0.5;
kMaxRate = 8;

// Must match kLatencySeconds in SwagHumanizer.h
kCenter = int(0.03 * ma.SR + 0.5);
kMaxExcursion = 0.0295 * ma.SR; // stay just inside kCenter
kMaxDelay = 16384; // enough for each stage and for their latency together, at 192 kHz

// One-pole smoother which starts at its target
slew(tau, x) = x : (\(y, in).(select2(first, y * p + in * (1 - p), in))) ~ _
with {
  p = ba.tau2pole(tau);
};

first = 1 - 1';

// A sine LFO around a [0, 1] knob position. At 100% it covers the whole range if the knob is in the middle
lfo(speed, amount, knob) = slew(0.02, knob) + slew(0.02, amount / 100) * 0.5 * os.osc(speed) : max(0) : min(1);

driftMod  = lfo(driftSpeed, driftAmount, drift / kMaxDrift) : driftLive : *(kMaxDrift);
rateMod   = lfo(rateSpeed, rateAmount, log(rate / kMinRate) / log(kMaxRate / kMinRate)) : rateLive
            : *(log(kMaxRate / kMinRate)) : exp : *(kMinRate);
stereoMod = lfo(stereoSpeed, stereoAmount, stereo / 100) : stereoLive;

// Random values in [-1, 1], as no.noise but seeded
noise(s) = (+(12345 + int(s) * first)) ~ *(1103515245) : /(2147483648.0);

// Two random signals in [-1, 1], with `rate` new values per second:
// - smooth: a uniform cubic B-spline through the values. The pitch (its slope) has no corners, and is at most 2 * rate
// - stepped: the values themselves
random(rate, s) = smooth, k3
with {
  smooth = (b0 * k0 + b1 * k1 + b2 * k2 + b3 * k3) / 6;
  ph = (+(rate / ma.SR) : ma.frac) ~ _;
  tick = ph < ph';
  hold(x) = (\(y).(select2(tick, y, x))) ~ _;
  k3 = hold(noise(s));
  k2 = hold(k3');
  k1 = hold(k2');
  k0 = hold(k1');
  b0 = (1 - ph) ^ 3;
  b1 = 3 * ph ^ 3 - 6 * ph ^ 2 + 4;
  b2 = -3 * ph ^ 3 + 3 * ph ^ 2 + 3 * ph + 1;
  b3 = ph ^ 3;
};
randomSmooth(rate, s) = random(rate, s) : _, !;
randomStepped(rate, s) = random(rate, s) : !, _;

// As an integer, so that adding an offset wraps around
seedInt = int(seed);

// Drift and Stereo scale the slope (the pitch), and the delay is the sum of that. So moving them, however
// quickly, changes how far the pitch drifts but never makes the delay jump, which would be a pitch glitch.
// The slope's RMS is about 0.47 * rateMod, so the drift in cents is roughly 2 standard deviations
slope(s) = randomSmooth(rateMod, s) <: _ - _';
slopeL = slope(seedInt);
slopeR = slopeL + stereoMod * (slope(seedInt + 715827883) - slopeL);
depth = (2 ^ (driftMod / 1200) - 1) / rateMod * ma.SR;

// A leaky sum, so that the delay returns to the center instead of wandering off. The limit is rarely reached,
// and only pauses the drift
excursion(x) = (+(depth * x) : *(ba.tau2pole(4)) : max(-kMaxExcursion) : min(kMaxExcursion)) ~ _;

// 4th order Lagrange interpolation, to keep the high end
wet(e) = de.fdelayltv(4, kMaxDelay, kCenter + e);

//---------------------------------- Jitter ----------------------------------

// In whole samples, so that the latency can be reported exactly
centerFrames = int(jitterCenter * ma.SR / 1000 + 0.5);
centerSmooth = slew(0.05, centerFrames);
// The delay must stay above 0. The last 2 samples are for the interpolation
kMinJitterDelay = 2;
depthFrames = min(jitterDepth * ma.SR / 1000, centerFrames);

jitterSeedL = seedInt + 357913942;
jitterSeedR = seedInt + 1431655766;
smoothL = randomSmooth(jitterRate, jitterSeedL);
smoothR = randomSmooth(jitterRate, jitterSeedR) : \(r).(r + slew(0.05, jitterLink) * (smoothL - r));
steppedL = randomStepped(jitterRate, jitterSeedL);
steppedR = select2(jitterLink, randomStepped(jitterRate, jitterSeedR), steppedL);

// Smooth: one interpolated tap that keeps moving, so the pitch bends
smoothJitter(r) = de.fdelayltv(4, kMaxDelay, max(kMinJitterDelay, centerSmooth + r * slew(0.05, depthFrames)));
// Stepped: crossfades to a second tap at each jump, so there is no click and no pitch bend
steppedJitter(r) = de.sdelay(kMaxDelay, int(0.005 * ma.SR), max(0, centerFrames + int(r * depthFrames)));

jitter(rSmooth, rStepped, in) = straight + slew(0.02, jitterMix) * (moved - straight)
with {
  straight = in : de.fdelayltv(4, kMaxDelay, centerSmooth);
  a = in : smoothJitter(rSmooth);
  b = in : steppedJitter(rStepped);
  moved = a + slew(0.01, jitterStepped) * (b - a);
};

//---------------------------------- Output ----------------------------------

// The dry signal has the same latency as both stages, so that switching only changes the effect.
// The crossfade avoids a click
wetDry(in, w) = w + slew(0.005, dry) * ((in : de.fdelayltv(4, kMaxDelay, kCenter + centerSmooth)) - w);

channel(slope, smooth, stepped, in) = wetDry(in, in : wet(excursion(slope)) : jitter(smooth, stepped));

process = channel(slopeL, smoothL, steppedL), channel(slopeR, smoothR, steppedR);
