#include <complex>
#include "Engine.h"
#include "Lugs.h"

#include "Shell.h"

#include "JobPool.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace tympanis
{

namespace
{
constexpr int kBlock = 32;             // bank coefficient update block (as the prototype)
constexpr int kMaxTransients = 24;
constexpr int kMaxPulses = 256;
constexpr int kMaxBursts = 8;
constexpr int kBurstBlock = 1024;     // bursts render in pieces of at most this (scratch size)
// A slot (or the whole bank) whose |z|^2 falls below this is cleared and skipped: -140 dB
// below a full hit's level (engine output peaks near 1).
constexpr double kSilent = 1e-14;

double clampd(double x, double lo, double hi) { return x < lo ? lo : x > hi ? hi : x; }

// r e^{i th} for any sign of r (std::polar needs r >= 0)
std::complex<double> cpol(double r, double th) { return { r * std::cos(th), r * std::sin(th) }; }

uint32_t crc32(const std::string& s)
{
    uint32_t c = 0xFFFFFFFFu;
    for (unsigned char ch : s)
    {
        c ^= ch;
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}
} // namespace

// ------------------------------------------------------------------------------------------------
// Drum

void Drum::init(const DrumData* data, const KitData* kit, bool restrikeDamp, bool variation, int maxBlock, uint32_t salt, uint32_t chanSeed)
{
    d_ = data;
    kit_ = kit;
    restrike_ = restrikeDamp;
    variation_ = variation;
    K_ = d_->K;
    isKick_ = d_->kind == DrumKind::Kick;
    isOctoban_ = d_->kind == DrumKind::Octoban;
    strikePos_ = d_->r0;
    sizeIn_ = d_->nativeIn;
    sf_ = 1;
    tubeLen_ = 1;
    tubefac_.assign((size_t) K_, 1.0);
    makeWoodKinds();   // the rim shot's own partials (the wood hoops'), worked out off the audio thread
    const size_t K = (size_t) K_, S = d_->lug.slots.size(), nb = d_->bands.size();
    const size_t Scap = std::max(S, (size_t) lugs::kMaxExtraTones);   // the twins: the old Lug Detune's, or the lug tones'
    twSlot_.reserve(Scap);
    twSlot_.assign(d_->lug.slots.begin(), d_->lug.slots.end());
    twN_ = (int) S;
    lugT_ = lugPending_ = nullptr;
    lugHasPending_ = false;
    lugApplied_.p.store(nullptr);
    lugFac_.assign(K, 1.0); twFac_.assign(Scap, 0.0); magX_.assign(K, 0.0);
    z_.assign(K, 0); zrm_.assign(K, 0);
    F_.assign(K, 0); D_.assign(K, 0); gw_.assign(K, 1); dmul_.assign(K, 1); wireFac_.assign(K, 1);
    calfE0_.assign(K, 0); calfE1_.assign(K, 0); calfFq_.assign(K, 0);
    zt_.assign(Scap, 0); zrmt_.assign(Scap, 0);
    pblk_.assign(K, 0); ptw_.assign(Scap, 0); wblk_.assign(K, 0); mag_.assign(K, 0); act_.assign(K, 0);
    gr_.assign(std::max({ K, Scap, (size_t) 64 }), 0); gi_ = gr_; hr_ = gr_; hi_ = gr_;
    scratchA_.assign(K, 0); scratchB_.assign(K, 0); scratchC_.assign(K, 0); scratchPh_.assign(K, 0);
    xsG_.assign(K, 0); xsS0_.assign(K, 0); xsW_.assign(K, 0);
    bp_.assign(nb, BandPass {});
    bnorm_.assign(nb, 0); env_.assign(nb, 0); nd_.assign(nb, 0); bandfc_.assign(nb, 0); bmul_.assign(nb, 1);
    effEnv_.assign(nb, 0); effR_.assign(nb, 0);
    nAdd_.assign(nb, 0); nAddEff_.assign(nb, 0);
    env2_.assign(nb, 0); nd2_.assign(nb, 0); eff2_.assign(nb, 0); effR2_.assign(nb, 0);
    noiseSeed_ = 7 + crc32(d_->seedName()) + salt + chanSeed;
    noise_.resize((int) nb, noiseSeed_);
    bzNoise_.resize((int) nb, noiseSeed_ + 7919u);   // buzzWires: its own streams
    thNoise_.resize((int) nb, noiseSeed_ + 104729u);  // throwWires: its own streams
    for (size_t j = 0; j < nb; ++j) bandfc_[j] = std::sqrt(d_->bands[j][0] * d_->bands[j][1]);
    tr_.assign(kMaxTransients, Transient {});
    pulses_.assign(kMaxPulses, Pulse {});
    bursts_.assign(kMaxBursts, Burst {});
    const size_t nbb = kit_->burstBands.size();
    if (nbb > 32) throw std::runtime_error("too many burst bands");
    for (int a = 0; a < kNumArts; ++a)
        for (const auto& l : d_->arts[(size_t) a])
        {
            if (l.trModes.size() > 64) throw std::runtime_error("transient has more than 64 modes");
            if (! l.trBurst.empty() && l.trBurst.size() != nbb) throw std::runtime_error("burst band count differs");
        }
    bbp_.assign(nbb, BandPass {});
    bbnorm_.assign(nbb, 0);
    burstSeed_ = 11 + crc32(d_->seedName()) + salt + chanSeed;
    burstNoise_.resize((int) nbb, burstSeed_);
    share_ = false;
    maxBlock_ = maxBlock;
    benv_.assign(nbb * (size_t) kBurstBlock, 0);
    vrng_.reseed(crc32(d_->seedName() + ".json") + salt);
    // a stereo drum's R channel: a Drum of its own on R's data, the same hit variation, its own noise
    r_.reset();
    if (data->right)
    {
        r_ = std::make_unique<Drum>();
        r_->init(data->right.get(), kit, restrikeDamp, variation, maxBlock, salt, chanSeed + 1);
        // one bank, rung here and read into both channels (bake_kit.py bank_basis); R rings none of its own
        if (data->bankOutL.size() != K || data->bankOutR.size() != K) throw std::runtime_error("stereo drum without its bank outputs");
        r_->noBank_ = true;
        shared_ = true;
        domL_.assign(K, 0); cXr_.assign(K, 0); cXi_.assign(K, 0); cLabs_.assign(K, 0); cL_.assign(K, 0);
        for (size_t k = 0; k < K; ++k)
        {
            const C cl = data->bankOutL[k], cr = data->bankOutR[k];
            domL_[k] = cl == C(1.0, 0.0) ? 1 : 0;
            const C x = domL_[k] ? cr : cl;
            cXr_[k] = x.real(); cXi_[k] = x.imag();
            cL_[k] = cl; cLabs_[k] = std::abs(cl);
        }
        twDomL_.assign(Scap, 0); twXr_.assign(Scap, 0); twXi_.assign(Scap, 0); twL_.clear(); twR_.clear();
        twL_.reserve(Scap); twR_.reserve(Scap);
        for (size_t s = 0; s < S; ++s)
        {
            const size_t k = (size_t) d_->lug.slots[s];
            twDomL_[s] = domL_[k]; twXr_[s] = cXr_[k]; twXi_[s] = cXi_[k];
            (domL_[k] ? twL_ : twR_).push_back((int) s);
        }
        actX_.assign(K, 0);
        wr_.assign(gr_.size(), 0); wi_ = wr_;
    }
    useArt(Art::Head);
    // the prototype starts from the hardest head layer's frequencies
    F_ = (*L_)[0].freq;
    D_ = (*L_)[0].decay;
    nd_ = (*L_).back().noiseDecay;
    // Tune's loss law (Kris, 2026-12-06): how this drum's decay rates grow with frequency, the
    // log-log slope of decay against frequency over its 60 strongest head modes (hardest layer),
    // 0.5 .. 1.3; a retuned head's modes die tune^decayN_ as fast (setTune)
    {
        const Layer& H = d_->arts[(size_t) Art::Head].empty() ? (*L_)[0] : d_->arts[(size_t) Art::Head][0];
        std::vector<size_t> idx(H.freq.size());
        for (size_t i = 0; i < idx.size(); ++i) idx[i] = i;
        // a stereo drum: by each slot's strength in L and R together (its bank amplitudes are in the bank's basis)
        const auto w = [&](size_t k) { return shared_ ? std::sqrt(std::norm(d_->bankOutL[k]) + std::norm(d_->bankOutR[k])) : 1.0; };
        std::sort(idx.begin(), idx.end(), [&](size_t a, size_t b) { return H.amp[a] * w(a) > H.amp[b] * w(b); });
        double sx = 0, sy = 0, sxx = 0, sxy = 0; int n = 0;
        for (size_t j = 0; j < idx.size() && n < 60; ++j)
        {
            const size_t i = idx[j];
            if (H.freq[i] <= 0 || H.decay[i] <= 0) continue;
            const double x = std::log(H.freq[i]), y = std::log(H.decay[i]);
            sx += x; sy += y; sxx += x * x; sxy += x * y; ++n;
        }
        decayN_ = n > 2 ? clampd((n * sxy - sx * sy) / (n * sxx - sx * sx), 0.5, 1.3) : 1.0;
        tuneDecay_ = tunePhysics_ ? std::pow(tune_, decayN_) : 1.0;
    }
    updateDecayCache();
}

void Drum::prepare(double sampleRate)
{
    if (r_) r_->prepare(sampleRate);
    sr_ = sampleRate;
    // the softer contact's buffers (strike): its force up to 25 ms; the one-shot ring a power of two
    // past 80 ms
    contactF_.assign((size_t) (0.025 * sr_) + 2, 0.0);
    contactB_.assign(contactF_.size() + 1, 0.0);
    nFade_.assign(contactF_.size(), 0.0); nOldW_.assign(contactF_.size(), 1.0);   // the felt's noise fade, over the contact
    {
        int L = 1;
        while (L < (int) (0.08 * sr_)) L <<= 1;
        oneShot_.assign((size_t) L, 0.0);
        oneShotPos_ = 0;
        oneShotLeft_ = 0;
    }
    designBands();
    {
        // the loose wires' filters (setWireContact), as scipy's butter: the buzz's 2nd-order high pass at 1 kHz, the
        // one-pole low passes: the fill's 3 ms, the contact level's and the gain's (kWireEnvT, kWireGainT)
        const double K = std::tan(kPi * 1000.0 / sr_), nrm = 1 / (1 + std::sqrt(2.0) * K + K * K);
        hpB0_ = nrm; hpB1_ = -2 * nrm; hpB2_ = nrm; hpA1_ = 2 * (K * K - 1) * nrm; hpA2_ = (1 - std::sqrt(2.0) * K + K * K) * nrm;
        const auto lp1 = [this](double tc, double& b, double& a) {
            const double k = std::tan(kPi * (1 / (2 * kPi * tc)) / sr_); b = k / (1 + k); a = (k - 1) / (k + 1);
        };
        lp1(0.003, s3b_, s3a_); lp1(kWireEnvT, sEb_, sEa_); lp1(kWireGainT, sGb_, sGa_);
    }
    for (size_t j = 0; j < bbp_.size(); ++j)
    {
        const double lo = kit_->burstBands[j][0];
        const double hi = std::min({ kit_->burstBands[j][1], 20000.0, 0.45 * sr_ });
        if (lo >= 0.95 * hi) { bbnorm_[j] = 0; burstNoise_.setBand((int) j, BandPass {}, 0); continue; }
        bbp_[j].design(lo, hi, sr_);
        bbnorm_[j] = kit_->burstNormCorr[j] * bbp_[j].whiteNoiseNorm(sr_);
        burstNoise_.setBand((int) j, bbp_[j], bbnorm_[j]);
    }
    reset();
}

void Drum::designBands()
{
    for (size_t j = 0; j < bp_.size(); ++j)
    {
        const double lo0 = d_->bands[j][0] * sf_, hi0 = std::min(d_->bands[j][1] * sf_, 21000.0);
        const double lo = std::max(lo0, 20.0);
        const double hi = std::min(std::max(hi0, lo0 * 1.05 + 1), 0.45 * sr_);
        if (lo >= 0.95 * hi) { bnorm_[j] = 0; bp_[j] = BandPass {}; noise_.setBand((int) j, bp_[j], 0); bzNoise_.setBand((int) j, bp_[j], 0); thNoise_.setBand((int) j, bp_[j], 0); continue; }
        bp_[j].design(lo, hi, sr_);
        bnorm_[j] = d_->bandNormCorr[j] * bp_[j].whiteNoiseNorm(sr_);
        noise_.setBand((int) j, bp_[j], bnorm_[j]);
        bzNoise_.setBand((int) j, bp_[j], bnorm_[j]);
        thNoise_.setBand((int) j, bp_[j], bnorm_[j]);
    }
}

void Drum::reset()
{
    if (r_) r_->reset();
    std::fill(z_.begin(), z_.end(), C(0));
    std::fill(zrm_.begin(), zrm_.end(), C(0));
    std::fill(zt_.begin(), zt_.end(), C(0));
    std::fill(zrmt_.begin(), zrmt_.end(), C(0));
    bankActive_ = twinActive_ = zrmValid_ = zrmtValid_ = false;
    rmLeft_ = 0; rmTot_ = 1;
    gam_ = gam2_ = 0;
    magDirty_ = polesDirty_ = true;
    std::fill(env_.begin(), env_.end(), 0.0);
    std::fill(env2_.begin(), env2_.end(), 0.0);
    bzPrev_ = 0; std::fill(bzEnv_.begin(), bzEnv_.end(), 0.0); bzNoise_.reset();
    thLeft_ = 0; thNoise_.reset();
    wSim_ = WireSim {}; wFit_ = WireSim {}; hPrev_ = 0; eS_ = 0; gS_ = 0; wcL_ = wcW_ = 0; shT_ = 0; wcTrim_ = 1; split_ = false; chAge_ = chRate_ = chNow_ = 0;
    noiseActive_ = false;
    noise_.reset();
    burstNoise_.reset();
    nTr_ = nPulse_ = nBurst_ = 0;
}

void Drum::useArt(Art a)
{
    if (! d_->hasArt(a)) a = Art::Head;
    art_ = a;
    L_ = (a == Art::Rim && tomRim_ && ! tomRimL_.empty()) ? &tomRimL_ : &d_->arts[(size_t) a];
    hasGw_ = ! (*L_)[0].glideW.empty();
}

double Drum::decayMul(double f) const
{
    if (decay_ == 1.0) return 1.0;
    const double w = clampd(1 - 0.35 * std::log2(std::max(f, 1.0) / d_->fref), 0.3, 1.0);
    return std::pow(decay_, -w);
}

void Drum::updateDecayCache()
{
    for (int k = 0; k < K_; ++k) dmul_[(size_t) k] = decayMul(F_[(size_t) k]);
    for (size_t j = 0; j < bmul_.size(); ++j) bmul_[j] = decayMul(bandfc_[j]);
}

void Drum::setCalf(bool on, const HeadTone& t)
{
    if (r_) r_->setCalf(on, t);
    calfT_ = t;
    calf_ = on;
}

// The softer contact (setCalf, setFeltBeater): a striker of mass m arriving at v0 on a viscoelastic
// contact, F = K d^p (1 + lam d') (Hunt-Crossley), with a felt (Kf, pf, lamf) in series if Kf > 0
// (the same force through both: the compression split by bisection), the head as recorded. Integrated
// at 8 x the sample rate until the striker leaves (at most 25 ms); contactF_ gets the force per
// sample, scaled to a unit impulse. Returns its length in samples (0: no contact).
int Drum::contactPulse(double m, double v0, double K, double p, double lam, double Kf, double pf, double lamf)
{
    constexpr int sub = 8;
    const double dt = 1 / (sr_ * sub);
    const int nMax = (int) contactF_.size();
    double x = 0, v = v0, acc = 0, total = 0;
    int n = 0, k = 0;
    bool started = false;
    const auto force = [&](double d, double dv) {
        if (d <= 0) return 0.0;
        if (Kf <= 0) return std::max(K * std::pow(d, p) * (1 + lam * dv), 0.0);
        double lo = 0, hi = d;
        for (int it = 0; it < 24; ++it)
        {
            const double mid = 0.5 * (lo + hi);
            if (K * std::pow(mid, p) > Kf * std::pow(d - mid, pf)) hi = mid; else lo = mid;
        }
        const double dp = lo, df = d - lo;
        // the two layers' rates of compression share d' as their stiffnesses do
        const double kp = K * p * std::pow(std::max(dp, 1e-12), p - 1), kf = Kf * pf * std::pow(std::max(df, 1e-12), pf - 1);
        const double dvp = dv * kf / (kp + kf), dvf = dv - dvp;
        return std::max(std::min(K * std::pow(dp, p) * (1 + lam * dvp), Kf * std::pow(df, pf) * (1 + lamf * dvf)), 0.0);
    };
    while (n < nMax)
    {
        const double f = force(x, v);
        v -= f / m * dt;
        x += v * dt;
        acc += f;
        if (f > 0) started = true;
        if (++k == sub)
        {
            contactF_[(size_t) n++] = acc / sub;
            total += acc / sub;
            acc = 0;
            k = 0;
        }
        if (started && (x <= 0 || (f <= 0 && v < 0))) break;
    }
    if (k > 0 && n < nMax) { contactF_[(size_t) n++] = acc / sub; total += acc / sub; }
    if (total <= 0) return 0;
    const double norm = sr_ / total;   // unit impulse: sum f dt = 1
    for (int i = 0; i < n; ++i) contactF_[(size_t) i] *= norm;
    return n;
}

// What the driven modes play before the striker leaves, less their free ring (strike), added once.
void Drum::renderOneShot(double* out, int n)
{
    if (oneShotLeft_ <= 0) return;
    const int L = (int) oneShot_.size(), m = std::min(n, oneShotLeft_);
    for (int i = 0; i < m; ++i)
    {
        double& v = oneShot_[(size_t) ((oneShotPos_ + i) & (L - 1))];
        out[i] += v;
        v = 0;
    }
    oneShotPos_ = (oneShotPos_ + n) & (L - 1);
    oneShotLeft_ -= n;
}

// the plugin's Tune: -4 .. +4 semitones, the roto-toms -6 .. +6 (Kris, 2026-12-11; KitMap.h tuneRangeSt)
void Drum::setTune(double semi)
{
    if (r_) r_->setTune(semi);
    tuneSemi_ = semi;
    applyTune();
}
void Drum::setBaseTune(double semi)
{
    if (r_) r_->setBaseTune(semi);
    baseTune_ = semi;
    applyTune();
}
void Drum::applyTune()
{
    const double t = std::pow(2.0, (clampd(tuneSemi_, -6, 6) + baseTune_) / 12.0);   // base 0: as before, bit for bit
    if (t != tune_) { tune_ = t; polesDirty_ = true; magDirty_ = true; tuneDecay_ = tunePhysics_ ? std::pow(t, decayN_) : 1.0; }
}
void Drum::setLugDetune(double x)
{
    if (r_) r_->setLugDetune(x);
    // 0 .. 8: 1 is the prototype's lug_detune 1 (5 % RMS); the plugin's range reaches 8 (40 %)
    const double l = clampd(x, 0, 8);
    if (l != lug_) { lug_ = l; polesDirty_ = true; }
}
void Drum::setLugTones(const lugs::Tones* tones)
{
    if (r_) r_->setLugTones(tones);
    if (tones != nullptr && (tones->K != K_ || (int) tones->slot.size() > (int) zt_.size())) tones = nullptr;   // not this drum's
    lugPending_ = tones;
    lugHasPending_ = true;
}
void Drum::applyLugTones()
{
    lugHasPending_ = false;
    lugT_ = lugPending_;
    lugApplied_.p.store(lugT_, std::memory_order_release);
    // the twins remapped: what rang on the old ones is let go
    std::fill(zt_.begin(), zt_.end(), C(0));
    std::fill(zrmt_.begin(), zrmt_.end(), C(0));
    twinActive_ = zrmtValid_ = false;
    if (lugT_ != nullptr) twSlot_.assign(lugT_->slot.begin(), lugT_->slot.end());
    else twSlot_.assign(d_->lug.slots.begin(), d_->lug.slots.end());
    twN_ = (int) twSlot_.size();
    if (shared_)
    {
        twL_.clear(); twR_.clear();
        for (size_t s = 0; s < (size_t) twN_; ++s)
        {
            const size_t k = (size_t) twSlot_[s];
            twDomL_[s] = domL_[k]; twXr_[s] = cXr_[k]; twXi_[s] = cXi_[k];
            (domL_[k] ? twL_ : twR_).push_back((int) s);
        }
    }
    polesDirty_ = magDirty_ = true;
}
void Drum::setLugCharacter(double u)
{
    if (r_) r_->setLugCharacter(u);
    u = clampd(u, 0, 1);
    if (u == lugU_) return;
    lugU_ = u;
    lugBoost_ = std::pow(10.0, 6.0 * u / 20.0);
    lugGlide_ = 1 - 0.85 * (1 - std::pow(1 - u, 2.37));
    lugWander_ = 0.15 + 0.45 * u;
    if (lugShift_.empty())
    {
        // this drum's own shift of its fundamental's group: a sign and a size 0.5 .. 1 from its key
        lugShift_.assign((size_t) K_, 0.0);
        uint64_t h = 1469598103934665603ull;
        for (char c : d_->key) h = (h ^ (uint64_t) (unsigned char) c) * 1099511628211ull;
        Noise g(h);
        const double size = 0.5 + 0.5 * g.uniform(), sd = (g.uniform() < 0.5 ? -1.0 : 1.0) * size;
        const Layer& Lr = d_->arts[0].back();
        for (int k = 0; k < K_; ++k)
            if (std::abs(Lr.freq[(size_t) k] / d_->fMain - 1) < 0.06) lugShift_[(size_t) k] = 0.015 * sd;
    }
    polesDirty_ = true;
}
void Drum::setDecay(double x)
{
    if (r_) r_->setDecay(x);
    decay_ = clampd(x, 0.25, 4.0);
    updateDecayCache();
    magDirty_ = polesDirty_ = true;
}
void Drum::setStrikePos(double r)
{
    if (r_) r_->setStrikePos(r);
    if (isKick_) return;
    strikePos_ = r < 0 ? d_->r0 : clampd(r, 0, 0.95);
}
void Drum::setHitVariation(double x)
{
    if (r_) r_->setHitVariation(x);
    hitVar_ = clampd(x, 0, 1);
}
void Drum::setKickStrike(double scale)
{
    if (r_) r_->setKickStrike(scale);
    if (! isKick_) return;
    strikePos_ = clampd(d_->r0 * scale, 0, 0.95);
}
void Drum::setSize(double inches)
{
    if (r_) r_->setSize(inches);
    const double D0 = d_->nativeIn;
    sizeIn_ = inches < 0 ? D0 : clampd(inches, 0.5 * D0, 2.0 * D0);
    sf_ = D0 / sizeIn_;
    magDirty_ = polesDirty_ = true;
    designBands();      // coefficients only; call from the audio thread only between blocks
}
// Shell depth. The models hold one depth per drum (as recorded); a deeper or shallower shell is
// modelled from the air it encloses, q = recorded depth / depth:
//  - the air between the heads stiffens the modes that move it (the fundamental's group, below
//    1.3 x the main mode): f^2 = f_head^2 + f_air^2 with f_air^2 proportional to 1/depth, the air
//    taking kAirShare of the recorded stiffness, so f' = f sqrt((1 + kAirShare q) / (1 + kAirShare));
//    the same group sustains as sqrt(depth) (shallower: shorter, deeper: longer);
//  - the shell's first axial air mode (c / 2 depth) moves as 1 / depth: the slots within 3 % of it.
// Only the plugin sets it (Toms 1-4, the Size parameter); q = 1 is bit-identical to before.
namespace
{
constexpr double kAirShare = 0.12, kLowGroup = 1.3, kSoundInPerS = 13504.0, kCavityWindow = 0.03;
}
void Drum::setDepth(double recordedIn, double depthIn)
{
    if (r_) r_->setDepth(recordedIn, depthIn);
    if (recordedIn <= 0 || depthIn <= 0) return;
    recDepthIn_ = recordedIn;
    const double q = clampd(recordedIn / depthIn, 0.25, 4.0);
    if (q != depthQ_) { depthQ_ = q; magDirty_ = polesDirty_ = true; }
}
double Drum::depthPitch(double f) const
{
    const double low = f < kLowGroup * d_->fMain ? airPitch_ : 1;   // setAirLoadingPitch
    if (depthQ_ == 1) return low;
    if (f < kLowGroup * d_->fMain) return low * std::sqrt((1 + kAirShare * depthQ_) / (1 + kAirShare));
    const double fc = kSoundInPerS / (2 * recDepthIn_);  // the recorded shell's first axial mode
    if (std::fabs(f / fc - 1) < kCavityWindow) return depthQ_;
    return 1;
}
double Drum::depthDecay(double f) const
{
    if (depthQ_ == 1 || f >= kLowGroup * d_->fMain) return 1;
    return std::sqrt(depthQ_);   // decay rate: shallower (q > 1) faster
}

void Drum::setWireShares(const std::vector<double>& share)
{
    if (r_) r_->setWireShares(share);
    wireShare_ = share;
    wireShare_.resize((size_t) K_, 0.0);
    updateWireFac();
}
double Drum::wireDampingKept(double t)
{
    // fitted by ear (Kris, 2026-11-26): the Snare's level over today's +1, +2, +3, +4 dB at a
    // quarter, half, three quarters and fully loose
    static const double kept[5] = { 1.0, 0.605, 0.366, 0.196, 0.075 };
    const double x = clampd(t, 0, 1) * 4;
    const int i = std::min(3, (int) x);
    return kept[i] + (kept[i + 1] - kept[i]) * (x - i);
}
void Drum::setWireTension(double t)
{
    if (r_) r_->setWireTension(t);
    t = clampd(t, 0, 1);
    if (t == wireT_) return;
    wireT_ = t;
    updateWireFac();
}
void Drum::setWireRange(const DrumData* off, std::vector<double> t, std::vector<double> s)
{
    // a stereo drum's R channel moves its noise bands toward the wires-off model's R channel (the Snare, 2026-12-22)
    if (r_) r_->setWireRange(off != nullptr && off->right ? off->right.get() : off, t, s);
    rangeOff_ = off;
    rangeT_ = std::move(t);
    rangeS_ = std::move(s);
    updateWireFac();
}
double Drum::rangeS(double tIn) const
{
    // on the knob's steps (0.001, as the table): a float parameter's value lands exactly on a table point
    const double t = std::round(clampd(tIn, 0, 1) * 1000.0) / 1000.0;
    if (rangeT_.size() < 2) return t;
    for (size_t i = 1; i < rangeT_.size(); ++i)
        if (t <= rangeT_[i])
        {
            if (t == rangeT_[i]) return rangeS_[i];
            const double w = rangeT_[i] > rangeT_[i - 1] ? (t - rangeT_[i - 1]) / (rangeT_[i] - rangeT_[i - 1]) : 0.0;
            return (1 - w) * rangeS_[i - 1] + w * rangeS_[i];
        }
    return rangeS_.back();
}
double Drum::pchip3(double v0, double v1, double v2, double s)
{
    // scipy's PchipInterpolator on x = 0, 0.5, 1: the slopes (Fritsch-Butland at the middle, scipy's
    // three-point end condition), then the cubic Hermite on the segment
    const double h = 0.5, d0 = (v1 - v0) / h, d1 = (v2 - v1) / h;
    const auto sgn = [](double x) { return (x > 0) - (x < 0); };
    const double mMid = (sgn(d0) != sgn(d1) || d0 == 0 || d1 == 0) ? 0.0 : 2.0 / (1.0 / d0 + 1.0 / d1);
    const auto edge = [&](double dA, double dB) {   // dA the end segment's slope, dB the other's
        double m = 1.5 * dA - 0.5 * dB;
        if (sgn(m) != sgn(dA)) m = 0;
        else if (sgn(dA) != sgn(dB) && std::fabs(m) > 3 * std::fabs(dA)) m = 3 * dA;
        return m;
    };
    const double m0 = edge(d0, d1), m2 = edge(d1, d0);
    const bool first = s <= 0.5;
    const double ya = first ? v0 : v1, yb = first ? v1 : v2, ma = first ? m0 : mMid, mb = first ? mMid : m2;
    const double x = clampd((first ? s : s - 0.5) / h, 0, 1), x2 = x * x, x3 = x2 * x;
    return (2 * x3 - 3 * x2 + 1) * ya + (x3 - 2 * x2 + x) * h * ma + (-2 * x3 + 3 * x2) * yb + (x3 - x2) * h * mb;
}
void Drum::setNoiseShare(double rho0, double rho1, double tau, double rhoB)
{
    if (! r_) return;
    Drum& R = *r_;
    R.share_ = true; R.shRho0_ = rho0; R.shRho1_ = rho1; R.shTau_ = tau; R.shRhoB_ = rhoB;
    R.noise_.setPartner(R.noise_.size(), noiseSeed_);         // L's streams, run in step
    R.burstNoise_.setPartner(R.burstNoise_.size(), burstSeed_);
}
double Drum::wireLoose(double tIn) const
{
    if (wc_ == nullptr) return 0.0;
    const double t = std::round(clampd(tIn, 0, 1) * 1000.0) / 1000.0;
    return t > wc_->v0 ? (t - wc_->v0) / (1 - wc_->v0) : 0.0;
}
double Drum::wireLevel(Art art, double vel, double tIn) const
{
    // V3's level table (WireContact::lvl), bilinear in velocity and knob (in log), as snare_wires.py's lvl_lookup
    if (wc_ == nullptr || wc_->lvlKnobs.size() < 2) return 1.0;
    const auto& tab = wc_->lvl[(size_t) art];
    const size_t nv = wc_->vels.size(), nk = wc_->lvlKnobs.size();
    if (nv < 2 || tab.size() != nv * nk) return 1.0;
    const double t = std::round(clampd(tIn, 0, 1) * 1000.0) / 1000.0;
    double vi = 0;
    for (size_t i = 1; i < nv; ++i)
        if (vel >= wc_->vels[i] || i == nv - 1) { vi = (double) (i - 1) + clampd((wc_->vels[i - 1] - vel) / (wc_->vels[i - 1] - wc_->vels[i]), 0, 1); break; }
    double ki = 0;
    for (size_t i = 1; i < nk; ++i)
        if (t <= wc_->lvlKnobs[i] || i == nk - 1) { ki = (double) (i - 1) + clampd((t - wc_->lvlKnobs[i - 1]) / (wc_->lvlKnobs[i] - wc_->lvlKnobs[i - 1]), 0, 1); break; }
    const size_t i0 = std::min((size_t) vi, nv - 2), j0 = std::min((size_t) ki, nk - 2);
    const double fv = vi - (double) i0, fk = ki - (double) j0;
    const auto lk = [&](size_t i, size_t j) { return std::log(std::max(tab[i * nk + j], 1e-12)); };
    return std::exp((1 - fv) * ((1 - fk) * lk(i0, j0) + fk * lk(i0, j0 + 1)) + fv * ((1 - fk) * lk(i0 + 1, j0) + fk * lk(i0 + 1, j0 + 1)));
}
void Drum::wireImage(double vel, double t, double* peak, double* rate) const
{
    // strike()'s noise layer for a head hit at vel with Wire Tension t (its bands' start and decay rate per second, the
    // Decay knob's included), without the hit's variation, its heads' energy change, wood or rim
    const size_t nb = env_.size();
    const std::vector<Layer>& L = d_->arts[(size_t) Art::Head];
    if (L.empty() || L[0].noisePeak.size() < nb || L[0].noiseDecay.size() < nb)
    {
        for (size_t j = 0; j < nb; ++j) { peak[j] = 0; rate[j] = 0; }
        return;
    }
    vel = clampd(vel, 0.0, 1.0);
    t = clampd(t, 0.0, 1.0);
    const size_t K = (size_t) K_;
    const int nl = (int) L.size();
    const double lp = (1 - vel) * (nl - 1);
    const int i = (int) std::floor(lp), i2 = std::min(i + 1, nl - 1);
    const double fr = lp - i;
    const Layer& A = L[(size_t) i];
    const Layer& B = L[(size_t) i2];
    const std::vector<Layer>* Loff = rangeOff_ ? &rangeOff_->arts[(size_t) Art::Head] : nullptr;
    const bool ranged = Loff && Loff->size() == L.size() && (*Loff)[0].decay.size() == K;
    const Layer* offA = ranged ? &(*Loff)[(size_t) i] : nullptr;
    const Layer* offB = ranged ? &(*Loff)[(size_t) i2] : nullptr;
    const double rs = ranged ? rangeS(t) : 0.5;
    const double wl = ranged ? wireLoose(t) : 0.0;
    const double lvlTrim = ranged ? wireLevel(Art::Head, vel, t) : 1.0;
    const double gain = lvlTrim * hitGain_ * artTrim_[(size_t) Art::Head] * std::pow(10.0, -velRange_ * std::pow(1 - vel, 1.3) / 20.0);
    const auto median = [](const std::vector<double>& v) {
        if (v.empty()) return 1.0;
        std::vector<double> c(v);
        const size_t m = c.size() / 2;
        std::nth_element(c.begin(), c.begin() + (long) m, c.end());
        if (c.size() % 2) return c[m];
        const double hi = c[m];
        return 0.5 * (hi + *std::max_element(c.begin(), c.begin() + (long) m));
    };
    const double medA = wl > 0 ? median(A.noiseDecay) : 1.0, medB = wl > 0 ? median(B.noiseDecay) : 1.0;
    const double looseL = t > 0 ? std::pow(10.0, -looseDb_ * std::pow(t, 1.5) / 20.0) : 1.0;
    const double looseD = 1 - kWireLooseDecay * t;
    for (size_t j = 0; j < nb; ++j)
    {
        double pk = std::exp((1 - fr) * std::log(A.noisePeak[j] + 1e-12) + fr * std::log(B.noisePeak[j] + 1e-12));
        double nd = (1 - fr) * A.noiseDecay[j] + fr * B.noiseDecay[j];
        if (wl > 0 && wc_ != nullptr)
            nd = (1 - fr) * std::pow(A.noiseDecay[j], 1 - wl) * std::pow(medA, wl) + fr * std::pow(B.noiseDecay[j], 1 - wl) * std::pow(medB, wl),
            nd *= 1 - wc_->dl * wl;
        double lL = looseL, lD = looseD;
        if (ranged && j < offA->noisePeak.size())
        {
            const double fc = bandfc_[j], k = fc < 1000 ? kRangeTightK[0] : fc < 4000 ? kRangeTightK[1] : kRangeTightK[2];
            const double pf = std::exp((1 - fr) * std::log(offA->noisePeak[j] + 1e-12) + fr * std::log(offB->noisePeak[j] + 1e-12));
            const double ndf = (1 - fr) * offA->noiseDecay[j] + fr * offB->noiseDecay[j];
            const double lpk = std::log(pk), ld = std::log(nd);
            const double lpA = lpk - (fc < 1000 ? kRangeTightDb / 20 * std::log(10.0) : 0.0), ldA = std::log(nd * (1 + k));
            double lpC = lpk, ldC = ld;
            if (pk > pf)
            {
                const double w = std::pow(10.0, -rangeLooseDb_ / 10);
                lpC = 0.5 * std::log(pf * pf + w * (pk * pk - pf * pf));
                ldC = w * ld + (1 - w) * std::log(ndf * wireSus_);
            }
            pk = std::exp(pchip3(lpA, lpk, lpC, rs));
            nd = std::exp(pchip3(ldA, ld, ldC, rs));
            lL = lD = 1.0;
        }
        peak[j] = gain * pk * noiseMix_ * lL;
        rate[j] = nd * lD / wireSus_ * bmul_[j];
    }
}
void Drum::buzzNoise(const double* g, int n, double* out)
{
    const size_t nb = env_.size();
    if (nb == 0) return;
    if (bzPeak_.size() != nb) { bzPeak_.assign(nb, 0.0); bzRate_.assign(nb, 0.0); bzEnv_.assign(nb, 0.0); }
    if (bzRow_.size() < (size_t) n * nb) bzRow_.resize((size_t) n * nb);
    wireImage(1.0, std::max(wireT_, kBuzzWireT), bzPeak_.data(), bzRate_.data());
    double mx = 0;
    for (size_t j = 0; j < nb; ++j)
    {
        const double q = std::exp(-bzRate_[j] / sr_), pk = kBuzzLevel * bzPeak_[j];
        double e = bzEnv_[j], top = 0;
        double* row = bzRow_.data() + j;
        for (int i = 0; i < n; ++i, row += nb)
        {
            e *= q;
            const double tgt = pk * g[i];
            if (tgt > e) e = tgt;
            *row = e;
            top = std::max(top, e);
        }
        bzEnv_[j] = e;
        mx = std::max(mx, top);
    }
    if (mx < 1e-9) return;
    bzNoise_.processEnv(out, n, bzRow_.data(), (int) nb);
}
void Drum::buzzWires(const double* h, int n, double* out, double* outR)
{
    if (wc_ == nullptr || n <= 0) return;
    // how far the head's motion passes the wires' seating (the kit's buzz as tuned: its envelope 0.5 ms up, 30 ms down;
    // past the seating ^0.7, full at kBuzzFull), the seating at the buzz's setting's preload
    const double tB = std::max(wireT_, kBuzzWireT);
    const double thr = kBuzzSeat * std::max(0.15, std::fabs(1 - wireLoose(tB) / wc_->gap));
    const double ka = std::exp(-1 / (0.0005 * sr_)), kr = std::exp(-1 / (0.03 * sr_));
    if ((int) bzEb_.size() < n) bzEb_.resize((size_t) n);
    double e = bzPrev_;
    for (int i = 0; i < n; ++i)
    {
        const double a = std::fabs(h[i]);
        e = a > e ? ka * e + (1 - ka) * a : kr * e + (1 - kr) * a;
        bzEb_[(size_t) i] = std::pow(clampd((e - thr) / (kBuzzFull - thr), 0, 1), 0.7);
    }
    bzPrev_ = e;
    buzzNoise(bzEb_.data(), n, out);
    if (r_ && outR) r_->buzzNoise(bzEb_.data(), n, outR);
}
void Drum::throwWires(bool on)
{
    if (r_) r_->throwWires(on);
    const size_t nb = env_.size();
    thP_.assign(nb, 0.0); thR_.assign(nb, 0.0); thC_.assign(nb, 0.0);
    // the wires at a soft head hit, at the knob (its colours, level and decay)
    const double t = clampd(wireT_, 0, 1);
    wireImage(kThrowVel, t, thP_.data(), thR_.data());
    for (size_t j = 0; j < nb; ++j)
    {
        if (! on) thR_[j] *= kThrowOffRate;   // lifting off, they rattle shorter
        thC_[j] = bandfc_[j] >= kThrowClickHz ? thP_[j] : 0.0;
    }
    // the head knocked: less toward tight (none at the tightest), more loose
    const double v0 = wc_ != nullptr ? wc_->v0 : 0.15;
    const double loose = t < v0 ? t / v0 : 1.0 + wireLoose(t);
    thHead_ = std::pow(10.0, kThrowHeadDb / 20.0) * 0.5 * loose;
    thTail_ = std::pow(10.0, (kThrowTailDb[0] + (kThrowTailDb[1] - kThrowTailDb[0]) * 0.5 * loose) / 20.0);
    thZ_.clear(); thStep_.clear();
    // the open drum's tones (its wires-off model on the same slots, where it has one: setWireRange), ringing as that
    // drum (off: the wires gone) or as this one (on: the wires landing on its snare-side head)
    const std::vector<Layer>& Lown = d_->arts[(size_t) Art::Head];
    const bool open = rangeOff_ != nullptr && ! rangeOff_->arts[(size_t) Art::Head].empty()
                      && rangeOff_->arts[(size_t) Art::Head].size() == Lown.size();
    const std::vector<Layer>& L = open ? rangeOff_->arts[(size_t) Art::Head] : Lown;
    if (! L.empty() && thHead_ > 0 && ! noBank_)
    {
        const int nl = (int) L.size();
        const double lp = (1 - kThrowVel) * (nl - 1);
        const int i = (int) std::floor(lp), i2 = std::min(i + 1, nl - 1);
        const double fr = lp - i, g = hitGain_ * std::pow(10.0, -velRange_ * std::pow(1 - kThrowVel, 1.3) / 20.0);
        const Layer& A = L[(size_t) i];
        const Layer& B = L[(size_t) i2];
        const Layer& D = on ? Lown[(size_t) i] : A;   // whose decays
        for (size_t k = 0; k < A.freq.size() && k < A.amp.size() && k < B.amp.size(); ++k)
        {
            if (A.freq[k] >= kThrowHeadHz || (A.amp[k] <= 0 && B.amp[k] <= 0)) continue;
            // the wires slap the snare-side head along their length, not a stick at one point: its upper tones more
            // (kThrowHeadTilt per octave above the main note), as in the recordings
            const double tilt = std::pow(std::max(1.0, A.freq[k] / d_->fMain), kThrowHeadTilt / 6.0206);
            const double amp = thHead_ * g * tilt * std::exp((1 - fr) * std::log(A.amp[k] + 1e-12) + fr * std::log(B.amp[k] + 1e-12));
            const double ph = k < A.phase.size() ? A.phase[k] : 0.0;
            const double dk = k < D.decay.size() ? D.decay[k] : (k < A.decay.size() ? A.decay[k] : 1.0);
            thZ_.push_back(amp * std::exp(C(0, ph)));
            thStep_.push_back(std::exp(C(-dk * decayMul(A.freq[k]), 2 * kPi * A.freq[k] * tune_) / sr_));
        }
    }
    thOn_ = on;
    thT_ = 0;
    thLeft_ = (int64_t) (2.5 * sr_);
}
void Drum::renderThrow(double* out, double* outR, int n)
{
    if (r_ && outR) r_->renderThrow(outR, nullptr, n);
    if (thLeft_ <= 0 || n <= 0) return;
    const size_t nb = thP_.size();
    if (thRow_.size() < (size_t) n * nb) thRow_.resize((size_t) n * nb);
    const double msS = 0.001 * sr_;
    const double tSnap = (thOn_ ? kThrowSnapMs : kThrowSnapOffMs) * msS, tRise = kThrowSwellMs * msS;
    const double sw = std::pow(10.0, kThrowSwellDb / 20.0);
    double tb[kThrowBounces + 1], gb[kThrowBounces + 1];
    tb[0] = tSnap; gb[0] = 1.0;
    for (int b = 0; b < kThrowBounces; ++b) { tb[b + 1] = tSnap + kThrowBounceMs[b] * msS; gb[b + 1] = std::pow(10.0, kThrowBounceDb[b] / 20.0); }
    double mx = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = (double) (thT_ + i);
        // the swell: up over tRise (a raised cosine), then ringing down; the snap and its bounces, each ringing down
        const double up = t < tRise ? 0.5 - 0.5 * std::cos(kPi * t / tRise) : 1.0;
        double* row = thRow_.data() + (size_t) i * nb;
        for (size_t j = 0; j < nb; ++j)
        {
            const double r = thR_[j] / sr_;
            const double e = sw * up * thP_[j] * std::exp(-r * std::max(0.0, t - tRise));
            double ev = 0;
            for (int b = 0; b <= kThrowBounces; ++b)
                if (t >= tb[b])
                {
                    const double dt = t - tb[b];
                    ev += gb[b] * (thP_[j] * ((1 - thTail_) * std::exp(-kThrowFastRate * dt / sr_) + thTail_ * std::exp(-r * dt))
                                   + thC_[j] * std::exp(-kThrowClickRate * dt / sr_));
                }
            row[j] = std::max(e, ev);
            mx = std::max(mx, e);
        }
    }
    if (mx > 1e-9) thNoise_.processEnv(out, n, thRow_.data(), (int) nb);
    // the head knocked at the snap (L only: a stereo drum's R channel has no bank of its own, the same tones go to both)
    const int64_t s0 = (int64_t) tSnap;
    if (! thZ_.empty())
        for (int i = 0; i < n; ++i)
            if (thT_ + i >= s0)
            {
                double y = 0;
                for (size_t k = 0; k < thZ_.size(); ++k) { y += thZ_[k].real(); thZ_[k] *= thStep_[k]; }
                out[i] += y;
                if (outR) outR[i] += y;
            }
    thT_ += n;
    thLeft_ -= n;
}
void Drum::buzzIdle(int n)
{
    for (size_t j = 0; j < bzEnv_.size() && j < bzRate_.size(); ++j) bzEnv_[j] *= std::exp(-bzRate_[j] * n / sr_);
    if (r_) r_->buzzIdle(n);
}
double Drum::contactK(Art art, double vel, double L) const
{
    // the table's k, bilinear in velocity and L (in log)
    const auto& tab = wc_->k[(size_t) art];
    const size_t nv = wc_->vels.size(), nL = wc_->Ls.size();
    if (nv < 2 || nL < 2 || tab.size() != nv * nL) return 1.0;
    double vi = 0;   // fractional index (vels descending)
    for (size_t i = 1; i < nv; ++i)
        if (vel >= wc_->vels[i] || i == nv - 1) { vi = (double) (i - 1) + clampd((wc_->vels[i - 1] - vel) / (wc_->vels[i - 1] - wc_->vels[i]), 0, 1); break; }
    double li = 0;
    for (size_t i = 1; i < nL; ++i)
        if (L <= wc_->Ls[i] || i == nL - 1) { li = (double) (i - 1) + clampd((L - wc_->Ls[i - 1]) / (wc_->Ls[i] - wc_->Ls[i - 1]), 0, 1); break; }
    const size_t i0 = std::min((size_t) vi, nv - 2), j0 = std::min((size_t) li, nL - 2);
    const double fv = vi - (double) i0, fl = li - (double) j0;
    const auto lk = [&](size_t i, size_t j) { return std::log(std::max(tab[i * nL + j], 1e-12)); };
    return std::exp((1 - fv) * ((1 - fl) * lk(i0, j0) + fl * lk(i0, j0 + 1)) + fv * ((1 - fl) * lk(i0 + 1, j0) + fl * lk(i0 + 1, j0 + 1)));
}
double Drum::wireStep(WireSim& w, double h, double hv, double pre, double fw)
{
    // the wire groups against the head (semi-implicit Euler, as the reference), the buzz's level
    const double dt = 1 / sr_, kc = std::pow(2 * kPi * wc_->fc, 2), cc = 2 * 0.3 * std::sqrt(kc);
    double F = 0;
    for (int i = 0; i < kWires; ++i)
    {
        const double om = 2 * kPi * fw * (0.85 + 0.3 * i / (kWires - 1));
        const double pen = h - w.y[i];
        const double fc = pen > 0 ? std::max(kc * pen + cc * (hv - w.v[i]), 0.0) : 0.0;
        w.v[i] += (-om * om * (w.y[i] + pre) - 2 * 0.02 * om * w.v[i] + fc) * dt;
        w.y[i] += w.v[i] * dt;
        F += fc;
    }
    F /= kWires;
    const double b = hpB0_ * F + w.hp1;
    w.hp1 = hpB1_ * F - hpA1_ * b + w.hp2;
    w.hp2 = hpB2_ * F - hpA2_ * b;
    const double b2 = b * b;
    const double e = sEb_ * b2 + w.e;  w.e = sEb_ * b2 - sEa_ * e;
    return std::sqrt(std::max(e, 0.0)) + 1e-12;
}
void Drum::contactGains(int n)
{
    if ((int) gBuf_.size() < n) { gBuf_.resize((size_t) n); fBuf_.resize((size_t) n); }
    const double L = wcL_, w = wcW_, k = wcK_, kf = wcK_ * std::pow(10.0, -wc_->xdb * L / 20), inv = 1 / std::max(wc_->hnorm * wcTrim_, 1e-12);
    for (int i = 0; i < n; ++i)
    {
        const double h = hBuf_[(size_t) i] * inv, hv = (h - hPrev_) * sr_;
        hPrev_ = h;
        const double Eb = wireStep(wSim_, h, hv, wcPre_, wcFw_);
        const double Ef = wireStep(wFit_, h, hv, wc_->pre, wc_->fw);
        const double rr = clampd(Eb / Ef, 0, 30);
        const double x = w == 1 ? rr : std::pow(rr, w);
        const double g = sGb_ * x + gS_;   // the wires' level, smoothed (from 1 at the hit)
        gS_ = sGb_ * x - sGa_ * g;
        gBuf_[(size_t) i] = k * g;
        const double xf = kf * x, es = s3b_ * xf + eS_;
        eS_ = s3b_ * xf - s3a_ * es;
        fBuf_[(size_t) i] = w * (1 - clampd(es, 0, 1));
    }
}
void Drum::updateWireFac()
{
    const double lost = rangeOff_ ? 0.0 : 1 - wireDampingKept(wireT_);   // a range (setWireRange): its own
    for (size_t k = 0; k < wireFac_.size(); ++k) wireFac_[k] = k < wireShare_.size() ? 1 - wireShare_[k] * lost : 1.0;
    magDirty_ = polesDirty_ = true;
}

void Drum::setTubeLen(double x)
{
    if (r_) r_->setTubeLen(x);
    tubeLen_ = clampd(x, 0.5, 2.0);
    if (isOctoban_ && d_->tubeCluster.size() == (size_t) K_)
        for (int k = 0; k < K_; ++k) tubefac_[(size_t) k] = d_->tubeCluster[(size_t) k] ? 1.0 / tubeLen_ : 1.0;
    polesDirty_ = true;
}

void Drum::gridRow(const std::vector<std::vector<double>>& grid, double r, std::vector<double>& out) const
{
    const int n = (int) grid.size();
    const double inv = std::round(1.0 / d_->gridStep);
    double x = clampd(r * inv, 0.0, (double) (n - 1));
    const double xr = std::round(x);
    if (std::fabs(x - xr) < 1e-9)
    {
        out = grid[(size_t) xr];
        return;
    }
    int i = (int) std::floor(x);
    if (i >= n - 1) i = n - 2;
    const double fr = x - i;
    const auto& a = grid[(size_t) i];
    const auto& b = grid[(size_t) i + 1];
    for (int k = 0; k < K_; ++k) out[(size_t) k] = (1 - fr) * a[(size_t) k] + fr * b[(size_t) k];
}

Drum::ShapeNow Drum::shapeAt(double vel) const
{
    ShapeNow s;
    const StrikeShape* t = strikeShape_;
    // the knob's default reaches here as 0.35f (0.3499999940...): within a millionth of r0 is r0 (its step is 0.005)
    if (t == nullptr || d_ == nullptr || std::fabs(strikePos_ - d_->r0) < 1e-6) return s;
    const double r0 = d_->r0;
    const bool out = strikePos_ > r0;
    const double w = out ? clampd((strikePos_ - r0) / (0.95 - r0), 0.0, 1.0) : clampd((r0 - strikePos_) / r0, 0.0, 1.0);
    if (w <= 0) return s;
    const double v = clampd(vel, StrikeShape::kVel[0], StrikeShape::kVel[StrikeShape::kVels - 1]);
    int i = 0;
    while (i < StrikeShape::kVels - 2 && v > StrikeShape::kVel[i + 1]) ++i;
    const double f = (v - StrikeShape::kVel[i]) / (StrikeShape::kVel[i + 1] - StrikeShape::kVel[i]);
    const auto& db = out ? t->edgeDb : t->centreDb;
    const double* ring = out ? t->edgeRing : t->centreRing;
    for (int b = 0; b < StrikeShape::kBands; ++b)
    {
        s.db[b] = w * ((1 - f) * db[i][b] + f * db[i + 1][b]);
        s.ring[b] = w * ring[b];
    }
    s.on = true;
    return s;
}
double Drum::shapeBand(const double* v, double f)
{
    const double x = std::log2(std::max(f, 1.0) / StrikeShape::kBandHz[0]);
    if (x <= 0) return v[0];
    if (x >= StrikeShape::kBands - 1) return v[StrikeShape::kBands - 1];
    const int b = (int) x;
    const double u = x - b;
    return (1 - u) * v[b] + u * v[b + 1];
}

void Drum::strikeGain(double r, Art art, std::vector<double>& g) const
{
    const auto& grid = d_->strikeGainGrid[(size_t) art];
    // the bass drums: their grid plays only through the plugin's Beater Height (setKickStrike;
    // at r0, as the prototype, 1)
    if (r == d_->r0 || grid.empty())
    {
        std::fill(g.begin(), g.end(), 1.0);
        return;
    }
    gridRow(grid, r, g);
}

void Drum::contactDamp(double vel, Art art, std::vector<double>& fac, double& tc)
{
    double r;
    if (isKick_) { r = 0.05; tc = 4.5e-3 * std::pow(vel + 0.1, -0.2); }
    else if (art == Art::Rim) { r = tomRim_ && ! tomRimL_.empty() ? strikePos_ : 0.9; tc = 1.5e-3 * std::pow(vel + 0.1, -0.2); }
    else if (art == Art::Side) { r = 0.55; tc = 5e-3; }
    else { r = strikePos_; tc = 2.0e-3 * std::pow(vel + 0.1, -0.2); }
    gridRow(d_->shape2Grid, r, fac);          // fac holds s2 here
    const double v = 0.4 + 0.6 * vel;
    for (int k = 0; k < K_; ++k)
    {
        const double s2 = clampd(fac[(size_t) k], 0, 1);
        fac[(size_t) k] = std::exp(-v * s2 * (0.2 + 0.74 * std::min(F_[(size_t) k] * tune_ * tc, 3.0)));
    }
}

Drum::Transient& Drum::newTransient()
{
    if (nTr_ < kMaxTransients) return tr_[(size_t) nTr_++];
    // full: replace the oldest
    int oldest = 0;
    for (int i = 1; i < nTr_; ++i) if (tr_[(size_t) i].pos > tr_[(size_t) oldest].pos) oldest = i;
    return tr_[(size_t) oldest];
}
Drum::Pulse& Drum::newPulse()
{
    if (nPulse_ < kMaxPulses) return pulses_[(size_t) nPulse_++];
    int oldest = 0;
    for (int i = 1; i < nPulse_; ++i) if (pulses_[(size_t) i].pos > pulses_[(size_t) oldest].pos) oldest = i;
    return pulses_[(size_t) oldest];
}
Drum::Burst& Drum::newBurst()
{
    if (nBurst_ < kMaxBursts) return bursts_[(size_t) nBurst_++];
    int oldest = 0;
    for (int i = 1; i < nBurst_; ++i) if (bursts_[(size_t) i].pos > bursts_[(size_t) oldest].pos) oldest = i;
    return bursts_[(size_t) oldest];
}

void Drum::strike(double vel, Art art)
{
    if (r_)
    {
        r_->bankActive_ = bankActive_;   // R reads whether the (shared) bank rings: its re-strike damping of the
        r_->twinActive_ = twinActive_;   // noise layer and contact modes follows it, as L's does
        r_->strike(vel, art);
    }
    nFadeLeft_ = 0;   // a felt hit's noise fade still running ends here (env_ holds the whole level)
    nEm_ = 1.0;
    std::fill(nAdd_.begin(), nAdd_.end(), 0.0);
    useArt(art);
    art = art_;
    const std::vector<Layer>& L = *L_;
    if (lugHasPending_) applyLugTones();   // the lug tones set since the last hit (setLugTones)
    const size_t K = (size_t) K_, S = (size_t) twN_;
    vel = clampd(vel, 0.0, 1.0);
    const bool twinsOn = (lug_ > 0 || twinActive_ || lugT_ != nullptr) && S > 0;
    // the rim shot's stick on the hoop (setRimContact): its half-sine force's spectrum, 1 when off
    const double rimTau = (art == Art::Rim && rimTau0_ > 0)
                              ? rimTau0_ * std::pow((kStickVmin + (kStickVmax - kStickVmin) * vel) / kStickVmax, -0.2) : 0.0;
    const auto rimF = [rimTau](double f) {
        if (rimTau <= 0) return 1.0;
        const double x = 2 * f * rimTau;
        if (std::abs(x - 1) < 1e-6) return 0.25 * kPi;
        return std::abs(std::cos(0.5 * kPi * x) / (1 - x * x));
    };
    const auto crack = [&](double f) { return (rimTau > 0 || rimCrack_ != 1.0) && art == Art::Rim && f < rimCrackHz_ ? rimCrack_ : 1.0; };

    // ---- re-strike damping: the stick loads what is already ringing
    if (restrike_ && bankActive_)
    {
        std::vector<double>& fac = scratchA_;
        double tc = 0;
        contactDamp(vel, art, fac, tc);
        if (! noBank_)   // a stereo drum's R channel has no bank of its own (L's holds the one bank)
        {
            if (! (zrmValid_ && rmLeft_ > 0)) std::fill(zrm_.begin(), zrm_.end(), C(0));
            for (size_t k = 0; k < K; ++k) zrm_[k] += z_[k] * (1 - fac[k]);
            zrmValid_ = true;
        }
        if (twinsOn && ! noBank_)
        {
            if (! (zrmtValid_ && rmLeft_ > 0)) std::fill(zrmt_.begin(), zrmt_.end(), C(0));
            for (size_t s = 0; s < S; ++s) zrmt_[s] += zt_[s] * (1 - fac[(size_t) twSlot_[s]]);
            zrmtValid_ = true;
        }
        rmTot_ = std::max(1, (int) (tc * sr_));
        rmLeft_ = rmTot_;
        const double em = 0.5 + 0.5 * (1 - 0.5 * vel);        // wires re-seat under the new hit
        for (auto& e : env_) e *= em;
        nEm_ = em;   // faded along the felt's contact (renderNoiseRun) when the noise fades in
        // the previous hits' short contact modes are loaded by the stick too
        const double v = 0.4 + 0.6 * vel;
        for (int t = 0; t < nTr_; ++t)
        {
            Transient& tr = tr_[(size_t) t];
            if (tr.nRamps == 4)
            {
                // fold the oldest ramp in early (rare: four re-strikes within one contact time)
                for (int q = 0; q < tr.nm; ++q) tr.c[q] *= tr.fac[0][q];
                for (int r = 1; r < 4; ++r) { tr.ramps[r - 1] = tr.ramps[r]; std::memcpy(tr.fac[r - 1], tr.fac[r], sizeof(tr.fac[r])); }
                tr.nRamps = 3;
            }
            Ramp& rp = tr.ramps[tr.nRamps];
            rp.start = tr.pos;
            rp.len = std::max(1, (int) (tc * sr_));
            for (int q = 0; q < tr.nm; ++q)
                tr.fac[tr.nRamps][q] = std::exp(-v * 0.3 * (0.2 + 0.74 * std::min(tr.f[q] * tune_ * tc, 3.0)));
            ++tr.nRamps;
        }
    }

    // ---- hit-to-hit variation
    double tilt = 0, pos = strikePos_;
    // Hit Variation: the radius's and the angle's spread (at 0.25 exactly as before)
    const double hv = hitVar_;
    const double sdR = hitSpreadR(hv, sizeIn_);
    const double wander = hv <= 0.25 ? lugWander_ * (hv / 0.25) : lugWander_ + (0.6 - lugWander_) * ((hv - 0.25) / 0.75);
    // the bass drums vary not at all from hit to hit (Kris, 2026-12-22): no strength, brightness or angle jitter.
    // The other drums (Kris, 2026-12-23): all of it under Hit Variation, sv = hv / 0.25 (1 at the default 25 %, 4 at
    // 100 %, none at 0): the strength, the stick's contact (a tilt of the upper tones and of the stick attack), where it
    // lands (the radius: toward the centre's sound or the edge's, the edge tones without the dead zone), and a rim
    // shot's crack or a cross stick's knock
    const double sv = hv / 0.25;
    double crackDb = 0, dR = 0;
    if (variation_ && ! isKick_)
    {
        vel = clampd(vel + kVarVel * sv * vrng_.normal(), 0.0, 1.0);
        tilt = kVarTilt * sv * vrng_.normal();           // dB per octave above 2x the main mode
        if (art == Art::Head) { dR = sdR * vrng_.normal(); pos = clampd(strikePos_ + dR, 0.0, 0.95); }
        else crackDb = kVarCrackDb * sv * vrng_.normal();
    }
    // the stick attack's share of the tilt (its contact) and the crack, by frequency
    const auto varAtk = [&](double f) {
        double g = crackDb != 0 ? std::pow(10.0, crackDb / 20.0) : 1.0;
        if (tilt != 0) g *= std::pow(10.0, tilt * std::log2(std::max(f / (2 * d_->fMain), 1.0)) / 20.0);
        return g;
    };
    lastPos_ = pos;
    {
        // the angle drawn when Lug Detune is off (it is not heard then): its own generator
        drawRng_ ^= drawRng_ << 13; drawRng_ ^= drawRng_ >> 17; drawRng_ ^= drawRng_ << 5;
        const double u1 = ((drawRng_ >> 8) + 0.5) / 16777216.0;
        drawRng_ ^= drawRng_ << 13; drawRng_ ^= drawRng_ >> 17; drawRng_ ^= drawRng_ << 5;
        const double u2 = ((drawRng_ >> 8) + 0.5) / 16777216.0;
        lastAngle_ = (variation_ && ! isKick_) ? wander * std::sqrt(-2 * std::log(u1)) * std::cos(2 * kPi * u2) : 0.0;
    }

    // CALFTONE and the felt beater, modelled (setCalf, setFeltBeater): the softer contact's force at
    // this hit (the head's strike only), and what calf's heavier head changes (not a rim shot's hoop parts)
    const bool calfOn = calf_, feltOn = felt_ && isKick_;
    const bool calfHead = calfOn && art != Art::Side;          // the heavier head, its loss (partials)
    const double mu = calfHead ? calfT_.massRatio : 1.0;
    int nC = 0;
    if (art == Art::Head && (calfOn || feltOn) && ! contactF_.empty())
    {
        const double R = isKick_ ? kBeaterFace : kStickTip;
        const double m = isKick_ ? (feltOn ? kFeltMass : kBeaterMass) : kStickMass;
        const double v0 = isKick_ ? kBeaterVmin + (kBeaterVmax - kBeaterVmin) * clampd(vel, 0.0, 1.0)
                                  : kStickVmin + (kStickVmax - kStickVmin) * clampd(vel, 0.0, 1.0);
        const double Kp = 4.0 / 3.0 * calfT_.padE / (1 - kPadPoisson * kPadPoisson) * std::sqrt(R);
        if (calfOn && feltOn) nC = contactPulse(m, v0, Kp, kPadP, kPadLambda, kFeltK, kFeltP, kFeltLambda);
        else if (calfOn) nC = contactPulse(m, v0, Kp, kPadP, kPadLambda, 0, 0, 0);
        else nC = contactPulse(m, v0, kFeltK, kFeltP, kFeltLambda, 0, 0, 0);
    }
    const bool driven = nC > 0;
    // the felt beater on noise already running (the band filters swinging since an earlier hit): its noise fades in
    // over the contact (from rest, the filters build it up themselves, and the hit plays as before)
    const bool feltFade = driven && feltOn && extG_ == nullptr && ! noise_.atRest();
    const double dtC = 1 / sr_;
    const int Lmask = oneShot_.empty() ? 0 : (int) oneShot_.size() - 1;
    // a mode of per-sample pole p under the contact's force: contactB_[j] = B(j - 1), B(n) = sum over
    // m > n of f[m] q^(m - n - 1), q = 1 / p; returns F = dt B(-1) (its recorded amplitude's factor)
    const auto drive = [&](C pz) {
        const C q = 1.0 / pz;
        C b = 0;
        contactB_[(size_t) nC] = 0;
        for (int n = nC - 1; n >= 0; --n) { b = contactF_[(size_t) n] + q * b; contactB_[(size_t) n] = b; }
        return dtC * b;
    };
    // its one-shot (after drive): what it plays while driven less its free ring, -Re(A dt B(n)) for the
    // bank's modes (they step before their first output), -Re(A dt B(n) / p) for the transients'
    const auto oneShotMode = [&](C Arec, C pz, bool bank) {
        const C kk = bank ? Arec * dtC : Arec * dtC / pz;
        for (int n = 0; n < nC; ++n)
            oneShot_[(size_t) ((oneShotPos_ + n) & Lmask)] -= (kk * contactB_[(size_t) n + 1]).real();
    };
    // |F| at a frequency (the noise bands, the burst)
    const auto Fmag = [&](double f) {
        const C w = std::exp(C(0, -2 * kPi * f / sr_));
        C acc = 0, e = 1;
        for (int n = 0; n < nC; ++n) { acc += contactF_[(size_t) n] * e; e *= w; }
        return std::abs(acc) * dtC;
    };
    const auto modePole = [&](double f, double d) { return std::exp(C(-d, 2 * kPi * f) / sr_); };
    double eRec = 0, eNew = 0;   // the head partials' energy before and after (a snare's wires follow it)
    if (calfSplit_) std::fill(calfE0_.begin(), calfE0_.end(), 0.0), std::fill(calfE1_.begin(), calfE1_.end(), 0.0);

    // ---- layer interpolation
    const int nl = (int) L.size();
    const double lp = (1 - vel) * (nl - 1);
    const int i = (int) std::floor(lp), i2 = std::min(i + 1, nl - 1);
    const double fr = lp - i;
    const Layer& A = L[(size_t) i];
    const Layer& B = L[(size_t) i2];
    // Wire Tension's range (setWireRange): the wires-off model's same layers, s on its curve
    const std::vector<Layer>* Loff = rangeOff_ ? &rangeOff_->arts[(size_t) art] : nullptr;
    const bool ranged = Loff && Loff->size() == L.size() && (*Loff)[0].decay.size() == K;
    const Layer* offA = ranged ? &(*Loff)[(size_t) i] : nullptr;
    const Layer* offB = ranged ? &(*Loff)[(size_t) i2] : nullptr;
    const double rs = ranged ? rangeS() : 0.5;
    // the loose wires (setWireContact): past the default the head comes toward the target, u = L
    const double wl = ranged ? wireLoose() : 0.0;
    // (the main Snare's wires-on model in Wire Tension's crossfade keeps its own tones: setWiresStay)
    const double hu = wl > 0 && wc_ != nullptr && ! stay_ ? wc_->headU * wl : 0.0;
    const auto ampA = [&](size_t k) { return hu > 0 ? (1 - hu) * A.amp[k] + hu * offA->amp[k] : A.amp[k]; };
    const auto ampB = [&](size_t k) { return hu > 0 ? (1 - hu) * B.amp[k] + hu * offB->amp[k] : B.amp[k]; };
    // a cross stick on the wood hoops: its level matched to the die-cast one (setWoodHoops)
    const bool wood = wood_ && art == Art::Side;
    // the rim shot and the head on the wood hoops (kWoodTone; die-cast: as before)
    const bool woodRim = wood_ && art == Art::Rim;
    const bool woodHead = wood_ && art == Art::Head;
    const WoodTone& wt = *wt_;
    // the hoop from its material (setHoopMaterial): the rim shot's hoop and contact parts against die-cast zinc's
    const bool matOn = hoopMat_ != nullptr && hoopKind_.size() == K;
    const bool matRim = matOn && art == Art::Rim;
    const HoopMaterial& hz = kHoopZinc;
    const double hfR = matOn ? std::sqrt((hoopMat_->E / hoopMat_->rho) / (hz.E / hz.rho)) : 1.0;   // its modes' pitch
    const double hM = matOn ? (hz.rho * hz.area) / (hoopMat_->rho * hoopMat_->area) : 1.0;         // die-cast's mass / its
    const double dEta = matOn ? hoopMat_->eta - hz.eta : 0.0;
    const double v0Rim = kStickVmin + (kStickVmax - kStickVmin) * vel;
    const double tauZ = matRim ? rimContactTau(hz, v0Rim) : 0.0, tauM = matRim ? rimContactTau(*hoopMat_, v0Rim) : 0.0;
    const auto contactS = [](double x) { return 1.0 / std::sqrt(1 + 0.621 * x * x * x * x); };
    // its contact's force at fNew against die-cast's at fOld (both unit impulses)
    const auto matR = [&](double fNew, double fOld) { return matRim ? contactS(2 * fNew * tauM) / contactS(2 * fOld * tauZ) : 1.0; };
    // V3's level (WireContact::lvl): the hit at the default's loudness wherever the knob is
    const double lvlTrim = ranged && ! stay_ ? wireLevel(art, vel) : 1.0;
    const double hg = stay_ ? headGain_ : 1.0;   // setWiresStay: the head's share
    const double gainC = hitGain_ * artTrim_[(size_t) art] * std::pow(10.0, -velRange_ * std::pow(1 - vel, 1.3) / 20.0)
                        * (wood ? std::pow(10.0, woodHoopsTrimDb() / 20.0) : 1.0)
                        * (woodRim ? std::pow(10.0, woodRimTrimDb() / 20.0) : 1.0)
                        // strike position: the whole hit edgeRimDb quieter at the rim, by the edge tones' weight (prototype/engine.py
                        // edge_rim_db; the gong drum, Kris 2026-12-22); none at and round r0
                        * ((d_->edgeRimDb != 0 && art == Art::Head && ! isKick_ && ! A.edge.empty() && ! B.edge.empty())
                               ? std::pow(10.0, d_->edgeRimDb * clampd((pos - (d_->r0 + kEdgeDead)) / (0.95 - (d_->r0 + kEdgeDead)), 0.0, 1.0) / 20.0)
                               : 1.0);
    const double gain = lvlTrim * gainC;   // the stick's transient keeps gainC (the click block)

    std::vector<double>& sg = scratchB_;
    if (art != Art::Side) strikeGain(pos, art, sg);
    else std::fill(sg.begin(), sg.end(), 1.0);
    std::vector<double>& amp = scratchC_;
    // each mode's start: the prototype's (log amplitude, the nearer layer's phase) or, with the
    // layer blend on, the straight blend of the two layers' start states
    std::vector<double>& ph = scratchPh_;
    // a layer's band gain (addLayerGain): its slot amplitude before the blend
    const auto lg = [&](int layer, const Layer& ly, size_t k) {
        double g = 1;
        for (const auto& q : layerGains_)
            if (q.art == art && q.layer == layer && ly.freq[k] >= q.lo && ly.freq[k] < q.hi) g *= q.g;
        return g;
    };
    const bool anyLg = ! layerGains_.empty();
    if (layerBlend_)
        for (size_t k = 0; k < K; ++k)
        {
            const double ga = anyLg ? lg(i, A, k) : 1.0, gb = anyLg ? lg(i2, B, k) : 1.0;
            const C z0 = (1 - fr) * cpol(ampA(k) * ga, A.phase[k]) + fr * cpol(ampB(k) * gb, B.phase[k]);
            amp[k] = std::abs(z0);
            ph[k] = amp[k] > 0 ? std::arg(z0) : A.phase[k];
        }
    else
    {
        const std::vector<double>& near = fr < 0.5 ? A.phase : B.phase;
        for (size_t k = 0; k < K; ++k)
        {
            const double ga = anyLg ? lg(i, A, k) : 1.0, gb = anyLg ? lg(i2, B, k) : 1.0;
            // a stereo drum's layers hold the shared amplitude x |u_dom| (bank_scale): blended in the shared amplitude's
            // own scale, as the prototype blends it (its 1e-9 floor sits there)
            const double sc = k < d_->bankScale.size() && d_->bankScale[k] > 0 ? d_->bankScale[k] : 1.0;
            amp[k] = sc * std::exp((1 - fr) * std::log(ampA(k) * ga / sc + 1e-9) + fr * std::log(ampB(k) * gb / sc + 1e-9));
            ph[k] = near[k];
        }
    }
    for (size_t k = 0; k < K; ++k)
    {
        double a = amp[k];
        if (art == Art::Rim && woodKind_[k] != 1) a *= rimRing_;   // a rim shot drives the drum harder (not the hoop's own ring)
        if (rimTau > 0) a *= rimF((1 - fr) * A.freq[k] + fr * B.freq[k]);
        if (tilt != 0)
            a *= std::pow(10.0, tilt * std::log2(std::max(A.freq[k] / (2 * d_->fMain), 1.0)) / 20.0);
        amp[k] = gain * hg * a * sg[k];
        if (matRim && hoopKind_[k] != 0)
        {
            // the hoop's own mode, as the lighter hoop moves, at its pitch; the shell through the hoop; both driven by its contact
            const double f0 = (1 - fr) * A.freq[k] + fr * B.freq[k];
            amp[k] *= hoopKind_[k] == 1 ? hM * matR(f0 * hfR, f0) : matR(f0, f0);
        }
        if (woodRim)
            amp[k] *= woodKind_[k] == 1 ? wt.hoopA : (woodKind_[k] == 2 ? wt.bodyA : 1.0);
        else if (woodHead && A.freq[k] > 1500)
            amp[k] *= std::pow(10.0, wt.headHiDb * std::min((A.freq[k] - 1500) / 1500.0, 1.0) / 20.0);
        if (calfHead && ! (art == Art::Rim && woodKind_[k] != 0))
        {
            // the head's partial: the heavier head, and (the head's strike) driven by the softer contact
            const double a0 = amp[k];
            amp[k] /= mu;
            if (driven)
            {
                const double f = ((1 - fr) * A.freq[k] + fr * B.freq[k]) * tune_;
                const double dk = (1 - fr) * A.decay[k] + fr * B.decay[k] + calfLoss(f);
                const C pz = modePole(f, dk), Arec = cpol(amp[k], ph[k]);
                const C An = Arec * drive(pz);
                oneShotMode(shared_ ? Arec * cL_[k] : Arec, pz, true);
                amp[k] = std::abs(An);
                ph[k] = amp[k] > 0 ? std::arg(An) : ph[k];
            }
            const double cl2 = shared_ ? cLabs_[k] * cLabs_[k] : 1.0;   // a stereo drum: as its L channel hears it
            eRec += a0 * a0 * cl2;
            eNew += amp[k] * amp[k] * cl2;
            calfE0_[k] = a0 * a0 * cl2; calfE1_[k] = amp[k] * amp[k] * cl2; calfFq_[k] = (1 - fr) * A.freq[k] + fr * B.freq[k];
        }
        else if (driven)
        {
            // the felt beater alone on a Standard head
            const double f = ((1 - fr) * A.freq[k] + fr * B.freq[k]) * tune_, dk = (1 - fr) * A.decay[k] + fr * B.decay[k];
            const C pz = modePole(f, dk), Arec = cpol(amp[k], ph[k]);
            const C An = Arec * drive(pz);
            oneShotMode(shared_ ? Arec * cL_[k] : Arec, pz, true);
            const double cl2 = shared_ ? cLabs_[k] * cLabs_[k] : 1.0;
            eRec += amp[k] * amp[k] * cl2;
            amp[k] = std::abs(An);
            ph[k] = amp[k] > 0 ? std::arg(An) : ph[k];
            eNew += amp[k] * amp[k] * cl2;
        }
    }
    // the cross stick drives the head under it (setCrossStickHead): the head hit's tones at the strike position, each by
    // its mode's shape there, `share` under a head hit, energy-added to the cross stick's own
    const bool xsOn = art == Art::Side && xs_.share > 0 && d_->hasArt(Art::Head) && ! d_->shape2Grid.empty();
    int xi = 0, xi2 = 0, xsNC = 0;
    double xfr = 0, xsGainH = 0, xsMotion = 1;
    ShapeNow xsShape;
    if (xsOn)
    {
        const auto& HL = d_->arts[(size_t) Art::Head];
        const int nh = (int) HL.size();
        const double lph = (1 - vel) * (nh - 1);
        xi = (int) std::floor(lph);
        xi2 = std::min(xi + 1, nh - 1);
        xfr = lph - xi;
        xsGainH = hitGain_ * artTrim_[(size_t) Art::Head] * std::pow(10.0, -velRange_ * std::pow(1 - vel, 1.3) / 20.0) * xs_.share * hg;
        gridRow(d_->shape2Grid, pos, xsG_);
        gridRow(d_->shape2Grid, d_->r0, xsS0_);
        const double cap = std::pow(10.0, xs_.capDb / 20.0);
        for (size_t k = 0; k < K; ++k)
            xsG_[k] = std::min(cap, std::sqrt(std::max(xsG_[k], 0.0) / std::max(xsS0_[k], 1e-9)));
        xsShape = shapeAt(vel);   // the head hit's strike position by frequency there (setStrikeShape)
        const Layer& HA = HL[(size_t) xi];
        const Layer& HB = HL[(size_t) xi2];
        // the stick pressed into the head as its shaft meets the rim: a soft contact about contactMs long
        if (xs_.contactMs > 0 && ! contactF_.empty() && nC == 0)
        {
            const double v0 = kStickVmin + (kStickVmax - kStickVmin) * vel;
            const double T = xs_.contactMs * 1e-3, Kx = kStickMass / std::pow(T / (3.218 * std::pow(v0, -0.2)), 2.5);
            xsNC = nC = contactPulse(kStickMass, v0, Kx, 1.5, 0.3, 0, 0, 0);
        }
        const double f0 = xsNC > 0 ? std::max(Fmag(d_->fMain * tune_), 1e-6) : 1.0;   // the main note as loud as without it
        double e0 = 0, e1 = 0;
        std::fill(xsW_.begin(), xsW_.end(), 0.0);
        for (size_t k = 0; k < K; ++k)
        {
            const double sc = k < d_->bankScale.size() && d_->bankScale[k] > 0 ? d_->bankScale[k] : 1.0;
            double ah = sc * std::exp((1 - xfr) * std::log(HA.amp[k] / sc + 1e-9) + xfr * std::log(HB.amp[k] / sc + 1e-9));
            if (ah < 1e-8 * sc) continue;
            e0 += ah * ah;
            ah *= xsGainH * xsG_[k];
            const double ag = ah;   // by the shapes alone
            if (xsShape.on) ah *= std::pow(10.0, shapeBand(xsShape.db, (1 - xfr) * HA.freq[k] + xfr * HB.freq[k]) / 20.0);
            double phH = xfr < 0.5 ? HA.phase[k] : HB.phase[k];
            if (xsNC > 0)   // the head's tone builds up over the contact, its upper tones less
            {
                const double fh = ((1 - xfr) * HA.freq[k] + xfr * HB.freq[k]) * tune_;
                const double dh = (1 - xfr) * HA.decay[k] + xfr * HB.decay[k];
                const C pz = modePole(fh, dh), Arec = cpol(ah, phH);
                const C An = Arec * drive(pz) / f0;
                oneShotMode(shared_ ? Arec * cL_[k] / f0 : Arec / f0, pz, true);
                ah = std::abs(An);
                phH = ah > 0 ? std::arg(An) : phH;
            }
            // the motion: by the shapes alone, or as driven by the contact (its tones as they ring)
            if (xsGainH > 0) e1 += xsNC > 0 ? (ah / xsGainH) * (ah / xsGainH) : (ag / xsGainH) * (ag / xsGainH);
            const double a0 = amp[k];
            if (a0 < 1e-3 * ah) ph[k] = phH;
            amp[k] = std::sqrt(a0 * a0 + ah * ah);
            xsW_[k] = amp[k] > 0 ? (ah * ah) / (amp[k] * amp[k]) : 0.0;   // the head's share of the slot
        }
        xsMotion = e0 > 0 ? std::sqrt(e1 / e0) : 1.0;   // the head's motion against its hit at r0: its noise, the wires
    }
    // strike position's level by frequency (setStrikeShape): each tone at its own (the model's) frequency
    const ShapeNow shape = art == Art::Head && ! isKick_ ? shapeAt(vel) : ShapeNow {};
    if (shape.on)
        for (size_t k = 0; k < K; ++k)
            amp[k] *= std::pow(10.0, shapeBand(shape.db, (1 - fr) * A.freq[k] + fr * B.freq[k]) / 20.0);
    // new hit's mode amplitudes; with uneven lug tension the split pairs share them by strike angle
    if (lugT_ != nullptr)
    {
        // the lug tones (setLugTones): each slot's hit shared between its main tone and its extra tones as the stick at
        // its angle drives each (lugs::Tones: a share c_j at this angle, the slot's energy kept: c_j / |c|)
        const lugs::Tones& T = *lugT_;
        const double dth = (variation_ && ! isKick_) ? wander * vrng_.normal() : 0.0;
        const double th = lugs::kStrikeAngle + dth;
        if (! isKick_) lastAngle_ = dth;                             // heard: where it landed
        bool any = false;
        for (size_t k = 0; k < K; ++k)
        {
            const double a = T.amp[k];
            if (T.plain[k]) { lugFac_[k] = a; amp[k] *= a; continue; }
            const double cs = std::cos(T.m[k] * th), sn = std::sin(T.m[k] * th);
            const int j0 = T.first[k], j1 = T.first[k + 1];
            const double c0 = std::max(0.0, T.pcc[k] * cs * cs + T.pss[k] * sn * sn + 2 * T.pcs[k] * cs * sn);
            double sum = c0;
            for (int j = j0; j < j1; ++j)
            {
                twFac_[(size_t) j] = std::max(0.0, T.tcc[(size_t) j] * cs * cs + T.tss[(size_t) j] * sn * sn + 2 * T.tcs[(size_t) j] * cs * sn);
                sum += twFac_[(size_t) j];
            }
            if (sum <= 1e-12)
            {
                lugFac_[k] = a; amp[k] *= a;
                for (int j = j0; j < j1; ++j) twFac_[(size_t) j] = 0;
                continue;
            }
            double n2 = (c0 / sum) * (c0 / sum);
            for (int j = j0; j < j1; ++j) n2 += (twFac_[(size_t) j] / sum) * (twFac_[(size_t) j] / sum);
            const double g = a / (sum * std::sqrt(n2));
            lugFac_[k] = c0 * g;
            const C b = cpol(amp[k], ph[k]);
            for (int j = j0; j < j1; ++j)
            {
                twFac_[(size_t) j] *= g;
                if (! noBank_) zt_[(size_t) j] += b * twFac_[(size_t) j];
            }
            amp[k] *= lugFac_[k];
            any = any || j1 > j0;
        }
        if (any) twinActive_ = true;
    }
    else if (lug_ > 0 && S > 0)
    {
        const double dth = (variation_ && ! isKick_) ? wander * vrng_.normal() : 0.0;
        const double th = d_->lug.theta + dth;
        if (! isKick_) lastAngle_ = dth;                             // heard: where it landed
        for (size_t s = 0; s < S; ++s)
        {
            const size_t k = (size_t) d_->lug.slots[s];
            const double dl = d_->lug.m[s] * (th - d_->lug.phi[s]);
            amp[k] *= lugBoost_;                                     // Lug Detune's character: louder split overtones
            const C b = cpol(amp[k], ph[k]);
            if (! noBank_) zt_[s] += b * std::sin(dl);
            amp[k] *= std::cos(dl);
        }
        twinActive_ = true;
    }
    // strike position's edge tones (Kris, 2026-12-21; prototype/engine.py EDGE_DEAD): a head hit past the dead zone
    // beyond the as-recorded strike adds the layers' edge amplitudes in proportion w (1 at 0.95), and the low modes
    // (below 3.6x the main note) ring shorter, their decay rate x (1 + edgeAlpha w); at and round r0 nothing changes
    // Hit Variation's outward scatter brings the edge tones in without the dead zone: kVarEdge x the scatter's share of
    // the way to the rim (a hit landing 0.02 out: about a tenth of the rim's edge tones)
    const bool edgeData = art == Art::Head && ! isKick_ && ! A.edge.empty() && ! B.edge.empty();
    const double edgeW = edgeData
                             ? std::max(clampd((pos - (d_->r0 + kEdgeDead)) / (0.95 - (d_->r0 + kEdgeDead)), 0.0, 1.0),
                                        dR > 0 ? clampd(kVarEdge * dR / (0.95 - d_->r0), 0.0, 1.0) : 0.0)
                             : 0.0;
    for (size_t k = 0; k < K; ++k)
    {
        if (! noBank_) z_[k] += cpol(amp[k], ph[k]);
        F_[k] = (1 - fr) * A.freq[k] + fr * B.freq[k];
        D_[k] = (1 - fr) * A.decay[k] + fr * B.decay[k];
        if (matOn && hoopKind_[k] == 1)
        {
            // the hoop's own mode (every hit, so a ringing one keeps its pitch): its mounting's loss at the same Q, and its own
            F_[k] *= hfR;
            D_[k] = D_[k] * hfR + kPi * F_[k] * dEta;
        }
        if (hu > 0)   // the loose wires: each layer's decay rate toward the target's (as the reference: per layer, then blended)
            D_[k] = (1 - fr) * A.decay[k] * std::pow(offA->decay[k] / A.decay[k], hu) + fr * B.decay[k] * std::pow(offB->decay[k] / B.decay[k], hu);
        if (edgeW > 0 && F_[k] < 3.6 * d_->fMain) D_[k] *= 1 + d_->edgeAlpha * edgeW;
        if (shape.on) D_[k] *= std::exp(-shapeBand(shape.ring, F_[k]));   // setStrikeShape: its ring
        if (xsOn && xs_.tones && xsW_[k] > 0)   // setCrossStickHead: the head's tone and ring by its share of the slot
        {
            const auto& HL = d_->arts[(size_t) Art::Head];
            const Layer& HA = HL[(size_t) xi];
            const Layer& HB = HL[(size_t) xi2];
            const double fh = (1 - xfr) * HA.freq[k] + xfr * HB.freq[k];
            double dh = (1 - xfr) * HA.decay[k] + xfr * HB.decay[k];
            if (xsShape.on) dh *= std::exp(-shapeBand(xsShape.ring, fh));
            const double w = xsW_[k];
            F_[k] = (1 - w) * F_[k] + w * fh;
            D_[k] = std::pow(std::max(D_[k], 1e-9), 1 - w) * std::pow(std::max(dh, 1e-9), w);
        }
        gw_[k] = hasGw_ ? (1 - fr) * A.glideW[k] + fr * B.glideW[k] : 1.0;
        if (ranged)
        {
            // Wire Tension's range: the slot's decay rate through its three anchors (setWireRange)
            const double lA = F_[k] < 600 ? std::log(kRangeBodyTight) : 0.0;
            const double lC = F_[k] < 1500 ? (1 - rangeKept_) * std::log(((1 - fr) * offA->decay[k] + fr * offB->decay[k]) / D_[k]) : 0.0;
            D_[k] *= std::exp(pchip3(lA, 0.0, lC, rs));
        }
        if (woodRim && woodKind_[k] == 1) D_[k] *= wt.hoopD;
        else if (woodHead && F_[k] > 1200) D_[k] *= wt.headD;
        // CALFTONE: the head's internal loss (not a rim shot's hoop partials)
        if (calfOn && ! (art == Art::Rim && woodKind_[k] != 0))
            D_[k] += calfLoss(F_[k] * tune_);
    }
    if (edgeW > 0 && ! noBank_)
    {
        const std::vector<double>& nearPh = fr < 0.5 ? A.phase : B.phase;
        for (size_t k = 0; k < K; ++k)
        {
            if (A.edge[k] == 0 && B.edge[k] == 0) continue;
            C ec(0);
            if (layerBlend_)
                ec = gain * hg * edgeW * ((1 - fr) * cpol(A.edge[k], A.phase[k]) + fr * cpol(B.edge[k], B.phase[k]));
            else if (A.edge[k] > 0 && B.edge[k] > 0)
                ec = cpol(gain * hg * edgeW * std::exp((1 - fr) * std::log(A.edge[k] + 1e-12) + fr * std::log(B.edge[k] + 1e-12)), nearPh[k]);
            else
                continue;
            if (shape.on) ec *= std::pow(10.0, shapeBand(shape.db, F_[k]) / 20.0);   // setStrikeShape
            if (lugT_ == nullptr) { z_[k] += ec; continue; }
            // the lug tones: the edge tones shared as the hit
            z_[k] += ec * lugFac_[k];
            if (! lugT_->plain[k])
                for (int j = lugT_->first[k]; j < lugT_->first[k + 1]; ++j) zt_[(size_t) j] += ec * twFac_[(size_t) j];
        }
    }
    // ring caps (addRingCap): the stray long rings of this articulation shortened
    for (const auto& rc : ringCaps_)
        if (rc.art == art)
            for (size_t k = 0; k < K; ++k)
                if (F_[k] >= rc.lo && F_[k] <= rc.hi)
                {
                    // held at any Wire Tension: the decay rate as rung (x the wires' factor) at least dmin
                    const double wf = k < wireFac_.size() ? wireFac_[k] : 1.0;
                    if (D_[k] * wf < rc.dmin) D_[k] = rc.dmin / std::max(wf, 1e-6);
                }
    if (evenFund_)
    {
        const double lo = 0.82 * d_->fMain, hi = evenHi_ * d_->fMain;
        size_t km = K;
        for (size_t k = 0; k < K; ++k)
            if (F_[k] > lo && F_[k] < hi && (km == K || amp[k] > amp[km])) km = k;
        if (km < K)
        {
            const auto wf = [&](size_t k) { return k < wireFac_.size() ? wireFac_[k] : 1.0; };
            const double dm = D_[km] * wf(km);
            for (size_t k = 0; k < K; ++k)
                if (F_[k] > lo && F_[k] < hi && D_[k] * wf(k) < dm) D_[k] = dm / std::max(wf(k), 1e-6);
        }
    }
    bankActive_ = true;
    updateDecayCache();
    magDirty_ = polesDirty_ = true;

    // ---- tension-modulation glide (accumulates in rolls, capped)
    double gAmt = glideAmt_ * lugGlide_;                           // Lug Detune's character: less glide
    if (calfOn) gAmt /= calfT_.massRatio * calfT_.massRatio;     // CALFTONE: a heavier head stretches less
    // Tune (Kris, 2026-12-06): a retuned head is a tighter or slacker membrane; the same stick moves a
    // tighter one less (displacement ~ 1/f), its stretch's extra tension ~ displacement^2 ~ 1/T, the
    // pitch change that over the tension: df/f ~ 1/T^2 ~ 1/f^4 (exactly as recorded at Tune 0)
    if (tunePhysics_ && tune_ != 1) gAmt /= tune_ * tune_ * tune_ * tune_;
    const double gt = ((1 - fr) * A.glideG + fr * B.glideG) * gAmt;
    tau_ = (1 - fr) * A.glideTau + fr * B.glideTau;
    if (gt > 0) gam_ = std::min(gam_ + gt, d_->glideGmax * gAmt);
    const double gt2 = ((1 - fr) * A.glideG2 + fr * B.glideG2) * gAmt;
    tau2_ = (1 - fr) * A.glideTau2 + fr * B.glideTau2;
    if (gt2 > 0) gam2_ = std::min(gam2_ + gt2, 1.3 * std::max(L[0].glideG2, 1e-6) * gAmt);

    // ---- noise layer
    // the loose wires (setWireContact): each layer's median band decay rate (np.median), the rate the bands move to
    const auto median = [](const std::vector<double>& v) {
        if (v.empty()) return 1.0;
        std::vector<double> c(v);
        const size_t m = c.size() / 2;
        std::nth_element(c.begin(), c.begin() + (long) m, c.end());
        if (c.size() % 2) return c[m];
        const double hi = c[m];
        return 0.5 * (hi + *std::max_element(c.begin(), c.begin() + (long) m));
    };
    const double medA = wl > 0 ? median(A.noiseDecay) : 1.0, medB = wl > 0 ? median(B.noiseDecay) : 1.0;
    for (size_t j = 0; j < env_.size(); ++j)
    {
        // Wire Tension: looser, the wires softer (backed off the head) and a little longer
        const double looseL = wireT_ > 0 ? std::pow(10.0, -looseDb_ * std::pow(wireT_, 1.5) / 20.0) : 1.0;
        const double looseD = 1 - kWireLooseDecay * wireT_;
        // a snare's wires follow the head's motion (its partials' rms); the others' noise is the head's own
        // (the heavier head, the force's spectrum at the band)
        const bool wires = ! wireShare_.empty();   // a wires-on model (setWireShares)
        const double sn = (calfHead || driven) ? (wires ? (eRec > 0 ? std::sqrt(eNew / eRec) : 1.0)
                                                         : (driven ? Fmag(bandfc_[j]) : 1.0) / mu)
                                               : 1.0;
        double pk = std::exp((1 - fr) * std::log(A.noisePeak[j] + 1e-12) + fr * std::log(B.noisePeak[j] + 1e-12));
        double nd = (1 - fr) * A.noiseDecay[j] + fr * B.noiseDecay[j];
        if (wl > 0 && j < A.noiseDecay.size() && j < B.noiseDecay.size())   // the loose wires: the bands ring as one, longer (per layer, then blended)
            nd = (1 - fr) * std::pow(A.noiseDecay[j], 1 - wl) * std::pow(medA, wl) + fr * std::pow(B.noiseDecay[j], 1 - wl) * std::pow(medB, wl),
            nd *= 1 - wc_->dl * wl;
        if (art == Art::Head && j < hnGain_.size())   // setHeadNoiseShape (the roto-toms: the 10"'s head noise)
        {
            pk *= hnGain_[j];
            nd /= hnLen_[j];
        }
        if (shape.on)   // setStrikeShape: the band's level and ring at its centre
        {
            pk *= std::pow(10.0, shapeBand(shape.db, bandfc_[j]) / 20.0);
            nd *= std::exp(-shapeBand(shape.ring, bandfc_[j]));
        }
        if (xsOn && gain > 0)   // setCrossStickHead: the head hit's noise band as the head moves, energy-added
        {
            const auto& HL = d_->arts[(size_t) Art::Head];
            const Layer& HA = HL[(size_t) xi];
            const Layer& HB = HL[(size_t) xi2];
            if (j < HA.noisePeak.size() && j < HB.noisePeak.size())
            {
                double hp = std::exp((1 - xfr) * std::log(HA.noisePeak[j] + 1e-12) + xfr * std::log(HB.noisePeak[j] + 1e-12))
                            * xsGainH * xsMotion * xs_.noiseTrim / gain;
                double hd = (1 - xfr) * HA.noiseDecay[j] + xfr * HB.noiseDecay[j];
                if (xsShape.on)
                {
                    hp *= std::pow(10.0, shapeBand(xsShape.db, bandfc_[j]) / 20.0);
                    hd *= std::exp(-shapeBand(xsShape.ring, bandfc_[j]));
                }
                const double P1 = pk * pk, P2 = hp * hp;
                if (P1 + P2 > 0) { nd = (P1 * nd + P2 * hd) / (P1 + P2); pk = std::sqrt(P1 + P2); }
            }
        }
        double lL = looseL, lD = looseD;
        if (ranged && j < offA->noisePeak.size())
        {
            // Wire Tension's range: the band's level and decay rate through their three anchors (setWireRange)
            const double fc = bandfc_[j], k = fc < 1000 ? kRangeTightK[0] : fc < 4000 ? kRangeTightK[1] : kRangeTightK[2];
            const double pf = std::exp((1 - fr) * std::log(offA->noisePeak[j] + 1e-12) + fr * std::log(offB->noisePeak[j] + 1e-12));
            const double ndf = (1 - fr) * offA->noiseDecay[j] + fr * offB->noiseDecay[j];
            const double lp = std::log(pk), ld = std::log(nd);
            const double lpA = lp - (fc < 1000 ? kRangeTightDb / 20 * std::log(10.0) : 0.0), ldA = std::log(nd * (1 + k));
            double lpC = lp, ldC = ld;
            if (pk > pf)
            {
                const double w = std::pow(10.0, -rangeLooseDb_ / 10);
                lpC = 0.5 * std::log(pf * pf + w * (pk * pk - pf * pf));
                ldC = w * ld + (1 - w) * std::log(ndf * wireSus_);
            }
            pk = std::exp(pchip3(lpA, lp, lpC, rs));
            nd = std::exp(pchip3(ldA, ld, ldC, rs));
            lL = lD = 1.0;
        }
        double snEff = sn;
        if (ranged && calfSplit_ && (calfHead || driven) && j < offA->noisePeak.size())
        {
            // CALFTONE, the band split (setCalfWireSplit): the wires-off band driven as a drum without wires,
            // the wires' excess over it by the head's motion, overall and near the band
            const double pf = std::exp((1 - fr) * std::log(offA->noisePeak[j] + 1e-12) + fr * std::log(offB->noisePeak[j] + 1e-12));
            const double P = pk * pk, Pof = std::min(pf * pf, P), Pex = P - Pof;
            const double sOff = (driven ? Fmag(bandfc_[j]) : 1.0) / mu;
            double sW = eRec > 0 ? std::sqrt(eNew / eRec) : 1.0;
            if (calfLocal_ > 0)
            {
                double e0 = 0, e1 = 0;
                const double lo = bandfc_[j] * 0.5, hi = bandfc_[j] * 2.0;
                for (size_t k = 0; k < K; ++k)
                    if (calfFq_[k] >= lo && calfFq_[k] <= hi) { e0 += calfE0_[k]; e1 += calfE1_[k]; }
                if (e0 > 0) sW = std::pow(sW, 1 - calfLocal_) * std::pow(std::sqrt(e1 / e0), calfLocal_);
            }
            snEff = P > 0 ? std::sqrt((Pof * sOff * sOff + Pex * sW * sW) / P) : sn;
        }
        // a wood rim shot's noise from 1.2 kHz: the hoop's share of it (WoodTone::noiseA, noiseD; the Snare's maple)
        double woodN = 1.0, woodND = 1.0;
        if ((woodRim && (wt.noiseA != 1.0 || wt.noiseD != 1.0) && bandfc_[j] >= 1200) || matRim)
        {
            // the hoop's share of the band: the rim shot's noise over the head hit's at the same layer (the wires and the
            // head's own noise play in both)
            double share = 1.0;
            const auto& HL = d_->arts[(size_t) Art::Head];
            if (HL.size() == L.size() && j < HL[(size_t) i].noisePeak.size())
            {
                const double ph = std::exp((1 - fr) * std::log(HL[(size_t) i].noisePeak[j] + 1e-12) + fr * std::log(HL[(size_t) i2].noisePeak[j] + 1e-12));
                const double pr = std::exp((1 - fr) * std::log(A.noisePeak[j] + 1e-12) + fr * std::log(B.noisePeak[j] + 1e-12));
                share = pr > 0 ? clampd(1 - (ph * ph) / (pr * pr), 0.0, 1.0) : 0.0;
            }
            if (matRim)   // the hoop's share driven by its contact
            {
                const double rn = matR(bandfc_[j], bandfc_[j]);
                woodN = std::sqrt(share * rn * rn + (1 - share));
            }
            else
            {
                woodN = std::sqrt(share * wt.noiseA * wt.noiseA + (1 - share));
                woodND = share * wt.noiseD + (1 - share);
            }
        }
        {
            const double addN = gain * woodN * (stay_ ? wiresGain_ : 1.0) * pk * noiseMix_ * lL * snEff * (art == Art::Rim ? rimRing_ : 1.0);   // the wires follow the harder-driven head
            env_[j] += addN;
            if (feltFade) nAdd_[j] = addN;   // the felt's noise fades in with its contact
        }
        // CALFTONE: the head's noise rings as its tones; with the wires on, the wires' noise by the head's wires law
        // (HeadTone::wiresHi, wiresExp; 0 on the toms and bass drums, which have no wires)
        const bool wiresOn = wc_ != nullptr || calfSplit_;
        nd_[j] = nd * woodND * lD / wireSus_
                 + (calfHead && calfT_.lossHi > 0 ? (wiresOn ? calfT_.wiresHi * std::pow(bandfc_[j] / 4000.0, calfT_.wiresExp) : calfLoss(bandfc_[j])) : 0.0);
        if (wl > 0 && ! stay_ && j < offA->noisePeak.size())
        {
            // the loose wires: the target's band, the fill where the wires stop touching (setWireContact)
            const double pt = std::exp((1 - fr) * std::log(offA->noisePeak[j] + 1e-12) + fr * std::log(offB->noisePeak[j] + 1e-12));
            env2_[j] += gain * pt * noiseMix_ * snEff * (art == Art::Rim ? rimRing_ : 1.0);
            nd2_[j] = ((1 - fr) * offA->noiseDecay[j] + fr * offB->noiseDecay[j]) / wireSus_;
        }
    }
    if (feltFade)   // the fade's curve: the contact force's running sum, 0 to 1 over the contact
    {
        double tot = 0;
        for (int c = 0; c < nC; ++c) tot += contactF_[(size_t) c];
        double run = 0;
        for (int c = 0; c < nC; ++c) { run += contactF_[(size_t) c]; nFade_[(size_t) c] = tot > 0 ? run / tot : 1.0; }
        nFadeLeft_ = nC; nFadePos_ = 0;
    }
    noiseActive_ = true;
    shT_ = 0;   // the noise share's time (setNoiseShare)
    if (wc_ != nullptr)
    {
        wcL_ = wl;
        gS_ = 1 - sGb_;   // the wires' level smoothing starts at 1 (as the default) at each hit
        const double x = wc_->ramp > 0 ? clampd(wl / wc_->ramp, 0, 1) : 1.0;
        wcW_ = x * x * (3 - 2 * x);
        wcK_ = wl > 0 ? contactK(art, vel, wl) : 1.0;
        wcPre_ = wc_->pre * (1 - wl / wc_->gap);
        wcFw_ = wc_->fw * (1 - wc_->slack * wl);
        wcTrim_ = lvlTrim * hg;   // the contact reads the head as struck
        split_ = wc_->split && wl > 0;
        if (ch_ != nullptr)
        {
            // the wires' choke (setWireChoke): from this hit, the window and the extra damping's rate
            chAge_ = 0;
            chT0_ = ch_->tLand / (1 - 0.5 * wl) * sr_;
            chT1_ = chT0_ + ch_->ramp * sr_;
            const double dep = art == Art::Side ? 0.0 : ch_->depthDb * (1 - wl);
            chRate_ = dep * std::log(10.0) / 20.0 / (ch_->ramp * sr_);
            chMask_.assign(K, 0);
            for (size_t k = 0; k < K; ++k) chMask_[k] = F_[k] < ch_->cut * d_->fMain ? 1 : 0;
            if (chNow_ != 0) { chNow_ = 0; magDirty_ = polesDirty_ = true; }
        }
        if (split_)
        {
            const size_t nb = env_.size();
            spGa_.resize(nb); spGb_.resize(nb); spFa_.resize(nb); spFb_.resize(nb);
            const double lr = std::log(wc_->splitHi / wc_->splitLo);
            for (size_t j = 0; j < nb; ++j)
            {
                const double w = clampd(std::log(wc_->splitHi / bandfc_[j]) / lr, 0.0, 1.0);
                if (stay_)
                {
                    spGa_[j] = 1 - w; spGb_[j] = w * (1 - wl);   // the wires: the rattle follows the contact, the low part fades
                    spFa_[j] = spFb_[j] = 0;                     // no target: the wires-off model plays the head
                    continue;
                }
                spGa_[j] = 1 - w; spGb_[j] = w * (1 - wl);   // the wires: the rattle follows the contact, the low part fades
                spFa_[j] = 1 - w; spFb_[j] = w * wl;         // the target's noise: the fill, and the low part coming in
            }
        }
        lowIdx_.clear();
        for (size_t k = 0; k < K; ++k)
            if (F_[k] < 3.6 * d_->fMain) lowIdx_.push_back((int) k);
    }

    // ---- modelled contact transient: damped modes + contact pulses (both layers, crossfaded) + one noise burst
    // (at gainC: V3's level gain leaves the stick's transient as it is, Kris 2026-12-23: the rim shot's crack was lost loose)
    if (clickMix_ > 0)
    {
        const std::pair<double, const Layer*> ws[2] = { { 1 - fr, &A }, { fr, &B } };
        for (const auto& [w, ly] : ws)
        {
            if (w < 1e-6) continue;
            const double g = gainC * hg * clickMix_ * w;
            if (! ly->trModes.empty())
            {
                Transient& tr = newTransient();
                tr.nm = (int) ly->trModes.size();
                tr.pos = 0;
                tr.nRamps = 0;
                tr.tuneUsed = 0;              // forces the step update
                for (int q = 0; q < tr.nm; ++q)
                {
                    const auto& m = ly->trModes[(size_t) q];
                    if (matRim)
                    {
                        // the crack's modes: the hoop's (built as its bending), as its own modes above
                        const double fN = m[0] * hfR;
                        tr.f[q] = fN;
                        tr.d[q] = m[1] * hfR + kPi * fN * dEta;
                        tr.c[q] = cpol(g * m[2] * hM * matR(fN, m[0]) * varAtk(m[0]), m[3]);
                        continue;
                    }
                    if (woodRim)
                    {
                        tr.f[q] = m[0] * wt.clickF;
                        tr.d[q] = m[1] * wt.clickD;
                        tr.c[q] = cpol(g * m[2] * wt.clickA * (m[0] > 2500 ? wt.bright : 1.0) * varAtk(m[0]), m[3]);
                        continue;
                    }
                    tr.f[q] = wood ? m[0] * kWoodClickF : m[0];
                    tr.d[q] = wood ? m[1] * kWoodClickDecay : m[1];
                    tr.c[q] = cpol(g * m[2] * (wood && m[0] > 2500 ? kWoodBright : 1.0) * rimF(m[0]) * crack(m[0]) * varAtk(m[0]), m[3]);
                    if (driven)
                    {
                        // the head's click modes: the heavier head, driven as the partials
                        const C Arec = tr.c[q] / mu, pz = modePole(tr.f[q] * tune_, tr.d[q]);
                        tr.c[q] = Arec * drive(pz);
                        oneShotMode(Arec, pz, false);
                    }
                }
                if (wood || woodRim)
                {
                    // the wood hoop's knock, at the full-velocity click's level times this hit's gain
                    double sumFull = 0;
                    for (const auto& m0 : L[0].trModes) sumFull += std::abs(m0[2]);
                    const double kk = woodRim ? wt.knock : kWoodKnock;
                    Transient& kn = newTransient();
                    kn.nm = 5;
                    kn.pos = 0;
                    kn.nRamps = 0;
                    kn.tuneUsed = 0;
                    for (int q = 0; q < 5; ++q)
                    {
                        kn.f[q] = kWoodKnockF[q] * (woodRim ? wt.knockF : 1.0);
                        kn.d[q] = kWoodKnockD[q];
                        // (the rim shot's start at zero, no click; the cross stick's as chosen)
                        kn.c[q] = cpol(g * kk * sumFull * kWoodKnockA[q], woodRim ? -0.5 * kPi : -0.5 * kPi + 0.7 * q);
                    }
                }
            }
            for (const auto& p : ly->trPulses)
            {
                Pulse& pu = newPulse();
                const double ct = wood ? kWoodContact : (woodRim ? wt.contact : 1.0);
                pu.tc = (wood || woodRim) ? p[0] * ct : p[0];
                pu.fp = (wood || woodRim) ? p[1] / ct : p[1];
                pu.a = g * p[2] * rimF(pu.fp) * crack(pu.fp) * varAtk(pu.fp) * (woodRim ? wt.pulseA : 1.0) * matR(pu.fp, pu.fp);
                if (driven)
                {
                    // the head's contact pulse, convolved with the softer contact's force (one-shot)
                    const double cpf = kPi * pu.fp, amp0 = pu.a / mu;
                    const int len = std::min((int) ((pu.tc + 3.0 / pu.fp) * sr_) + 1, Lmask / 2 - nC);
                    for (int t = 0; t < len; ++t)
                    {
                        const double tt = t / sr_ - pu.tc, u = cpf * cpf * tt * tt, r = amp0 * (1 - 2 * u) * std::exp(-u) * dtC;
                        for (int n = 0; n < nC; ++n) oneShot_[(size_t) ((oneShotPos_ + t + n) & Lmask)] += r * contactF_[(size_t) n];
                    }
                    oneShotLeft_ = std::max(oneShotLeft_, len + nC);
                    pu.a = 0;
                }
                pu.pos = 0;
            }
        }
        if (! A.trBurst.empty() && ! B.trBurst.empty())
        {
            Burst& bu = newBurst();
            bu.pos = 0;
            for (size_t j = 0; j < A.trBurst.size(); ++j)
            {
                bu.pk[j] = gainC * hg * clickMix_ * std::exp((1 - fr) * std::log(A.trBurst[j][0] + 1e-12) + fr * std::log(B.trBurst[j][0] + 1e-12))
                           * (driven ? Fmag(std::sqrt(kit_->burstBands[j][0] * kit_->burstBands[j][1])) / mu : 1.0)
                           * rimF(std::sqrt(kit_->burstBands[j][0] * kit_->burstBands[j][1]))
                           * varAtk(std::sqrt(kit_->burstBands[j][0] * kit_->burstBands[j][1]))
                           * (woodRim && std::sqrt(kit_->burstBands[j][0] * kit_->burstBands[j][1]) >= 1500 ? wt.burstHiA : 1.0)
                           * matR(std::sqrt(kit_->burstBands[j][0] * kit_->burstBands[j][1]), std::sqrt(kit_->burstBands[j][0] * kit_->burstBands[j][1]));
                bu.tp[j] = (1 - fr) * A.trBurst[j][1] + fr * B.trBurst[j][1];
                bu.dd[j] = ((1 - fr) * A.trBurst[j][2] + fr * B.trBurst[j][2]) * (wood ? kWoodClickDecay : (woodRim ? wt.clickD : 1.0));
                bu.decaying[j] = false;
                bu.e[j] = 0;
            }
        }
    }
    if (driven) oneShotLeft_ = std::max(oneShotLeft_, nC);
    if (xsNC > 0) oneShotLeft_ = std::max(oneShotLeft_, xsNC);   // setCrossStickHead's contact
}

// (Drum::init) The rim shot's own partials: a slot the head never plays (at most 1/10 of the rim shot's
// amplitude in every head layer) is the hoop's from 1.2 kHz, the body's from 150 to 800 Hz.
void Drum::makeWoodKinds()
{
    woodKind_.assign((size_t) K_, 0);
    const auto& H = d_->arts[(size_t) Art::Head];
    const auto& R = d_->arts[(size_t) Art::Rim];
    if (H.empty() || R.empty()) return;
    for (size_t k = 0; k < (size_t) K_; ++k)
    {
        double h = 0, r = 0;
        for (const auto& l : H) h = std::max(h, std::abs(l.amp[k]));
        for (const auto& l : R) r = std::max(r, std::abs(l.amp[k]));
        if (r <= 0 || h > 0.1 * r) continue;
        const double f = R[0].freq[k];
        woodKind_[k] = f >= 1200 ? 1 : (f >= 150 && f <= 800 ? 2 : 0);
    }
    // setHoopMaterial's parts: the rim-only partials the rim shots were built with as the die-cast hoop's bending, from
    // 2 kHz x (14 / D)^2 (tools build_tom_rim: a 14" snare's rim-only slots over 2 kHz x (14 / D)^2), the rest the shell
    hoopKind_.assign((size_t) K_, 0);
    const double fHoop = 2000.0 * std::pow(14.0 / std::max(d_->nativeIn, 1.0), 2.0);
    for (size_t k = 0; k < (size_t) K_; ++k)
    {
        double h = 0, r = 0;
        for (const auto& l : H) h = std::max(h, std::abs(l.amp[k]));
        for (const auto& l : R) r = std::max(r, std::abs(l.amp[k]));
        if (r <= 0 || h > 0.1 * r) continue;
        hoopKind_[k] = R[0].freq[k] >= fHoop ? 1 : 2;
    }
}

// The energy a set of modes plays from t0 to t1 s, with their phases (close modes that cancel count as they sound): for
// each pair the difference-frequency term (the sum-frequency ones average out); e^((s_i + conj s_j) t) = u_i conj(u_j)
static double modalEnergy(const std::vector<double>& f, const std::vector<double>& d, const std::vector<double>& a,
                          const std::vector<double>& ph, const std::vector<char>* kinds, int kind, double t0, double t1)
{
    using C = std::complex<double>;
    constexpr double tau = 2 * 3.14159265358979323846;
    std::vector<size_t> ix;
    for (size_t k = 0; k < a.size(); ++k)
        if (a[k] != 0 && (kinds == nullptr || ((*kinds)[k] != 0) == (kind != 0))) ix.push_back(k);
    std::vector<C> c, u0, u1;
    for (size_t k : ix)
    {
        c.push_back(std::polar(a[k], ph[k]));
        u0.push_back(std::exp(C(-d[k], tau * f[k]) * t0));
        u1.push_back(std::exp(C(-d[k], tau * f[k]) * t1));
    }
    double e = 0;
    for (size_t p = 0; p < ix.size(); ++p)
        for (size_t q = 0; q < ix.size(); ++q)
        {
            const C sg(-(d[ix[p]] + d[ix[q]]), tau * (f[ix[p]] - f[ix[q]]));
            const C in = std::abs(sg) < 1e-12 ? C(t1 - t0) : (u1[p] * std::conj(u1[q]) - u0[p] * std::conj(u0[q])) / sg;
            e += 0.5 * (c[p] * std::conj(c[q]) * in).real();
        }
    return std::max(e, 0.0);
}

void Drum::setTomRim(bool on)
{
    if (r_) r_->setTomRim(on);
    tomRim_ = on;
    tomRimL_.clear();
    if (! on) return;
    const auto& H = d_->arts[(size_t) Art::Head];
    const auto& R = d_->arts[(size_t) Art::Rim];
    const size_t nr = R.size(), K = (size_t) K_;
    if (nr < 2 || H.size() != 2 * (nr - 1) + 1 || hoopKind_.size() != K) return;   // the toms: rim layer j at head layer 2j
    auto lvl = [&](const Layer& l, int kind) { return std::sqrt(modalEnergy(l.freq, l.decay, l.amp, l.phase, &hoopKind_, kind, 0.0, 0.5)); };
    auto crackOf = [](const Layer& l) {
        std::vector<double> f, d, a, ph;
        for (const auto& m : l.trModes) { f.push_back(m[0]); d.push_back(m[1]); a.push_back(m[2]); ph.push_back(m[3]); }
        return std::sqrt(modalEnergy(f, d, a, ph, nullptr, 0, 0.0, 0.05));
    };
    // the head part: the head hit itself (the tip strikes the head as in a head hit, with the stick's speed); the hoop's
    // parts and the crack keep their level against it at the hardest hit (the rim shot's as built)
    const double hn0 = lvl(H[0], 0), s = 1.0;
    const double ro0 = lvl(R[0], 1), cr0 = crackOf(R[0]);
    // one rim layer per head layer, so the head part blends between velocities exactly as a head hit does; the hoop's
    // parts and crack from the rim layer at that velocity (between two: the harder), at the hardest hit's balance
    for (size_t i = 0; i < H.size(); ++i)
    {
        const Layer& h = H[i];
        const Layer& rj = R[i / 2];
        Layer l = rj;
        const double hn = lvl(h, 0), ro = lvl(rj, 1), cr = crackOf(rj);
        const double cH = (ro > 0 && hn0 > 0) ? (ro0 / hn0) / (ro / hn) : 1.0;
        const double cC = (cr > 0 && hn0 > 0) ? (cr0 / hn0) / (cr / hn) : 1.0;
        for (size_t k = 0; k < K; ++k)
        {
            if (hoopKind_[k] == 0) { l.amp[k] = h.amp[k] * s; l.phase[k] = h.phase[k]; l.freq[k] = h.freq[k]; l.decay[k] = h.decay[k]; }
            else l.amp[k] *= cH;
        }
        l.noisePeak = h.noisePeak; l.noiseDecay = h.noiseDecay;   // the tom head's own noise, at this velocity
        for (auto& m : l.trModes) m[2] *= cC;
        for (auto& p : l.trPulses) p[2] *= cC;
        for (auto& b : l.trBurst) b[0] *= cC;
        tomRimL_.push_back(std::move(l));
    }
}

double Drum::rimContactTau(const HoopMaterial& m, double v0)
{
    const double eStar = 1.0 / ((1 - kRimStickNu * kRimStickNu) / kRimStickE + (1 - m.nuTop * m.nuTop) / m.eTop);
    const double K = 4.0 / 3.0 * eStar * std::sqrt(kRimContactR);
    return 3.218 * std::pow(kStickMass / K, 0.4) * std::pow(std::max(v0, 1e-3), -0.2);
}

// The wood rim shot's level match (rms over velocities 0.3 .. 1, variation off): the Snare's
// wires-on model and its wires-off model (snare2).
void Drum::setWoodHoops(bool on, const WoodTone& t)
{
    if (r_) r_->setWoodHoops(on, t);
    wood_ = on;
    wt_ = &t;
}

void Drum::setWoodHoops(bool on)
{
    setWoodHoops(on, kWoodTone);
}

double Drum::woodRimTrimDb() const
{
    // the Snare's two models (the toms' purpleheart is setHoopMaterial's, nothing trimmed)
    return d_->key == "snare2" ? -1.38 : -1.27;
}

double Drum::woodHoopsTrimDb() const
{
    // the Snare's wood cross stick at its die-cast loudness (velocity 100), re-matched 2026-12-22 for the Snare's refitted
    // models (their fitted clicks carry more click modes, and the wood knock follows their sum); the SP models' -3.0, -3.4
    return d_->key == "snare1" ? -13.26 : d_->key == "snare2" ? -15.91 : 0.0;
}

void Drum::render(double* out, int n, double* outR)
{
    if (n <= 0) return;
    // the loose wires (setWireContact): the head's motion from the bank, then the wires' gains for both channels
    const bool contact = wc_ != nullptr && wcL_ > 0 && shared_;
    if (contact)
    {
        if ((int) hBuf_.size() < n) hBuf_.resize((size_t) n);
        std::fill(hBuf_.begin(), hBuf_.begin() + n, 0.0);
        hOut_ = hBuf_.data();
    }
    if (shared_) renderBank2(out, outR, n);
    else if (! noBank_) renderBank(out, n);
    hOut_ = nullptr;
    if (contact) { contactGains(n); extG_ = gBuf_.data(); extF_ = fBuf_.data(); }
    renderNoise(out, n);
    renderTransients(out, n);
    renderPulses(out, n);
    renderBursts(out, n);
    renderOneShot(out, n);
    if (r_)
    {
        r_->extG_ = contact ? gBuf_.data() : nullptr;   // the R channel's noise follows the same wires
        r_->extF_ = contact ? fBuf_.data() : nullptr;
        r_->render(outR, n);   // the R channel's own noise layer and contact transient
        r_->extG_ = r_->extF_ = nullptr;
    }
    extG_ = extF_ = nullptr;
}

void Drum::computePoles(bool all, double gam)
{
    // per-slot pole: decay and pitch (tune, size, tube, glide); lug split moves the main slot up, the twin down
    const double twoPiOverSr = 2 * kPi / sr_;
    if (magDirty_)
    {
        for (int k = 0; k < K_; ++k)
        {
            const double x = D_[(size_t) k] * dmul_[(size_t) k] * wireFac_[(size_t) k] * sf_ * depthDecay(F_[(size_t) k]) * tuneDecay_ / sr_;
            const double ch = chNow_ > 0 && (size_t) k < chMask_.size() && chMask_[(size_t) k] ? chNow_ : 0.0;
            magX_[(size_t) k] = x;
            mag_[(size_t) k] = lugT_ != nullptr ? std::exp(-x * lugT_->dq[(size_t) k] - ch) : std::exp(-x - ch);
        }
        magDirty_ = false;
    }
    // Lug Detune's character: the fundamental's group moved off its overtones (exactly 1 at u = 0)
    auto lugShift = [&](size_t k) { return lugShift_.empty() ? 1.0 : 1 + lugU_ * lugShift_[k]; };
    auto pole = [&](size_t k) {
        double w = twoPiOverSr * F_[k] * depthPitch(F_[k]) * tune_ * sf_ * tubefac_[k] * (1 + gam * gw_[k]) * lugShift(k);
        if (lugT_ != nullptr) w *= lugT_->ratio[k];   // the lug tones: the slot's main tone
        wblk_[k] = w;
        pblk_[k] = std::polar(mag_[k], w);
    };
    if (all) for (size_t k = 0; k < (size_t) K_; ++k) pole(k);
    else for (int j = 0; j < nAct_; ++j) pole((size_t) act_[(size_t) j]);
    const size_t S = (size_t) twN_;
    if (lugT_ != nullptr && S > 0)
    {
        // the lug tones' extra tones: each at its slot's pitch (before the main tone's ratio) times its own ratio, its
        // slot's decay times its own factor
        for (size_t s = 0; s < S; ++s)
        {
            const size_t k = (size_t) twSlot_[s];
            const double w = twoPiOverSr * F_[k] * depthPitch(F_[k]) * tune_ * sf_ * tubefac_[k] * (1 + gam * gw_[k]) * lugShift(k) * lugT_->tratio[s];
            const double ch = chNow_ > 0 && k < chMask_.size() && chMask_[k] ? chNow_ : 0.0;
            ptw_[s] = std::polar(std::exp(-magX_[k] * lugT_->tdq[s] - ch), w);
        }
    }
    else if ((lug_ > 0 || twinActive_) && S > 0)
    {
        const double scale = lug_ * d_->lug.sigma;
        for (size_t s = 0; s < S; ++s)
        {
            const size_t k = (size_t) twSlot_[s];
            const double dl = scale * d_->lug.rel[s];
            const double w = twoPiOverSr * F_[k] * depthPitch(F_[k]) * tune_ * sf_ * tubefac_[k] * (1 + gam * gw_[k]) * lugShift(k);
            ptw_[s] = std::polar(mag_[k], w * (1 - dl));      // the lower eigenmode
            pblk_[k] = std::polar(mag_[k], w * (1 + dl));     // main slot: the upper eigenmode
        }
    }
}

// Rings a set of complex states through one block (SIMD across slots), adding the real parts to out.
static double ringBlock(std::complex<double>* z, const std::complex<double>* p, const int* idx, int n,
                        double* ar, double* ai, double* cr, double* ci, double* out, int b)
{
    for (int j = 0; j < n; ++j)
    {
        const int k = idx ? idx[j] : j;
        ar[j] = z[k].real(); ai[j] = z[k].imag(); cr[j] = p[k].real(); ci[j] = p[k].imag();
    }
    for (int i = 0; i < b; ++i)
    {
        double acc = 0;
#pragma omp simd reduction(+ : acc)
        for (int j = 0; j < n; ++j)
        {
            const double re = ar[j] * cr[j] - ai[j] * ci[j];
            const double im = ar[j] * ci[j] + ai[j] * cr[j];
            ar[j] = re; ai[j] = im;
            acc += re;
        }
        out[i] += acc;
    }
    double e = 0;
    for (int j = 0; j < n; ++j)
    {
        const int k = idx ? idx[j] : j;
        z[k] = { ar[j], ai[j] };
        e += ar[j] * ar[j] + ai[j] * ai[j];
    }
    return e;
}

void Drum::renderBank(double* out, int n)
{
    const size_t K = (size_t) K_, S = (size_t) twN_;
    if (! bankActive_ && ! twinActive_)
    {
        // nothing ringing: only the glide state moves on
        gam_ *= std::exp(-n / (tau_ * sr_));
        if (gam2_ != 0) gam2_ *= std::exp(-n / (tau2_ * sr_));
        rmLeft_ = 0;
        return;
    }
    for (int k0 = 0; k0 < n; k0 += kBlock)
    {
        const int b = std::min(kBlock, n - k0);
        chokeStep(b);
        double gam = gam2_ != 0 ? gam_ + gam2_ : gam_;
        gam_ *= std::exp(-b / (tau_ * sr_));
        if (gam2_ != 0) gam2_ *= std::exp(-b / (tau2_ * sr_));
        if (gam < 1e-12)
        {
            // glide has died away: the poles stop moving and are reused until something changes
            if (gam != 0 || gam_ != 0 || gam2_ != 0) polesDirty_ = true;
            gam = gam_ = gam2_ = 0;
        }

        // re-strike damping: remove the loaded part of what was ringing, over the contact time
        if (rmLeft_ > 0)
        {
            if (polesDirty_ || gam != 0) { computePoles(true, gam); polesDirty_ = false; }
            const double f = (double) std::min(b, rmLeft_) / rmTot_;
            if (twinActive_ && zrmtValid_)
                for (size_t s = 0; s < S; ++s)
                {
                    zt_[s] -= zrmt_[s] * f;
                    zrmt_[s] *= std::pow(ptw_[s], b);
                }
            for (size_t k = 0; k < K; ++k)
            {
                z_[k] -= zrm_[k] * f;
                zrm_[k] *= std::pow(pblk_[k], b);
            }
            rmLeft_ -= b;
        }
        // slots still ringing
        nAct_ = 0;
        for (size_t k = 0; k < K; ++k)
            if (std::norm(z_[k]) > kSilent) act_[(size_t) nAct_++] = (int) k;
        if (polesDirty_ || gam != 0)
        {
            computePoles(polesDirty_, gam);
            polesDirty_ = false;
        }
        if (twinActive_ && S > 0)
        {
            const double e = ringBlock(zt_.data(), ptw_.data(), nullptr, (int) S, gr_.data(), gi_.data(), hr_.data(), hi_.data(), out + k0, b);
            if (e < kSilent * (double) S && rmLeft_ <= 0)
            {
                std::fill(zt_.begin(), zt_.end(), C(0));
                twinActive_ = false;
                zrmtValid_ = false;
            }
        }
        ringBlock(z_.data(), pblk_.data(), act_.data(), nAct_, gr_.data(), gi_.data(), hr_.data(), hi_.data(), out + k0, b);
        if (nAct_ == 0 && rmLeft_ <= 0)
        {
            std::fill(z_.begin(), z_.end(), C(0));
            bankActive_ = false;
            zrmValid_ = false;
            if (! twinActive_)
            {
                const int rest = n - k0 - b;
                if (rest > 0)
                {
                    gam_ *= std::exp(-rest / (tau_ * sr_));
                    if (gam2_ != 0) gam2_ *= std::exp(-rest / (tau2_ * sr_));
                }
                return;
            }
        }
    }
}

// A stereo drum's bank (one state per slot, as its louder channel hears it): rings a set of states through one
// block, adding their real parts to outF (that channel) and Re(x z) to outX (the other, x the cross weight).
static double ringBlock2(std::complex<double>* z, const std::complex<double>* p, const int* idx, int n,
                         const double* xr, const double* xi, double* ar, double* ai, double* cr, double* ci,
                         double* wr, double* wi, double* outF, double* outX, int b)
{
    for (int j = 0; j < n; ++j)
    {
        const int k = idx[j];
        ar[j] = z[k].real(); ai[j] = z[k].imag(); cr[j] = p[k].real(); ci[j] = p[k].imag();
        wr[j] = xr[k]; wi[j] = xi[k];
    }
    for (int i = 0; i < b; ++i)
    {
        double accF = 0, accX = 0;
#pragma omp simd reduction(+ : accF, accX)
        for (int j = 0; j < n; ++j)
        {
            const double re = ar[j] * cr[j] - ai[j] * ci[j];
            const double im = ar[j] * ci[j] + ai[j] * cr[j];
            ar[j] = re; ai[j] = im;
            accF += re;
            accX += wr[j] * re - wi[j] * im;
        }
        outF[i] += accF;
        outX[i] += accX;
    }
    double e = 0;
    for (int j = 0; j < n; ++j)
    {
        const int k = idx[j];
        z[k] = { ar[j], ai[j] };
        e += ar[j] * ar[j] + ai[j] * ai[j];
    }
    return e;
}

// renderBank for a stereo drum: the same steps on the one bank, read into L and R (shared_). A slot goes
// silent when it is below kSilent in its louder channel (so in both).
void Drum::chokeStep(int b)
{
    // the wires' choke (setWireChoke): this sub-block's share of the window, as an extra damping on the choked tones
    if (ch_ == nullptr || chRate_ <= 0) return;
    const double a0 = chAge_, a1 = chAge_ + b;
    const double ov = std::max(0.0, std::min(a1, chT1_) - std::max(a0, chT0_));
    const double x = ov > 0 ? chRate_ * ov / b : 0.0;
    if (x != chNow_) { chNow_ = x; magDirty_ = polesDirty_ = true; }
    chAge_ = a1;
}
void Drum::renderBank2(double* outL, double* outR, int n)
{
    const size_t K = (size_t) K_, S = (size_t) twN_;
    if (! bankActive_ && ! twinActive_)
    {
        gam_ *= std::exp(-n / (tau_ * sr_));
        if (gam2_ != 0) gam2_ *= std::exp(-n / (tau2_ * sr_));
        rmLeft_ = 0;
        return;
    }
    for (int k0 = 0; k0 < n; k0 += kBlock)
    {
        const int b = std::min(kBlock, n - k0);
        chokeStep(b);
        double gam = gam2_ != 0 ? gam_ + gam2_ : gam_;
        gam_ *= std::exp(-b / (tau_ * sr_));
        if (gam2_ != 0) gam2_ *= std::exp(-b / (tau2_ * sr_));
        if (gam < 1e-12)
        {
            if (gam != 0 || gam_ != 0 || gam2_ != 0) polesDirty_ = true;
            gam = gam_ = gam2_ = 0;
        }
        if (rmLeft_ > 0)
        {
            if (polesDirty_ || gam != 0) { computePoles(true, gam); polesDirty_ = false; }
            const double f = (double) std::min(b, rmLeft_) / rmTot_;
            if (twinActive_ && zrmtValid_)
                for (size_t s = 0; s < S; ++s)
                {
                    zt_[s] -= zrmt_[s] * f;
                    zrmt_[s] *= std::pow(ptw_[s], b);
                }
            for (size_t k = 0; k < K; ++k)
            {
                z_[k] -= zrm_[k] * f;
                zrm_[k] *= std::pow(pblk_[k], b);
            }
            rmLeft_ -= b;
        }
        int nL = 0, nX = 0;
        for (size_t k = 0; k < K; ++k)
            if (std::norm(z_[k]) > kSilent)
            {
                if (domL_[k]) act_[(size_t) nL++] = (int) k;
                else actX_[(size_t) nX++] = (int) k;
            }
        nAct_ = nL + nX;
        if (polesDirty_ || gam != 0)
        {
            // computePoles(false) visits act_[0 .. nAct_): every ringing slot, both lists
            if (! polesDirty_)
                for (int j = 0; j < nX; ++j) act_[(size_t) (nL + j)] = actX_[(size_t) j];
            computePoles(polesDirty_, gam);
            polesDirty_ = false;
        }
        if (twinActive_ && S > 0)
        {
            double e = 0;
            if (! twL_.empty())
                e += ringBlock2(zt_.data(), ptw_.data(), twL_.data(), (int) twL_.size(), twXr_.data(), twXi_.data(),
                                gr_.data(), gi_.data(), hr_.data(), hi_.data(), wr_.data(), wi_.data(), outL + k0, outR + k0, b);
            if (! twR_.empty())
                e += ringBlock2(zt_.data(), ptw_.data(), twR_.data(), (int) twR_.size(), twXr_.data(), twXi_.data(),
                                gr_.data(), gi_.data(), hr_.data(), hi_.data(), wr_.data(), wi_.data(), outR + k0, outL + k0, b);
            if (e < kSilent * (double) S && rmLeft_ <= 0)
            {
                std::fill(zt_.begin(), zt_.end(), C(0));
                twinActive_ = false;
                zrmtValid_ = false;
            }
        }
        if (hOut_ != nullptr)
            // the loose wires' head motion (setWireContact): the low slots, (L + R) / 2, sample by sample as ringBlock2
            for (const int k : lowIdx_)
            {
                if (std::norm(z_[(size_t) k]) <= kSilent) continue;
                C zz = z_[(size_t) k];
                const C p = pblk_[(size_t) k];
                const double cr = 0.5 * (1 + cXr_[(size_t) k]), ci = 0.5 * cXi_[(size_t) k];
                for (int i = 0; i < b; ++i) { zz *= p; hOut_[k0 + i] += cr * zz.real() - ci * zz.imag(); }
            }
        ringBlock2(z_.data(), pblk_.data(), act_.data(), nL, cXr_.data(), cXi_.data(),
                   gr_.data(), gi_.data(), hr_.data(), hi_.data(), wr_.data(), wi_.data(), outL + k0, outR + k0, b);
        ringBlock2(z_.data(), pblk_.data(), actX_.data(), nX, cXr_.data(), cXi_.data(),
                   gr_.data(), gi_.data(), hr_.data(), hi_.data(), wr_.data(), wi_.data(), outR + k0, outL + k0, b);
        if (nAct_ == 0 && rmLeft_ <= 0)
        {
            std::fill(z_.begin(), z_.end(), C(0));
            bankActive_ = false;
            zrmValid_ = false;
            if (! twinActive_)
            {
                const int rest = n - k0 - b;
                if (rest > 0)
                {
                    gam_ *= std::exp(-rest / (tau_ * sr_));
                    if (gam2_ != 0) gam2_ *= std::exp(-rest / (tau2_ * sr_));
                }
                return;
            }
        }
    }
}

void Drum::renderNoise(double* out, int n)
{
    if (nFadeLeft_ > 0)   // a felt hit's noise fading in over its contact, then the rest of the block as before
    {
        const int m = std::min(n, nFadeLeft_);
        renderNoiseRun(out, m, nFade_.data() + nFadePos_, true);
        nFadePos_ += m; nFadeLeft_ -= m;
        if (nFadeLeft_ == 0) std::fill(nAdd_.begin(), nAdd_.end(), 0.0);
        if (n > m) renderNoiseRun(out + m, n - m, nullptr, false);
        return;
    }
    renderNoiseRun(out, n, nullptr, true);
}

void Drum::renderNoiseRun(double* out, int n, const double* fade, bool first)
{
    // bands below 1e-7 are off (as the prototype); the rest run side by side
    bool any = false;
    const size_t nb = env_.size();
    for (size_t j = 0; j < nb; ++j)
    {
        const bool on = env_[j] >= 1e-7;
        effEnv_[j] = on ? env_[j] : 0.0;
        effR_[j] = on ? std::exp(-nd_[j] * bmul_[j] / sr_) : 1.0;
        any = any || on;
    }
    // the loose wires (setWireContact): the target's bands too, the fill
    const bool two = extG_ != nullptr;
    if (two)
        for (size_t j = 0; j < nb; ++j)
        {
            const bool on = env2_[j] >= 1e-7;
            eff2_[j] = on ? env2_[j] : 0.0;
            effR2_[j] = on ? std::exp(-nd2_[j] * bmul_[j] / sr_) : 1.0;
            any = any || on;
        }
    noiseActive_ = any;
    if (! any) { shT_ += n; return; }
    // the noise share (setNoiseShare): R's white noise sqrt(rho) L's + sqrt(1 - rho) its own; L hands R its streams
    // as they stand before this block (R renders after L), so R's partner noise is the very noise L makes in it
    if (first && r_ && r_->share_) r_->noise_.takePartner(noise_);
    const double* mA = nullptr; const double* mB = nullptr;
    if (share_ && noise_.hasPartner())
    {
        if ((int) mixA_.size() < n) { mixA_.resize((size_t) n); mixB_.resize((size_t) n); }
        for (int i = 0; i < n; ++i)
        {
            const double rho = shRho1_ + (shRho0_ - shRho1_) * std::exp(-(double) (shT_ + i) / (shTau_ * sr_));
            mixA_[(size_t) i] = std::sqrt(rho); mixB_[(size_t) i] = std::sqrt(1 - rho);
        }
        mA = mixA_.data(); mB = mixB_.data();
    }
    shT_ += n;
    if (fade != nullptr && ! two && ! noiseless_)
    {
        // the felt's noise fade: each band's old level (its restrike drop nEm_ faded in) and the hit's new level
        // (x the fade), both decaying as the band; n is within the contact (nFade_'s length)
        for (size_t j = 0; j < nb; ++j)
        {
            const double a = effEnv_[j] > 0 ? std::min(nAdd_[j], effEnv_[j]) : 0.0;
            nAddEff_[j] = a; effEnv_[j] -= a;
        }
        for (int i = 0; i < n; ++i) nOldW_[(size_t) i] = (1 - (1 - nEm_) * fade[i]) / nEm_;
        noise_.processDecay2(out, n, effEnv_.data(), effR_.data(), nOldW_.data(), nAddEff_.data(), effR_.data(), fade, mA, mB);
        for (size_t j = 0; j < nb; ++j)
        {
            if (env_[j] >= 1e-7) env_[j] = effEnv_[j] + nAddEff_[j];
            nAdd_[j] = nAddEff_[j];
        }
        return;
    }
    if (noiseless_)
        for (size_t j = 0; j < nb; ++j) { effEnv_[j] *= std::pow(effR_[j], n); if (two) eff2_[j] *= std::pow(effR2_[j], n); }
    else if (two && split_ && spGa_.size() == nb)
        noise_.processDecay2s(out, n, effEnv_.data(), effR_.data(), extG_, eff2_.data(), effR2_.data(), extF_,
                              spGa_.data(), spGb_.data(), spFa_.data(), spFb_.data(), mA, mB);
    else if (two)
        noise_.processDecay2(out, n, effEnv_.data(), effR_.data(), extG_, eff2_.data(), effR2_.data(), extF_, mA, mB);
    else
        noise_.processDecay(out, n, effEnv_.data(), effR_.data(), mA, mB);
    for (size_t j = 0; j < nb; ++j)
    {
        if (env_[j] >= 1e-7) env_[j] = effEnv_[j];
        if (two && env2_[j] >= 1e-7) env2_[j] = eff2_[j];
    }
}

void Drum::renderTransients(double* out, int n)
{
    const double lifetime = 0.25 * sr_;
    for (int t = 0; t < nTr_; ++t)
    {
        Transient& tr = tr_[(size_t) t];
        if (tr.tuneUsed != tune_)
        {
            for (int q = 0; q < tr.nm; ++q) tr.p[q] = std::polar(std::exp(-tr.d[q] / sr_), 2 * kPi * tr.f[q] * tune_ / sr_);
            tr.tuneUsed = tune_;
        }
        if (tr.nRamps == 0)
        {
            // output then step (the transient starts at t = 0), SIMD across modes
            double* ar = gr_.data(); double* ai = gi_.data(); double* cr = hr_.data(); double* ci = hi_.data();
            const int nm = tr.nm;
            for (int q = 0; q < nm; ++q) { ar[q] = tr.c[q].real(); ai[q] = tr.c[q].imag(); cr[q] = tr.p[q].real(); ci[q] = tr.p[q].imag(); }
            for (int i = 0; i < n; ++i)
            {
                double acc = 0;
#pragma omp simd reduction(+ : acc)
                for (int q = 0; q < nm; ++q)
                {
                    acc += ar[q];
                    const double re = ar[q] * cr[q] - ai[q] * ci[q];
                    const double im = ar[q] * ci[q] + ai[q] * cr[q];
                    ar[q] = re; ai[q] = im;
                }
                out[i] += acc;
            }
            for (int q = 0; q < nm; ++q) tr.c[q] = { ar[q], ai[q] };
        }
        else
        {
            for (int q = 0; q < tr.nm; ++q)
            {
                C c = tr.c[q];
                const C p = tr.p[q];
                for (int i = 0; i < n; ++i)
                {
                    const int idx = tr.pos + i;
                    double m = 1;
                    for (int r = 0; r < tr.nRamps; ++r)
                    {
                        const double rmp = std::min((double) (idx - tr.ramps[r].start) / tr.ramps[r].len, 1.0);
                        m *= 1 - rmp * (1 - tr.fac[r][q]);
                    }
                    out[i] += c.real() * m;
                    c *= p;
                }
                tr.c[q] = c;
            }
            // ramps that have reached 1 for every later sample fold into the state
            int keep = 0;
            for (int r = 0; r < tr.nRamps; ++r)
            {
                if (tr.pos + n - 1 - tr.ramps[r].start >= tr.ramps[r].len)
                {
                    for (int q = 0; q < tr.nm; ++q) tr.c[q] *= tr.fac[r][q];
                }
                else
                {
                    if (keep != r) { tr.ramps[keep] = tr.ramps[r]; std::memcpy(tr.fac[keep], tr.fac[r], sizeof(tr.fac[r])); }
                    ++keep;
                }
            }
            tr.nRamps = keep;
        }
        tr.pos += n;
    }
    int keep = 0;
    for (int t = 0; t < nTr_; ++t)
        if (tr_[(size_t) t].pos < lifetime)
        {
            if (keep != t) tr_[(size_t) keep] = tr_[(size_t) t];
            ++keep;
        }
    nTr_ = keep;
}

void Drum::renderPulses(double* out, int n)
{
    for (int k = 0; k < nPulse_; ++k)
    {
        Pulse& pu = pulses_[(size_t) k];
        const double c = kPi * pu.fp;
        for (int i = 0; i < n; ++i)
        {
            const double t = (pu.pos + i) / sr_ - pu.tc;
            const double u = (c * t) * (c * t);
            if (u > 80) continue;                // below 1e-35
            out[i] += pu.a * (1 - 2 * u) * std::exp(-u);
        }
        pu.pos += n;
    }
    int keep = 0;
    for (int k = 0; k < nPulse_; ++k)
    {
        const Pulse& pu = pulses_[(size_t) k];
        if (pu.pos / sr_ < pu.tc + 3.0 / pu.fp)
        {
            if (keep != k) pulses_[(size_t) keep] = pu;
            ++keep;
        }
    }
    nPulse_ = keep;
}

void Drum::renderBursts(double* out, int n)
{
    if (r_ && r_->share_ && nBurst_ > 0) r_->burstNoise_.takePartner(burstNoise_);   // the noise share (setNoiseShare)
    for (int k = 0; k < n && nBurst_ > 0; k += kBurstBlock) renderBurstsPart(out + k, std::min(kBurstBlock, n - k));
}

void Drum::renderBurstsPart(double* out, int n)
{
    if (nBurst_ == 0) return;
    const size_t nb = bbp_.size();
    std::fill(benv_.begin(), benv_.begin() + (ptrdiff_t) (nb * (size_t) n), 0.0);   // [sample][band]
    for (size_t j = 0; j < nb; ++j)
    {
        for (int k = 0; k < nBurst_; ++k)
        {
            Burst& bu = bursts_[(size_t) k];
            if (bu.pk[j] <= 0) continue;
            const double tp = bu.tp[j], dd = bu.dd[j], pk = bu.pk[j];
            const double r = std::exp(-dd / sr_), tpd = std::max(tp, 1e-4);
            double e = bu.e[j];
            bool dec = bu.decaying[j];
            for (int i = 0; i < n; ++i)
            {
                const double t = (bu.pos + i) / sr_;
                double v;
                if (t < tp) v = t / tpd;
                else
                {
                    if (! dec) { e = std::exp(-dd * std::max(t - tp, 0.0)); dec = true; }
                    v = e;
                    e *= r;
                }
                benv_[(size_t) i * nb + j] += pk * v;
            }
            bu.e[j] = e;
            bu.decaying[j] = dec;
        }
    }
    if (! noiseless_)
    {
        if (share_ && burstNoise_.hasPartner())
        {
            // the noise share's burst (setNoiseShare)
            if ((int) bmixA_.size() < n) { bmixA_.assign((size_t) n, 0); bmixB_.assign((size_t) n, 0); }
            std::fill(bmixA_.begin(), bmixA_.begin() + n, std::sqrt(shRhoB_));
            std::fill(bmixB_.begin(), bmixB_.begin() + n, std::sqrt(1 - shRhoB_));
            burstNoise_.processEnv(out, n, benv_.data(), (int) nb, bmixA_.data(), bmixB_.data());
        }
        else
            burstNoise_.processEnv(out, n, benv_.data(), (int) nb);
    }
    const double lifetime = 0.12 * sr_;
    int keep = 0;
    for (int k = 0; k < nBurst_; ++k)
    {
        bursts_[(size_t) k].pos += n;
        if (bursts_[(size_t) k].pos < lifetime)
        {
            if (keep != k) bursts_[(size_t) keep] = bursts_[(size_t) k];
            ++keep;
        }
    }
    nBurst_ = keep;
}

// ------------------------------------------------------------------------------------------------
// Kit

void Kit::init(const KitData* data, bool restrikeDamp, bool variation, int chunk)
{
    std::vector<Instance> all(data->drums.size());
    for (size_t i = 0; i < all.size(); ++i) all[i].model = (int) i;
    init(data, all, restrikeDamp, variation, chunk);
}

void Kit::init(const KitData* data, const std::vector<Instance>& instances, bool restrikeDamp, bool variation, int chunk)
{
    data_ = data;
    chunk_ = std::max(32, chunk / 32 * 32);
    drums_.clear();
    drums_.resize(instances.size());   // a Drum holds its R channel (stereo drums) and is not copied
    model_.assign(instances.size(), 0);
    sym_.clear();
    airLess_.clear();
    for (size_t i = 0; i < drums_.size(); ++i)
    {
        model_[i] = instances[i].model;
        drums_[i].init(&data->drums[(size_t) model_[i]], data, restrikeDamp, variation, chunk_, instances[i].salt);
        const DrumData& d = data->drums[(size_t) model_[i]];
        if (! d.hasSym) continue;
        Sym s;
        s.drum = (int) i;
        s.F = d.sym.freq; s.D = d.sym.decay; s.w = d.sym.w; s.href = d.sym.href;
        s.c.assign(s.F.size(), 0);
        s.y.assign(s.F.size(), 0);
        s.p.assign(s.F.size(), 0);
        s.yr.assign(s.F.size(), 0); s.yi = s.yr; s.pr = s.yr; s.pi = s.yr;
        s.wires.resize((int) d.bands.size(), 23 + (uint32_t) i);
        s.bandMul.assign(d.bands.size(), 1.0);
        for (const auto& b : d.bands) s.bandCen.push_back(std::sqrt(b[0] * b[1]));
        sym_.push_back(std::move(s));
    }
    outs_.assign(drums_.size(), std::vector<double>((size_t) chunk_, 0.0));
    outsR_.assign(drums_.size(), {});
    for (size_t i = 0; i < drums_.size(); ++i)
        if (drums_[i].stereo()) outsR_[i].assign((size_t) chunk_, 0.0);
    runOrder_.assign(drums_.size(), 0);
    quiet_.assign(drums_.size(), 0);
    mix_.assign((size_t) chunk_, 0); head_.assign((size_t) chunk_, 0); drive_.assign((size_t) chunk_, 0); wire_.assign((size_t) chunk_, 0);
    wireR_.assign((size_t) chunk_, 0);
    size_t nbMax = 0;
    for (const auto& s : sym_) nbMax = std::max(nbMax, s.bandMul.size());
    bandEnv_.assign((size_t) chunk_ * nbMax, 0.0);
    gainL_.assign(drums_.size(), 1.0); gainR_ = gainL_; targetL_ = gainL_; targetR_ = gainL_;
    panNow_.assign(drums_.size(), 0.0); panTarget_ = panNow_; farLp_ = panNow_;
    widthNow_.assign(drums_.size(), 1.0); widthTarget_ = widthNow_;
    farLine_.assign(drums_.size(), {}); farPos_.assign(drums_.size(), 0);
    shell_.assign(drums_.size(), Shell {});
}

void Kit::setWireAir(int drum, double share)
{
    airLess_.erase(std::remove_if(airLess_.begin(), airLess_.end(), [drum](const auto& p) { return p.first == drum; }), airLess_.end());
    if (share != 1.0) airLess_.push_back({ drum, 1.0 - share });
}

void Kit::setSymRing(int drum, double g)
{
    for (auto& s : sym_)
        if (s.drum == drum) s.ring = g;
}

void Kit::setSymWires(int drum, double g, bool headOut)
{
    for (auto& s : sym_)
        if (s.drum == drum) { s.wiresG = g; s.headOut = headOut; }
}

void Kit::setSymDrive(int drum, double g)
{
    for (auto& s : sym_)
        if (s.drum == drum) s.drive = g;
}

void Kit::setSymTwins(int drum, const std::vector<int>& twins)
{
    for (auto& s : sym_)
        if (s.drum == drum) s.twins = twins;
}

void Kit::setSymActive(int drum, bool on)
{
    for (auto& s : sym_)
        if (s.drum == drum) s.active = on;
}

void Kit::prepare(double sampleRate)
{
    sr_ = sampleRate;
    for (auto& d : drums_) d.prepare(sampleRate);
    for (auto& s : sym_)
    {
        const DrumData& d = dataOf(s.drum);
        for (size_t j = 0; j < d.bands.size(); ++j)
        {
            const double lo = d.bands[j][0], hi = std::min({ d.bands[j][1], 20000.0, 0.45 * sr_ });
            BandPass bp;
            if (lo >= 0.95 * hi) { s.wires.setBand((int) j, bp, 0); continue; }
            bp.design(lo, hi, sr_);
            s.wires.setBand((int) j, bp, d.bandNormCorr[j] * bp.whiteNoiseNorm(sr_) * d.sym.noisePeak[j]);
        }
    }
    for (int d = 0; d < (int) drums_.size(); ++d) designShell(d);
    reset();
}

void Kit::reset()
{
    for (auto& d : drums_) d.reset();
    for (auto& s : sym_)
    {
        std::fill(s.y.begin(), s.y.end(), C(0));
        s.env = 0;
        s.wires.reset();
        for (double& a : s.air) a = 0;
        s.zc = 0; s.lastH = 0;
    }
    for (auto& s : shell_)
    {
        std::fill(s.s1.begin(), s.s1.end(), 0.0);
        std::fill(s.s2.begin(), s.s2.end(), 0.0);
        std::fill(s.s1r.begin(), s.s1r.end(), 0.0);
        std::fill(s.s2r.begin(), s.s2r.end(), 0.0);
        s.live = false;
    }
}

void Kit::setNoiseless(bool b)
{
    noiseless_ = b;
    for (auto& d : drums_) d.setNoiseless(b);
}

void Kit::render(double* out, int n)
{
    for (int k = 0; k < n; k += chunk_) renderChunk(out + k, nullptr, nullptr, std::min(chunk_, n - k));
}

void Kit::setDrumGains(int drum, double left, double right)
{
    targetL_[(size_t) drum] = left;
    targetR_[(size_t) drum] = right;
}

void Kit::setDrumImage(int drum, double gain, double pan)
{
    // under half a step of the PAN knob (it reads C) is the centre exactly: a host's float residue
    // (a Mac build's centred pan came in at about 1e-7) must not dull a centred drum's far side
    const double p = std::fabs(pan) < 0.005 ? 0.0 : clampd(pan, -1, 1);
    const double r = std::pow(10.0, -kBleedDb * std::fabs(p) / 20.0), gn = std::sqrt(2.0 / (1 + r * r)), gf = r * gn;
    setDrumGains(drum, gain * (p > 0 ? gf : gn), gain * (p > 0 ? gn : gf));
    panTarget_[(size_t) drum] = p;
}

void Kit::setDrumWidth(int drum, double w)
{
    widthTarget_[(size_t) drum] = clampd(w, 0, 2);
}

void Kit::setShellResonance(int drum, double setting)
{
    shell_[(size_t) drum].target = 2 * clampd(setting, 0, 1);
}

void Kit::setShellDepth(int drum, double depthIn)
{
    Shell& s = shell_[(size_t) drum];
    if (depthIn == s.depthIn) return;
    s.depthIn = depthIn;
    designShell(drum);
}

void Kit::setShellSize(int drum, double diamIn, int lugs)
{
    Shell& s = shell_[(size_t) drum];
    if (diamIn == s.diamIn && lugs == s.lugs) return;
    s.diamIn = diamIn;
    s.lugs = lugs;
    designShell(drum);
}

// The drum's shell modes at its depth and this sample rate. The states carry over when the
// number of modes stays (a Size step moves the axial modes a little); otherwise they start again.
void Kit::designShell(int drum)
{
    Shell& s = shell_[(size_t) drum];
    const shell::Spec* spec = shell::findSpec(dataOf(drum).key);
    const std::vector<shell::Mode> modes = spec ? shell::modes(*spec, s.depthIn, s.diamIn, s.lugs) : std::vector<shell::Mode> {};
    const size_t M = modes.size();
    if (s.b0.size() != M)
    {
        s.s1.assign(M, 0.0);
        s.s2.assign(M, 0.0);
        s.live = false;
    }
    if (drums_[(size_t) drum].stereo() && s.s1r.size() != M) { s.s1r.assign(M, 0.0); s.s2r.assign(M, 0.0); }
    s.b0.resize(M); s.a1.resize(M); s.a2.resize(M); s.g.resize(M);
    for (size_t j = 0; j < M; ++j)
    {
        // unit gain at f: b = [(1 - r^2)/2, 0, -(1 - r^2)/2], a = [1, -2 r cos w, r^2]
        const double f = std::min(modes[j].f, 0.45 * sr_);
        const double r = std::exp(-kPi * f / (modes[j].Q * sr_)), w = 2 * kPi * f / sr_;
        s.b0[j] = (1 - r * r) / 2;
        s.a1[j] = -2 * r * std::cos(w);
        s.a2[j] = r * r;
        s.g[j] = modes[j].g;
    }
}

// The shell's ring added to the drum's own buffer, the setting ramped over the call. Nothing is
// touched at setting 0 (the bit-identical path); a silent drum's shell runs only while it rings.
void Kit::runShell(int drum, double* o, double* oR, int n, bool drumSilent)
{
    Shell& s = shell_[(size_t) drum];
    const int M = (int) s.b0.size();
    if (M == 0) return;
    if (s.amt == 0 && s.target == 0)
    {
        if (s.live)
        {
            std::fill(s.s1.begin(), s.s1.end(), 0.0);
            std::fill(s.s2.begin(), s.s2.end(), 0.0);
            std::fill(s.s1r.begin(), s.s1r.end(), 0.0);
            std::fill(s.s2r.begin(), s.s2r.end(), 0.0);
            s.live = false;
        }
        return;
    }
    const double a0 = s.amt, da = (s.target - a0) / n;
    s.amt = s.target;
    if (drumSilent && ! s.live) return;
    const double* b0 = s.b0.data(); const double* a1 = s.a1.data(); const double* a2 = s.a2.data(); const double* g = s.g.data();
    // one channel through the bank's band-passes (a stereo drum's R channel: the same shell, its own states)
    const auto ring = [&](double* x_, double* s1, double* s2) {
        for (int i = 0; i < n; ++i)
        {
            const double x = x_[i];
            double y = 0;
#pragma omp simd reduction(+ : y)
            for (int j = 0; j < M; ++j)
            {
                const double v = b0[j] * x + s1[j];
                s1[j] = -a1[j] * v + s2[j];
                s2[j] = -b0[j] * x - a2[j] * v;
                y += g[j] * v;
            }
            x_[i] = x + (a0 + da * (i + 1)) * y;
        }
    };
    ring(o, s.s1.data(), s.s2.data());
    if (oR) ring(oR, s.s1r.data(), s.s2r.data());
    // a silent drum's shell stops once its ring is far below hearing (-200 dB)
    s.live = true;
    if (drumSilent)
    {
        double mx = 0;
        for (int j = 0; j < M; ++j) mx = std::max({ mx, std::fabs(s.s1[(size_t) j]), std::fabs(s.s2[(size_t) j]) });
        for (size_t j = 0; j < s.s1r.size(); ++j) mx = std::max({ mx, std::fabs(s.s1r[j]), std::fabs(s.s2r[j]) });
        if (mx < 1e-10)
        {
            std::fill(s.s1.begin(), s.s1.end(), 0.0);
            std::fill(s.s2.begin(), s.s2.end(), 0.0);
            std::fill(s.s1r.begin(), s.s1r.end(), 0.0);
            std::fill(s.s2r.begin(), s.s2r.end(), 0.0);
            s.live = false;
        }
    }
}

void Kit::renderStereo(double* L, double* R, int n)
{
    for (int k = 0; k < n; k += chunk_) renderChunk(nullptr, L + k, R + k, std::min(chunk_, n - k));
}

void Kit::renderDrumJob(void* kit, int drum)
{
    Kit& k = *static_cast<Kit*>(kit);
    double* o = k.outs_[(size_t) drum].data();
    std::fill(o, o + k.jobN_, 0.0);
    Drum& dr = k.drums_[(size_t) drum];
    const bool wasSilent = dr.silent();
    double* oR = nullptr;
    if (dr.stereo())   // its R channel in the same job
    {
        oR = k.outsR_[(size_t) drum].data();
        std::fill(oR, oR + k.jobN_, 0.0);
    }
    dr.render(o, k.jobN_, oR);
    k.runShell(drum, o, oR, k.jobN_, wasSilent);   // the shell's ring, in the drum's own job
}

// The chunk in four stages. 1: every drum renders into its own buffer; each drum has its own state
// and random sequences and reads only its own and the kit's read-only data, so the drums that are
// sounding go through the pool (if any), heaviest first, and the silent ones are rendered here
// after it (they cost little and keep their state as before); each drum's shell resonance runs
// in its own job, on its own buffer, after the drum. 2-4 stay on this thread, in this
// order, as before: 2: the mix, summed in drum order (so the same bits at any thread count);
// 3: the snare buzz, each snare driven by the mix with the earlier snares' sympathetic ring and
// wires in it (serial by nature); 4: the per-drum gain ramps into L and R, in drum order, after
// the snare pass has added into the snares' own buffers.
void Kit::renderChunk(double* out, double* L, double* R, int n)
{
    int nRun = 0, nQuiet = 0;
    for (int d = 0; d < (int) drums_.size(); ++d)
    {
        if (drums_[(size_t) d].silent()) { quiet_[(size_t) nQuiet++] = d; continue; }
        // heaviest first: by ringing slots, most first (ties keep drum order); insertion sort, 19 at most
        const int c = drums_[(size_t) d].ringingSlots();
        int k = nRun++;
        while (k > 0 && drums_[(size_t) runOrder_[(size_t) k - 1]].ringingSlots() < c) { runOrder_[(size_t) k] = runOrder_[(size_t) k - 1]; --k; }
        runOrder_[(size_t) k] = d;
    }
    jobN_ = n;
    if (pool_ != nullptr && nRun >= 2)
        pool_->run(nRun, runOrder_.data(), &Kit::renderDrumJob, this);
    else
        for (int k = 0; k < nRun; ++k) renderDrumJob(this, runOrder_[(size_t) k]);
    for (int k = 0; k < nQuiet; ++k) renderDrumJob(this, quiet_[(size_t) k]);

    std::fill(mix_.begin(), mix_.begin() + n, 0.0);
    for (size_t d = 0; d < drums_.size(); ++d)
    {
        const double* o = outs_[d].data();
        if (! outsR_[d].empty())   // a stereo drum: (L + R) / 2, its mono (prototype/engine.py's render())
        {
            const double* oR = outsR_[d].data();
            for (int i = 0; i < n; ++i) mix_[(size_t) i] += 0.5 * (o[i] + oR[i]);
            continue;
        }
        for (int i = 0; i < n; ++i) mix_[(size_t) i] += o[i];
    }
    if (buzz_ > 0)
    {
        // Sympathetic snare buzz: the rest of the kit drives each snare's head modes (air coupling);
        // when the head motion passes the wires' seating level, the wires rattle.
        const double ka = std::exp(-1 / (0.0005 * sr_)), kr = std::exp(-1 / (0.03 * sr_));
        const double thr = 0.004;
        for (auto& s : sym_)
        {
            Drum& dr = drums_[(size_t) s.drum];
            const size_t M = s.F.size();
            // a drum's mono, as it went into the mix: a stereo drum's (L + R) / 2
            const auto mono = [&](int d, int i) {
                const auto& r = outsR_[(size_t) d];
                return r.empty() ? outs_[(size_t) d][(size_t) i] : 0.5 * (outs_[(size_t) d][(size_t) i] + r[(size_t) i]);
            };
            // what drives it: the kit less this drum (its own models, setSymTwins)
            const auto others = [&](int i) {
                double x = mix_[(size_t) i] - mono(s.drum, i);
                for (const int t : s.twins) x -= mono(t, i);
                return x;
            };
            bool any = false;
            if (s.active)
                for (int i = 0; i < n && ! any; ++i) any = others(i) != 0.0;
            else // turned off: undriven, its ring dies away as it would (no click)
                for (size_t j = 0; j < M && ! any; ++j) any = std::norm(s.y[j]) > 1e-24;
            if (! any)
            {
                for (size_t j = 0; j < M; ++j) s.y[j] *= std::exp(C(-s.D[j], 2 * kPi * s.F[j]) * ((double) n / sr_));
                s.env *= std::exp(-n / (0.03 * sr_));
                if (wireTone_)
                    for (double& a : s.air) a *= std::exp(-2 * kPi * kWireAirHz * n / sr_);
                if (buzzWires_) dr.buzzIdle(n);
                continue;
            }
            const double tune = dr.tuneRatio();
            for (size_t j = 0; j < M; ++j)
            {
                s.c[j] = buzz_ * s.drive * s.ring * 0.00017 * s.w[j];
                s.p[j] = std::exp(C(-s.D[j] * dr.decayMul(s.F[j]), 2 * kPi * s.F[j] * tune) / sr_);
            }
            // driven head modes, SIMD across modes
            double* yr = s.yr.data(); double* yi = s.yi.data(); double* pr = s.pr.data(); double* pi = s.pi.data();
            const double* cc = s.c.data();
            for (size_t j = 0; j < M; ++j) { yr[j] = s.y[j].real(); yi[j] = s.y[j].imag(); pr[j] = s.p[j].real(); pi[j] = s.p[j].imag(); }
            const int Mi = (int) M;
            for (int i = 0; i < n; ++i)
            {
                const double x = s.active ? others(i) : 0.0;
                double acc = 0;
#pragma omp simd reduction(+ : acc)
                for (int j = 0; j < Mi; ++j)
                {
                    const double re = cc[j] * x + pr[j] * yr[j] - pi[j] * yi[j];
                    const double im = pr[j] * yi[j] + pi[j] * yr[j];
                    yr[j] = re; yi[j] = im;
                    acc += re;
                }
                head_[(size_t) i] = acc;
            }
            for (size_t j = 0; j < M; ++j) s.y[j] = { yr[j], yi[j] };
            double e = s.env, mx = 0;
            double* ownOut = outs_[(size_t) s.drum].data();
            // a stereo snare: its ring and wires go to both its channels (its mono gets them once, as the mix)
            double* ownOutR = outsR_[(size_t) s.drum].empty() ? nullptr : outsR_[(size_t) s.drum].data();
            if (buzzWires_)
            {
                // its own wires (setBuzzFromWires): the head's motion as they see it (its href the full hit's), with the
                // bass drums' air below the head's modes (setWireTone), into Drum::buzzWires; the ring along as before
                // (unless setSymWires keeps it to its wires). A model without wires (a wires-off model) rings along and does
                // not buzz
                const double kl = std::exp(-2 * kPi * kWireAirHz / sr_);
                const double air = wireTone_ ? kWireAirGain * buzz_ * s.drive * (s.href * s.ring) : 0.0;
                const double inv = 1 / (s.href * s.ring);
                for (int i = 0; i < n; ++i)
                {
                    double ax = 0;
                    if (wireTone_)
                    {
                        double x = s.active ? others(i) : 0.0;
                        if (s.active)
                            for (const auto& [d, less] : airLess_) x -= less * mono(d, i);
                        s.air[0] = kl * s.air[0] + (1 - kl) * x;
                        for (int k = 1; k < 4; ++k) s.air[k] = kl * s.air[k] + (1 - kl) * s.air[k - 1];
                        ax = air * s.air[3];
                    }
                    if (s.headOut)
                    {
                        mix_[(size_t) i] += head_[(size_t) i];
                        ownOut[i] += head_[(size_t) i];
                        if (ownOutR) ownOutR[i] += head_[(size_t) i];
                    }
                    drive_[(size_t) i] = (head_[(size_t) i] + ax) * inv;
                }
                if (noiseless_ || ! dr.hasWires()) continue;
                std::fill(wire_.begin(), wire_.begin() + n, 0.0);
                if (ownOutR) std::fill(wireR_.begin(), wireR_.begin() + n, 0.0);
                dr.buzzWires(drive_.data(), n, wire_.data(), ownOutR ? wireR_.data() : nullptr);
                for (int i = 0; i < n; ++i)
                {
                    const double wL = s.ring * s.wiresG * wire_[(size_t) i], wR = ownOutR ? s.ring * s.wiresG * wireR_[(size_t) i] : wL;
                    mix_[(size_t) i] += 0.5 * (wL + wR);
                    ownOut[i] += wL;
                    if (ownOutR) ownOutR[i] += wR;
                }
                continue;
            }
            if (! wireTone_)
            {
                for (int i = 0; i < n; ++i)
                {
                    mix_[(size_t) i] += head_[(size_t) i];
                    ownOut[i] += head_[(size_t) i];           // the snare's own sympathetic ring (after its drive was taken)
                    if (ownOutR) ownOutR[i] += head_[(size_t) i];
                    const double a = std::fabs(head_[(size_t) i]) / (s.href * s.ring);
                    e = a > e ? ka * e + (1 - ka) * a : kr * e + (1 - kr) * a;
                    const double dv = std::pow(clampd((e - thr) / (0.25 - thr), 0, 1), 0.7);
                    drive_[(size_t) i] = dv;
                    mx = std::max(mx, dv);
                }
                s.env = e;
                if (mx < 1e-6 || noiseless_) continue;
                std::fill(wire_.begin(), wire_.begin() + n, 0.0);
                s.wires.processCommon(wire_.data(), n, drive_.data());
            }
            else
            {
                // the wires' tone (setWireTone): the air below the head's modes joins the motion
                // that seats the wires; the driver's frequency sets the bands' gains every 32 samples
                const DrumData& dd = dataOf(s.drum);
                const int nb = s.wires.size();
                const double kl = std::exp(-2 * kPi * kWireAirHz / sr_), kz = std::exp(-1 / (0.012 * sr_));
                const double air = kWireAirGain * buzz_ * s.drive * (s.href * s.ring), lvl = std::pow(10.0, kWireLevelDb / 20.0);
                for (int i = 0; i < n; ++i)
                {
                    double x = s.active ? others(i) : 0.0;   // the rest of the kit, as it drove the head
                    if (s.active)
                        for (const auto& [d, less] : airLess_) x -= less * mono(d, i);   // the bass drums' share (a stereo drum: its mono)
                    s.air[0] = kl * s.air[0] + (1 - kl) * x;
                    for (int k = 1; k < 4; ++k) s.air[k] = kl * s.air[k] + (1 - kl) * s.air[k - 1];
                    mix_[(size_t) i] += head_[(size_t) i];
                    ownOut[i] += head_[(size_t) i];
                    if (ownOutR) ownOutR[i] += head_[(size_t) i];
                    const double h = head_[(size_t) i] + air * s.air[3];
                    s.zc = kz * s.zc + (1 - kz) * (((h > 0) != (s.lastH > 0)) ? 1.0 : 0.0);
                    s.lastH = h;
                    const double a = std::fabs(h) / (s.href * s.ring);
                    e = a > e ? ka * e + (1 - ka) * a : kr * e + (1 - kr) * a;
                    const double dv = lvl * std::pow(clampd((e - thr) / (0.25 - thr), 0, 1), 0.7);
                    mx = std::max(mx, dv);
                    if ((i & 31) == 0)
                    {
                        const double f = std::max(40.0, s.zc * 0.5 * sr_);
                        const double tilt = clampd(kWireTiltDb * std::log2(f / dd.fMain), -4.0, 4.0);
                        for (int j = 0; j < nb; ++j)
                        {
                            const double c = s.bandCen[(size_t) j];
                            double bump = 0;
                            for (int hN = 1; hN <= 3; ++hN)
                            {
                                const double o = std::log2(c / (f * hN));
                                bump += std::exp(-o * o / (2 * 0.33 * 0.33)) / hN;
                            }
                            s.bandMul[(size_t) j] = std::pow(10.0, (tilt * std::max(0.0, std::log2(c / 2000.0)) + kWireBumpDb * bump) / 20.0);
                        }
                    }
                    double* row = bandEnv_.data() + (size_t) i * (size_t) nb;
                    for (int j = 0; j < nb; ++j) row[j] = dv * s.bandMul[(size_t) j];
                }
                s.env = e;
                if (mx < 1e-6 || noiseless_) continue;
                std::fill(wire_.begin(), wire_.begin() + n, 0.0);
                s.wires.processEnv(wire_.data(), n, bandEnv_.data(), nb);
            }
            if (s.ring != 1.0)   // setSymRing: the wires as loud as the ring
                for (int i = 0; i < n; ++i) wire_[(size_t) i] *= s.ring;
            for (int i = 0; i < n; ++i)
            {
                mix_[(size_t) i] += wire_[(size_t) i];
                ownOut[i] += wire_[(size_t) i];
                if (ownOutR) ownOutR[i] += wire_[(size_t) i];
            }
        }
    }
    // the wires thrown on or off (Drum::throwWires): into the drum's own channels and the mix
    for (size_t d = 0; d < drums_.size(); ++d)
        if (drums_[d].throwing())
        {
            double* o = outs_[d].data();
            double* oR = outsR_[d].empty() ? nullptr : outsR_[d].data();
            std::fill(wire_.begin(), wire_.begin() + n, 0.0);
            if (oR) std::fill(wireR_.begin(), wireR_.begin() + n, 0.0);
            drums_[d].renderThrow(wire_.data(), oR ? wireR_.data() : nullptr, n);
            for (int i = 0; i < n; ++i)
            {
                o[i] += wire_[(size_t) i];
                if (oR) oR[i] += wireR_[(size_t) i];
                mix_[(size_t) i] += oR ? 0.5 * (wire_[(size_t) i] + wireR_[(size_t) i]) : wire_[(size_t) i];
            }
        }
    if (out) std::copy(mix_.begin(), mix_.begin() + n, out);
    if (L && R)
    {
        std::fill(L, L + n, 0.0);
        std::fill(R, R + n, 0.0);
        const double inv = 1.0 / n;
        for (size_t d = 0; d < drums_.size(); ++d)
        {
            const double l0 = gainL_[d], r0 = gainR_[d], dl = (targetL_[d] - l0) * inv, dr = (targetR_[d] - r0) * inv;
            gainL_[d] = targetL_[d];
            gainR_[d] = targetR_[d];
            const double p0 = panNow_[d], p1 = panTarget_[d];
            panNow_[d] = p1;
            const double w0 = widthNow_[d], w1 = widthTarget_[d];
            widthNow_[d] = w1;
            if (l0 == 0 && r0 == 0 && dl == 0 && dr == 0) continue;
            const double* o = outs_[d].data();
            // a stereo drum: each side from its own channel, Pan a balance (the same law; the far side's own
            // channel delayed and high-cut); a mono drum: its one output on both sides
            const double* oL = o;
            const double* oRt = outsR_[d].empty() ? o : outsR_[d].data();
            // its width first (setDrumWidth): the side times w, ramped from the last width to this one; at 1 nothing
            if (! outsR_[d].empty() && (w0 != 1.0 || w1 != 1.0))
            {
                if ((int) wideL_.size() < n) { wideL_.assign((size_t) n, 0.0); wideR_.assign((size_t) n, 0.0); }
                const double dw = (w1 - w0) * inv;
                for (int i = 0; i < n; ++i)
                {
                    const double m = 0.5 * (oL[i] + oRt[i]), s = 0.5 * (oL[i] - oRt[i]) * (w0 + dw * (i + 1));
                    wideL_[(size_t) i] = m + s;
                    wideR_[(size_t) i] = m - s;
                }
                oL = wideL_.data();
                oRt = wideR_.data();
            }
            if (p0 != 0 || p1 != 0)
            {
                // the far channel: delayed (ramped from the last pan's delay to this one's) and high-cut
                auto& line = farLine_[d];
                int wp = farPos_[d];
                const double ms = kBleedItdMs * 1e-3 * sr_, s0 = ms * std::fabs(p0), dsd = (ms * std::fabs(p1) - s0) * inv;
                const double ap = std::fabs(p1);
                const double fc = 20000.0 * std::pow(kBleedShadowHz / 20000.0, ap);
                // the high cut's pole, faded in over the first 0.1 of pan so it starts from nothing
                // (the pans in use, 0.1 and up, are as approved in render 59 A)
                const double a = std::exp(-2 * kPi * std::min(fc, 0.45 * sr_) / sr_) * std::min(1.0, ap / 0.1);
                if ((int) far_.size() < n) far_.assign((size_t) n, 0.0);
                double y = farLp_[d];
                const double* farSrc = p1 > 0 ? oL : oRt;   // the far side's channel
                for (int i = 0; i < n; ++i)
                {
                    line[(size_t) wp] = farSrc[i];
                    const double ds = s0 + dsd * (i + 1);
                    const int di = (int) ds;
                    const double df = ds - di;
                    const double x0 = line[(size_t) ((wp - di) & 511)], x1 = line[(size_t) ((wp - di - 1) & 511)];
                    y = (1 - a) * (x0 + df * (x1 - x0)) + a * y;
                    far_[(size_t) i] = y;
                    wp = (wp + 1) & 511;
                }
                farPos_[d] = wp;
                farLp_[d] = y;
                const double* fL = p1 > 0 ? far_.data() : oL;
                const double* fR = p1 > 0 ? oRt : far_.data();
                for (int i = 0; i < n; ++i)
                {
                    L[i] += (l0 + dl * (i + 1)) * fL[i];
                    R[i] += (r0 + dr * (i + 1)) * fR[i];
                }
                continue;
            }
            for (int i = 0; i < n; ++i)
            {
                L[i] += (l0 + dl * (i + 1)) * oL[i];
                R[i] += (r0 + dr * (i + 1)) * oRt[i];
            }
        }
    }
}

} // namespace tympanis
