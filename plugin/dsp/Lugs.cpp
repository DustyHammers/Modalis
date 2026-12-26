// Lugs.cpp: per-lug tuning, the C++ port of tools/fit/lugs/perlug.py (Lugs.h).
//
// The prototype works on a polar grid (110 radii x 220 angles). Here every grid sum is split into its radial and
// angular parts: each basis vector is a radial function times cos or sin of m theta, and the stress is a sum of
// radial functions times cos or sin of q theta, so a sum over the grid is a radial sum times an angular one, and
// the angular sum vanishes unless q = |m_i - m_j| or m_i + m_j. The sums are the grid's own (the same radii and
// angles), so the numbers are the prototype's to rounding.
#include "Lugs.h"

#include "KitData.h"
#include "LugTables.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

namespace tympanis::lugs
{
namespace
{
constexpr double kPi = 3.141592653589793;
constexpr double kJ01 = 2.404825557695773;
constexpr int kNr = 110, kNt = 220, kQ = 48;
constexpr double kFundUpto = 1.4, kMaxRatio = 12.0;
constexpr double kLooseFloor = 0.7, kTightTop = 1.0;

// the lug's tension change (fraction) for calibration quarter turns t (perlug.lug_tension)
double lugTension(double quarters)
{
    const double t = kQT * quarters;
    return t < 0 ? kLooseFloor * std::tanh(t / kLooseFloor) : kTightTop * std::tanh(t / kTightTop);
}

// Symmetric eigen decomposition (Householder tridiagonalisation, then the implicit QL; JAMA's tred2 / tql2).
// a: n x n row major, in: the matrix, out: the eigenvectors as columns; d: the eigenvalues, ascending.
void eigenSym(std::vector<double>& a, std::vector<double>& d, int n)
{
    std::vector<double> e((size_t) n, 0.0);
    d.assign((size_t) n, 0.0);
    auto V = [&](int i, int j) -> double& { return a[(size_t) i * (size_t) n + (size_t) j]; };
    for (int j = 0; j < n; ++j) d[(size_t) j] = V(n - 1, j);
    for (int i = n - 1; i > 0; --i)
    {
        double scale = 0, h = 0;
        for (int k = 0; k < i; ++k) scale += std::abs(d[(size_t) k]);
        if (scale == 0.0)
        {
            e[(size_t) i] = d[(size_t) i - 1];
            for (int j = 0; j < i; ++j) { d[(size_t) j] = V(i - 1, j); V(i, j) = 0; V(j, i) = 0; }
        }
        else
        {
            for (int k = 0; k < i; ++k) { d[(size_t) k] /= scale; h += d[(size_t) k] * d[(size_t) k]; }
            double f = d[(size_t) i - 1], g = std::sqrt(h);
            if (f > 0) g = -g;
            e[(size_t) i] = scale * g;
            h -= f * g;
            d[(size_t) i - 1] = f - g;
            for (int j = 0; j < i; ++j) e[(size_t) j] = 0;
            for (int j = 0; j < i; ++j)
            {
                f = d[(size_t) j];
                V(j, i) = f;
                g = e[(size_t) j] + V(j, j) * f;
                for (int k = j + 1; k <= i - 1; ++k) { g += V(k, j) * d[(size_t) k]; e[(size_t) k] += V(k, j) * f; }
                e[(size_t) j] = g;
            }
            f = 0;
            for (int j = 0; j < i; ++j) { e[(size_t) j] /= h; f += e[(size_t) j] * d[(size_t) j]; }
            const double hh = f / (h + h);
            for (int j = 0; j < i; ++j) e[(size_t) j] -= hh * d[(size_t) j];
            for (int j = 0; j < i; ++j)
            {
                f = d[(size_t) j]; g = e[(size_t) j];
                for (int k = j; k <= i - 1; ++k) V(k, j) -= (f * e[(size_t) k] + g * d[(size_t) k]);
                d[(size_t) j] = V(i - 1, j);
                V(i, j) = 0;
            }
        }
        d[(size_t) i] = h;
    }
    for (int i = 0; i < n - 1; ++i)
    {
        V(n - 1, i) = V(i, i);
        V(i, i) = 1;
        const double h = d[(size_t) i + 1];
        if (h != 0.0)
        {
            for (int k = 0; k <= i; ++k) d[(size_t) k] = V(k, i + 1) / h;
            for (int j = 0; j <= i; ++j)
            {
                double g = 0;
                for (int k = 0; k <= i; ++k) g += V(k, i + 1) * V(k, j);
                for (int k = 0; k <= i; ++k) V(k, j) -= g * d[(size_t) k];
            }
        }
        for (int k = 0; k <= i; ++k) V(k, i + 1) = 0;
    }
    for (int j = 0; j < n; ++j) { d[(size_t) j] = V(n - 1, j); V(n - 1, j) = 0; }
    V(n - 1, n - 1) = 1;
    e[0] = 0;
    // tql2
    for (int i = 1; i < n; ++i) e[(size_t) i - 1] = e[(size_t) i];
    e[(size_t) n - 1] = 0;
    double f = 0, tst1 = 0;
    const double eps = std::pow(2.0, -52.0);
    for (int l = 0; l < n; ++l)
    {
        tst1 = std::max(tst1, std::abs(d[(size_t) l]) + std::abs(e[(size_t) l]));
        int m = l;
        while (m < n)
        {
            if (std::abs(e[(size_t) m]) <= eps * tst1) break;
            ++m;
        }
        if (m > l)
        {
            do
            {
                double g = d[(size_t) l];
                double p = (d[(size_t) l + 1] - g) / (2.0 * e[(size_t) l]);
                double r = std::hypot(p, 1.0);
                if (p < 0) r = -r;
                d[(size_t) l] = e[(size_t) l] / (p + r);
                d[(size_t) l + 1] = e[(size_t) l] * (p + r);
                const double dl1 = d[(size_t) l + 1];
                double h = g - d[(size_t) l];
                for (int i = l + 2; i < n; ++i) d[(size_t) i] -= h;
                f += h;
                p = d[(size_t) m];
                double c = 1, c2 = c, c3 = c, el1 = e[(size_t) l + 1], s = 0, s2 = 0;
                for (int i = m - 1; i >= l; --i)
                {
                    c3 = c2; c2 = c; s2 = s;
                    g = c * e[(size_t) i];
                    h = c * p;
                    r = std::hypot(p, e[(size_t) i]);
                    e[(size_t) i + 1] = s * r;
                    s = e[(size_t) i] / r;
                    c = p / r;
                    p = c * d[(size_t) i] - s * g;
                    d[(size_t) i + 1] = h + s * (c * g + s * d[(size_t) i]);
                    for (int k = 0; k < n; ++k)
                    {
                        h = V(k, i + 1);
                        V(k, i + 1) = s * V(k, i) + c * h;
                        V(k, i) = c * V(k, i) - s * h;
                    }
                }
                p = -s * s2 * c3 * el1 * e[(size_t) l] / dl1;
                e[(size_t) l] = s * p;
                d[(size_t) l] = c * p;
            } while (std::abs(e[(size_t) l]) > eps * tst1);
        }
        d[(size_t) l] = d[(size_t) l] + f;
        e[(size_t) l] = 0;
    }
    // ascending, the vectors with them
    for (int i = 0; i < n - 1; ++i)
    {
        int k = i;
        double p = d[(size_t) i];
        for (int j = i + 1; j < n; ++j)
            if (d[(size_t) j] < p) { k = j; p = d[(size_t) j]; }
        if (k != i)
        {
            d[(size_t) k] = d[(size_t) i];
            d[(size_t) i] = p;
            for (int j = 0; j < n; ++j) std::swap(V(j, i), V(j, k));
        }
    }
}
} // namespace

double besselJ(int n, double x)
{
    if (n < 0) return (n % 2 ? -1.0 : 1.0) * besselJ(-n, x);
    if (x < 0) return (n % 2 ? -1.0 : 1.0) * besselJ(n, -x);
    if (x == 0.0) return n == 0 ? 1.0 : 0.0;
    // Miller's backward recurrence from well above max(n, x), normalised by J0 + 2 (J2 + J4 + ...) = 1
    const int top = std::max(n, (int) std::ceil(x));
    const int m = 2 * ((top + 20 + (int) std::sqrt(160.0 * (top + 1))) / 2);
    const double tox = 2.0 / x;
    double bjp = 0, bj = 1, sum = 0, ans = 0;
    bool jsum = false;
    for (int j = m; j > 0; --j)
    {
        const double bjm = j * tox * bj - bjp;
        bjp = bj;
        bj = bjm;
        if (std::abs(bj) > 1e200) { bj *= 1e-200; bjp *= 1e-200; ans *= 1e-200; sum *= 1e-200; }
        if (jsum) sum += bj;
        jsum = ! jsum;
        if (j == n) ans = bjp;
    }
    sum = 2.0 * sum - bj;
    if (n == 0) ans = bj;
    return ans / sum;
}

const double* detunePattern(const std::string& model, int lugs, bool bottom)
{
    for (const auto& p : kPatterns)
        if (p.lugs == lugs && model == p.model) return bottom ? p.bottom : p.top;
    return nullptr;
}

struct Model::Impl
{
    int N = 0, K = 0, B = 0;
    std::vector<double> F, A, D, E;   // the middle head layer (amplitudes as the model's, the bank scale taken out)
    std::vector<double> Esel;         // the energy the extra tones are ranked by (build's off)
    double fmain = 0;
    struct Fam { int m = 0, n = 0; double j = 0, ff = 0, dfam = 0; std::vector<int> members, basis; };
    std::vector<Fam> fams;
    std::vector<int> lab;             // per slot: its family, or -1 (above 12 x the fundamental)
    std::vector<int> vf, vo;          // per basis vector: its family, 0 cos / 1 sin
    std::vector<double> om;           // per basis vector: 2 pi ff
    std::vector<double> rr, wr;       // the grid's radii and their weights r dr
    std::vector<double> Ra, Rb;       // B x Nr: Dr's and Dt's radial parts (normalised)
    std::vector<double> ang, dang;    // B x Nt: their angular parts
    std::vector<double> cosq, sinq;   // (2 kQ + 1) x Nt: cos, sin of q theta
    std::vector<double> Prr, Ptt, Prt;   // (kQ + 1) x Nr: the stress harmonics' radial parts
    std::vector<double> lugAng;
    int i01 = -1, f01 = -1;           // the (0, 1) family's basis vector and family
    std::vector<int> hiFams;          // the 10 highest families
    double xq = 0;                    // the fundamental's exposure with one lug a calibration quarter turn off
    // the fundamental's coupled pair (the batter and bottom heads)
    bool pair = false;
    bool single = false;              // one head (build's singleHead): no two heads, no bottom lugs
    std::vector<int> g1, g2;
    double f1 = 0, f2 = 0, A1 = 0, A2 = 0, th = 0, fb = 0, fr = 0, kap = 0, mc = 0, d1 = 0, d2 = 0;
    int k01 = -1;                     // the strongest (0, 1) slot
    int kf = -1;                      // the strongest (0, 1) slot by energy (the fundamental, for the readout)

