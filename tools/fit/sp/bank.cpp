// Micro-benchmark: modal drum engine core (structure-of-arrays complex resonator bank)
#include <cmath>
#include <cstdio>
#include <chrono>
#include <vector>
#include <random>
constexpr int K=96, BLK=32, SR=48000;
struct Bank {
    alignas(64) float zr[K], zi[K], pr[K], pi[K], f[K], d[K];
    float gam=0.f, gdec=0.f;
    void init(std::mt19937& rng){ std::uniform_real_distribution<float> u(0,1);
        for(int k=0;k<K;k++){ f[k]=40.f*std::pow(250.f,u(rng)); d[k]=2.f+60.f*u(rng); zr[k]=u(rng); zi[k]=0; } gdec=std::exp(-BLK/(0.05f*SR)); gam=0.5f; }
    void coeffs(){ // control rate: once per block (glide/tune/decay changes)
        for(int k=0;k<K;k++){ float r=std::exp(-d[k]/SR), w=6.2831853f*f[k]*(1.f+gam)/SR; pr[k]=r*std::cos(w); pi[k]=r*std::sin(w);} gam*=gdec; }
    void process(float* out,int n){ // audio rate: complex rotate + sum real part
        for(int s=0;s<n;s++){ float acc=0.f;
            #pragma omp simd reduction(+:acc)
            for(int k=0;k<K;k++){ float a=zr[k]*pr[k]-zi[k]*pi[k]; float b=zr[k]*pi[k]+zi[k]*pr[k]; zr[k]=a; zi[k]=b; acc+=a; }
            out[s]+=acc; } }
};
struct NoiseBands { // 8 bands: 1 xorshift noise -> 8 TPT state-variable bandpasses with per-band exp envelopes
    static constexpr int NB=8; float g[NB],R[NB],s1[NB]={},s2[NB]={},env[NB],dec[NB]; unsigned x=2463534242u;
    void init(){ for(int b=0;b<NB;b++){ float fc=250.f*std::pow(2.f,b); g[b]=std::tan(3.14159f*std::min(fc,20000.f)/SR); R[b]=0.7f; env[b]=0.1f; dec[b]=std::exp(-(20.f+10.f*b)/SR);} }
    void process(float* out,int n){ for(int s=0;s<n;s++){ x^=x<<13; x^=x>>17; x^=x<<5; float in=(int)x*4.6566e-10f, acc=0;
        for(int b=0;b<NB;b++){ float hp=(in-(2*R[b]+g[b])*s1[b]-s2[b])/(1+2*R[b]*g[b]+g[b]*g[b]); float bp=g[b]*hp+s1[b]; s1[b]=g[b]*hp+bp; float lp=g[b]*bp+s2[b]; s2[b]=g[b]*bp+lp; acc+=bp*env[b]; env[b]*=dec[b]; }
        out[s]+=acc; } }
};
int main(){
    const int NDRUM=7; std::mt19937 rng(1); std::vector<Bank> banks(NDRUM); std::vector<NoiseBands> nz(NDRUM);
    for(auto& b:banks) b.init(rng); for(auto& n:nz) n.init();
    const double secs=20.0; const int nblk=int(secs*SR/BLK); std::vector<float> out(BLK);
    double sink=0; auto t0=std::chrono::high_resolution_clock::now();
    for(int i=0;i<nblk;i++){ std::fill(out.begin(),out.end(),0.f);
        for(int k=0;k<NDRUM;k++){ banks[k].coeffs(); banks[k].process(out.data(),BLK); nz[k].process(out.data(),BLK);} sink+=out[0]; }
    double el=std::chrono::duration<double>(std::chrono::high_resolution_clock::now()-t0).count();
    std::printf("%d drums x %d modes + 8 noise bands each, %.0f s of audio @%d Hz in %.3f s  -> %.2f%% of one core (sink %g)\n",NDRUM,K,secs,SR,el,100*el/secs,sink);
}
