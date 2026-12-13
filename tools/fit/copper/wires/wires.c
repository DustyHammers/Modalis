/* Snare wires against the snare-side head: the drum's modes (complex one-poles, as the engine runs them) coupled to N
   wire strands through a one-sided contact (power law with Hunt-Crossley damping).
   Each strand j lies at its own place across the head: it sees the head as u_j = sum_k sig[j*K+k] cdisp[k] Re z_k, and
   its contact force kicks each mode by sig[j*K+k] (reciprocal). The fundamental's shapes are alike for every strand
   (they move together); higher modes differ strand to strand.
   Up is positive. A strand's spring pulls it up toward +s (the strainer's press); contact while p = w - u + g > 0,
   F = Kc p^alpha (1 + lam (v - udot)) >= 0, down on the strand, up on the head. The head rests in equilibrium with the
   strands' press: only the change from it (F - F0_j) drives the modes.
   Each sample: the interval i -> i+1, the head's free path linear between its positions, each strand's own reaction
   (a local mass: Aj, its velocity per unit force-sample) within it; the modes take the impulses at mid-interval. */
#include <math.h>
#define MAXN 128
void sim(int n, int K, const double *pr, const double *pim, double *zr, double *zi, const double *cdisp,
         const double *cfi, const double *sig, int N, const double *wf, const double *zeta, const double *s,
         const double *g, double Kc, double alpha, double lam, double mass, int S, double sr,
         double *head, double *fsum, double *sep, double *uout, const double *Aj, const double *hpr, const double *hpi,
         double *imp, int Simp)
{
    double w[MAXN], v[MAXN], F0[MAXN], u0[MAXN], u1[MAXN], Fj[MAXN]; int cnt[MAXN], was[MAXN];
    for (int j = 0; j < N; ++j) {
        double om = 2 * M_PI * wf[j], lo = -1.0, hi = s[j] + 1.0;
        for (int it = 0; it < 80; ++it) {
            double mid = 0.5 * (lo + hi), p = mid + g[j];
            double F = p > 0 ? Kc * pow(p, alpha) : 0.0;
            if (-mass * om * om * (mid - s[j]) - F > 0) lo = mid; else hi = mid;
        }
        w[j] = 0.5 * (lo + hi); v[j] = 0.0; cnt[j] = 0; was[j] = 1;   /* seated: its first push is no impact */
        double p = w[j] + g[j]; F0[j] = p > 0 ? Kc * pow(p, alpha) : 0.0;
        double u = 0.0; for (int k = 0; k < K; ++k) u += sig[j * K + k] * cdisp[k] * zr[k];
        w[j] += u;                                    /* seated against the head where it starts */
    }
    const double h = 1.0 / (sr * S);
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < N; ++j) { u0[j] = 0.0; u1[j] = 0.0; Fj[j] = 0.0; }
        for (int k = 0; k < K; ++k) {
            double a = cdisp[k] * zr[k], b = cdisp[k] * (zr[k] * pr[k] - zi[k] * pim[k]);
            const double *sk = sig + k;
            for (int j = 0; j < N; ++j) { u0[j] += sk[j * K] * a; u1[j] += sk[j * K] * b; }
        }
        double F_tot = 0.0, I_tot = 0.0; int off = 0;
        for (int j = 0; j < N; ++j) {
            double om = 2 * M_PI * wf[j], ud = (u1[j] - u0[j]) * sr, du = 0.0, vh = 0.0, acc = 0.0, p = 0.0;
            for (int st = 0; st < S; ++st) {
                double us = u0[j] + (u1[j] - u0[j]) * (st + 0.5) / S + du, F = 0.0;
                p = w[j] - us + g[j];
                if (p > 0) { F = Kc * pow(p, alpha) * (1.0 + lam * (v[j] - ud - vh)); if (F < 0) F = 0; }
                double a = -om * om * (w[j] - s[j]) - 2 * zeta[j] * om * v[j] - F / mass;
                v[j] += a * h; w[j] += v[j] * h;
                acc += F;
                /* an impact: a strand landing after being off the head; its first Simp substeps of force radiate */
                if (p > 0 && !was[j]) cnt[j] = Simp;
                if (p > 0 && cnt[j] > 0) { I_tot += F; --cnt[j]; }
                was[j] = p > 0;
                vh += Aj[j] * (F - F0[j]) / S; du += vh * h;
            }
            Fj[j] = acc / S - F0[j]; F_tot += acc / S;
            if (p <= 0) ++off;
        }
        double y = 0.0;
        for (int k = 0; k < K; ++k) {
            double f = 0.0; const double *sk = sig + k;
            for (int j = 0; j < N; ++j) f += sk[j * K] * Fj[j];
            double r = zr[k] * pr[k] - zi[k] * pim[k], m = zr[k] * pim[k] + zi[k] * pr[k];
            zr[k] = r - cfi[k] * f * hpi[k]; zi[k] = m + cfi[k] * f * hpr[k];     /* + i cfi f p^(1/2) */
            y += zr[k];
        }
        double um = 0.0; for (int j = 0; j < N; ++j) um += u0[j];
        head[i] = y; fsum[i] = F_tot; imp[i] = I_tot / S; sep[i] = off; uout[i] = um / N;
    }
}