    double angSum(const double* x, const double* y, const double* z) const
    {
        double s = 0;
        for (int t = 0; t < kNt; ++t) s += x[t] * y[t] * z[t];
        return s * (2 * kPi / kNt);
    }
    double angSum2(const double* x, const double* y) const
    {
        double s = 0;
        for (int t = 0; t < kNt; ++t) s += x[t] * y[t];
        return s * (2 * kPi / kNt);
    }
    double radSum(const double* p, const double* x, const double* y) const
    {
        double s = 0;
        for (int r = 0; r < kNr; ++r) s += wr[(size_t) r] * p[r] * x[r] * y[r];
        return s;
    }
    double radSum2(const double* x, const double* y) const
    {
        double s = 0;
        for (int r = 0; r < kNr; ++r) s += wr[(size_t) r] * x[r] * y[r];
        return s;
    }
    const double* ra(int i) const { return Ra.data() + (size_t) i * kNr; }
    const double* rb(int i) const { return Rb.data() + (size_t) i * kNr; }
    const double* an(int i) const { return ang.data() + (size_t) i * kNt; }
    const double* da(int i) const { return dang.data() + (size_t) i * kNt; }
    int mOf(int i) const { return fams[(size_t) vf[(size_t) i]].m; }

    // the stress harmonics from per-lug tension changes (perlug.Membrane.field): the mean c0 and c_q, q = 2 .. kQ
    void field(const std::vector<double>& eps, double& c0, std::vector<double>& cr, std::vector<double>& ci) const
    {
        c0 = std::accumulate(eps.begin(), eps.end(), 0.0) / (double) N;
        cr.assign(kQ + 1, 0.0);
        ci.assign(kQ + 1, 0.0);
        for (int q = 2; q <= kQ; ++q)
        {
            double re = 0, im = 0;
            for (int k = 0; k < N; ++k) { re += eps[(size_t) k] * std::cos(q * lugAng[(size_t) k]); im -= eps[(size_t) k] * std::sin(q * lugAng[(size_t) k]); }
            const double g = (2.0 / N) * std::exp(-std::pow(q / (1.5 * N), 2.0));
            re *= g; im *= g;
            if (std::hypot(re, im) < 1e-9) continue;
            cr[(size_t) q] = re; ci[(size_t) q] = im;
        }
    }

