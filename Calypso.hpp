#pragma once
#include "Mimo.hpp"
#include "Level.hpp"
#include "Focus.hpp"
#include "Ear.hpp"
#include <atomic>
#include <memory>
#include <mach/mach_time.h>

// Always update history, even during bypass. The same preamp applies to both ears.
struct Calypso {
    Level level;
    Mimo engine,headphone,warm,space,depth;
    Focus focus;
    Heading heading;
    Turns roomTurns,spaceTurns,depthTurns,reverbTurns;
    std::unique_ptr<Mimo> reverb;     // modeled room, shared by all profiles
    std::vector<float> airy;
    std::atomic<float> ambience{0};   // 1 is the bank level, 50 % in the UI
    float ambient=0;
    std::unique_ptr<Mimo> front;      // measured speaker straight ahead, profile E only
    Turns frontTurns;
    Ear ear;                          // filters the front speaker only
    std::vector<float> sides,shared,ahead;
    std::atomic<float> middle{0};     // share of (L+R)/2 moved from the stereo pair to it
    float moved=0;
    unsigned ringing=0,longest=0;     // samples until its response has died away
    std::vector<float> input,wet,corrected,balanced,reflected,deep,centered;
    std::atomic<int> selection{1};
    std::atomic<unsigned> clips{0}, invalid{0};
    static constexpr int modes=7;
    float mix[modes]={1},currentGain=.5f;
    unsigned fadeFrames,remaining=0;
    int target=-1;
    double msPerTick;
    Calypso(const char *path,const char *eq,const char *tuned,const char *room,const char *bass,const char *center,unsigned rate,unsigned block):
        level(rate),engine(path,rate,block),headphone(eq,rate,block),warm(tuned,rate,block),space(room,rate,block),depth(bass,rate,block),focus(center,rate,block),heading(rate,block),
        input(2*block),wet(2*block),corrected(2*block),balanced(2*block),reflected(2*block),deep(2*block),centered(2*block),fadeFrames(rate*80/1000){
        mach_timebase_info_data_t t;
        mach_timebase_info(&t);
        msPerTick=1e-6*t.numer/t.denom;
        engine.render(input.data(),wet.data());
        headphone.render(wet.data(),corrected.data(),true);
        warm.render(wet.data(),balanced.data(),true);
        space.render(input.data(),reflected.data(),true);
        depth.render(input.data(),deep.data(),true);
        focus.render(input.data(),centered.data(),true);
    }
    // Optional: the added room and its head tracking data.
    void furnish(const char *bank,const char *turned,unsigned rate,unsigned block){
        reverb=std::make_unique<Mimo>(bank,rate,block);
        airy.assign(2*block,0);
        reverbTurns.load(*reverb,turned,rate);
    }
    // Optional: the front speaker for what both channels share.
    void centre(const char *bank,const char *turned,const char *ears,unsigned rate,unsigned block){
        front=std::make_unique<Mimo>(bank,rate,block);
        for(auto *v:{&sides,&shared,&ahead})v->assign(2*block,0);
        frontTurns.load(*front,turned,rate);
        ear.load(ears,rate,block);
        longest=2*rate;
    }
    // Optional: head tracking data for each bank that is convolved directly.
    void track(const char *room,const char *space_,const char *depth_,const char *center,unsigned rate){
        roomTurns.load(engine,room,rate);
        spaceTurns.load(space,space_,rate);
        depthTurns.load(depth,depth_,rate);
        focus.turns.load(focus.engine,center,rate);
    }
    void render(const float *x,float *y,float preamp) noexcept {
        int mode=selection.load();
        if(target!=mode){
            target=mode;
            remaining=fadeFrames;
        }
        for(size_t i=0;i<input.size();i++){
            if(std::isfinite(x[i])) input[i]=x[i];
            else {input[i]=0; ++invalid;}
        }
        auto audible=[&](int m){return target==m || mix[m]!=0;};
        heading.step();
        auto turn=[&](Turns &t,Mimo &m,std::vector<float> &out){
            t.add(m,heading.before,heading.now,0,out.data(),out.data());
        };
        engine.render(input.data(),wet.data());
        turn(roomTurns,engine,wet); // A and B filter this signal, so they follow too
        headphone.render(wet.data(),corrected.data(),audible(2));
        warm.render(wet.data(),balanced.data(),audible(3));
        space.render(input.data(),reflected.data(),audible(4));
        if(audible(4))turn(spaceTurns,space,reflected);
        depth.render(input.data(),deep.data(),audible(5));
        if(audible(5))turn(depthTurns,depth,deep);
        if(front){
            // Both parts go in before the convolutions, so changing the amount never cuts a tail.
            float share=middle.load(),step=(share-moved)*2/input.size();
            for(size_t i=0;i<input.size();i+=2){
                float a=moved+step*(i/2+1),mid=a*(input[i]+input[i+1])/2;
                shared[i]=shared[i+1]=mid;
                sides[i]=input[i]-mid;sides[i+1]=input[i+1]-mid;
            }
            if(share>0 || moved>0)ringing=longest;
            else ringing-=std::min<unsigned>(ringing,input.size()/2);
            moved=share;
            focus.render(sides.data(),centered.data(),audible(6),heading.before,heading.now);
            ear.process(shared.data());
            bool on=ringing && audible(6);
            front->render(shared.data(),ahead.data(),on);
            if(on){
                turn(frontTurns,*front,ahead);
                for(size_t i=0;i<input.size();i++)centered[i]+=ahead[i];
            }
        }
        else focus.render(input.data(),centered.data(),audible(6),heading.before,heading.now);
        float wanted=reverb?ambience.load():0,ambientStep=(wanted-ambient)*2/input.size();
        if(reverb){
            bool on=wanted>0 || ambient>0;
            reverb->render(input.data(),airy.data(),on);
            if(on)turn(reverbTurns,*reverb,airy);
        }
        bool changing=remaining!=0;
        float startGain=currentGain;
        for(size_t i=0;i<input.size();i++){
            if(!(i%2)){
                if(remaining){
                    for(int m=0;m<modes;m++)
                        mix[m]+=((target==m)-mix[m])/remaining;
                    --remaining;
                }
                currentGain+=std::clamp(preamp-currentGain,-1.f/fadeFrames,1.f/fadeFrames);
            }
            y[i]=(mix[0]*input[i]+engine.trim*
                    (mix[1]*wet[i]+mix[2]*corrected[i]+mix[3]*balanced[i]+mix[4]*reflected[i]+mix[5]*deep[i]+mix[6]*centered[i]));
            if(reverb)y[i]+=engine.trim*(1-mix[0])*(ambient+ambientStep*(i/2+1))*airy[i];
        }
        ambient=wanted;
        level.process(input.data(),y,input.size()/2,target,changing,std::max(startGain,currentGain));
        for(size_t i=0;i<input.size();i++){
            float v=y[i]*(startGain+(currentGain-startGain)*float(i/2+1)/(input.size()/2));
            if(!std::isfinite(v)){v=0; ++invalid;}
            if(fabsf(v)>1) ++clips;
            y[i]=std::clamp(v,-1.f,1.f);
        }
    }
};
