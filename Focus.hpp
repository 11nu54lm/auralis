#pragma once
#include "Mimo.hpp"
#include <atomic>
#include <cstring>

// Head direction shared by all profiles, advanced once per audio block.
struct Heading {
    std::atomic<float> yaw{0};    // degrees, positive when the head turns left
    std::atomic<int> angle{0};    // measured set in use
    static constexpr int most=40;
    int before=0,now=0;
    Heading(unsigned rate,unsigned block):glide(1-exp(-double(block)/rate/.03)){}
    void step() noexcept {
        // Ease toward the tracker's 30 Hz updates. Hysteresis stops chatter between two angles.
        smooth+=(std::clamp(yaw.load(),-float(most),float(most))-smooth)*glide;
        before=angle;
        now=fabs(smooth-before)>.6?(int)lround(smooth):before;
        angle=now;
    }
private:
    float smooth=0,glide;
};
// For each measured degree, the change of an engine's early response from straight ahead.
struct Turns {
    void load(Mimo &engine,const char *path,unsigned rate){
        std::ifstream file(path,std::ios::binary);
        uint32_t info[4]{};
        file.read((char*)info,sizeof info);
        if(!file || info[0]!=0x324e5254 || info[1]!=rate || !info[2] || info[2]>rate || info[3]!=Heading::most)
            throw std::runtime_error("head tracking bank header");
        std::vector<__fp16> half(size_t(2*Heading::most+1)*4*info[2]);
        file.read((char*)half.data(),half.size()*2);
        if(!file || file.peek()!=EOF)throw std::runtime_error("head tracking bank length");
        std::vector<float> data(half.begin(),half.end());
        engine.prepare(sets,data.data(),2*Heading::most+1,info[2]);
    }
    void add(Mimo &engine,int before,int now,unsigned back,float *same,float *far) noexcept {
        if(!sets.count)return;
        auto one=[&](int degrees,float from,float to){
            if(degrees)engine.add(sets,degrees+Heading::most,back,from,to,same,far);
        };
        if(before==now)one(now,1,1);
        else {one(before,1,0);one(now,0,1);}
    }
private:
    Mimo::Sets sets;
};

// Profile E. The far-ear paths leave the convolver separately, so a small
// fractional delay can widen or narrow the interaural time difference live.
struct Focus {
    static constexpr unsigned lead=32;  // samples omitted from the bank by focus.py
    static constexpr unsigned taps=2*lead;
    static constexpr float itd=297;     // measured difference in us at 30 degrees
    static constexpr float limit=.2f*itd;
    static void kernel(float us,unsigned rate,float *h){
        // Windowed sinc, half width 20 samples. Zero shift is an exact unit delay line.
        double center=lead+std::clamp(us,-1.6f*limit,1.6f*limit)*1e-6*rate,sum=0;
        for(unsigned i=0;i<taps;i++){
            double x=i-center,w=fabs(x)<13?.42+.5*cos(M_PI*x/13)+.08*cos(M_PI*x/6.5):0;
            double v=fabs(x)<1e-9?1:sin(M_PI*x)/(M_PI*x);
            sum+=h[i]=v*w;
        }
        for(unsigned i=0;i<taps;i++)h[i]/=sum;
    }
    // Spherical head: how much of the 30 degree delay applies at another angle.
    static float share(float degrees){
        double a=std::clamp(degrees,-90.f,90.f)*M_PI/180;
        return (sin(a)+a)/(.5+M_PI/6);
    }
    Mimo engine;
    std::atomic<float> shift{0};  // us at 30 degrees
    Turns turns;
    Focus(const char *path,unsigned rate_,unsigned block):
        engine(path,rate_,block),rate(rate_),B(block),
        near(2*block),far(2*block),pastNear(2*(taps+block)),pastFar(2*(taps+block)){
        kernel(0,rate,h[0]);kernel(0,rate,h[1]);
    }
    void render(const float *in,float *out,bool active,int before=0,int now=0) noexcept {
        engine.feed(in);
        if(!active){
            if(running)std::fill_n(out,2*B,0.f);
            running=false;
            return;
        }
        if(!running){ // rebuild the previous block too, the delay line reaches into it
            engine.output(2,nullptr,nullptr,true);
            engine.output(1,near.data(),far.data());
            turns.add(engine,before,before,1,near.data(),far.data());
            push(pastNear,near);push(pastFar,far);
            running=true;
        }
        engine.output(0,near.data(),far.data());
        turns.add(engine,before,now,0,near.data(),far.data());
        push(pastNear,near);push(pastFar,far);
        float us=shift.load();
        for(unsigned e=0;e<2;e++){
            // The right ear's far path comes from the left speaker, at +30 degrees.
            float want=us*share(e?30-now:30+now),next[taps];
            bool change=want!=applied[e];
            if(change)kernel(want,rate,next);
            for(unsigned i=0;i<B;i++){
                const float *x=pastFar.data()+2*(taps+i)+e;
                float a=0,b=0;
                for(unsigned k=0;k<taps;k++)a+=h[e][k]*x[-2*int(k)];
                if(change){
                    for(unsigned k=0;k<taps;k++)b+=next[k]*x[-2*int(k)];
                    a+=(b-a)*float(i+1)/B;
                }
                out[2*i+e]=a+pastNear[2*(taps+i-lead)+e];
            }
            if(change){memcpy(h[e],next,sizeof next);applied[e]=want;}
        }
    }
private:
    unsigned rate,B;
    std::vector<float> near,far,pastNear,pastFar;
    float h[2][taps],applied[2]={0,0};
    bool running=false;
    void push(std::vector<float> &past,const std::vector<float> &fresh) noexcept {
        memmove(past.data(),past.data()+2*B,2*taps*sizeof(float));
        memcpy(past.data()+2*taps,fresh.data(),2*B*sizeof(float));
    }
};