    // G_ij: the stress's coupling of basis vectors i and j (perlug.Membrane.solve's G)
    double coupling(int i, int j, double c0, const std::vector<double>& cr, const std::vector<double>& ci,
                    std::vector<double>& cq, std::vector<double>& sq) const
    {
        const int mi = mOf(i), mj = mOf(j);
        double g = 0;
        if (mi == mj && c0 != 0)
            g += c0 * (radSum2(ra(i), ra(j)) * angSum2(an(i), an(j)) + radSum2(rb(i), rb(j)) * angSum2(da(i), da(j)));
        const int qs[2] = { std::abs(mi - mj), mi + mj };
        for (int c = 0; c < 2; ++c)
        {
            const int q = qs[c];
            if (c == 1 && q == qs[0]) break;
            if (q < 2 || q > kQ || (cr[(size_t) q] == 0 && ci[(size_t) q] == 0)) continue;
            const double* cs = cosq.data() + (size_t) q * kNt;
            const double* sn = sinq.data() + (size_t) q * kNt;
            for (int t = 0; t < kNt; ++t)
            {
                cq[(size_t) t] = cr[(size_t) q] * cs[t] - ci[(size_t) q] * sn[t];
                sq[(size_t) t] = cr[(size_t) q] * sn[t] + ci[(size_t) q] * cs[t];
            }
            const double* prr = Prr.data() + (size_t) q * kNr;
            const double* ptt = Ptt.data() + (size_t) q * kNr;
            const double* prt = Prt.data() + (size_t) q * kNr;
            g += radSum(prr, ra(i), ra(j)) * angSum(an(i), an(j), cq.data());
            g += radSum(ptt, rb(i), rb(j)) * angSum(da(i), da(j), cq.data());
            g += radSum(prt, ra(i), rb(j)) * angSum(an(i), da(j), sq.data());
            g += radSum(prt, ra(j), rb(i)) * angSum(an(j), da(i), sq.data());
        }
        return g;
    }

