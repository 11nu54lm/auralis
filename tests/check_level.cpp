// Loudness matching, its behavior in silence, and the peak guard.
// check_level [weights | start | guard]: one part only, so that they can run side by side.
#include "Calypso.hpp"
#include <random>
#include <cstdio>
#include <cassert>
#include <cstring>
constexpr int B=512,fs=44100;
static void weighting(){
    for(auto &k:weights)for(auto f:{31.5,100.,1000.,4000.,10000.,16000.,20000.}){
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
static void matching(){
    Calypso dsp("build",fs,B);
    dsp.level.enabled=true;
    std::mt19937 rng(42);
    std::normal_distribution<float> noise(0,.012);
    float x[B*2]{},y[B*2];
    WeightedMeter ref[2],proc[2];
    for(int c=0;c<=12;c++){
        Mapping m{c<12,c%3,c/6,c/3%2,c%2?1.f:0,c%4==3?.7f:0};
        double a=0,b=0;
        dsp.set(m);
        for(int n=0;n<680;n++){
            for(auto &v:x)v=noise(rng);
            dsp.render(x,y,1);
            for(int j=0;j<2*B;j++){
                double u=ref[j%2].pass(x[j],weights[0]),v=proc[j%2].pass(y[j],weights[0]);
                if(n>=500){a+=u*u;b+=v*v;}
            }
        }
        printf("on %d placement %d surface %d phones %d diff=%.3f dB gain=%.3f dB\n",m.on,m.placement,m.surface,m.phones,
            10*log10(b/a),20*log10(dsp.level.applied.load()));
        assert(fabs(10*log10(b/a))<.3);
    }
    dsp.set({true});
    for(int j=0;j<160;j++){for(float &v:x)v=noise(rng);dsp.render(x,y,1);}
    std::fill_n(x,2*B,0);
    for(int j=0;j<200;j++)dsp.render(x,y,1);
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
// Off must hand the samples through untouched, also right after a loud passage with the guard down.
static void original(){
    Calypso dsp("build",fs,B);
    dsp.level.enabled=true;
    std::mt19937 rng(3);
    std::uniform_real_distribution<float> loud(-1,1);
    float x[B*2],y[B*2];
    for(int turn=0;turn<2;turn++){
        for(int n=0;n<400;n++){
            if(n==200)dsp.set({turn==0});
            for(float &v:x)v=loud(rng);
            dsp.render(x,y,1);
            if(!turn && n<200)assert(!memcmp(x,y,sizeof x));
            if(turn && n>=300)assert(!memcmp(x,y,sizeof x));
        }
    }
    assert(!dsp.clips && !dsp.invalid);
    puts("off: identical to the input");
}
// Pink noise. Just after switching on, or after moving a slider, on must not be louder than the original.
static void starting(){
    for(int k=0;k<24;k++){
        Mapping m{true,k%3,k/3%2,k/6%2,k/12?2.f:0,k/12?1.f:0};
        Calypso dsp("build",fs,B);
        dsp.level.enabled=true;
        std::mt19937 rng(5);
        std::normal_distribution<float> noise(0,.02);
        float x[B*2],y[B*2],pink[2][3]{};
        WeightedMeter ref[2],proc[2];
        double in[2]{},out[2]{};
        for(int n=0;n<fs*4/B;n++){
            double t=double(n)*B/fs;
            if(t>=.5)dsp.set(m);
            if(t>=2.5){Mapping b=m;b.room=2-m.room;dsp.set(b);}
            for(int i=0;i<B;i++){
                float mid=noise(rng);
                for(int c=0;c<2;c++){
                    float w=.7f*(mid+noise(rng));
                    auto &q=pink[c];
                    q[0]=.99765f*q[0]+w*.099046f;q[1]=.963f*q[1]+w*.2965164f;q[2]=.57f*q[2]+w*1.0526913f;
                    x[2*i+c]=q[0]+q[1]+q[2]+w*.1848f;
                }
            }
            dsp.render(x,y,1);
            int part=t>=.6 && t<1.1?0:t>=2.6 && t<3.1?1:-1;
            for(int j=0;j<2*B;j++){
                double u=ref[j%2].pass(x[j],weights[0]),v=proc[j%2].pass(y[j],weights[0]);
                if(part>=0){in[part]+=u*u;out[part]+=v*v;}
            }
        }
        double a=10*log10(out[0]/in[0]),b=10*log10(out[1]/in[1]);
        printf("placement %d surface %d phones %d room %.0f: just after on %+.2f dB, after moving Room Reflections %+.2f dB\n",m.placement,m.surface,m.phones,m.room,a,b);
        assert(fabs(a)<.6 && fabs(b)<1);
    }
}
// Synthetic loud, bass-heavy music, clipped to full scale like a modern master.
// Reports how far the guard lowers the level, and how much it moves once settled.
static void guard(){
    struct Case {int placement,phones;float room,center;};
    std::vector<Case> cases;
    for(int phones=0;phones<2;phones++){
        for(int placement=0;placement<3;placement++)cases.push_back({placement,phones,.5f,0});
        cases.push_back({2,phones,2,1});
    }
    for(auto [placement,phones,room,center]:cases){
        Calypso dsp("build",fs,B);
        dsp.level.enabled=true;
        dsp.set({true,placement,1,phones,room,center});
        std::mt19937 rng(7);
        std::normal_distribution<float> noise(0,1);
        float x[B*2],y[B*2],pink[2][3]{};
        WeightedMeter ref[2],proc[2];
        double t=0,sum=0,low=0,high=-99,in=0,out=0;
        double after=0;int late=0,count=0;
        for(int n=0;n<fs*24/B;n++){
            for(int i=0;i<B;i++,t+=1./fs){
                double beat=fmod(t,.5),kick=.9*exp(-beat*9)*sin(2*M_PI*(50*beat+3*(1-exp(-beat*30))));
                double bass=.35*sin(2*M_PI*(fmod(t,4)<2?55:41.2)*t);
                for(int c=0;c<2;c++){
                    float w=noise(rng);
                    pink[c][0]=.99765f*pink[c][0]+w*.099046f;pink[c][1]=.963f*pink[c][1]+w*.2965164f;pink[c][2]=.57f*pink[c][2]+w*1.0526913f;
                    double v=kick+bass+.09*(pink[c][0]+pink[c][1]+pink[c][2]+w*.1848f);
                    x[2*i+c]=std::clamp(1.3*v,-.98,.98);
                }
            }
            dsp.render(x,y,1);
            for(float v:y)assert(std::abs(v)<=.9651f);
            // Back to Free-standing at the end: the level must follow quickly.
            if(t>=20)dsp.set({true,0,1,phones,.5f,0});
            if(t>=22){after+=20*log10(dsp.level.guard);++late;}
            for(int j=0;j<2*B;j++){
                double u=ref[j%2].pass(x[j],weights[0]),v=proc[j%2].pass(y[j],weights[0]);
                if(t>=10 && t<20){in+=u*u;out+=v*v;}
            }
            if(t<10 || t>=20)continue;
            double g=20*log10(dsp.level.guard);
            ++count;sum+=g;low=std::min(low,g);high=std::max(high,g);
        }
        double louder=10*log10(out/in);
        printf("placement %d phones %d room %.1f center %.1f: guard mean %.2f dB, range %.2f to %.2f dB, loudness %+.2f dB against off, 2 s after changing to Free-standing %.2f dB, clips %u\n",
            placement,phones,room,center,sum/count,low,high,louder,after/late,dsp.clips.load());
        assert(!dsp.clips && !dsp.invalid && louder<.3 && after/late>-2.2);
    }
}
int main(int argc,char **argv){
    bool all=argc<2;
    if(all || !strcmp(argv[1],"weights")){weighting();matching();original();}
    if(all || !strcmp(argv[1],"start"))starting();
    if(all || !strcmp(argv[1],"guard"))guard();
}
