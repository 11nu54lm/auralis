#include "Calypso.hpp"
#include <random>
#include <cstdio>
#include <cassert>
int main(){
    constexpr int B=512,fs=44100;
    for(auto &k:weights){
        for(auto f:{31.5,100.,1000.,4000.,10000.,16000.,20000.}){
            WeightedMeter a;
            double power=0;
            for(unsigned i=0;i<k.hz*2;i++){
                double y=a.pass(sin(2*M_PI*f*i/k.hz),k);
                if(i>=k.hz)power+=y*y;
            }
            double target=f*f*f*f;
            for(double p:{20.598997,20.598997,107.65265,737.86223,12194.217,12194.217})
                target*=hypot(1000.,p)/hypot(f,p);
            assert(std::abs(10*log10(2*power/k.hz)-20*log10(target/1e12))<.15);
        }
    }
    Calypso dsp("build/8030A-44100.fir","build/XM6-44100.fir","build/Warm-44100.fir",
                "build/Space-44100.fir","build/Depth-44100.fir","build/Focus-44100.fir",fs,B);
    dsp.level.enabled=true;
    std::mt19937 rng(42);
    std::normal_distribution<float> noise(0,.012);
    float x[B*2]{},y[B*2];
    WeightedMeter ref[2],proc[2];
    for(int mode:{6,5,3,0}){
        double a=0,b=0;
        dsp.selection=mode;
        for(int n=0;n<680;n++){
            for(auto &v:x)v=noise(rng);
            dsp.render(x,y,1.f);
            for(int j=0;j<2*B;j++){
                double u=ref[j%2].pass(x[j],weights[0]),v=proc[j%2].pass(y[j],weights[0]);
                if(n>=500){a+=u*u;b+=v*v;}
            }
        }
        printf("mode=%d diff=%.3f dB gain=%.3f dB\n",mode,10*log10(b/a),20*log10(dsp.level.applied.load()));
        assert(fabs(10*log10(b/a))<.3);
    }
    dsp.selection=5;
    for(int j=0;j<160;j++){for(float &v:x)v=noise(rng);dsp.render(x,y,1);}
    std::fill_n(x,2*B,0);
    for(int j=0;j<110;j++)dsp.render(x,y,1);
    auto before=dsp.level.applied.load();
    for(int j=0;j<50;j++)dsp.render(x,y,1);
    assert(fabsf(before-dsp.level.applied.load())<1e-6);
    for(int j=0;j<12;j++){
        for(float &v:x)v=noise(rng)*60;
        dsp.render(x,y,1);
        for(float v:y)assert(std::abs(v)<=.966f);
    }
    assert(!dsp.clips && !dsp.invalid);
}
