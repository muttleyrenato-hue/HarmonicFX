// HarmonicChain.h — effetto seriale riordinabile, mono, oversampling 2x interno,
// con gain staging (in/out/ceiling/mix/auto-makeup) e meter.
#pragma once
#include <cmath>
#include <array>
#include <vector>
#include <algorithm>
#include <atomic>
#include <cstdint>

namespace hfx {

constexpr double kPid = 3.141592653589793;
constexpr float  kPif = 3.14159265358979f;

inline float flush(float v){ return std::fabs(v) < 1e-15f ? 0.f : v; }
inline float dbToLin(float db){ return std::exp2(db * 0.16609640474f); }

inline float safety(float x){
    float ax = std::fabs(x);
    if (ax > 0.95f)
        x = std::copysign(0.95f + 0.05f * std::tanh((ax - 0.95f) * 20.f), x);
    return std::clamp(x, -1.f, 1.f);
}

struct Smoother {
    float a = 0.f, z = 0.f;
    void setTau(float ms, float F){ a = 1.f - std::exp(-1.f / (0.001f * ms * F)); }
    void snap(float v){ z = v; }
    inline float tick(float t){ z = flush(z + a * (t - z)); return z; }
};

struct Biquad {
    double b0=1,b1=0,b2=0,a1=0,a2=0, x1=0,x2=0,y1=0,y2=0;
    void lowpass(float fc, float F, float Q){
        fc = std::clamp(fc, 5.f, 0.49f * F);
        double w = 2.0 * kPid * fc / F, cw = std::cos(w), sw = std::sin(w);
        double al = sw / (2.0 * Q), a0 = 1.0 + al;
        b0 = (1.0 - cw) * 0.5 / a0; b1 = (1.0 - cw) / a0; b2 = b0;
        a1 = -2.0 * cw / a0;        a2 = (1.0 - al) / a0;
    }
    void snap(float v){ x1=x2=y1=y2=v; }
    void reset(){ x1=x2=y1=y2=0; }
    inline float tick(float x){
        double y = b0*x + b1*x1 + b2*x2 - a1*y1 - a2*y2;
        x2=x1; x1=x; y2=y1; y1=y;
        return (float)y;
    }
};

struct SvfBp {
    float g=0.f, k=0.125f, a1=1.f, ic1=0.f, ic2=0.f;
    void set(float f0, float F){
        f0 = std::clamp(f0, 20.f, 0.45f * F);
        g  = std::tan(kPif * f0 / F);
        a1 = 1.f / (1.f + g * (g + k));
    }
    void reset(){ ic1=ic2=0.f; }
    inline float tick(float x){
        float hp = (x - k*ic1 - ic2) * a1;
        float v1 = g*hp + ic1;
        float v2 = g*v1 + ic2;
        ic1 = flush(v1 + g*hp);
        ic2 = flush(v2 + g*v1);
        return k * v1;
    }
};

struct HalfBand {
    std::array<float,47> h{};
    std::array<float,24> xH{};
    std::array<float,48> zH{};
    void design(){
        const int N=47, C=23; double sum=0.0;
        for(int n=0;n<N;++n){
            double m = n - C;
            double win = 0.42 - 0.5*std::cos(2.0*kPid*n/(N-1))
                              + 0.08*std::cos(4.0*kPid*n/(N-1));
            double sinc = (m==0.0) ? 1.0 : std::sin(kPid*0.5*m)/(kPid*0.5*m);
            double v = 0.5*sinc*win;
            h[n]=(float)v; sum+=v;
        }
        for(int n=0;n<N;++n) h[n]=(float)(h[n]/sum);
    }
    void reset(){ xH.fill(0); zH.fill(0); }
    inline void up(float x, float& u0, float& u1){
        for(int i=23;i>0;--i) xH[i]=xH[i-1];
        xH[0]=x;
        float a0=0.f, a1=0.f;
        for(int k=0;k<24;++k){
            a0 += (2.f*h[2*k]) * xH[k];
            if(2*k+1 < 47) a1 += (2.f*h[2*k+1]) * xH[k];
        }
        u0=a0; u1=a1;
    }
    inline float down(float s0, float s1){
        for(int i=47;i>1;--i) zH[i]=zH[i-2];
        zH[1]=s0; zH[0]=s1;
        float acc=0.f;
        for(int j=0;j<47;++j) acc += h[j]*zH[1+j];
        return acc;
    }
};

struct PitchDet {
    float Fd=6000.f;
    std::array<float,1024> buf{}; int pos=0, decAcc=0, hop=0; float decSum=0.f;
    float f0 = 220.f, clarity = 0.f; bool have = false;
    bool ext = false; float extF = 220.f;
    bool voiced = false; int lostCount = 0;              // isteresi: on 0.60 / off 0.40 + hold
    void reset() {
        buf.fill(0); pos = decAcc = hop = 0; decSum = 0; have = false; clarity = 0;
        voiced = false; lostCount = 0;
    }
    inline void push(float x){
        decSum += x;
        if(++decAcc == 16){
            float d = decSum * (1.f/16.f); decSum=0.f; decAcc=0;
            pos=(pos+1)&1023; buf[pos]=d;
            if(++hop >= 256){ hop=0; detect(); }
        }
    }
    void detect(){
        if (ext) { f0 = extF; clarity = 1.f; have = true; voiced = true; lostCount = 0; return; }
        const int W=256;
        int lagMin = std::max(4,   (int)(Fd/1200.f));
        int lagMax = std::min(480, (int)(Fd/30.f));
        if(lagMax <= lagMin+2){ have=false; clarity=0; return; }
        float dcum=0.f, bestC=1e9f, cmPrev=1e9f, cm1=1e9f, cp1=1e9f, cChosen=1e9f;
        int bestL=lagMin, chosen=-1;
        for(int lag=1; lag<=lagMax; ++lag){
            float d=0.f;
            for(int i=0;i<W;++i){
                float a = buf[(pos-i+1024)&1023];
                float b = buf[(pos-i-lag+1024)&1023];
                d += std::fabs(a-b);
            }
            dcum += d;
            float c = (dcum>1e-9f) ? d*lag/dcum : 1.f;
            if(lag>=lagMin){
                if(c<bestC){ bestC=c; bestL=lag; }
                if(chosen<0 && c<0.12f && lag>lagMin){
                    chosen=lag; cChosen=c; cm1=cmPrev;
                    if(lag<lagMax){
                        int l2=lag+1; float d2=0.f;
                        for(int i=0;i<W;++i){
                            float a=buf[(pos-i+1024)&1023];
                            float b=buf[(pos-i-l2+1024)&1023];
                            d2+=std::fabs(a-b);
                        }
                        dcum+=d2; cp1=(dcum>1e-9f)? d2*l2/dcum : c;
                    } else cp1=c;
                    break;
                }
            }
            cmPrev=c;
        }
        if(chosen<0){ chosen=bestL; cChosen=bestC; }
        float lagF=(float)chosen;
        if(cm1<1e8f && cp1<1e8f){
            float den = cm1 - 2.f*cChosen + cp1;
            if(std::fabs(den)>1e-9f)
                lagF += std::clamp(0.5f*(cm1-cp1)/den, -1.f, 1.f);
        }
        float f = Fd / lagF, cl = 1.f - cChosen;
        bool valid = std::isfinite(f) && f >= 30.f && f <= 1200.f;
        if (valid) {
            if (!voiced) { if (cl > 0.60f) { voiced = true; lostCount = 0; } }
            else if (cl < 0.40f) { if (++lostCount >= 3) voiced = false; }
            else lostCount = 0;
        }
        else if (++lostCount >= 3) voiced = false;
        if (voiced) {
            if (valid) { f0 = f; clarity = cl; }           // in hold: f0/clarity congelati
            have = true;
        }
        else { have = false; clarity = 0.f; lostCount = 0; }
    }
};

struct OddEven {
    std::vector<float> dl; uint32_t mask=0, wp=0;
    Smoother sAmt, sF0, sD2; SvfBp fund;
    float F=96000.f, rDc=0.999f, dcx1=0.f, dcy1=0.f; int cc=15;
    void prepare(float F_){
        F=F_;
        uint32_t need=(uint32_t)(F/60.f)+8, sz=256;
        while(sz<need) sz<<=1;
        dl.assign(sz,0.f); mask=sz-1; wp=0;
        rDc = std::exp(-2.f*kPif*12.f/F);
        sAmt.setTau(10.f,F); sF0.setTau(10.f,F); sD2.setTau(8.f,F);
        sF0.snap(220.f); sD2.snap(F/440.f);
        fund.set(220.f,F);
    }
    void reset(){ std::fill(dl.begin(),dl.end(),0.f); wp=0; dcx1=dcy1=0; fund.reset(); }
    inline float tick(float x, float s, float f0in, float clarity){
        float a  = sAmt.tick(s);
        float f0 = sF0.tick(std::clamp(f0in, 25.f, 4000.f));
        float D2 = sD2.tick(std::clamp(F/(2.f*f0), 2.f, (float)(dl.size()-2)));
        int wi=(int)wp; dl[wp]=x; wp=(wp+1)&mask;
        float amt = std::fabs(a)*clarity;
        if(amt < 1e-4f){ dcx1=dcy1=0.f; cc=15; return x; }
        int d=(int)D2; float fr=D2-(float)d;
        float s0=dl[(wi-d+(int)dl.size())&mask];
        float s1=dl[(wi-d-1+(int)dl.size())&mask];
        float xd = s0 + fr*(s1-s0);
        float target;
        if(a >= 0.f){
            target = 0.5f*(x - xd);
        } else {
            float ce = 0.5f*(x + xd);
            if(++cc>=16){ cc=0; fund.set(f0,F); }
            target = ce + fund.tick(x);
        }
        float y = x + amt*(target - x);
        if(a < 0.f){
            float dc = y - dcx1 + rDc*dcy1; dcx1=y; dcy1=flush(dc);
            y = dc;
        }
        return y;
    }
};

struct RateReducer {
    Biquad pre, post; Smoother sA;
    float F=96000.f, minRatio=1.f/120.f, ph=0.f, held=0.f, rCur=1.f; int cc=15;
    void prepare(float F_, float baseFs){ F=F_; minRatio=400.f/baseFs; sA.setTau(10.f,F); }
    void reset(){ pre.reset(); post.reset(); ph=0; held=0; cc=15; }
    inline float tick(float x, float aT){
        float a = sA.tick(aT);
        if(a < 1e-4f){ ph=0.f; held=x; pre.snap(x); post.snap(x); cc=15; return x; }
        if(++cc>=16){
            cc=0;
            rCur = std::pow(minRatio, a);
            float fc = std::clamp(0.42f*rCur*F, 20.f, 0.49f*F);
            pre.lowpass(fc,F,0.70710678f); post.lowpass(fc,F,0.70710678f);
        }
        float xf = pre.tick(x);
        ph += rCur;
        if(ph >= 1.f){ ph -= 1.f; held = xf; }
        return post.tick(held);
    }
};

struct BitCrusher {
    static constexpr int bits[12] = {32,28,24,20,16,14,12,10,8,6,5,4};
    double qv[12]{}; int cur=0, prev=0, fade=0, fadeLen=480;
    void prepare(float F){
        fadeLen = std::max(1,(int)(0.005f*F));
        for(int i=0;i<12;++i) qv[i] = (double)((1ull<<(bits[i]-1))-1ull);
    }
    void reset(){ fade=0; prev=cur; }
    inline float tick(float x, int step){
        step = std::clamp(step,0,11);
        if(step!=cur){ prev=cur; cur=step; fade=fadeLen; }
        if(bits[cur]>=24 && fade==0) return x;
        auto quant = [&](int s)->float{
            if(bits[s]>=24) return x;
            double q=qv[s];
            return (float)(std::nearbyint((double)x*q)/q);
        };
        float y = quant(cur);
        if(fade>0){
            float yp = quant(prev);
            float t = (float)fade/(float)fadeLen; --fade;
            y = t*yp + (1.f-t)*y;
        }
        return y;
    }
};

struct Wrap {
    Smoother sG, sT;
    float uPrev = 0.f, wPrev = 0.f; bool primed = false;
    void prepare(float F) { sG.setTau(8.f, F); sT.setTau(8.f, F); sG.snap(1.f); sT.snap(1.f); }
    void reset() { uPrev = wPrev = 0.f; primed = false; }
    inline float tick(float x, float gT, float tT) {
        float g = sG.tick(std::exp2(4.f * gT));
        float T = sT.tick(1.f - 0.75f * tT);
        float drive = g / T;
        if (std::fabs(drive - 1.f) < 1e-3f) { primed = false; return x; }
        float u = drive * x;
        float w = u - 2.f * std::floor((u + 1.f) * 0.5f);
        float y;
        if (!primed) { primed = true; y = w; }
        else {
            float du = u - uPrev;
            if (std::fabs(du) > 1e-5f)
                y = ((w - wPrev) * (w + wPrev)) / (2.f * du);   // ADAA: F(u)=w^2/2, forma fattorizzata
            else {
                float um = 0.5f * (u + uPrev);                 // fallback midpoint
                y = um - 2.f * std::floor((um + 1.f) * 0.5f);
            }
        }
        uPrev = u; wPrev = w;
        return std::clamp(y, -1.f, 1.f);
    }
};

struct OutShaper {
    Smoother sA;
    void prepare(float F){ sA.setTau(8.f,F); }
    inline float tick(float x, float aT){
        float a = sA.tick(aT);
        if(a < 1e-4f) return x;
        float p  = 1.f/(1.f + 3.f*a);
        float ax = std::fabs(x);
        if(ax < 1e-12f) return 0.f;
        return std::copysign(std::pow(ax,p), x);
    }
};

class HarmonicChain {
public:
    static constexpr int kLatency = 23;