    // the unevenness's Gram matrix Gu (perlug.unevenness weighted by the basis): rows of the basis vectors in `want`
    // (all: every vector), as a B x B matrix
    void unevenGram(const std::vector<double>& eps, std::vector<double>& Gu, int only = -1) const
    {
        double c0;
        std::vector<double> cr, ci;
        field(eps, c0, cr, ci);
        // U on the grid: (srr - c0)^2 + (stt - c0)^2 + 2 srt^2
        std::vector<double> U((size_t) kNr * kNt, 0.0), s1((size_t) kNt), s2((size_t) kNt), s3((size_t) kNt);
        for (int r = 0; r < kNr; ++r)
        {
            std::fill(s1.begin(), s1.end(), 0.0); std::fill(s2.begin(), s2.end(), 0.0); std::fill(s3.begin(), s3.end(), 0.0);
            for (int q = 2; q <= kQ; ++q)
            {
                if (cr[(size_t) q] == 0 && ci[(size_t) q] == 0) continue;
                const double* cs = cosq.data() + (size_t) q * kNt;
                const double* sn = sinq.data() + (size_t) q * kNt;
                const double prr = Prr[(size_t) q * kNr + (size_t) r], ptt = Ptt[(size_t) q * kNr + (size_t) r], prt = Prt[(size_t) q * kNr + (size_t) r];
                for (int t = 0; t < kNt; ++t)
                {
                    const double cqv = cr[(size_t) q] * cs[t] - ci[(size_t) q] * sn[t];
                    const double sqv = cr[(size_t) q] * sn[t] + ci[(size_t) q] * cs[t];
                    s1[(size_t) t] += prr * cqv; s2[(size_t) t] += ptt * cqv; s3[(size_t) t] += prt * sqv;
                }
            }
            for (int t = 0; t < kNt; ++t)
                U[(size_t) r * kNt + (size_t) t] = s1[(size_t) t] * s1[(size_t) t] + s2[(size_t) t] * s2[(size_t) t] + 2 * s3[(size_t) t] * s3[(size_t) t];
        }
        // its Fourier series in theta at each radius (exact on the grid: U's harmonics stay under kNt / 2)
        const int P = 2 * kQ;
        std::vector<double> Uc((size_t) (P + 1) * kNr, 0.0), Us((size_t) (P + 1) * kNr, 0.0);
        for (int r = 0; r < kNr; ++r)
            for (int p = 0; p <= P; ++p)
            {
                double c = 0, s = 0;
                const double* cs = cosq.data() + (size_t) p * kNt;
                const double* sn = sinq.data() + (size_t) p * kNt;
                for (int t = 0; t < kNt; ++t) { c += U[(size_t) r * kNt + (size_t) t] * cs[t]; s += U[(size_t) r * kNt + (size_t) t] * sn[t]; }
                const double nrm = p == 0 ? 1.0 / kNt : 2.0 / kNt;
                Uc[(size_t) p * kNr + (size_t) r] = c * nrm;
                Us[(size_t) p * kNr + (size_t) r] = s * nrm;
            }
        Gu.assign((size_t) B * (size_t) B, 0.0);
        for (int i = 0; i < B; ++i)
            for (int j = i; j < B; ++j)
            {
                if (only >= 0 && (i != only || j != only)) continue;
                const int mi = mOf(i), mj = mOf(j);
                const int ps[2] = { std::abs(mi - mj), mi + mj };
                double g = 0;
                for (int c = 0; c < 2; ++c)
                {
                    const int p = ps[c];
                    if (c == 1 && p == ps[0]) break;
                    const double* cs = cosq.data() + (size_t) p * kNt;
                    const double* sn = sinq.data() + (size_t) p * kNt;
                    const double* uc = Uc.data() + (size_t) p * kNr;
                    const double* us = Us.data() + (size_t) p * kNr;
                    g += radSum(uc, ra(i), ra(j)) * angSum(an(i), an(j), cs) + radSum(us, ra(i), ra(j)) * angSum(an(i), an(j), sn);
                    g += radSum(uc, rb(i), rb(j)) * angSum(da(i), da(j), cs) + radSum(us, rb(i), rb(j)) * angSum(da(i), da(j), sn);
                }
                Gu[(size_t) i * (size_t) B + (size_t) j] = Gu[(size_t) j * (size_t) B + (size_t) i] = g;
            }
    }
};

Model::Model() = default;
Model::~Model() = default;
Model::Model(Model&&) noexcept = default;
Model& Model::operator=(Model&&) noexcept = default;
bool Model::valid() const noexcept { return p != nullptr; }
bool Model::hasPair() const noexcept { return p != nullptr && p->pair; }
int Model::lugs() const noexcept { return p ? p->N : 0; }

bool Model::build(const DrumData& d, int lugs, const DrumData* off, bool singleHead)
{
    p.reset();
    if (! d.hasArt(Art::Head) || lugs < 2 || lugs > kMaxLugs) return false;
    auto m = std::make_unique<Impl>();
    const auto& HL = d.arts[(size_t) Art::Head];
    const Layer& L = HL[HL.size() / 2];
    m->N = lugs;
    m->single = singleHead;
    m->K = (int) L.freq.size();
    const size_t K = (size_t) m->K;
    m->F = L.freq; m->D = L.decay; m->A = L.amp;
    if (d.bankScale.size() == K)
        for (size_t k = 0; k < K; ++k) m->A[k] = d.bankScale[k] > 0 ? L.amp[k] / d.bankScale[k] : L.amp[k];
    m->E.resize(K);
    for (size_t k = 0; k < K; ++k) m->E[k] = m->A[k] * m->A[k] / std::max(m->D[k], 0.5);
    // the energy the extra tones are ranked by (the cap): with a snare's wires-off model on the same slots, each slot's
    // larger of the two (its middle head layer too); else its own
    m->Esel = m->E;
    if (off != nullptr && off->hasArt(Art::Head))
    {
        const auto& OL = off->arts[(size_t) Art::Head];
        const Layer& O = OL[OL.size() / 2];
        if (O.amp.size() == K && O.decay.size() == K)
            for (size_t k = 0; k < K; ++k)
            {
                const double a = off->bankScale.size() == K && off->bankScale[k] > 0 ? O.amp[k] / off->bankScale[k] : O.amp[k];
                m->Esel[k] = std::max(m->Esel[k], a * a / std::max(O.decay[k], 0.5));
            }
    }
    {
        double best = -1;
        for (size_t k = 0; k < K; ++k)
            if (m->F[k] < 600 && m->E[k] > best) { best = m->E[k]; m->fmain = m->F[k]; }
        if (best < 0) return false;
    }
    // each slot's family (perlug.labels): under 1.4 x the fundamental (0, 1); over 12 x none; else the nearest ideal
    // mode in log frequency (never (0, 1))
    std::vector<int> zlab(K, -1);
    for (size_t k = 0; k < K; ++k)
    {
        const double r = m->F[k] / m->fmain;
        if (r < kFundUpto) zlab[k] = 0;
        else if (r > kMaxRatio) zlab[k] = -1;
        else
        {
            int bi = 0;
            double bv = 1e300;
            for (int i = 0; i < kNumZeros; ++i)
            {
                const double rat = kZeros[i].j / kJ01;
                const double v = std::abs(std::log(rat / r)) + (rat < 1.01 ? 9.0 : 0.0);
                if (v < bv) { bv = v; bi = i; }
            }
            zlab[k] = bi;
        }
    }
    // the families, by frequency (kZeros is), and their slots
    std::vector<int> famOfZero((size_t) kNumZeros, -1);
    for (int i = 0; i < kNumZeros; ++i)
    {
        bool used = false;
        for (size_t k = 0; k < K; ++k) used = used || zlab[k] == i;
        if (! used) continue;
        famOfZero[(size_t) i] = (int) m->fams.size();
        Impl::Fam f;
        f.m = kZeros[i].m; f.n = kZeros[i].n; f.j = kZeros[i].j;
        m->fams.push_back(f);
    }
    m->lab.assign(K, -1);
    for (size_t k = 0; k < K; ++k)
        if (zlab[k] >= 0) { m->lab[k] = famOfZero[(size_t) zlab[k]]; m->fams[(size_t) m->lab[k]].members.push_back((int) k); }
    for (auto& f : m->fams)
    {
        double se = 0, sl = 0, sd = 0, sumD = 0;
        for (const int k : f.members) { se += m->E[(size_t) k]; sl += m->E[(size_t) k] * std::log(m->F[(size_t) k]); sd += m->E[(size_t) k] * m->D[(size_t) k]; sumD += m->D[(size_t) k]; }
        f.ff = std::exp(sl / std::max(se, 1e-30));
        f.dfam = se > 0 ? sd / std::max(se, 1e-30) : sumD / (double) f.members.size();
    }
    // the basis: each family's cos, then its sin (m > 0)
    for (size_t fi = 0; fi < m->fams.size(); ++fi)
        for (int o = 0; o < (m->fams[fi].m == 0 ? 1 : 2); ++o)
        {
            m->fams[fi].basis.push_back((int) m->vf.size());
            m->vf.push_back((int) fi); m->vo.push_back(o);
            m->om.push_back(2 * kPi * m->fams[fi].ff);
        }
    m->B = (int) m->vf.size();
    const int B = m->B;
    // the grid and the basis vectors' parts on it (perlug.Membrane)
    m->rr.resize(kNr); m->wr.resize(kNr);
    for (int r = 0; r < kNr; ++r) { m->rr[(size_t) r] = (r + 0.5) / kNr; m->wr[(size_t) r] = m->rr[(size_t) r] / kNr; }
    m->Ra.assign((size_t) B * kNr, 0.0); m->Rb.assign((size_t) B * kNr, 0.0);
    m->ang.assign((size_t) B * kNt, 0.0); m->dang.assign((size_t) B * kNt, 0.0);
    for (int i = 0; i < B; ++i)
    {
        const auto& f = m->fams[(size_t) m->vf[(size_t) i]];
        const int o = m->vo[(size_t) i];
        double* ra = m->Ra.data() + (size_t) i * kNr;
        double* rb = m->Rb.data() + (size_t) i * kNr;
        double* an = m->ang.data() + (size_t) i * kNt;
        double* da = m->dang.data() + (size_t) i * kNt;
        for (int r = 0; r < kNr; ++r)
        {
            const double x = f.j * m->rr[(size_t) r];
            const double jp = f.m == 0 ? -besselJ(1, x) : 0.5 * (besselJ(f.m - 1, x) - besselJ(f.m + 1, x));
            ra[r] = f.j * jp;
            rb[r] = besselJ(f.m, x) / m->rr[(size_t) r];
        }
        for (int t = 0; t < kNt; ++t)
        {
            const double th = 2 * kPi * t / kNt;
            an[t] = o == 0 ? std::cos(f.m * th) : std::sin(f.m * th);
            da[t] = o == 0 ? -f.m * std::sin(f.m * th) : f.m * std::cos(f.m * th);
        }
        // normalised in gradient energy over the grid
        const double nrm = std::sqrt(m->radSum2(ra, ra) * m->angSum2(an, an) + m->radSum2(rb, rb) * m->angSum2(da, da));
        for (int r = 0; r < kNr; ++r) { ra[r] /= nrm; rb[r] /= nrm; }
    }
    m->cosq.assign((size_t) (2 * kQ + 1) * kNt, 0.0); m->sinq.assign((size_t) (2 * kQ + 1) * kNt, 0.0);
    for (int q = 0; q <= 2 * kQ; ++q)
        for (int t = 0; t < kNt; ++t)
        {
            const double th = 2 * kPi * t / kNt;
            m->cosq[(size_t) q * kNt + (size_t) t] = std::cos(q * th);
            m->sinq[(size_t) q * kNt + (size_t) t] = std::sin(q * th);
        }
    m->Prr.assign((size_t) (kQ + 1) * kNr, 0.0); m->Ptt = m->Prr; m->Prt = m->Prr;
    for (int q = 2; q <= kQ; ++q)
        for (int r = 0; r < kNr; ++r)
        {
            const double R = m->rr[(size_t) r], a = std::pow(R, q - 2), b = std::pow(R, q);
            m->Prr[(size_t) q * kNr + (size_t) r] = q / 2.0 * a - (q - 2) / 2.0 * b;
            m->Ptt[(size_t) q * kNr + (size_t) r] = -q / 2.0 * a + (q + 2) / 2.0 * b;
            m->Prt[(size_t) q * kNr + (size_t) r] = -q / 2.0 * (a - b);
        }
    m->lugAng.resize((size_t) lugs);
    for (int k = 0; k < lugs; ++k) m->lugAng[(size_t) k] = kPi / lugs + 2 * kPi * k / lugs;   // lug 1 half a gap past 12 o'clock
    for (size_t fi = 0; fi < m->fams.size(); ++fi)
        if (m->fams[fi].m == 0 && m->fams[fi].n == 1) { m->f01 = (int) fi; m->i01 = m->fams[fi].basis[0]; }
    for (size_t fi = m->fams.size() > 10 ? m->fams.size() - 10 : 0; fi < m->fams.size(); ++fi) m->hiFams.push_back((int) fi);
    // the slack's scale: the fundamental's exposure with one lug a calibration quarter turn off
    if (m->i01 >= 0)
    {
        std::vector<double> eps1((size_t) lugs, 0.0);
        eps1[0] = lugTension(-1.0);
        std::vector<double> Gu;
        m->unevenGram(eps1, Gu, m->i01);
        m->xq = Gu[(size_t) m->i01 * (size_t) B + (size_t) m->i01];
    }
    // the two heads: the fundamental's group and the bottom head's partner (kPartnerMin), the stronger side
    {
        double best = -1;
        for (size_t k = 0; k < K; ++k)
            if (m->lab[k] == m->f01 && m->f01 >= 0 && m->E[k] > best) { best = m->E[k]; m->kf = (int) k; }
        std::vector<int> g0, gb, ga;   // the fundamental's, below it, above it
        for (size_t k = 0; k < K; ++k)
        {
            if (m->f01 < 0 || m->lab[k] != m->f01) continue;
            const double r = m->F[k] / m->fmain;
            if (std::abs(r - 1) < 0.025) g0.push_back((int) k);
            else if (r >= 0.92 && r < 0.975) gb.push_back((int) k);
            else if (r > 1.025 && r <= 1.10) ga.push_back((int) k);
        }
        const auto energy = [&](const std::vector<int>& g) { double e = 0; for (const int k : g) e += m->E[(size_t) k]; return e; };
        const double E0 = energy(g0), Eb = energy(gb), Ea = energy(ga);
        const bool above = Ea >= Eb;
        // a drum with one head has no bottom head to couple: its tones near the fundamental (the gong drum's 1.03-1.10 x,
        // three octobans' too) are the batter's own
        if (m->single) g0.clear();
        const std::vector<int> g1 = above ? g0 : gb, g2 = above ? ga : g0;   // the lower group, the upper
        const double E1 = above ? E0 : Eb, E2 = above ? Ea : E0, Ep = above ? Ea : Eb;
        if (! g1.empty() && ! g2.empty() && E1 > 0 && E2 > 0 && Ep / (E0 + Ep) >= kPartnerMin)
        {
            m->pair = true;
            m->g1 = g1; m->g2 = g2;
            double l1 = 0, l2 = 0, a1 = 0, a2 = 0, sd1 = 0, sd2 = 0;
            for (const int k : g1) { l1 += m->E[(size_t) k] * std::log(m->F[(size_t) k]); a1 += m->A[(size_t) k] * m->A[(size_t) k]; sd1 += m->E[(size_t) k] * m->D[(size_t) k]; }
            for (const int k : g2) { l2 += m->E[(size_t) k] * std::log(m->F[(size_t) k]); a2 += m->A[(size_t) k] * m->A[(size_t) k]; sd2 += m->E[(size_t) k] * m->D[(size_t) k]; }
            m->f1 = std::exp(l1 / E1); m->f2 = std::exp(l2 / E2);
            m->A1 = std::sqrt(a1); m->A2 = std::sqrt(a2);
            m->d1 = sd1 / std::max(E1, 1e-30); m->d2 = sd2 / std::max(E2, 1e-30);
            m->th = std::atan(std::sqrt(m->A2 / m->A1));
            m->mc = 0.5 * (m->f1 + m->f2);
            const double half = 0.5 * (m->f2 - m->f1);
            m->fb = m->mc - half * std::cos(2 * m->th);
            m->fr = m->mc + half * std::cos(2 * m->th);
            m->kap = half * std::sin(2 * m->th);
            double bk = -1;
            for (const int k : g0)
                if (m->E[(size_t) k] > bk) { bk = m->E[(size_t) k]; m->k01 = k; }
        }
    }
    p = std::move(m);
    return true;
}

std::unique_ptr<Tones> Model::solve(const double* top, const double* bottom, Info* info) const
{
    if (! p) return nullptr;
    const Impl& m = *p;
    if (m.single) bottom = nullptr;   // one head: no bottom lugs
    const int N = m.N, B = m.B;
    const size_t K = (size_t) m.K;
    bool anyTop = false, anyBottom = false;
    for (int k = 0; k < N; ++k) { anyTop = anyTop || (top != nullptr && top[k] != 0.0); anyBottom = anyBottom || (bottom != nullptr && bottom[k] != 0.0); }
    if (! anyTop && ! anyBottom) return nullptr;
    std::vector<double> eps((size_t) N, 0.0), epsB((size_t) N, 0.0);
    for (int k = 0; k < N; ++k)
    {
        eps[(size_t) k] = lugTension((top != nullptr ? top[k] : 0.0) * kTurnQ);
        epsB[(size_t) k] = lugTension((bottom != nullptr ? bottom[k] : 0.0) * kTurnQ);
    }
    // the slack (below): only lugs looser than as recorded (the head sits loose on the bearing edge there); the tight
    // term: each head's lugs' mean turns tighter
    std::vector<double> slackT((size_t) N), slackB((size_t) N);
    bool anySlackT = false, anySlackB = false;
    double tightT = 0, tightB = 0;
    for (int k = 0; k < N; ++k)
    {
        slackT[(size_t) k] = std::min(eps[(size_t) k], 0.0);
        slackB[(size_t) k] = std::min(epsB[(size_t) k], 0.0);
        anySlackT = anySlackT || slackT[(size_t) k] < 0;
        anySlackB = anySlackB || slackB[(size_t) k] < 0;
        tightT += std::max(top != nullptr ? top[k] : 0.0, 0.0) / N;
        tightB += std::max(bottom != nullptr ? bottom[k] : 0.0, 0.0) / N;
    }
    const auto gTight = [](double turns) { return kTightMax * (1 - std::exp(-turns / kTightTurns)); };
    // the batter: K = diag(om^2) + om G om, its modes (perlug.Membrane.solve)
    double c0;
    std::vector<double> cr, ci, cq((size_t) kNt), sq((size_t) kNt);
    m.field(eps, c0, cr, ci);
    std::vector<double> Km((size_t) B * (size_t) B, 0.0);
    for (int i = 0; i < B; ++i)
        for (int j = i; j < B; ++j)
        {
            const double g = m.coupling(i, j, c0, cr, ci, cq, sq);
            const double v = m.om[(size_t) i] * g * m.om[(size_t) j] + (i == j ? m.om[(size_t) i] * m.om[(size_t) i] : 0.0);
            Km[(size_t) i * (size_t) B + (size_t) j] = Km[(size_t) j * (size_t) B + (size_t) i] = v;
        }
    std::vector<double> w2;
    eigenSym(Km, w2, B);
    std::vector<double> w((size_t) B);
    for (int e = 0; e < B; ++e) w[(size_t) e] = std::sqrt(std::max(w2[(size_t) e], 1e-9));
    const auto X = [&](int i, int e) { return Km[(size_t) i * (size_t) B + (size_t) e]; };
    const size_t NF = m.fams.size();
    std::vector<double> comp(NF * (size_t) B, 0.0);   // [family][mode]: each new mode's share of each family
    for (int i = 0; i < B; ++i)
        for (int e = 0; e < B; ++e) comp[(size_t) m.vf[(size_t) i] * (size_t) B + (size_t) e] += X(i, e) * X(i, e);

    // each slot's tones: the new modes it projects onto, modes at one frequency as one tone; kept by their largest
    // share at any stick angle (at least kKeep), the four largest
    struct T { int g; double pcc, pss, pcs, mx; };
    std::vector<std::vector<T>> tones(K);
    for (size_t k = 0; k < K; ++k)
    {
        const int fi = m.lab[k];
        if (fi < 0) { tones[k].push_back({ -1, 1, 0, 0, 1 }); continue; }
        const auto& fam = m.fams[(size_t) fi];
        const int ic = fam.basis[0], is = fam.m > 0 ? fam.basis[1] : -1;
        std::vector<T> grp;
        for (int e = 0; e < B; ++e)
        {
            const double xc = X(ic, e), xs = is >= 0 ? X(is, e) : 0.0;
            if (xc * xc + xs * xs < 1e-12) continue;
            T* t = nullptr;
            for (auto& gq : grp)
                if (std::abs(w[(size_t) gq.g] / w[(size_t) e] - 1) < 1e-7) { t = &gq; break; }
            if (t == nullptr) { grp.push_back({ e, 0, 0, 0, 0 }); t = &grp.back(); }
            t->pcc += xc * xc; t->pss += xs * xs; t->pcs += xc * xs;
        }
        // each tone's largest share where the stick lands (kStrikeAngle, give or take two of its wanders)
        for (auto& t : grp)
        {
            if (fam.m == 0) { t.mx = t.pcc; continue; }
            t.mx = 0;
            for (int a = -2; a <= 2; ++a)
            {
                const double ph = fam.m * (kStrikeAngle + a * kAngleWander), c = std::cos(ph), s = std::sin(ph);
                t.mx = std::max(t.mx, t.pcc * c * c + t.pss * s * s + 2 * t.pcs * c * s);
            }
        }
        std::sort(grp.begin(), grp.end(), [](const T& a, const T& b) { return a.mx > b.mx; });
        std::vector<T> sel;
        for (const auto& t : grp)
            if (t.mx >= kKeep && sel.size() < 4) sel.push_back(t);
        if (sel.empty() && ! grp.empty()) sel.push_back(grp[0]);
        tones[k] = sel;
    }
    // the cap: the extra tones ranked by the slot's energy times their largest share
    {
        std::vector<std::pair<double, std::pair<size_t, size_t>>> extra;
        for (size_t k = 0; k < K; ++k)
            for (size_t j = 1; j < tones[k].size(); ++j) extra.push_back({ m.Esel[k] * tones[k][j].mx, { k, j } });
        std::sort(extra.begin(), extra.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        std::vector<std::vector<uint8_t>> keep(K);
        for (size_t k = 0; k < K; ++k) keep[k].assign(tones[k].size(), 1);
        for (size_t x = (size_t) kMaxExtraTones; x < extra.size(); ++x) keep[extra[x].second.first][extra[x].second.second] = 0;
        for (size_t k = 0; k < K; ++k)
        {
            std::vector<T> kept;
            for (size_t j = 0; j < tones[k].size(); ++j)
                if (keep[k][j]) kept.push_back(tones[k][j]);
            tones[k] = kept;
        }
    }
    // the fundamental's coupled pair: the batter's own (0, 1) move, the bottom head's own lugs
    double r1 = 1, r2 = 1, a1n = 1, a2n = 1, th2 = m.th, sr = 1, xb = 0, f1n = 0, f2n = 0, sbv = 1;
    // the batter's (0, 1) mode: the one the pair's strongest batter slot projects onto most (the pair), and the
    // strongest (0, 1) slot's (the slack)
    int e01 = -1, e01s = -1;
    if (m.k01 >= 0 && ! tones[(size_t) m.k01].empty()) e01 = tones[(size_t) m.k01][0].g;
    if (m.kf >= 0 && ! tones[(size_t) m.kf].empty()) e01s = tones[(size_t) m.kf][0].g;
    if (anyBottom && m.i01 >= 0)
    {
        // the bottom head's (0, 1) mode in the stress its lugs set up (a membrane of that mode alone)
        double cb0;
        std::vector<double> cbr, cbi;
        m.field(epsB, cb0, cbr, cbi);
        const double g = m.coupling(m.i01, m.i01, cb0, cbr, cbi, cq, sq);
        sr = std::sqrt(std::max(1.0 + g, 1e-9));
    }
    if (m.pair && e01 >= 0)
    {
        const double sb = w[(size_t) e01] / (2 * kPi * m.fams[(size_t) m.f01].ff);
        sbv = sb;
        const double fb2 = m.fb * sb;
        const double frr = m.fr * sr;
        const double mc2 = 0.5 * (fb2 + frr), half2 = std::sqrt(std::pow(0.5 * (frr - fb2), 2.0) + m.kap * m.kap);
        th2 = 0.5 * std::atan2(2 * m.kap, frr - fb2);
        const double ca = std::pow(std::cos(th2), 2.0) / std::pow(std::cos(m.th), 2.0), sa = std::pow(std::sin(th2), 2.0) / std::pow(std::sin(m.th), 2.0);
        const double nrm = std::sqrt((m.A1 * m.A1 + m.A2 * m.A2) / (ca * ca * m.A1 * m.A1 + sa * sa * m.A2 * m.A2));
        r1 = (mc2 - half2) / m.f1; r2 = (mc2 + half2) / m.f2;
        f1n = mc2 - half2; f2n = mc2 + half2;
        a1n = ca * nrm; a2n = sa * nrm;
    }
    // the slack: each new mode's exposure to the head's unevenness, and the bottom head's (0, 1) to its own
    std::vector<double> expo((size_t) B, 0.0);
    double x0 = 0, expoHi = 0;
    const auto gsat = [&](double x) { return x0 > 0 ? kSlackMax * (1 - std::exp(-x / x0)) : 0.0; };
    if (kSlackQuarter > 0 && m.i01 >= 0 && m.xq > 0)
    {
        x0 = -m.xq / std::log(1 - kSlackQuarter / kSlackMax);
        if (anySlackT)
        {
            std::vector<double> Gu;
            m.unevenGram(slackT, Gu);
            for (int e = 0; e < B; ++e)
            {
                double s = 0;
                for (int i = 0; i < B; ++i)
                {
                    const double xi = X(i, e);
                    if (xi == 0) continue;
                    double r = 0;
                    for (int j = 0; j < B; ++j) r += Gu[(size_t) i * (size_t) B + (size_t) j] * X(j, e);
                    s += xi * r;
                }
                expo[(size_t) e] = s;
            }
        }
        if (anySlackB)
        {
            std::vector<double> Gu;
            m.unevenGram(slackB, Gu, m.i01);
            xb = Gu[(size_t) m.i01 * (size_t) B + (size_t) m.i01];
        }
        double sh = 0;
        int nh = 0;
        for (int e = 0; e < B; ++e)
        {
            size_t best = 0;
            for (size_t f = 1; f < NF; ++f)
                if (comp[f * (size_t) B + (size_t) e] > comp[best * (size_t) B + (size_t) e]) best = f;
            if (std::find(m.hiFams.begin(), m.hiFams.end(), (int) best) != m.hiFams.end()) { sh += expo[(size_t) e]; ++nh; }
        }
        expoHi = nh > 0 ? sh / nh : 0.0;
    }
    // the tones for the engine
    auto out = std::make_unique<Tones>();
    Tones& t = *out;
    t.K = (int) K;
    t.ratio.assign(K, 1.0); t.dq.assign(K, 1.0); t.amp.assign(K, 1.0); t.m.assign(K, 0);
    t.pcc.assign(K, 1.0); t.pss.assign(K, 0.0); t.pcs.assign(K, 0.0); t.first.assign(K + 1, 0); t.plain.assign(K, 1);
    // the two heads (kPartnerMin): every tone of the fundamental's family keeps its recorded level and moves together
    // (Kris, 2026-12-26: turning the lugs mustn't make Tom 3 wider; a recording's two groups are often many tones that
    // partly cancel, Tom 3's 13 between 118 and 128 Hz, so moving level between them changed the fundamental's level over
    // the ring and with it the drum's width): in pitch by the two coupled modes' log mean, weighted by how the hit shares
    // between them after the move against before (the tone the hit drives); in ring by the match (kRadShare)
    const bool heads = m.pair && e01 >= 0;
    double rc = 1, qm = 1, wr1 = 0;   // wr1: the bottom head's share of the hit's tones (its slack term)
    if (heads)
    {
        const double E1 = m.A1 * m.A1, E2 = m.A2 * m.A2;
        const double w1o = E1 / (E1 + E2), w2o = 1 - w1o;
        const double n1 = a1n * a1n * E1, n2 = a2n * a2n * E2;
        const double w1n = n1 / (n1 + n2), w2n = 1 - w1n;
        rc = std::exp(w1n * std::log(r1 * m.f1) + w2n * std::log(r2 * m.f2) - w1o * std::log(m.f1) - w2o * std::log(m.f2));
        wr1 = w1n * std::pow(std::sin(th2), 2.0) + w2n * std::pow(std::cos(th2), 2.0);
        // ring times: the lower mode (heads together) radiates (cos t - sin t)^2 = 1 - sin 2t of a single head, the
        // upper (heads apart) 1 + sin 2t
        const auto ring = [](double t, double wl, double wu) {
            const double s = std::sin(2 * t);
            return wl / ((1 - kRadShare) + kRadShare * (1 - s)) + wu / ((1 - kRadShare) + kRadShare * (1 + s));
        };
        qm = std::clamp(ring(m.th, w1o, w2o) / ring(th2, w1n, w2n), 0.5, 2.0);
    }
    // the second tone (kTwinMax): the weaker mode's amplitude share (cos^2 t, sin^2 t) now against the recording's
    double ytw = 0, twRatio = 1, twDq = 1;
    if (heads)
    {
        const double c2n = std::pow(std::cos(th2), 2.0), c2o = std::pow(std::cos(m.th), 2.0);
        const double qn = std::min(c2n, 1 - c2n), qo = std::min(c2o, 1 - c2o);
        ytw = std::clamp((qn - qo) / std::max(1 - qo, 1e-9), 0.0, kTwinMax);
        if (ytw > 1e-6)
        {
            const bool lowerMain = th2 < 0.25 * kPi;   // the hit drives the lower mode (the batter's side of it)
            const double fm = lowerMain ? f1n : f2n, fp = lowerMain ? f2n : f1n;
            twRatio = fp / fm;
            const double s = std::sin(2 * th2);
            const double dl = (1 - kRadShare) + kRadShare * (1 - s), du = (1 - kRadShare) + kRadShare * (1 + s);
            twDq = lowerMain ? du / dl : dl / du;
        }
        else ytw = 0;
    }
    const double eHi = gsat(expoHi), e01x = e01s >= 0 ? gsat(expo[(size_t) e01s]) : 0.0, eb = gsat(xb);
    // the circle tones, (0, 2) and (0, 3) (research item 2; Worland: they couple the two heads through the shell's air at
    // any depth, as the fundamental does; (1, 1) only in very shallow drums, left out): the same coupling as the
    // fundamental's, on top of the batter's own move, the same ring rule and second tone
    const auto circle = [&](int fi) { return heads && fi >= 0 && fi != m.f01 && m.fams[(size_t) fi].m == 0 && (m.fams[(size_t) fi].n == 2 || m.fams[(size_t) fi].n == 3); };
    const double rcCircle = rc / sbv;
    // no partner: the reso reaches the fundamental's tones by kResoShare (its pitch move in cents, its slack, its tight term)
    const bool resoShared = ! heads && m.f01 >= 0 && ! m.single;
    const double resoRatio = resoShared ? std::pow(sr, kResoShare) : 1.0;
    const auto toneOf = [&](size_t k, const T& tn, double& ratio, double& dq) {
        const int fi = m.lab[k];
        const double d = m.D[k];
        double dn = d;
        const bool fund = heads && fi == m.f01;   // the fundamental's family, moving as one
        if (fund) { ratio = rc; dn = d * qm; }
        else if (tn.g < 0 || fi < 0) { ratio = 1.0; }
        else
        {
            ratio = w[(size_t) tn.g] / (2 * kPi * m.fams[(size_t) fi].ff);
            dn = 0;
            for (size_t f = 0; f < NF; ++f)
                dn += comp[f * (size_t) B + (size_t) tn.g] * (f == (size_t) fi ? d : m.fams[f].dfam);
            if (resoShared && fi == m.f01) ratio *= resoRatio;
            if (circle(fi)) { ratio *= rcCircle; dn *= qm; }
        }
        if (x0 > 0)
        {
            const double ex = fund ? e01x : (tn.g < 0 || fi < 0) ? eHi : gsat(expo[(size_t) tn.g]);
            dn *= 1 + ex;
            if (xb > 0 && fund) dn *= 1 + wr1 * eb;
            if (xb > 0 && resoShared && fi == m.f01) dn *= 1 + kResoShare * eb;
        }
        // the tight term: the top head's lugs on every tone (the bottom head's ring comes from the match, or by
        // kResoShare without a partner)
        dn *= 1 - gTight(tightT);
        if (tightB > 0 && resoShared && fi == m.f01) dn *= 1 - kResoShare * gTight(tightB);
        dq = d > 0 ? dn / d : 1.0;
    };
    // the second tone's room: what the cap (kMaxExtraTones) leaves after the uneven lugs' tones, given to the
    // fundamental's strongest tones first
    std::vector<uint8_t> twin(K, 0);
    if (ytw > 0)
    {
        size_t used = 0;
        std::vector<std::pair<double, size_t>> fund;
        for (size_t k = 0; k < K; ++k)
        {
            if (tones[k].empty()) continue;
            used += tones[k].size() - 1;
            if ((m.lab[k] == m.f01 || circle(m.lab[k])) && tones[k].size() == 1) fund.push_back({ m.Esel[k], k });
        }
        std::sort(fund.begin(), fund.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (size_t i = 0; i < fund.size() && used < (size_t) kMaxExtraTones; ++i, ++used) twin[fund[i].second] = 1;
    }
    for (size_t k = 0; k < K; ++k)
    {
        t.first[k] = (int) t.slot.size();
        const auto& tk = tones[k];
        if (tk.empty()) continue;
        t.m[k] = m.lab[k] >= 0 ? m.fams[(size_t) m.lab[k]].m : 0;
        t.amp[k] = 1.0;
        toneOf(k, tk[0], t.ratio[k], t.dq[k]);
        t.pcc[k] = tk[0].pcc; t.pss[k] = tk[0].pss; t.pcs[k] = tk[0].pcs;
        t.plain[k] = tk.size() == 1 ? 1 : 0;
        for (size_t j = 1; j < tk.size(); ++j)
        {
            double ratio = 1, dq = 1;
            toneOf(k, tk[j], ratio, dq);
            t.slot.push_back((int) k); t.tratio.push_back(ratio); t.tdq.push_back(dq);
            t.tcc.push_back(tk[j].pcc); t.tss.push_back(tk[j].pss); t.tcs.push_back(tk[j].pcs);
        }
        if (twin[k])
        {
            // the main tone (1 - y) and its twin (y), the same at any angle, in phase: amplitudes adding to the slot's
            // (the engine keeps the shares' energy, so the slot's level factor is their norm)
            t.plain[k] = 0;
            t.pcc[k] = t.pss[k] = 1 - ytw; t.pcs[k] = 0;
            t.amp[k] = std::sqrt((1 - ytw) * (1 - ytw) + ytw * ytw);
            t.slot.push_back((int) k); t.tratio.push_back(t.ratio[k] * twRatio); t.tdq.push_back(t.dq[k] * twDq);
            t.tcc.push_back(ytw); t.tss.push_back(ytw); t.tcs.push_back(0.0);
        }
    }
    t.first[K] = (int) t.slot.size();
    t.fundCents = m.kf >= 0 ? 1200 * std::log2(t.ratio[(size_t) m.kf]) : 0.0;
    if (info != nullptr)
    {
        info->fundCents = t.fundCents;
        info->bottomCents = 1200 * std::log2(sr);
        info->bottomDamp = eb;
        info->tones = (int) K + (int) t.slot.size();
    }
    return out;
}

} // namespace tympanis::lugs
