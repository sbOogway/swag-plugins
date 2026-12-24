// The per-sample part of the loudness meter (ITU-R BS.1770-4). The gating, the
// windows and the statistics are in LoudnessMeter.h.
// Inputs: left, right. Outputs:
//   0: K-weighted power, zL^2 + zR^2
//   1: true peak (absolute), the largest of the 4x oversampled left and right
//   2: sample peak (absolute)
declare name "SwagLUFS";
import("stdfaust.lib");

// K-weighting: a high shelf (the head) and a high pass (RLB). The coefficients
// are designed for the sample rate, so that they match the ones in BS.1770 at 48 kHz
kShelf = fi.tf2(b0, b1, b2, a1, a2)
with {
  f0 = 1681.974450955533;
  G = 3.999843853973347;
  Q = 0.7071752369554196;
  K = tan(ma.PI * f0 / ma.SR);
  Vh = pow(10, G / 20);
  Vb = pow(Vh, 0.4996667741545416);
  a0 = 1 + K / Q + K * K;
  b0 = (Vh + Vb * K / Q + K * K) / a0;
  b1 = 2 * (K * K - Vh) / a0;
  b2 = (Vh - Vb * K / Q + K * K) / a0;
  a1 = 2 * (K * K - 1) / a0;
  a2 = (1 - K / Q + K * K) / a0;
};

kHighPass = fi.tf2(1, -2, 1, a1, a2)
with {
  f0 = 38.13547087602444;
  Q = 0.5003270373238773;
  K = tan(ma.PI * f0 / ma.SR);
  a0 = 1 + K / Q + K * K;
  a1 = 2 * (K * K - 1) / a0;
  a2 = (1 - K / Q + K * K) / a0;
};

kWeight = kShelf : kHighPass;

// True peak: the 4x oversampling filter of BS.1770-4 (Annex 2), as its 4 phases.
// Each phase makes one of the 4 samples between two input samples
phase0 = fi.fir((0.0017089843750, 0.0109863281250, -0.0196533203125, 0.0332031250000, -0.0594482421875, 0.1373291015625,
                 0.9721679687500, -0.1022949218750, 0.0476074218750, -0.0266113281250, 0.0148925781250, -0.0083007812500));
phase1 = fi.fir((-0.0291748046875, 0.0292968750000, -0.0517578125000, 0.0891113281250, -0.1665039062500, 0.4650878906250,
                 0.7797851562500, -0.2003173828125, 0.1015625000000, -0.0582275390625, 0.0330810546875, -0.0189208984375));
phase2 = fi.fir((-0.0189208984375, 0.0330810546875, -0.0582275390625, 0.1015625000000, -0.2003173828125, 0.7797851562500,
                 0.4650878906250, -0.1665039062500, 0.0891113281250, -0.0517578125000, 0.0292968750000, -0.0291748046875));
phase3 = fi.fir((-0.0083007812500, 0.0148925781250, -0.0266113281250, 0.0476074218750, -0.1022949218750, 0.9721679687500,
                 0.1373291015625, -0.0594482421875, 0.0332031250000, -0.0196533203125, 0.0109863281250, 0.0017089843750));

truePeak = _ <: abs(phase0), abs(phase1), abs(phase2), abs(phase3) : max, max : max;

process(l, r) = kWeight(l)^2 + kWeight(r)^2, max(truePeak(l), truePeak(r)), max(abs(l), abs(r));