    void prepare(double hostFs){
        F = (float)(2.0*hostFs); Fs = (float)hostFs;
        hb.design();
        oe.prepare(F); rr.prepare(F,(float)hostFs); bc.prepare(F);
        wr.prepare(F); os.prepare(F);
        clSm.setTau(60.f,F);
        pd.Fd = F/16.f;
        sInDb.setTau(10.f,Fs); sOutDb.setTau(10.f,Fs); sCeilDb.setTau(10.f,Fs);
        sMix.setTau(10.f,Fs);  sMakeupDb.setTau(200.f,Fs);
        rmsA    = 1.f - std::exp(-1.f/(0.1f*Fs));
        pkDecay = std::exp(-1.f/(0.4f*Fs));
        sInDb.snap(pInDb.load(std::memory_order_relaxed));
        sOutDb.snap(pOutDb.load(std::memory_order_relaxed));
        sCeilDb.snap(pCeilDb.load(std::memory_order_relaxed));
        sMix.snap(pMix.load(std::memory_order_relaxed));
        sMakeupDb.snap(0.f);
        reset();
    }
    void reset(){
        hb.reset(); oe.reset(); rr.reset(); bc.reset(); pd.reset(); wr.reset(); clSm.snap(0.f);
        dryDl.fill(0); dryWp=0;
        rmsIn=rmsOut=rmsOutMon=0.f; inPk=outPk=0.f; mkTarget=0.f; mkCtr=0;
    }
    int latency() const { return kLatency; }

