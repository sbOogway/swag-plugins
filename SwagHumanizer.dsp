// Humanizer: slow random pitch drift, like a player or singer who is never exactly in tune.
//
// The audio is read from a delay line whose length wanders around kCenter. A changing delay is a
// pitch shift (ratio = 1 - d(delay)/dt), so there are no grains or crossfades as in a pitch shifter.
// The pitch always averages out to the original: it drifts around the note, it doesn't transpose it.

declare name "SwagHumanizer";
declare options "[midi:off]";

import("stdfaust.lib");

// The order of these matches EParams in SwagHumanizer.h
drift  = hslider("[0]Drift [unit:cents]", 8, 0, 25, 0.1);
rate   = hslider("[1]Rate [unit:Hz][scale:log]", 1.5, 0.5, 8, 0.01);
stereo = hslider("[2]Stereo [unit:%]", 0, 0, 100, 1) / 100;
// Not a plug-in parameter: set from C++, so that every instance drifts differently
seed   = nentry("[3]Seed [hidden:1]", 1, 1, 2147483647, 1);

// Must match kLatencySeconds in SwagHumanizer.h. It has to exceed the largest excursion: depth at 25 cents, 0.5 Hz = 29.1 ms
kCenter = int(0.03 * ma.SR + 0.5);
kMaxDelay = 16384; // 2 * kCenter at 192 kHz, with headroom

// One-pole smoother which starts at its target. Slow, because moving the delay quickly is audible as a pitch jump
slew(x) = x : (\(y, in).(select2(first, y * p + in * (1 - p), in))) ~ _
with {
  p = ba.tau2pole(0.5);
};

first = 1 - 1';

// Random values in [-1, 1], as no.noise but seeded
noise(s) = (+(12345 + int(s) * first)) ~ *(1103515245) : /(2147483648.0);

// Uniform cubic B-spline through random knots, `rate` knots per second. It is smooth enough that the pitch
// (its slope) has no corners, it stays in [-1, 1], and its slope is at most 2 * rate
wander(s) = (b0 * k0 + b1 * k1 + b2 * k2 + b3 * k3) / 6
with {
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

// Delay excursion in samples for the requested drift. The slope's RMS is about 0.47 * rate,
// so the drift in cents is roughly 2 standard deviations: mostly within it, with rare peaks above
depth = slew((2 ^ (drift / 1200) - 1) / rate) * ma.SR;

wanderL = wander(seed);
wanderR = wanderL + slew(stereo) * (wander(seed + 715827883) - wanderL);

// 4th order Lagrange interpolation, to keep the high end
humanize(w) = de.fdelayltv(4, kMaxDelay, kCenter + depth * w);

process = humanize(wanderL), humanize(wanderR);
