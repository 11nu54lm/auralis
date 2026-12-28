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
    double energyIn=0,energyOut=0;
    float gain=1,guard=1;
    int previous=-1;
    double age=0;
    explicit Level(unsigned rate){
        for(auto &k:weights)if(k.hz==rate)coef=&k;
        if(!coef)throw std::runtime_error("unsupported weighting rate");
    }
    // Monitoring branch only. Both ears share the same multiplier.
    void process(const float *x,float *y,unsigned n,int mode,bool fading,float preamp) noexcept {
        if(!enabled && gain==1 && guard==1){previous=-1;applied=preamp;return;}
        if(previous!=mode){
            energyIn=energyOut=age=0;previous=mode;
        }
        double in=0,out=0;
        float peak=0;
        for(unsigned i=0;i<2*n;i++){
            double a=dry[i%2].pass(x[i],*coef),b=wet[i%2].pass(y[i],*coef);
            in+=a*a;out+=b*b;peak=std::max(peak,std::abs(y[i]));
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
        double goal=gain;
        if(bypass)goal=1;
        else if(age>.35 && !fading && in>n*2e-7 && out>n*2e-10)
            goal=std::clamp(sqrt(energyIn/energyOut),.25118864,3.9810717);
        float next=gain+(goal-gain)*(1-exp(-dt/(bypass?.012:.65)));
        if(bypass && std::abs(next-1)<1e-5)next=1;
        float limit=peak>0?.965f/(peak*preamp*std::max(gain,next)):1;
        float safe=std::min({1.f,limit,guard+float(dt/.55)});
        if(bypass && !fading && mode==0)safe=1;
        for(unsigned j=0;j<n;j++){
            float f=float(j+1)/n;
            float g=(gain+(next-gain)*f)*std::min(safe,guard+(safe-guard)*f);
            y[2*j]*=g;y[2*j+1]*=g;
        }
        gain=next;guard=safe;applied=preamp*gain*guard;
    }
};
