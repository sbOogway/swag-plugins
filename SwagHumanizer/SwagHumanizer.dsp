// Humanizer: slow random pitch drift, like a player or singer who is never exactly in tune.
//
// The audio is read from a delay line whose length wanders around kCenter. A changing delay is a
// pitch shift (ratio = 1 - d(delay)/dt), so there are no grains or crossfades as in a pitch shifter.
// The pitch always averages out to the original: it drifts around the note, it doesn't transpose it.
//
// The other effects are a jitter stage, which moves the timing randomly, earlier and later, saturation like tubes,
// tape or a transformer with a spring reverb, background noise and crackle that follow the volume of the sound, and tape dropouts.
//
// Each effect is compiled to a class of its own (see the end), and PatchRouter.h connects them.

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
dry          = checkbox("[09]Dry"); // used in C++
// Jitter. Sound can only be moved earlier because all of it is delayed by the center, so that limits the depth
jitterCenter  = hslider("[10]Jitter Center [unit:ms]", 5, 1, 20, 0.1);
jitterDepth   = hslider("[11]Jitter Depth [unit:ms]", 0, 0, 20, 0.01);
jitterRate    = hslider("[12]Jitter Rate [unit:Hz][scale:log]", 3, 0.1, 20, 0.01);
jitterMix     = hslider("[13]Jitter Mix [unit:%]", 100, 0, 100, 1) / 100;
jitterStepped = checkbox("[14]Jitter Stepped"); // off: smooth wow and flutter, on: sample and hold
jitterLink    = checkbox("[15]Jitter Link");    // on: the same jitter on the left and right
noiseLevel = hslider("[16]Noise Level [unit:dB]", kNoiseOff, kNoiseOff, -30, 0.1); // off at the minimum
noiseColor = nentry("[17]Noise Color [style:menu{'White':0;'Pink':1;'Brown':2}]", 1, 0, 2, 1);
noiseFade  = hslider("[18]Noise Fade [unit:s][scale:log]", 0.5, 0.05, 3, 0.01);
noiseWidth = hslider("[19]Noise Width [unit:%]", 100, 0, 100, 1) / 100;
tubeDrive = hslider("[20]Tube Drive [unit:%]", 0, 0, 100, 0.1) / 100; // off at the minimum
tubeType  = nentry("[21]Tube Type [style:menu{'Triode':0;'Push-Pull':1;'Tape':2;'Transformer':3}]", 0, 0, 3, 1);
tubeTone  = hslider("[22]Tube Tone [unit:%]", 0, -100, 100, 1) / 100; // darker below 0, brighter above
tubeSag   = hslider("[23]Tube Sag [unit:%]", 25, 0, 100, 1) / 100;
tubeWear  = hslider("[24]Tube Wear [unit:%]", 25, 0, 100, 1) / 100;
tubeMix   = hslider("[25]Tube Mix [unit:%]", 100, 0, 100, 1) / 100;
// Bypass one panel each, at the same latency
driftDry  = checkbox("[26]Drift Dry");
jitterDry = checkbox("[27]Jitter Dry");
noiseDry  = checkbox("[28]Noise Dry");
tubeDry   = checkbox("[29]Tube Dry");
dropRate   = hslider("[30]Dropout Rate [unit:Hz][scale:log]", 0.5, 0.05, 5, 0.01);
dropDepth  = hslider("[31]Dropout Depth [unit:%]", 0, 0, 100, 1) / 100; // off at the minimum
dropLength = hslider("[32]Dropout Length [unit:ms][scale:log]", 150, 1, 1000, 1) / 1000;
dropDry    = checkbox("[33]Dropout Dry");
crackleLevel   = hslider("[34]Crackle Level [unit:dB]", kCrackleOff, kCrackleOff, -6, 0.1); // off at the minimum
crackleDensity = hslider("[35]Crackle Density [unit:Hz][scale:log]", 12, 1, 100, 0.1);
cracklePops    = hslider("[36]Crackle Pops [unit:%]", 40, 0, 100, 1) / 100;
crackleDry     = checkbox("[37]Crackle Dry");
springMix   = hslider("[38]Spring Mix [unit:%]", 0, 0, 100, 1) / 100; // off at the minimum
springDecay = hslider("[39]Spring Decay [unit:s][scale:log]", 2, 0.5, 6, 0.01);
springTone  = hslider("[40]Spring Tone [unit:Hz][scale:log]", 3000, 800, 4500, 1);
springDry   = checkbox("[41]Spring Dry");
// Not a plug-in parameter: set from C++, so that every instance drifts differently
seed         = nentry("[42]Seed [hidden:1]", 1, 1, 2147483647, 1);