    void setOddEven(float v){ pOE.store(std::clamp(v,-1.f,1.f), std::memory_order_relaxed); }
    void setRateReduction(float v){ pRR.store(std::clamp(v,0.f,1.f), std::memory_order_relaxed); }
    void setBitStep(int i){ pBit.store(std::clamp(i,0,11), std::memory_order_relaxed); }
    void setWrapGain(float v){ pWG.store(std::clamp(v,0.f,1.f), std::memory_order_relaxed); }
    void setWrapLimit(float v){ pWT.store(std::clamp(v,0.f,1.f), std::memory_order_relaxed); }
    void setOutAmount(float v){ pOS.store(std::clamp(v,0.f,1.f), std::memory_order_relaxed); }
    void setInputGainDb(float v){ pInDb.store(std::clamp(v,-24.f,24.f), std::memory_order_relaxed); }
    void setOutputGainDb(float v){ pOutDb.store(std::clamp(v,-60.f,12.f), std::memory_order_relaxed); }
    void setCeilingDb(float v){ pCeilDb.store(std::clamp(v,-6.f,0.f), std::memory_order_relaxed); }
    void setMix(float v){ pMix.store(std::clamp(v,0.f,1.f), std::memory_order_relaxed); }
    void setAutoMakeup(bool on){ pAuto.store(on?1.f:0.f, std::memory_order_relaxed); }
    float inputPeak()  const { return mInPk.load(std::memory_order_relaxed); }
    float outputPeak() const { return mOutPk.load(std::memory_order_relaxed); }
    float inputRms()   const { return mInRms.load(std::memory_order_relaxed); }
    float outputRms()  const { return mOutRms.load(std::memory_order_relaxed); }
    float makeupDb()   const { return mMakeup.load(std::memory_order_relaxed); }

