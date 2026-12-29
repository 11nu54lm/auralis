#pragma once
#include <cmath>
#include <algorithm>
#include <atomic>
#include <stdexcept>
struct WeightBank {unsigned hz;double sos[3][6],fir[25];};
static constexpr WeightBank weights[]={
#include "AWeights.inc"
};
struct WeightedMeter {
    double z[3][2]{},history[25]{};
    double pass(double v,const WeightBank &k) noexcept {
        for(int j=0;j<3;j++){
            auto c=k.sos[j];
            double y=c[0]*v+z[j][0];
            z[j][0]=c[1]*v-c[4]*y+z[j][1];
            z[j][1]=c[2]*v-c[5]*y;
            v=y;
        }
        double sum=k.fir[0]*v;
        for(int j=24;j>0;j--){
            history[j]=history[j-1];sum+=history[j]*k.fir[j];
        }
        history[0]=v;
        return sum;
    }
};
struct Level {
    const WeightBank *coef=nullptr;
    WeightedMeter dry[2],wet[2];
    std::atomic<bool> enabled{false};
    std::atomic<float> applied{1};
    std::atomic<float> lowered{1}; // the guard, for the display
    double energyIn=0,energyOut=0;
    float gain=1,guard=1,lead=1;
    int previous=-1;
    double age=0;
    explicit Level(unsigned rate){
        for(auto &k:weights)if(k.hz==rate)coef=&k;
        if(!coef)throw std::runtime_error("unsupported weighting rate");
    }
    // Monitoring branch only. Both ears share the same multiplier.
    // expected: the usual gain for the settings. Its changes apply at once, music only refines it.
    void process(const float *x,float *y,unsigned n,int mode,bool fading,float preamp,float expected=1) noexcept {
        if(!enabled && gain==1 && guard==1){previous=-1;applied=preamp;lowered=1;return;}
        if(previous!=mode){
            energyIn=energyOut=age=0;previous=mode;
        }
        double in=0,out=0;
        float peak=0,source=0;
        for(unsigned i=0;i<2*n;i++){
            double a=dry[i%2].pass(x[i],*coef),b=wet[i%2].pass(y[i],*coef);
            in+=a*a;out+=b*b;peak=std::max(peak,std::abs(y[i]));source=std::max(source,std::abs(x[i]));
        }
        double dt=double(n)/coef->hz;
        bool bypass=mode==0 || !enabled;
        // Freeze on quiet blocks and while changing profiles. Use an exponential
        // energy ratio, not the average of per-block ratios.
        if(!fading && in>n*2e-7 && out>n*2e-10){
            double p=exp(-dt/3.);
            energyIn=p*energyIn+(1-p)*in;
            energyOut=p*energyOut+(1-p)*out;
            age+=dt;
        }
        const float ahead=bypass?1:lead+(expected-lead)*float(1-exp(-dt/.025));
        const float ratio=bypass?1:ahead/lead;
        lead=ahead;energyOut/=ratio*ratio;
        double goal=gain*ratio;
        if(bypass)goal=1;
        else if(age>.35 && !fading && in>n*2e-7 && out>n*2e-10)
            goal=std::clamp(sqrt(energyIn/energyOut),.25118864,3.9810717);
        float next=gain*ratio;
        next+=(goal-next)*(1-exp(-dt/(bypass?.012:.65)));
        if(bypass && std::abs(next-1)<1e-5)next=1;
        // Off may be as loud as the original, also during the fade to it.
        const float ceiling=bypass?std::max(.965f,source*preamp):.965f;
        float limit=peak>0?ceiling/(peak*preamp*std::max(gain,next)):1;
        // The guard lets go slowly (.3 dB/s), so that it settles below repeated peaks
        // instead of pumping. Other settings, off included, start afresh.
        float release=bypass || fading?guard+float(dt/.08):guard*float(pow(10,.3*dt/20));
        float safe=std::min({1.f,limit,release});
        if(bypass && !fading && mode==0)safe=1;
        // Going down, arrive just in time for the first sample that would be too loud.
        unsigned reach=n;
        if(safe<guard){
            const float most=ceiling/(preamp*std::max(gain,next)*guard);
            for(reach=1;reach<n && std::max(std::abs(y[2*reach-2]),std::abs(y[2*reach-1]))<=most;)++reach;
        }
        for(unsigned j=0;j<n;j++){
            float f=float(j+1)/n;
            float g=(gain+(next-gain)*f)*(guard+(safe-guard)*std::min(1.f,float(j+1)/reach));
            y[2*j]*=g;y[2*j+1]*=g;
        }
        gain=next;guard=safe;applied=preamp*gain*guard;lowered=guard;
    }
};