// The modulated knob positions, for the UI. The order matches ECtrlTags in SwagHumanizer.h
driftLive  = hbargraph("[43]Drift Live", 0, 1);
rateLive   = hbargraph("[44]Rate Live", 0, 1);
stereoLive = hbargraph("[45]Stereo Live", 0, 1);

kMaxDrift = 25;
kMinRate = 0.5;
kMaxRate = 8;
kNoiseOff = -72; // must match SwagHumanizer.h
kCrackleOff = -60; // this one too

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

// As an integer, so that adding an offset wraps around. The offsets give unrelated random signals as long as the difference
// between any two isn't a multiple of a large power of 2
seedInt = int(seed);

// Drift and Stereo scale the slope (the pitch), and the delay is the sum of that. So moving them, however
// quickly, changes how far the pitch drifts but never makes the delay jump, which would be a pitch glitch.
// The slope's RMS is about 0.47 * rateMod, so the drift in cents is roughly 2 standard deviations
slope(s) = randomSmooth(rateMod, s) <: _ - _';
slopeL = slope(seedInt);
slopeR = slopeL + stereoMod * (slope(seedInt + 831349823) - slopeL);
depth = (2 ^ (driftMod / 1200) - 1) / rateMod * ma.SR;

// A leaky sum, so that the delay returns to the center instead of wandering off. The limit is rarely reached,
// and only pauses the drift
excursion(x) = (+(depth * x) : *(ba.tau2pole(4)) : max(-kMaxExcursion) : min(kMaxExcursion)) ~ _;

// 4th order Lagrange interpolation, to keep the high end
wet(e, in) = moved + slew(0.005, driftDry) * (de.delay(kMaxDelay, kCenter, in) - moved)
with {
  moved = in : de.fdelayltv(4, kMaxDelay, kCenter + e);
};

//---------------------------------- Jitter ----------------------------------

// In whole samples, so that the latency can be reported exactly
centerFrames = int(jitterCenter * ma.SR / 1000 + 0.5);
centerSmooth = slew(0.05, centerFrames);
// The delay must stay above 0. The last 2 samples are for the interpolation
kMinJitterDelay = 2;
depthFrames = min(jitterDepth * ma.SR / 1000, centerFrames);

jitterSeedL = seedInt + 784803167;
jitterSeedR = seedInt + 867050046;
smoothL = randomSmooth(jitterRate, jitterSeedL);
smoothR = randomSmooth(jitterRate, jitterSeedR) : \(r).(r + slew(0.05, jitterLink) * (smoothL - r));
steppedL = randomStepped(jitterRate, jitterSeedL);
steppedR = select2(jitterLink, randomStepped(jitterRate, jitterSeedR), steppedL);

// Smooth: one interpolated tap that keeps moving, so the pitch bends
smoothJitter(r) = de.fdelayltv(4, kMaxDelay, max(kMinJitterDelay, centerSmooth + r * slew(0.05, depthFrames)));
// Stepped: crossfades to a second tap at each jump, so there is no click and no pitch bend
steppedJitter(r) = de.sdelay(kMaxDelay, int(0.005 * ma.SR), max(0, centerFrames + int(r * depthFrames)));

jitter(rSmooth, rStepped, in) = straight + slew(0.02, jitterMix * (1 - jitterDry)) * (moved - straight)
with {
  straight = in : de.fdelayltv(4, kMaxDelay, centerSmooth);
  a = in : smoothJitter(rSmooth);
  b = in : steppedJitter(rStepped);
  moved = a + slew(0.01, jitterStepped) * (b - a);
};

//---------------------------------- Tubes -----------------------------------

// One tube clips softly around its bias, x / sqrt(1 + x^2) here. The bias is off center, so one side clips first:
// - triode: a single tube. Mostly the 2nd harmonic until it is driven hard
// - push-pull: two tubes biased in opposite directions, which cancels the even harmonics
// This shapes the sound like tubes do, it isn't a circuit simulation.

saturatorFade(type) = slew(0.01, tubeType == type); // the fades of all types add up to 1
tubePushPull = saturatorFade(1);
tubeBias = 0.5 - 0.3 * tubePushPull;
tubeGain = ba.db2linear(-18 + 42 * slew(0.02, tubeDrive) + 5 * tubePushPull);
tubeSlope = (1 + tubeBias ^ 2) ^ -1.5; // the gain of quiet sounds through the curve

