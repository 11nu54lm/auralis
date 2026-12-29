#import <CoreAudio/CATapDescription.h>
#import <AppKit/AppKit.h>
#import <CoreAudio/CoreAudio.h>
#import <CoreAudio/AudioHardwareTapping.h>
#include "Calypso.hpp"
#include <memory>
#include <atomic>
#include <cmath>
#include <algorithm>
#include <unistd.h>

using ID=AudioObjectID;
constexpr auto input=kAudioObjectPropertyScopeInput, output=kAudioObjectPropertyScopeOutput;
static volatile sig_atomic_t done=0;
static void stop(int){done=1;}
static void check(OSStatus s,const char *step){
    if(s){printf("error %s OSStatus=%d (0x%x)\n",step,s,s);throw 1;}
}
template<class T> T readProp(ID id,UInt32 key,UInt32 scope=kAudioObjectPropertyScopeGlobal,
                            UInt32 size=0,const void *q=nullptr){
    AudioObjectPropertyAddress a{key,scope,0};
    T v{}; UInt32 n=sizeof v;
    check(AudioObjectGetPropertyData(id,&a,size,q,&n,&v),"property");
    return v;
}
static NSString *strProp(ID id,UInt32 key){
    return CFBridgingRelease(readProp<CFStringRef>(id,key));
}
static void format(const char *label,AudioStreamBasicDescription f){
    printf("%s %.1f Hz channels=%u bits=%u bytes/frame=%u flags=0x%x\n",
        label,f.mSampleRate,f.mChannelsPerFrame,f.mBitsPerChannel,f.mBytesPerFrame,f.mFormatFlags);
    if(f.mFormatID!=kAudioFormatLinearPCM || f.mChannelsPerFrame!=2 ||
       f.mBitsPerChannel!=32 || !(f.mFormatFlags&kAudioFormatFlagIsFloat) ||
       (f.mFormatFlags&kAudioFormatFlagIsBigEndian) || f.mBytesPerFrame!=8)
        check(-1,"requires stereo interleaved Float32");
}
struct Stats {
    double energy[2]{}, peak[2]{}, out[2]{}, diff=0;
    unsigned frames=0, blocks=0, gaps=0, bad=0, silent=0;
    float gain=0;
    int mode=-1;
    uint64_t ticks=0;
};
struct State {
    std::unique_ptr<Calypso> room;
    std::atomic<uint64_t> maxTicks{0};
    std::atomic<unsigned> missedStats{0};
    Stats current{}, queue[16]{};
    std::atomic<unsigned> head{0},tail{0},errors{0};
    std::atomic<float> gain{0};
    double next=-1,rate=0;
    unsigned buffer=0;
};
static State state;
#include "Menu.h"
static OSStatus process(ID,const AudioTimeStamp*,const AudioBufferList *in,
    const AudioTimeStamp *time,AudioBufferList *out,const AudioTimeStamp*,void*){
    auto &s=state;
    uint64_t start=mach_absolute_time();
    if(!in || !out || in->mNumberBuffers!=1 || out->mNumberBuffers!=1){
        ++s.errors; return 0;
    }
    auto &a=in->mBuffers[0]; auto &b=out->mBuffers[0];
    if(!a.mData || !b.mData || a.mNumberChannels!=2 || b.mNumberChannels!=2 ||
       a.mDataByteSize!=b.mDataByteSize || !a.mDataByteSize || a.mDataByteSize%8){
        ++s.errors; return 0;
    }
    unsigned n=a.mDataByteSize/8;
    auto x=(const float*)a.mData; auto y=(float*)b.mData;
    scope.push(x,n);
    auto &r=s.current;
    float g=s.gain.load();
    if(r.gain!=g){r={};r.gain=g;}
    if(time->mFlags&kAudioTimeStampSampleTimeValid){
        if(s.next>=0 && fabs(time->mSampleTime-s.next)>0.5) ++r.gaps;
        s.next=time->mSampleTime+n;
    } else ++r.bad;
    if(n!=s.buffer) ++r.bad;
    if(s.room){
        s.room->heading.yaw=headYaw.load(std::memory_order_relaxed);
        if(n!=s.buffer){memset(y,0,b.mDataByteSize); ++s.errors;return 0;}
        s.room->render(x,y,g);
    }
    if(s.room){
        if(!r.blocks) r.mode=s.room->target;
        if(s.room->remaining || r.mode!=s.room->target) r.mode=-1;
    }
    bool silent=true;
    for(unsigned i=0;i<2*n;i++){
        int c=i%2;
        float v=x[i];
        if(!std::isfinite(v)){v=0;++r.bad;}
        silent &= v==0;
        r.energy[c]+=double(v)*v;
        r.peak[c]=std::max(r.peak[c],fabs(double(v)));
        if(!s.room) y[i]=std::clamp(v*g,-1.f,1.f);
        r.out[c]+=double(y[i])*y[i];
        if(c) {double d=v-x[i-1]; r.diff+=d*d;}
    }
    r.frames+=n; ++r.blocks; r.silent+=silent;
    if(s.room){
        uint64_t ticks=mach_absolute_time()-start;
        r.ticks+=ticks;
        if(ticks>s.maxTicks.load()) s.maxTicks.store(ticks);
    }
    if(r.frames>=s.rate){
        unsigned h=s.head.load();
        if(h-s.tail.load()<16){s.queue[h%16]=r;s.head.store(h+1);}
        else ++s.missedStats;
        r={};
    }
    return 0;
}
struct Session {
    ID tap=0,device=0;
    AudioDeviceIOProcID io=nullptr;
    bool started=false;
    NSTask *__strong tone=nil;
    ~Session(){
        if(tone.running) [tone terminate];
        if(started) printf("stop=%d\n",AudioDeviceStop(device,io));
        if(io) printf("removeIO=%d\n",AudioDeviceDestroyIOProcID(device,io));
        if(device) printf("removeDevice=%d\n",AudioHardwareDestroyAggregateDevice(device));
        if(tap) printf("removeTap=%d\n",AudioHardwareDestroyProcessTap(tap));
    }
};
static int run(int argc,char **argv){
    if([NSRunningApplication runningApplicationsWithBundleIdentifier:@"local.audio.Auralis"].count>1){
        puts("Auralis already running");
        return 2;
    }
    bool menu=argc==1 || !strncmp(argv[1],"-psn_",5);
    bool tune=!menu && (!strcmp(argv[1],"tune") || !strcmp(argv[1],"tunetest"));
    bool compare=!menu && (!strcmp(argv[1],"xm6") || !strcmp(argv[1],"xm6test"));
    bool room=tune || compare || menu || !strcmp(argv[1],"room") || !strcmp(argv[1],"calibrate");
    if(menu){
        state.head=state.tail=state.errors=state.missedStats=0;
        state.maxTicks=0;state.next=-1;state.current={};
    }
    Session s;
    bool test=!menu && (!strcmp(argv[1],"tunetest") || !strcmp(argv[1],"xm6test") || !strcmp(argv[1],"test") || !strcmp(argv[1],"calibrate"));
    bool observe=!menu && !strcmp(argv[1],"observe");
    if(!room && !test && !observe && strcmp(argv[1],"music")) return 2;
    ID dest=readProp<ID>(1,kAudioHardwarePropertyDefaultOutputDevice);
    NSString *uid=strProp(dest,kAudioDevicePropertyDeviceUID);
    double rate=readProp<double>(dest,kAudioDevicePropertyNominalSampleRate);
    printf("output=%s %.1f Hz\n",strProp(dest,kAudioObjectPropertyName).UTF8String,rate);
    AudioObjectPropertyAddress addr{kAudioDevicePropertyStreams,input,0};
    UInt32 bytes=0;
    check(AudioObjectGetPropertyDataSize(dest,&addr,0,nullptr,&bytes),"input streams");
    if(bytes) check(-1,"select output-only device to avoid microphone input");
    pid_t pid;
    if(test){
        if(argc!=3) return 2;
        s.tone=[NSTask new];
        s.tone.executableURL=[NSURL fileURLWithPath:@"/usr/bin/afplay"];
        s.tone.arguments=@[@(argv[2])];
        if(![s.tone launchAndReturnError:nil]) return 2;
        pid=s.tone.processIdentifier;
    } else {
        NSRunningApplication *music=[NSRunningApplication runningApplicationsWithBundleIdentifier:@"com.apple.Music"].firstObject;
        if(!music){puts("Music not running");return 2;}
        pid=music.processIdentifier;
    }
    ID proc=0;
    for(int i=0;i<50 && !proc;i++){
        usleep(100000);
        proc=readProp<ID>(1,kAudioHardwarePropertyTranslatePIDToProcessObject,kAudioObjectPropertyScopeGlobal,sizeof pid,&pid);
    }
    if(!proc) check(-1,"no HAL process");
    printf("source=%s running=%u observe=%d\n",test?"afplay":"Music",readProp<UInt32>(proc,kAudioProcessPropertyIsRunningOutput),observe);
    CATapDescription *d=[[CATapDescription alloc] initWithProcesses:@[@(proc)] andDeviceUID:uid withStream:0];
    d.name=@"Auralis"; d.privateTap=YES;
    d.muteBehavior=observe?CATapUnmuted:CATapMutedWhenTapped;
    check(AudioHardwareCreateProcessTap(d,&s.tap),"create tap");
    NSString *tid=strProp(s.tap,kAudioTapPropertyUID);
    auto f=readProp<AudioStreamBasicDescription>(s.tap,kAudioTapPropertyFormat);
    format("tap",f);
    NSDictionary *config=@{
        @kAudioAggregateDeviceNameKey:@"Auralis",
        @kAudioAggregateDeviceUIDKey:NSUUID.UUID.UUIDString,
        @kAudioAggregateDeviceIsPrivateKey:@YES,
        @kAudioAggregateDeviceMainSubDeviceKey:uid,
        @kAudioAggregateDeviceSubDeviceListKey:@[@{@kAudioSubDeviceUIDKey:uid}],
        @kAudioAggregateDeviceTapAutoStartKey:@YES,
        @kAudioAggregateDeviceTapListKey:@[@{@kAudioSubTapUIDKey:tid,@kAudioSubTapDriftCompensationKey:@YES}]
    };
    check(AudioHardwareCreateAggregateDevice((__bridge CFDictionaryRef)config,&s.device),"aggregate");
    usleep(300000);
    rate=readProp<double>(s.device,kAudioDevicePropertyNominalSampleRate);
    double physical=readProp<double>(dest,kAudioDevicePropertyNominalSampleRate);
    printf("aggregate=%.1f output=%.1f\n",rate,physical);
    for(auto scope:{input,output}){
        auto a=readProp<AudioStreamBasicDescription>(s.device,kAudioDevicePropertyStreamFormat,scope);
        format(scope==input?"in":"out",a);
        if(a.mSampleRate!=rate) check(-1,"rate mismatch");
    }
    state.rate=rate;
    state.buffer=readProp<UInt32>(s.device,kAudioDevicePropertyBufferFrameSize);
    if(room){
        if(f.mSampleRate!=rate || physical!=rate) check(-1,"tap rate mismatch");
        NSString *base=NSBundle.mainBundle.resourcePath;
        auto path=[&](NSString *model){
            return [base stringByAppendingPathComponent:
                [NSString stringWithFormat:@"%@-%u.fir",model,(unsigned)rate]];
        };
        state.room=std::make_unique<Calypso>(path(@"8030A").fileSystemRepresentation,
            path(@"XM6").fileSystemRepresentation,
            path(@"Warm").fileSystemRepresentation,
            path(@"Space").fileSystemRepresentation,
            path(@"Depth").fileSystemRepresentation,
            path(@"Focus").fileSystemRepresentation,
            rate,state.buffer);
        state.room->track(path(@"Turn8030A").fileSystemRepresentation,path(@"TurnSpace").fileSystemRepresentation,
            path(@"TurnDepth").fileSystemRepresentation,path(@"TurnFocus").fileSystemRepresentation,rate);
        state.room->furnish(path(@"Room").fileSystemRepresentation,path(@"TurnRoom").fileSystemRepresentation,rate,state.buffer);
        state.room->centre(path(@"Center").fileSystemRepresentation,path(@"TurnCenter").fileSystemRepresentation,path(@"Ear").fileSystemRepresentation,rate,state.buffer);
        printf("BRIR 8030A trim=%.5f\n",state.room->engine.trim);
        if(menu){
            scope.reset(rate);
            state.room->selection=selected;
            state.room->focus.shift=headShift;
            state.room->ambience=roomAmount/50;
            state.room->middle=centerAmount/100;
            state.room->ear.choice=Ear::index(earFit,frontCue);
            state.room->level.enabled=matching;
            route=strProp(dest,kAudioObjectPropertyName);
        }
        else state.room->selection=tune?2:compare?1:0;
    }
    printf("frames=%u starting IO\n",state.buffer);
    check(AudioDeviceCreateIOProcID(s.device,process,nullptr,&s.io),"IOProc");
    if(!menu)state.gain=observe?0:0.5f;
    if(menu){
        // Keep AppKit responsive while the first macOS consent dialog is up.
        auto ready=dispatch_semaphore_create(0);
        __block OSStatus startResult=0;
        ID device=s.device;
        auto callback=s.io;
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{
            startResult=AudioDeviceStart(device,callback);
            dispatch_semaphore_signal(ready);
        });
        while(dispatch_semaphore_wait(ready,dispatch_time(DISPATCH_TIME_NOW,5000000))!=0){
            @autoreleasepool { if(!done)[controls pump]; }
        }
        check(startResult,"start");
    }else check(AudioDeviceStart(s.device,s.io),"start");
    s.started=true;
    if(menu){
        connected=true;
        controls.view.needsDisplay=YES;
        notice=[NSString stringWithFormat:@"Connected    %.1f kHz    /    %u frames",rate/1000,state.buffer];
    }
    int seconds=room?36:30;
    if(test) seconds=tune?25:compare?20:room?12:10;
    else if(argc>2) seconds=std::clamp(atoi(argv[2]),room?10:1,room?600:180);
    int count=0,active=0;
    for(uint64_t i=0;(menu || i<unsigned(seconds*10)) && !done;i++) @autoreleasepool {
        if(menu){
            [controls pump];
            if(!requested || done)break;
        } else usleep(100000);
        if(tune){
            if(i==unsigned(seconds*2)) state.room->selection=3;
            if(i==unsigned(seconds*5)) state.room->selection=4;
            if(i==unsigned(seconds*8)) state.room->selection=3;
        } else if(room && !menu){
            if(i==unsigned(seconds*2)) state.room->selection=compare?2:1;
            if(i==unsigned(seconds*8)) state.room->selection=compare?1:0;
        }
        if(!room && !observe && i==29) state.gain=0;
        if(!room && !observe && i==49) state.gain=0.25f;
        if(!room && !observe && i==79) state.gain=0.5f;
        if(i%10==9 && (readProp<ID>(1,kAudioHardwarePropertyDefaultOutputDevice)!=dest ||
            readProp<double>(dest,kAudioDevicePropertyNominalSampleRate)!=physical)) check(-1,"route changed");
        while(state.tail.load()!=state.head.load()){
            auto r=state.queue[state.tail.load()%16]; ++state.tail;
            auto db=[&](double e){return 10*log10(e/r.frames);};
            printf("t=%.1f playing=%u gain=%.2f rms=%.2f,%.2f peak=%.2f,%.2f diff=%.2f out=%.2f,%.2f silent=%u/%u gaps=%u bad=%u\n",
                (i+1)*.1,readProp<UInt32>(proc,kAudioProcessPropertyIsRunningOutput),r.gain,
                db(r.energy[0]),db(r.energy[1]),20*log10(r.peak[0]),20*log10(r.peak[1]),
                db(r.diff),db(r.out[0]),db(r.out[1]),r.silent,r.blocks,r.gaps,r.bad);
            if(room) printf("mode=%d clips=%u invalid=%u maxIOms=%.3f loadPct=%.2f\n",
                r.mode,state.room->clips.load(),state.room->invalid.load(),
                state.maxTicks.load()*state.room->msPerTick,
                r.ticks*state.room->msPerTick*rate/(10*r.frames));
            ++count;
            if(r.energy[0]>0 && r.energy[1]>0) ++active;
        }
        if(state.errors || (!menu && i>30 && !count)) break;
    }
    if(room) printf("missedStats=%u\n",state.missedStats.load());
    printf("windows=%d stereoActive=%d errors=%u\n",count,active,state.errors.load());
    return (menu || active) && !state.errors?0:3;
}
static int attempt(int argc,char **argv){
    try{return run(argc,argv);}
    catch(int e){return e;}
    catch(const std::exception& e){printf("error %s\n",e.what());return 1;}
}