    void setMidiNote(int n){ setExternalPitchHz(440.f*std::exp2((n-69)/12.f)); }
    void setExternalPitchHz(float f){
        if(std::isfinite(f)){ pd.extF=std::clamp(f,25.f,4000.f); pd.ext=true; }
    }
    void clearExternalPitch(){ pd.ext=false; }

    bool setOrder(const std::array<int,5>& ord){
        auto s=ord; std::sort(s.begin(),s.end());
        if(s != std::array<int,5>{0,1,2,3,4}) return false;
        order = ord; return true;
    }

    float processSample(float x){
        if(!std::isfinite(x)) x = 0.f;
        float oeS=pOE.load(std::memory_order_relaxed), rrA=pRR.load(std::memory_order_relaxed);
        float wg=pWG.load(std::memory_order_relaxed),  wt=pWT.load(std::memory_order_relaxed);
        float osA=pOS.load(std::memory_order_relaxed); int bs=pBit.load(std::memory_order_relaxed);

        float inLin  = dbToLin(sInDb.tick(pInDb.load(std::memory_order_relaxed)));
        float outLin = dbToLin(sOutDb.tick(pOutDb.load(std::memory_order_relaxed)));
        float ceilLin= dbToLin(sCeilDb.tick(pCeilDb.load(std::memory_order_relaxed)));
        float mix    = sMix.tick(pMix.load(std::memory_order_relaxed));
        bool  amk    = pAuto.load(std::memory_order_relaxed) > 0.5f;

        float xin = x * inLin;
        dryDl[dryWp] = xin;
        float dry = dryDl[(dryWp - kLatency + 32) & 31];
        dryWp = (dryWp + 1) & 31;

        float u0,u1; hb.up(xin,u0,u1);
        pd.push(u0); pd.push(u1);
        float s0 = tickChain(u0,oeS,rrA,bs,wg,wt,osA);
        float s1 = tickChain(u1,oeS,rrA,bs,wg,wt,osA);
        float y = hb.down(s0,s1);
        if(!std::isfinite(y)){ hb.reset(); y=0.f; }

        rmsIn  += rmsA*(xin*xin - rmsIn);
        rmsOut += rmsA*(y*y     - rmsOut);
        if(++mkCtr>=16){ mkCtr=0;
            mkTarget = (amk && rmsIn>1e-6f && rmsOut>1e-12f)
                     ? std::clamp(10.f*std::log10(rmsIn/rmsOut), -12.f, 12.f) : 0.f;
        }
        float mkDbSm = sMakeupDb.tick(mkTarget);
        y *= dbToLin(mkDbSm);

        float mixed = dry + mix*(y - dry);
        mixed *= outLin;

        float c = ceilLin, t = 0.95f*c, am = std::fabs(mixed);
        if(am > t) mixed = std::copysign(t + (c-t)*std::tanh((am-t)/(c-t)), mixed);
        mixed = std::clamp(mixed, -c, c);

        inPk  = std::max(std::fabs(xin),   inPk*pkDecay);
        outPk = std::max(std::fabs(mixed), outPk*pkDecay);
        rmsOutMon += rmsA*(mixed*mixed - rmsOutMon);
        mInPk.store(inPk,std::memory_order_relaxed);   mOutPk.store(outPk,std::memory_order_relaxed);
        mInRms.store(std::sqrt(rmsIn),std::memory_order_relaxed);
        mOutRms.store(std::sqrt(rmsOutMon),std::memory_order_relaxed);
        mMakeup.store(mkDbSm,std::memory_order_relaxed);
        return mixed;
    }
    void processMono(float* d, int n){ for(int i=0;i<n;++i) d[i]=processSample(d[i]); }
    void processStereo(float* L, float* R, int n){
        for(int i=0;i<n;++i){
            float y = processSample(0.5f*(L[i]+R[i]));
            L[i]=R[i]=y;
        }
    }

private:
    inline float tickChain(float x, float oeS, float rrA, int bs, float wg, float wt, float osA){
        float cl = clSm.tick(pd.have ? pd.clarity : 0.f);
        float f0 = pd.f0, v = x;
        for(int id : order){
            switch(id){
                case 0: v = oe.tick(v,oeS,f0,cl); break;
                case 1: v = rr.tick(v,rrA);       break;
                case 2: v = bc.tick(v,bs);        break;
                case 3: v = wr.tick(v,wg,wt);     break;
                default:v = os.tick(v,osA);       break;
            }
        }
        v = safety(v);
        if(!std::isfinite(v)){ oe.reset(); rr.reset(); pd.reset(); v=0.f; }
        return v;
    }

    float F = 96000.f, Fs = 48000.f;
    HalfBand hb; OddEven oe; RateReducer rr; BitCrusher bc; Wrap wr; OutShaper os;
    PitchDet pd; Smoother clSm;
    std::array<int,5> order{0,1,2,3,4};
    std::atomic<float> pOE{0.f}, pRR{0.f}, pWG{0.f}, pWT{0.f}, pOS{0.f};
    std::atomic<int>   pBit{0};
    std::atomic<float> pInDb{0.f}, pOutDb{0.f}, pCeilDb{0.f}, pMix{1.f}, pAuto{0.f};
    Smoother sInDb, sOutDb, sCeilDb, sMix, sMakeupDb;
    float rmsA=0.f, pkDecay=0.9999f;
    float rmsIn=0.f, rmsOut=0.f, rmsOutMon=0.f, inPk=0.f, outPk=0.f, mkTarget=0.f; int mkCtr=0;
    std::array<float,32> dryDl{}; int dryWp=0;
    std::atomic<float> mInPk{0.f}, mOutPk{0.f}, mInRms{0.f}, mOutRms{0.f}, mMakeup{0.f};
};

} // namespace hfx