// Worn tubes: each bias wanders on its own, so the tone and level do too, and the pairs stop matching
tubeBiasOf(s) = tubeBias + slew(0.05, tubeWear) * 0.45 * randomSmooth(0.5, seedInt + s);

// The curves run at twice the sample rate, and average between neighbouring samples, to avoid aliasing
// (as aa.sinarctanStable). The half-band filters are allpass pairs, with 58 dB rejection, so they only add about 2 samples
// of delay. The last filter brings back the high end lost by averaging.
// "even" and "odd" are the two samples at twice the rate for each one at the normal rate
allpass1(a, x) = a * x + x' : (+ ~ *(0 - a));
halfBandA = allpass1(0.0694595) : allpass1(0.5423906);
halfBandB = allpass1(0.2681237) : allpass1(0.8374315);
oversample(shape, x) = 0.5 * (halfBandA(shape(odd, even)) + halfBandB(shape(even, odd'))) : *(1.1) : (+ ~ *(-0.1))
with {
  even = halfBandA(x);
  odd = halfBandB(x);
};

// The offset of the bias is removed, so silence stays silent
tubeCurve(b, x, last) = (x + last + 2 * b) / (F(x + b) + F(last + b)) - b / F(b)
with {
  F(v) = sqrt(1 + v * v);
};

tube(biasA, biasB, x) = oversample(shape, x * tubeGain) : /(tubeGain * tubeSlope) : fi.dcblockerat(5)
with {
  shape(x, last) = a + 0.5 * tubePushPull * (b - a)
  with {
    a = tubeCurve(biasA, x, last);
    b = tubeCurve(0 - biasB, x, last);
  };
};

// Must match SwagHumanizer.h. The tubes have this latency when they are off too, so that they line up with parallel effects
kTubeLatency = 2;

// Without a curve, so that it lines up with the tubes
tubeClean = oversample(\(x, last).(0.5 * (x + last)));

// Makes up for the level lost by clipping, for a sound at -18 dB RMS. Fitted to the curves above
tubeMakeup = (1 + (level / knee) ^ p) ^ (1 / p)
with {
  level = ba.db2linear(-18) * tubeGain;
  knee = 1.1 - 0.13 * tubePushPull;
  p = 2.45 - 0.95 * tubePushPull;
};

// The power supply droops with the load, and takes a moment to recover. Both channels share it
tubeSupply = sagging(tubeGain, 2, 1.5, 0.15);

// Turns the level down while it is loud, relative to a sound at -18 dB RMS whose peaks are `crest` times higher. `gain` is the one before the curve
sagging(gain, crest, amount, release, l, r) = droop(clip(crest * ba.db2linear(-18) * gain)) / droop(load)
with {
  clip(x) = x / sqrt(1 + x * x);
  droop(x) = 1 + amount * slew(0.02, tubeSag) * x;
  load = clip(max(abs(l), abs(r)) * gain) : (\(y, x).(max(x, y * ba.tau2pole(release) * (y > 1e-7)))) ~ _ : si.smooth(ba.tau2pole(0.01));
};

// Tilts around 800 Hz, where the level stays the same. At most +3 dB on one side and -12 dB on the other
tubeTilt(x) = (low / g + (x - low) * g) / sqrt(0.5 * (g * g + 1 / (g * g)))
with {
  low = fi.lowpass(1, 800, x);
  g = ba.db2linear(7.5 * slew(0.02, tubeTone));
};

tubes(l, r) = channel(l, tubeBiasOf(1009352464), tubeBiasOf(746239755)), channel(r, tubeBiasOf(536832885), tubeBiasOf(531956264))
with {
  level = tubeMakeup * tubeSupply(l, r);
  channel(x, biasA, biasB) = tube(biasA, biasB, x) * level;
};

//--------------------------- Tape and transformer ---------------------------

// Both are magnetic, so the curve depends on what came before it (hysteresis). They differ in what is boosted before the
// curve and cut after it: treble saturates first on tape, and bass in a transformer. Quiet sounds go through unchanged.
// Like the tubes, this shapes the sound without simulating the physics

// How far the tone of the machine itself has faded in
magneticColor = min(1, 2 * slew(0.02, tubeDrive));

// As `oversample` with `curve`, after taking away a part of the magnetization, which follows the sound up to +-width and
// stays there until the sound moves back (a Bouc-Wen model). It only depends on the path, not on the speed
oversampleMagnetic(curve, width, part, x) = 0.5 * (halfBandA(curve(outOdd, outEven)) + halfBandB(curve(outEven, outOdd'))) : *(1.1) : (+ ~ *(-0.1))
with {
  even = halfBandA(x);
  odd = halfBandB(x);
  move(m, d) = (m + d) / (1 + abs(d) * m * m / width ^ 3) : max(0 - width) : min(width); // fills up towards the limits
  moveEven(m) = move(m, even - odd');
  magOdd = (\(m).(move(moveEven(m), odd - even))) ~ _;
  magEven = moveEven(magOdd');
  outEven = (even - part * magEven) / (1 - part);
  outOdd = (odd - part * magOdd) / (1 - part);
};

magnetic(gain, bias, width, part, x) = oversampleMagnetic(tubeCurve(bias), width, part, x * gain) : /(gain * (1 + bias ^ 2) ^ -1.5);

// A shelf with a gain of 1 at low frequencies and `zero` to `pole` (in Hz) at high ones, and swapping these inverts it exactly
shelf(zero, pole, x) = (x - z * x') * (1 - p) / (1 - z) : (+ ~ *(p))
with {
  z = exp(0 - 2 * ma.PI * zero / ma.SR);
  p = exp(0 - 2 * ma.PI * pole / ma.SR);
};

// Moves towards `to` as the color fades in
colored(to, x) = x + magneticColor * (to(x) - x);

// As a one-pole lowpass, with a cutoff that can move
darken(cutoff, x) = x : (\(y, in).(y + c * (in - y))) ~ _
with {
  c = 1 - exp(0 - 2 * ma.PI * min(cutoff, ma.SR * 0.45) / ma.SR);
};

// Makes up for the level lost by clipping, as tubeMakeup
magneticMakeup(knee, p, gain) = (1 + (ba.db2linear(-18) * gain / knee) ^ p) ^ (1 / p);

// Cassette. Wear makes the contact with the head uneven, which takes away treble, and the bias drifts
tape(l, r) = channel(l, 421964093, 277803547), channel(r, 903715261, 655310989)
with {
  gain = ba.db2linear(-18 + 42 * slew(0.02, tubeDrive));
  level = magneticMakeup(kTapeKnee, kTapeP, gain) * sagging(gain, 1.2, 2, 0.3, l, r);
  channel(x, s1, s2) = x : shelf(1800, 6000) : magnetic(gain, bias, 0.6, 0.25) : shelf(6000, 1800)
                       : fi.dcblockerat(5) : colored(head) : *(level)
  with {
    wear = slew(0.05, tubeWear);
    bias = wear * 0.35 * randomSmooth(0.5, seedInt + s1);
    contact = wear * 0.5 * (1 + randomSmooth(1.7, seedInt + s2));
    head = fi.peak_eq_cq(2.5, 80, 0.9) : darken(12000 * 2 ^ (-1.8 * contact));
  };
};

// The flux in the core is larger at low frequencies. Sag is how much magnetization lingers, and Wear is how much of it is
// left in there, which makes the curve lopsided
transformer(l, r) = channel(l, 148350727), channel(r, 730116443)
with {
  gain = ba.db2linear(-18 + 42 * slew(0.02, tubeDrive) + kCoreGain);
  level = magneticMakeup(kCoreKnee, kCoreP, gain);
  linger = slew(0.02, tubeSag);
  channel(x, s) = x : shelf(240, 60) : *(4) : magnetic(gain, bias, 0.5, 0.45 * linger) : shelf(60, 240) : /(4)
                  : fi.dcblockerat(5) : colored(core) : *(level)
  with {
    bias = slew(0.05, tubeWear) * 0.8 * randomSmooth(0.5, seedInt + s);
    core = shelf(130, 110) : *(130 / 110) : darken(17000); // +1.5 dB in the lows
  };
};

// For a sound at -18 dB RMS, averaged over bass, chords and noise
kTapeKnee = 0.7;
kTapeP = 2.35;
kCoreGain = -12;
kCoreKnee = 0.36;
kCoreP = 2.55;

//-------------------------------- Saturator ---------------------------------

// All types always run, so that switching between them fades
saturator(l, r) = l, r, tubes(l, r), tape(l, r), transformer(l, r)
                  : \(l, r, tubeL, tubeR, tapeL, tapeR, coreL, coreR).(channel(l, tubeL, tapeL, coreL), channel(r, tubeR, tapeR, coreR))
with {
  channel(x, a, b, c) = off + slew(0.02, (tubeDrive > 0) * (1 - tubeDry)) * (mixed - off)
  with {
    off = x @ kTubeLatency;
    clean = tubeClean(x);
    driven = a * (saturatorFade(0) + saturatorFade(1)) + b * saturatorFade(2) + c * saturatorFade(3);
    mixed = clean + slew(0.02, tubeMix) * (tubeTilt(driven) - clean);
  };
};

//---------------------------------- Noise -----------------------------------

// White, pink or brown noise. The gains make white noise 0 dB RMS below 20 kHz, and the others as loud as that (K-weighted)
// at any sample rate
colorNoise(s) = noise(s) <: white, pink, brown :> _
with {
  perHz = sqrt(ma.SR / 48000); // white noise is spread over more inaudible frequencies at high sample rates
  fade(i) = slew(0.02, noiseColor == i);
  white = *(1.8974 * perHz * fade(0));
  pink = no.pink_filter : *(28.680 * fade(1));
  brown = fi.lowpass(1, 40) : fi.highpass(1, 20) : *(84.369 * perHz * fade(2));
};

noiseA = colorNoise(seedInt + 150621079);
noiseB = colorNoise(seedInt + 742056661);

// The left and right go from identical to unrelated, at a constant volume
noiseL = noiseA;
noiseR = noiseA * cos(angle) + noiseB * sin(angle)
with {
  angle = slew(0.02, noiseWidth) * ma.PI / 2;
};

// The peak level of the sound, falling by 60 dB in `fade` seconds
follow(fade, x) = (\(y).(max(x, y * ba.tau2pole(fade / log(1000)) * (y > 1e-7)))) ~ _ : si.smooth(ba.tau2pole(0.005));

// The noise is at its full level when the sound peaks at -12 dB or above, and proportionally quieter below that
noiseGain(l, r) = min(1, follow(noiseFade, max(abs(l), abs(r))) / ba.db2linear(-12))
                  * slew(0.02, ba.db2linear(noiseLevel) * (noiseLevel > kNoiseOff) * (1 - noiseDry));

addNoise(l, r) = l + g * noiseL, r + g * noiseR
with {
  g = noiseGain(l, r);
};

//---------------------------------- Spring ----------------------------------

// High frequencies travel along a spring more slowly than low ones, so a hit turns into a chirp that bounces back and forth.
// After Valimaki, Parker and Abel, "Parametric Spring Reverberation Effect": stretched allpass filters in a feedback loop

kSpringTop = 4500; // the chirps slow down towards this frequency, and there is nothing above it
kSpringStages = 70;
kSpringA = 0.62;
springStretch = int(ma.SR / (2 * kSpringTop) + 0.5);

dispersion = seq(i, kSpringStages, stage)
with {
  stage(x) = kSpringA * x + delayed(x) : (+ ~ (delayedBack : *(0 - kSpringA)));
  delayed = de.delay(32, springStretch);
  delayedBack = de.delay(32, springStretch - 1);
};

// `length` is the time of one bounce in seconds. It moves a little, which makes the tail less metallic
spring(length, s, x) = x * sqrt(1 - g * g) : (+ : dispersion : fi.dcblockerat(40) : bounce) ~ *(0 - g)
with {
  bounce = de.fdelay(16384, (length + 0.0002 * randomSmooth(1.3, seedInt + s)) * ma.SR);
  g = 10 ^ (-3 * length / slew(0.05, springDecay));
};

// Like a real tank this has one input, and two springs of different lengths. They are spread over the left and right
springReverb(l, r) = outL, outR
with {
  in = (l + r) * 0.5 : fi.highpass(1, 120) : fi.lowpass(4, kSpringTop * 0.9);
  a = in : spring(0.0411, 96388729);
  b = in : spring(0.0533, 609382311);
  out(x) = x : fi.lowpass(2, slew(0.05, springTone)) : *(1.6);
  outL = a + 0.35 * b : out;
  outR = b + 0.35 * a : out;
};

// Up to 50% the reverb is added, and above that the direct sound fades out
springs(l, r) = l, r, springReverb(l, r) : \(l, r, wetL, wetR).(l * direct + wetL * wetGain, r * direct + wetR * wetGain)
with {
  m = slew(0.02, springMix * (1 - springDry));
  direct = min(1, 2 - 2 * m);
  wetGain = min(1, 2 * m);
};

//---------------------------------- Crackle ---------------------------------

// 1 at random moments, `perSecond` times per second on average
randomTick(perSecond, s) = (noise(seedInt + s) + 1) * 0.5 < perSecond / ma.SR;
// A new random value in [0, 1] at each tick
randomAt(tick, s) = (\(y).(select2(tick, y, (noise(seedInt + s) + 1) * 0.5))) ~ _;

// Vinyl: many tiny ticks, different on the left and right, and a few low pops somewhere between them
addCrackle(l, r) = l + g * (ticks(868804540, 1222368197) + pops * cos(pan)), r + g * (ticks(945408536, 997119735) + pops * sin(pan))
with {
  g = min(1, follow(1, max(abs(l), abs(r))) / ba.db2linear(-12))
      * slew(0.02, ba.db2linear(crackleLevel) * (crackleLevel > kCrackleOff) * (1 - crackleDry));
  perImpulse = ma.SR / 48000; // an impulse is shorter at higher sample rates
  // Most are quiet and a few are loud
  ticks(s1, s2) = randomTick(crackleDensity, s1) * (0.06 + 0.94 * u ^ 5) * sign(u) * perImpulse : fi.highpass(1, 900) : fi.lowpass(2, 6000) : *(3.2)
  with {
    u = (noise(seedInt + s2) + 1) * 0.5;
  };
  sign(u) = select2(ma.frac(u * 1024) < 0.5, 1, -1);
  popTick = randomTick(crackleDensity * 0.06, 28611306);
  popSize = randomAt(popTick, 292482253);
  pan = randomAt(popTick, 1162953060) * ma.PI / 2;
  pops = popTick * (0.4 + 0.6 * popSize) * sign(popSize) * perImpulse * slew(0.02, cracklePops)
         : fi.resonlp(650, 1.2, 1) : fi.highpass(1, 60) : *(23);
};

//--------------------------------- Dropouts ---------------------------------

// Damaged tape loses contact with the head: the treble goes first, and then the level. The sides do so independently
dropout(s, x) = (x + min(1, 4 * loss) * (dull - x)) * (1 - loss ^ 1.5)
with {
  tick = randomTick(dropRate, s);
  size = randomAt(tick, s + 346111282);
  long = 0.5 + randomAt(tick, s + 295509038);
  // Counts down to the end of the dropout
  remaining = (\(y).(select2(tick, max(0, y - 1), dropLength * long * ma.SR))) ~ _;
  edge = si.smooth(ba.tau2pole(0.002 + 0.04 * dropLength));
  // Ragged, as the contact flutters
  flutter = 1 - 0.25 * (1 + randomSmooth(25, seedInt + s + 161461517));
  loss = (remaining > 0) * (0.6 + 0.4 * size) : edge : edge : *(flutter + (1 - flutter) * dropDepth) : *(slew(0.02, dropDepth * (1 - dropDry))) : min(1);
  // A one-pole lowpass from 16 kHz down to 400 Hz
  dull = x : (\(y, in).(y + c * (in - y))) ~ _;
  c = 1 - exp(0 - 2 * ma.PI * min(16000, ma.SR * 0.4) * 40 ^ (0 - loss) / ma.SR);
};

//--------------------------------- Modules ----------------------------------

// The entry points, see scripts/compile-faust-win.bat and CMakeLists.txt. Each of them has all the widgets, also those it
// doesn't use, so that the parameters have the same index everywhere
widgets = drift + rate + stereo + driftSpeed + driftAmount + rateSpeed + rateAmount + stereoSpeed + stereoAmount + dry
          + jitterCenter + jitterDepth + jitterRate + jitterMix + jitterStepped + jitterLink
          + noiseLevel + noiseColor + noiseFade + noiseWidth
          + tubeDrive + tubeType + tubeTone + tubeSag + tubeWear + tubeMix
          + driftDry + jitterDry + noiseDry + tubeDry
          + dropRate + dropDepth + dropLength + dropDry
          + crackleLevel + crackleDensity + cracklePops + crackleDry
          + springMix + springDecay + springTone + springDry + seed;

withWidgets(l, r) = attach(l, widgets), r;

driftModule    = withWidgets : wet(excursion(slopeL)), wet(excursion(slopeR));
jitterModule   = withWidgets : jitter(smoothL, steppedL), jitter(smoothR, steppedR);
tubesModule    = withWidgets : saturator : springs;
noiseModule    = withWidgets : addNoise;
crackleModule  = withWidgets : addCrackle;
dropoutsModule = withWidgets : dropout(698208788), dropout(820864577);

// All of them in a row, to listen to this file in other Faust tools
process = driftModule : jitterModule : tubesModule : noiseModule : crackleModule : dropoutsModule;