// A synthetic, silent display check. No audio session is opened in this mode.
// --preview out.png [--frames] [--detail] [--profile 0-6] [--room 0-100] [--center 0-100] [--ear -20..20] [--cue 0-100] [--size -20..20] [--yaw -40..40] [--ir] [--settings] [--style …] [--stage …] [cover title artist album]
static void preview(int argc,char **argv){
    int k=3;
    bool frames=k<argc && !strcmp(argv[k],"--frames"); // also save out.png.N every 80 ms
    if(frames)++k;
    bool detail=k<argc && !strcmp(argv[k],"--detail");
    if(detail)++k;
    if(k+1<argc && !strcmp(argv[k],"--profile")){
        [controls.profiles selectItemAtIndex:std::clamp(atoi(argv[k+1]),0,Calypso::modes-1)];
        [controls choose:controls.profiles];k+=2;
    }
    if(k+1<argc && !strcmp(argv[k],"--room")){
        controls.roomy.doubleValue=atof(argv[k+1]);[controls furnish:controls.roomy];k+=2;
    }
    if(k+1<argc && !strcmp(argv[k],"--center")){
        controls.voice.doubleValue=atof(argv[k+1]);[controls front:controls.voice];k+=2;
    }
    for(NSSlider *s in @[controls.fit,controls.cue])
        if(k+1<argc && !strcmp(argv[k],s==controls.fit?"--ear":"--cue")){
            s.doubleValue=atof(argv[k+1]);[controls adapt:s];k+=2;
        }
    if(k+1<argc && !strcmp(argv[k],"--size")){
        controls.head.doubleValue=atof(argv[k+1]);[controls resize:controls.head];k+=2;
    }
    if(k+1<argc && !strcmp(argv[k],"--yaw")){headYaw=atof(argv[k+1]);k+=2;}
    if(k<argc && !strcmp(argv[k],"--ir")){
        for(NSView *c in controls.view.settings)if([c isKindOfClass:NSSegmentedControl.class] && c!=controls.gain){
            ((NSSegmentedControl*)c).selectedSegment=1;[controls.view zoom:(NSSegmentedControl*)c];
        }
        ++k;
    }
    bool panelShot=k<argc && !strcmp(argv[k],"--settings"); // the visualizer's settings panel
    if(panelShot)++k;
    // --style layouts seconds effect scroll device font beat: settings of the visualizer, as in struct Choices.
    // beat 2 draws --stage at the height of a kick.
    int beat=0;
    if(k+7<argc && !strcmp(argv[k],"--style")){
        style.layouts=std::clamp(atoi(argv[k+1]),1,7);style.hold=atof(argv[k+2]);style.effect=std::clamp(atoi(argv[k+3]),-1,1);
        style.scroll=atoi(argv[k+4]);style.device=atoi(argv[k+5]);
        style.font=std::clamp(atoi(argv[k+6]),0,fontCount-1);beat=atoi(argv[k+7]);style.beat=beat;k+=8;
    }
    // --stage WxH@scale from to effect seconds: one moment of the full screen view, layouts 0-2,
    // effect 0 symbols, 1 outline, 2 Reduce Motion. --stage live N seconds: the real thing on screen N, with timings.
    int moment[3]={};double width=0,height=0,scale=1,seconds=0;
    int screen=0;
    bool live=k+3<argc && !strcmp(argv[k],"--stage") && !strcmp(argv[k+1],"live");
    if(live){screen=std::clamp(atoi(argv[k+2]),0,(int)NSScreen.screens.count-1);seconds=atof(argv[k+3]);k+=4;}
    else if(k+5<argc && !strcmp(argv[k],"--stage")){
        sscanf(argv[k+1],"%lfx%lf@%lf",&width,&height,&scale);
        for(int j=0;j<3;j++)moment[j]=std::clamp(atoi(argv[k+2+j]),0,2);
        seconds=atof(argv[k+5]);k+=6;
    }
    route=@"Offline test";notice=@"Synthetic signal    44.1 kHz    /    512 frames";
    scope.reset(44100);
    Waves *v=controls.view;
    if(k+3<argc){
        Song *s=[Song new];
        s.art=[NSData dataWithContentsOfFile:@(argv[k])];
        s.title=@(argv[k+1]);s.artist=@(argv[k+2]);s.album=@(argv[k+3]);
        s.length=176;s.seconds=67;s.when=NSProcessInfo.processInfo.systemUptime;
        s.playing=s.available=YES;
        [v sample:s];
    }
    if(detail)[v page:nil];
    // Long enough for the palette transition to finish.
    int sample=0,shot=0;
    auto save=[&](NSString *dest){
        auto rep=[v bitmapImageRepForCachingDisplayInRect:v.bounds];
        [v cacheDisplayInRect:v.bounds toBitmapImageRep:rep];
        [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:dest atomically:YES];
    };
    if(live){
        [controls.window setFrameOrigin:NSScreen.screens[screen].visibleFrame.origin];[controls.window orderFront:nil];
        [controls full:nil];if(style.hold==45)style.hold=5;}
    std::vector<double> gaps,busy,gpu;
    double shown=0,since=0;int counted=0;
    for(double begin=NSProcessInfo.processInfo.systemUptime;NSProcessInfo.processInfo.systemUptime-begin<(live?seconds:2.5) && !done;){
        int end=sample?live?(int)((NSProcessInfo.processInfo.systemUptime-begin+1)*44100):sample+1470:44100;
        for(;sample<end;sample++){
            float t=sample/44100.f;
            // 120 BPM kick, off-beat noise burst and two slowly modulated tones.
            float beat=fmodf(t,.5f),hat=fmodf(t+.25f,.5f);
            float drum=.5f*expf(-beat*13)*sinf(6.2832f*(52*beat+3.2f*(1-expf(-beat*30))));
            float tick=.12f*expf(-hat*45)*(rand()/float(RAND_MAX)*2-1);
            float x[2]={float(drum+tick+.16f*sin(2764*t)*(.57+.32*sin(24*t)+.1*cos(66*t))),
                        float(drum-tick+.11f*sin(4000*t)*(.6+.23*sin(29*t)+.15*cos(78*t)))};
            scope.push(x,1);
        }
        [controls pump];
        double at=NSProcessInfo.processInfo.systemUptime-begin;
        if(live && at>2 && v.stage){double t=NSProcessInfo.processInfo.systemUptime;if(shown)gaps.push_back(t-shown);else{since=t;counted=v.stage.frames;}
            shown=t;busy.push_back(v.stage.busy);gpu.push_back(v.stage.gpu);}
        if(frames && at>1.9+.08*shot)save([NSString stringWithFormat:@"%s.%d.png",argv[2],shot++]);
    }
    if(live){
        std::sort(gaps.begin(),gaps.end());std::sort(busy.begin(),busy.end());std::sort(gpu.begin(),gpu.end());
        BOOL full=controls.theater.styleMask&NSWindowStyleMaskFullScreen;
        if(!gaps.empty())printf("full=%d view=%.0fx%.0f@%.0f ticks=%zu gap ms median=%.1f p95=%.1f max=%.1f, prepare ms median=%.2f p95=%.2f max=%.2f, GPU ms median=%.2f p95=%.2f, %.1f fps\n",full,
            v.stage.bounds.size.width,v.stage.bounds.size.height,v.stage.window.backingScaleFactor,gaps.size(),gaps[gaps.size()/2]*1000,gaps[gaps.size()*95/100]*1000,gaps.back()*1000,
            busy[busy.size()/2]*1000,busy[busy.size()*95/100]*1000,busy.back()*1000,gpu[gpu.size()/2]*1000,gpu[gpu.size()*95/100]*1000,(v.stage.frames-counted)/(shown-since));
        auto wait=[&](double s){for(double t=NSProcessInfo.processInfo.systemUptime;NSProcessInfo.processInfo.systemUptime-t<s;)[controls pump];};
        for(int turn=0;turn<2;turn++){ // leave with Esc, twice
            if(turn){[controls full:nil];wait(2.5);}
            BOOL hidden=!controls.window.visible;
            auto escape=[&](NSWindow *w){
                [NSApp postEvent:[NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:w.windowNumber
                    context:nil characters:@"\x1b" charactersIgnoringModifiers:@"\x1b" isARepeat:NO keyCode:53] atStart:NO];
            };
            if(!turn){ // the settings panel over it, closed with Esc first
                [controls.gear performClick:nil];wait(1);
                BOOL over=controls.options.visible && controls.options.onActiveSpace && controls.options.keyWindow && controls.options.screen==controls.theater.screen;
                int frames=v.stage.frames;wait(1);frames=v.stage.frames-frames;
                escape(controls.options);wait(.5);
                printf("settings over it=%d fps=%d, after Esc settings=%d visualizer=%d\n",over,frames,controls.options.visible,controls.theater!=nil);
                [controls.theater makeKeyWindow];
            }
            escape(controls.theater);wait(2.5);
            printf("window hidden=%d, after Esc closed=%d window back=%d\n",hidden,controls.theater==nil,controls.window.visible);
        }
        return;
    }
    if(width>0){
        Stage *stage=[[Stage alloc] initWithFrame:NSMakeRect(0,0,width/scale,height/scale)];
        style.effect=std::min(moment[2],1);
        Feed f=[v feed:NSProcessInfo.processInfo.systemUptime];
        f.reduced=moment[2]==2;if(beat==2)f.kick=1;
        [stage test:f from:moment[0] to:moment[1] at:seconds];
        [[[stage picture:f scale:scale] representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(argv[2]) atomically:YES];
        return;
    }
    if(panelShot){[controls adjust:nil];[controls pump];v=(Waves*)controls.options.contentView;}
    save(@(argv[2]));
}
int main(int argc,char **argv){
    setbuf(stdout,nullptr);
    signal(SIGINT,stop);signal(SIGTERM,stop);
    @autoreleasepool {
        if(argc>1 && !strcmp(argv[1],"--head"))return headCheck(argc,argv);
        if(argc>1 && !strcmp(argv[1],"--quality"))return qualityCheck();
        if(argc>1 && !strcmp(argv[1],"--names"))return namesCheck(argc,argv);
        bool snapshot=argc>=3 && !strcmp(argv[1],"--preview");
        bool panelOnly=argc==2 && !strcmp(argv[1],"--panel");
        if(!snapshot && !panelOnly && argc>1 && strncmp(argv[1],"-psn_",5))return attempt(argc,argv);
        demo=snapshot;
        controls=[Monitor new];
        [controls install];
        if(snapshot){preview(argc,argv);return 0;}
        if(!panelOnly && [NSRunningApplication runningApplicationsWithBundleIdentifier:@"com.apple.Music"].count)
            [controls toggle:nil];
        while(!done) @autoreleasepool {
            [controls pump];
            if(done || !requested)continue;
            notice=@"Connecting… Allow system audio access if asked";
            [controls.view display];
            int result=attempt(argc,argv);
            connected=requested=false;
            controls.connect.title=@"Connect to Music";
            state.room.reset();
            controls.view.needsDisplay=YES;
            route=@"Not connected";
            notice=result?@"Check that Music is open, the output device, and audio access":@"Play something in Music, then connect";
        }
        return 0;
    }
}
