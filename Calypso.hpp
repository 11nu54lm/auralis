#pragma once
#include "Mimo.hpp"
#include "Level.hpp"
#include "Turn.hpp"
#include "Ear.hpp"
#include <atomic>
#include <array>
#include <memory>
#include <string>
#include <mach/mach_time.h>

// What the listener chooses. The same numbers name the filter banks.
struct Mapping {
    bool on=false;
    int placement=2;   // 0 free-standing, 1 near a wall, 2 near a corner
    int surface=1;     // 0 hard walls, 1 absorber panels
    int phones=1;      // 0 no correction, 1 WH-1000XM6
    float room=0;      // 1 is the bank level, 50 % in the UI
    float center=0;    // share of (L+R)/2 moved from the stereo pair to the front speaker
    int ear=0;         // Measured, 6 kHz Dip (CIPIC 027), 6 kHz Lift (CIPIC 008)
    static constexpr int placements=3,surfaces=2,tones=6;
    int tone()const{return 3*phones+placement;}
    static const char *suffix(int surface){return surface?"Soft":"Hard";}
};

// Speakers and room, then one equalizer for both ears, then level matching.
// Histories are always fed, also while off, so every switch resumes sample exact.
struct Calypso {
    Level level;
    Heading heading;
    std::atomic<bool> on{false};
    std::atomic<int> placement{2},surface{1},phones{1},ear{0};
    std::atomic<float> ambience{0},middle{0};
    std::atomic<unsigned> clips{0},invalid{0};
    int target=-1;             // 0 off, 1 on, for the statistics
    unsigned remaining=0;      // frames until all fades are done
    double msPerTick;
    float trim;
    static std::string file(const std::string &root,const std::string &name,unsigned rate){
        return root+"/"+name+"-"+std::to_string(rate)+".fir";
    }
    Calypso(const std::string &root,unsigned rate,unsigned block):level(rate),heading(rate,block),fadeFrames(rate*80/1000),longest(2*rate){
        mach_timebase_info_data_t t;
        mach_timebase_info(&t);
        msPerTick=1e-6*t.numer/t.denom;
        auto open=[&](const std::string &name){return std::make_unique<Mimo>(file(root,name,rate).c_str(),rate,block);};
        for(int s=0;s<Mapping::surfaces;s++){
            const char *kinds[]={"Pair","Center","Room"};
            Speakers *sets[]={&pair,&front,&reverb};
            for(int k=0;k<3;k++){
                std::string name=std::string(kinds[k])+Mapping::suffix(s);
                sets[k]->engine[s]=open(name);
                sets[k]->turns[s].load(*sets[k]->engine[s],file(root,"Turn"+name,rate).c_str(),rate);
            }
        }
        pairEars.load(*pair.engine[0],file(root,"EarPair",rate),rate);
        frontEars.load(*front.engine[0],file(root,"EarCenter",rate),rate);
        sub=open("Sub");
        for(int k=0;k<Mapping::tones;k++)eq[k]=open("EQ"+std::to_string(k));
        trim=pair.engine[0]->trim;
        for(auto *v:{&input,&sides,&shared,&bus,&wet,&part})v->assign(2*block,0);
        set({});
        walls[1].value=corner.value=tone[5].value=1; // the defaults of Mapping
    }
    // From any thread.
    void set(const Mapping &m){
        placement=m.placement;surface=m.surface;phones=m.phones;ambience=m.room;middle=m.center;on=m.on;
        ear=std::clamp(m.ear,0,int(EarDeltas::profiles));
    }
    void render(const float *x,float *y,float preamp) noexcept {
        const size_t size=input.size(),frames=size/2;
        Mapping m;
        m.on=on;m.placement=placement;m.surface=surface;m.phones=phones;
        m.ear=ear;
        int id=m.on?1+(m.ear*Mapping::surfaces+m.surface)*Mapping::tones+m.tone():0;
        if(id!=config){
            config=id;target=m.on;
            remaining=fadeFrames;
        }
        const unsigned fading=remaining;
        remaining-=std::min<unsigned>(remaining,frames);
        const bool changing=fading!=0;
        for(size_t i=0;i<size;i++){
            if(std::isfinite(x[i]))input[i]=x[i];
            else {input[i]=0;++invalid;}
        }
        heading.step();
        for(size_t i=0;i<EarDeltas::profiles;i++)
            earFade[i]=earWeight[i].to(m.ear==int(i+1),fading,frames);
        // Moved into the front speaker before the convolutions, so changing the amount never cuts a tail.
        const float share=middle,step=(share-moved)/frames;
        for(size_t i=0;i<size;i+=2){
            float mid=(moved+step*(i/2+1))*(input[i]+input[i+1])/2;
            shared[i]=shared[i+1]=mid;
            sides[i]=input[i]-mid;sides[i+1]=input[i+1]-mid;
        }
        if(share>0 || moved>0)ringing=longest;
        else ringing-=std::min<unsigned>(ringing,frames);
        moved=share;
        std::fill(bus.begin(),bus.end(),0.f);
        const float wanted=ambience;
        for(int s=0;s<Mapping::surfaces;s++){
            Fade f=walls[s].to(m.surface==s,fading,frames);
            const bool audible=f.from!=0 || f.now!=0;
            add(pair,s,sides,audible,f,1,1,fading,&pairEars);
            add(front,s,shared,audible && ringing,f,1,1,fading,&frontEars);
            add(reverb,s,input,audible && (wanted>0 || ambient>0),f,ambient,wanted,fading);
        }
        ambient=wanted;
        Fade low=corner.to(m.placement==2,fading,frames);
        sub->render(input.data(),part.data(),low.from!=0 || low.now!=0);
        mix(part,bus,low,1,1,fading);
        std::fill(wet.begin(),wet.end(),0.f);
        for(int k=0;k<Mapping::tones;k++){
            Fade f=tone[k].to(m.tone()==k,fading,frames);
            eq[k]->render(bus.data(),part.data(),f.from!=0 || f.now!=0);
            mix(part,wet,f,1,1,fading);
        }
        Fade w=processed.to(m.on,fading,frames);
        if(currentGain<0)currentGain=preamp;
        const float startGain=currentGain;
        for(size_t i=0;i<size;i++){
            if(!(i%2))currentGain+=std::clamp(preamp-currentGain,-1.f/fadeFrames,1.f/fadeFrames);
            float a=w.at(i/2,fading);
            y[i]=(1-a)*input[i]+a*trim*wet[i];
        }
        level.process(input.data(),y,frames,config,changing,std::max(startGain,currentGain),m.on?usual(m,wanted):1);
        for(size_t i=0;i<size;i++){
            float v=y[i]*(startGain+(currentGain-startGain)*float(i/2+1)/frames);
            if(!std::isfinite(v)){v=0;++invalid;}
            if(fabsf(v)>1)++clips;
            y[i]=std::clamp(v,-1.f,1.f);
        }
    }
    // Matching gain for pink noise without and with full room reflections, so that switching
    // never starts louder than the original. Measured with check_level, which verifies it.
    static float usual(const Mapping &m,float room){
        static constexpr float dB[2][2][3][2]={
            {{{-2.77,-6.47},{-.17,-3.87},{1.20,-2.51}},{{-2.64,-4.96},{-.04,-2.36},{1.33,-1.00}}},
            {{{.72,-3.45},{.68,-3.50},{2.67,-1.53}},{{.88,-1.88},{.84,-1.95},{2.83,.02}}}};
        auto &v=dB[m.phones][m.surface][m.placement];
        const float dry=powf(10,-v[0]/10),full=powf(10,-v[1]/10);
        return 1/sqrtf(dry+(full-dry)*room*room/4);
    }
private:
    // Linear weight that reaches its goal when the common fade ends.
    struct Fade {
        float from,goal,now;
        float at(size_t frame,unsigned fading)const{
            return frame+1>=fading?goal:from+(goal-from)*float(frame+1)/fading;
        }
    };
    struct Weight {
        float value=0;
        Fade to(float goal,unsigned fading,size_t frames){
            Fade f{value,goal,0};
            value=f.now=f.at(frames-1,fading);
            // Audible in this block even if it only starts at its very end.
            if(f.now==0 && goal!=0)f.now=goal;
            return f;
        }
    };
    struct Speakers {std::unique_ptr<Mimo> engine[Mapping::surfaces];Turns turns[Mapping::surfaces];};
    Speakers pair,front,reverb;
    EarDeltas pairEars,frontEars;
    Weight earWeight[EarDeltas::profiles];
    Fade earFade[EarDeltas::profiles]{};
    std::unique_ptr<Mimo> sub,eq[Mapping::tones];
    std::vector<float> input,sides,shared,bus,wet,part;
    unsigned fadeFrames,longest;
    unsigned ringing=0;          // samples until the front speaker's response has died away
    float ambient=0,moved=0,currentGain=-1;
    int config=-1;
    Weight walls[Mapping::surfaces],tone[Mapping::tones],corner,processed;
    void mix(const std::vector<float> &in,std::vector<float> &out,const Fade &f,float a,float b,unsigned fading) noexcept {
        if(f.from==0 && f.now==0)return;
        const float n=in.size()/2;
        for(size_t i=0;i<in.size();i++)out[i]+=in[i]*f.at(i/2,fading)*(a+(b-a)*(i/2+1)/n);
    }
    void add(Speakers &s,int k,const std::vector<float> &in,bool active,const Fade &f,float a,float b,unsigned fading,EarDeltas *ears=nullptr) noexcept {
        s.engine[k]->render(in.data(),part.data(),active);
        if(!active)return;
        s.turns[k].add(*s.engine[k],heading.before,heading.now,0,part.data(),part.data());
        if(ears)for(size_t i=0;i<EarDeltas::profiles;i++){
            const Fade &g=earFade[i];
            if(g.from || g.now)
                ears->add(*s.engine[k],i+1,heading.before,heading.now,g.from,g.now,part.data());
        }
        mix(part,bus,f,a,b,fading);
    }
};
