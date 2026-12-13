/* Snare wires against the snare-side head: the drum's modes (complex one-poles, as the engine runs them) coupled to N
   wire strands through a one-sided contact (power law with Hunt-Crossley damping).
   Coordinates: up is positive. u = the head at the wire line (a weighted sum of the modes' displacements).
   A strand j: w (position), v; its spring pulls it up toward +s (into the head: the strainer's press); contact while
   p = w - u + g_j > 0, force F = Kc p^alpha (1 + lam (v - udot)), >= 0, down on the strand and up on the head.
   Each mode gets the force as a velocity kick (coef_k = i Gh sigma_k w_k / wref^2 / SR, precomputed).
   Out: head[n] (the modes' sum, as the engine's output), fsum[n] (the total contact force), sep[n] (strands off). */
#include <math.h>
void sim(int n, int K, const double *pr, const double *pim, double *zr, double *zi, const double *cdisp,
         const double *cfr, const double *cfi, int N, const double *wf, const double *zeta, const double *s,
         const double *g, double Kc, double alpha, double lam, double mass, int S, double sr,
         double *head, double *fsum, double *sep, double *uout, double Ahead,
         const double *hpr, const double *hpi)
{
    double w[256], v[256];
    for (int j = 0; j < N; ++j) { w[j] = s[j] > 0 ? 0.0 : 0.0; v[j] = 0.0; }
    /* start seated: each strand where its spring balances the contact (a few fixed-point steps) */
    for (int j = 0; j < N; ++j) {
        double om = 2 * M_PI * wf[j], lo = -1.0, hi = s[j] + 1.0;
        for (int it = 0; it < 80; ++it) {
            double mid = 0.5 * (lo + hi), p = mid - 0.0 + g[j];
            double F = p > 0 ? Kc * pow(p, alpha) : 0.0;
            double net = -mass * om * om * (mid - s[j]) - F;   /* > 0: it would move up */
            if (net > 0) lo = mid; else hi = mid;
        }
        w[j] = 0.5 * (lo + hi);
    }
    /* the head rests in equilibrium with the strands' press: only the change from it drives the modes */
    double F0 = 0.0;
    for (int j = 0; j < N; ++j) { double p = w[j] + g[j]; if (p > 0) F0 += Kc * pow(p, alpha); }
    double u0 = 0.0;
    for (int k = 0; k < K; ++k) u0 += cdisp[k] * zr[k];
    for (int j = 0; j < N; ++j) w[j] += u0;           /* seated against the head where it starts */
    const double h = 1.0 / (sr * S);
    for (int i = 0; i < n; ++i) {
        /* the interval i -> i+1: the head's free path (linear between its positions), plus its reaction to the wires */
        double u0 = 0.0, u1 = 0.0;
        for (int k = 0; k < K; ++k) { u0 += cdisp[k] * zr[k]; u1 += cdisp[k] * (zr[k] * pr[k] - zi[k] * pim[k]); }
        double ud = (u1 - u0) * sr, F_acc = 0.0, du = 0.0, vh = 0.0; int off = 0;
        for (int st = 0; st < S; ++st) {
            double us = u0 + (u1 - u0) * (st + 0.5) / S + du, Fsub = 0.0;
            for (int j = 0; j < N; ++j) {
                double om = 2 * M_PI * wf[j], p = w[j] - us + g[j], F = 0.0;
                if (p > 0) { F = Kc * pow(p, alpha) * (1.0 + lam * (v[j] - ud - vh)); if (F < 0) F = 0; }
                double a = -om * om * (w[j] - s[j]) - 2 * zeta[j] * om * v[j] - F / mass;
                v[j] += a * h; w[j] += v[j] * h;
                Fsub += F;
                if (st == S - 1 && p <= 0) ++off;
            }
            F_acc += Fsub / S;
            vh += Ahead * (Fsub - F0) / S; du += vh * h;
        }
        double y = 0.0;
        for (int k = 0; k < K; ++k) {
            /* the kick at mid-interval: propagated half a sample (p^(1/2) ~ phase only; the decay over half a sample ~ 1) */
            double r = zr[k] * pr[k] - zi[k] * pim[k], m = zr[k] * pim[k] + zi[k] * pr[k];
            double hr = hpr[k], hi = hpi[k], kr = -cfi[k] * (F_acc - F0) * hi, ki = cfi[k] * (F_acc - F0) * hr;   /* i cfi F x p^(1/2) */
            zr[k] = r + kr; zi[k] = m + ki;
            y += zr[k];
        }
        head[i] = y; fsum[i] = F_acc; sep[i] = off; uout[i] = u0;
    }
}
