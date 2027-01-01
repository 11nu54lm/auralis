#pragma once
// A synthetic, silent display check. No audio session is opened in this mode.
// --preview out.png [--frames] [--detail] [--map placement 0-2,surface 0-1,headphones 0-1,room 0-100,center 0-100[,ear 0-2]] [--yaw -40..40] [--ir] [--settings] [--style …] [--stage …] [cover title artist album]
// Without --map, Spatial Mapping is off. Headphones 1 is the WH-1000XM6.
static void preview(int argc,char **argv){
    int k=3;
    bool frames=k<argc && !strcmp(argv[k],"--frames"); // also save out.png.N every 80 ms
    if(frames)++k;
    bool detail=k<argc && !strcmp(argv[k],"--detail");
    if(detail)++k;
    if(k+1<argc && !strcmp(argv[k],"--map")){
        int place=2,walls=1,phones=1,ear=0;double room=0,center=0;
        sscanf(argv[k+1],"%d,%d,%d,%lf,%lf,%d",&place,&walls,&phones,&room,&center,&ear);
        controls.place.selectedSegment=std::clamp(place,0,2);
        controls.walls.selectedSegment=std::clamp(walls,0,1);
        controls.phones.selectedSegment=phones?0:1;
        controls.ears.selectedSegment=std::clamp(ear,0,2);
        controls.roomy.doubleValue=room;controls.voice.doubleValue=center;
        mapping.on=true;[controls shape:nil];k+=2;
    }
    if(k+1<argc && !strcmp(argv[k],"--yaw")){headYaw=atof(argv[k+1]);k+=2;}
    if(k<argc && !strcmp(argv[k],"--ir")){
        controls.zoom.selectedSegment=1;[controls.view zoom:controls.zoom];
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
