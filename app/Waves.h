#pragma once
// The player window: artwork, waveforms, room view and measurements. Included by Menu.h.
// text() for a line that may be too long: it goes round, with soft edges. t: seconds on screen.
static void ticker(NSString *str,double x,double base,double size,NSColor *color,double limit,double t,NSColor *second=nil){
    double w=widthOf(str,size);
    if(w<=limit){text(str,x,base,size,color,0,limit,second);return;}
    double round=w+size*.9,d=slide(t,round,size*1.1),e=size*.4/(limit+2);
    CGContextRef c=NSGraphicsContext.currentContext.CGContext;
    CGRect box=CGRectMake(x-2,base-size*1.3,limit+2,size*1.8);
    CGContextSaveGState(c);
    CGContextBeginTransparencyLayerWithRect(c,box,nullptr);
    CGContextClipToRect(c,box);
    text(str,x-d,base,size,color,0,0,second);
    text(str,x-d+round,base,size,color,0,0,second);
    CGContextSetBlendMode(c,kCGBlendModeDestinationIn);
    auto space=CGColorSpaceCreateDeviceGray();
    const CGFloat colors[]={0,1-unit(d/(size*.4)),0,1,0,1,0,0},places[]={0,e,1-e,1};
    auto g=CGGradientCreateWithColorComponents(space,colors,places,4);
    CGContextDrawLinearGradient(c,g,box.origin,CGPointMake(CGRectGetMaxX(box),box.origin.y),0);
    CGGradientRelease(g);CGColorSpaceRelease(space);
    CGContextEndTransparencyLayer(c);
    CGContextRestoreGState(c);
}
constexpr double L=37,R=393,inset=65; // page margins, row indent
@interface Waves : NSView {
    std::vector<Extrema> live,curves[4];
    std::unique_ptr<EffectiveIR> ir;
    Mapping irFor;
    double peak[2],lastSignal,pos[4],height[4],lastPoll,current,irGain;
    double envelope[2][48],phase,lastWeave;
    double low,bass,bassMean,air,level,kick,pulse[pulses];
    int span,zoomIndex;
    Ambience ambience;
    MusicBridge *bridge;
    QualityReader *quality;
    NameFinder *finder;
    Song *song,*heard; // on screen; latest, also while the window is hidden
    NSImage *cover;
    NSBitmapImageRep *card;
    NSButton *buttons[3],*edit,*back;
    NSSlider *slider;
    HeadTracker *tracker;
    NSButton *recenter;
    BOOL reduced,still,detail,charts;
    NSString *rolled; // title on screen, and since when
    double rolledAt;
    double nudge,opened; // how far opening moved the window left, and to where
    SceneView *scene;
}
@property(nonatomic,strong) NSArray<NSView*> *settings; // on the detail panel, right of the player
@property(nonatomic,readonly) HeadTracker *tracker;
@property(nonatomic,readonly) NameFinder *finder;
@property(nonatomic,strong) Stage *stage; // full screen view, set while it is open
-(void)tick;
-(void)coast;
-(void)backdrop:(NSRect)box;
-(NSString*)device;
-(Feed)feed:(double)now;
-(void)zoom:(NSSegmentedControl*)sender;
-(void)page:(id)sender;
-(void)layoutPage;
-(void)sample:(Song*)value;
-(NSArray<NSString*>*)playing;
-(std::array<int,statusBars>)bars;
@end
@interface Waves ()
-(void)drawLoad;
@end
@implementation Waves
@synthesize tracker=tracker,finder=finder;
-(BOOL)isFlipped{return YES;}
-(BOOL)mouseDownCanMoveWindow{return YES;}
-(void)symbol:(NSString*)name title:(NSString*)title index:(int)index{
    NSImage *im=[NSImage imageWithSystemSymbolName:name accessibilityDescription:title];
    buttons[index].image=[im imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPointSize:index==1?28:17 weight:NSFontWeightMedium]];
    buttons[index].toolTip=title;
    [buttons[index] setAccessibilityLabel:title];
}
-(NSButton*)plain:(NSString*)title frame:(NSRect)frame action:(SEL)action{
    NSButton *b=[NSButton buttonWithTitle:title target:self action:action];
    b.bordered=NO;b.frame=frame;b.font=face(15);b.contentTintColor=NSColor.whiteColor;
    [self addSubview:b];
    return b;
}
-(instancetype)initWithFrame:(NSRect)frame{
    if((self=[super initWithFrame:frame])){
        live.resize(800);
        bridge=[MusicBridge new];
        quality=[QualityReader new];
        finder=[NameFinder new];
        __weak Waves *me=self;
        finder.changed=^{me.needsDisplay=YES;};
        for(int j=0;j<3;j++){
            buttons[j]=[self plain:@"" frame:NSMakeRect(188+(j-1)*76,508,54,46) action:@selector(transport:)];
            buttons[j].tag=j;buttons[j].imagePosition=NSImageOnly;
        }
        [self symbol:@"backward.fill" title:@"Previous" index:0];
        [self symbol:@"play.fill" title:@"Play" index:1];
        [self symbol:@"forward.fill" title:@"Next" index:2];
        slider=[[NSSlider alloc] initWithFrame:NSMakeRect(L,475,R-L,20)];
        slider.cell=[BarCell new];
        slider.minValue=0;slider.maxValue=1;slider.target=self;slider.action=@selector(seek:);
        slider.continuous=NO;
        [slider setAccessibilityLabel:@"Playback position"];
        [self addSubview:slider];
        for(int j=0;j<3;j++)buttons[j].enabled=NO;
        slider.enabled=NO;
        edit=[self plain:@"Edit Spatial Audio Mapping & IR" frame:NSMakeRect(inset,812,R-inset,48) action:@selector(page:)];
        edit.toolTip=@"Speakers, room and impulse response details";
        back=[self plain:@"‹   Close" frame:NSMakeRect(pageW+L,35,80,34) action:@selector(page:)];
        back.font=face(19);back.alignment=NSTextAlignmentLeft;back.keyEquivalent=@"\033";
        tracker=[HeadTracker new];
        recenter=[self plain:@"Recenter" frame:NSMakeRect(pageW+R-58,409,58,24) action:@selector(recenter:)];
        recenter.font=face(13);recenter.toolTip=@"Make your current direction the front";
        scene=[[SceneView alloc] initWithFrame:NSMakeRect(pageW+L,568,R-L,340)];
        [self addSubview:scene];
        [self refreshIR];
    }
    return self;
}
-(void)recenter:(id)sender{[tracker recenter];}
// While the full screen view is open this view only does the analysis. Drawing its ribbons
// on the CPU as well would hold the full screen view back to a few frames per second.
-(void)setNeedsDisplay:(BOOL)flag{if(!flag || !self.stage)[super setNeedsDisplay:flag];}
-(void)setNeedsDisplayInRect:(NSRect)r{if(!self.stage)[super setNeedsDisplayInRect:r];}
-(void)backdrop:(NSRect)box{
    if(ambience.last<0)ambience.update(NSProcessInfo.processInfo.systemUptime,reduced);
    ambience.draw(box);
}
-(NSString*)device{return demo?@"WH-1000XM6":heard.device?:@"";}
-(Feed)feed:(double)now{
    BOOL has=song.title.length>0;
    NSArray<NSString*> *names=finder.names;
    NSString *device=style.device?self.device:@"";
    NSArray *words=!has?@[@"Auralis",demo?@"Offline test":(song.reason?:@"Loading track info…"),@"",device]:
        names?@[names[0],names[1],names[2],device]:@[song.title,song.artist?:@"",song.album?:@"",device];
    double ahead=reduced?0:std::clamp(now-lastWeave,0.,.1)*(.45+1.5*level+5.5*kick);
    return {now,kick,air,level,phase+ahead,reduced?ambience.to:ambience.current(now),envelope,pulse,cover,words,reduced,(BOOL)(has && song.playing)};
}
// The frame between two ticks, for smooth motion on the full screen.
-(void)coast{
    if(self.stage && (self.stage.window.occlusionState&NSWindowOcclusionStateVisible))
        [self.stage frame:[self feed:NSProcessInfo.processInfo.systemUptime]];
}
-(void)layoutPage{
    for(NSView *v in self.settings)v.hidden=!detail;
    scene.hidden=!detail || charts;
    back.hidden=!detail;recenter.hidden=!detail || !tracker.running;
    edit.toolTip=detail?@"Close the panel on the right":@"Speakers, room and impulse response details";
    self.needsDisplay=YES;
}
// Page units stay fixed when the window is scaled to a small screen or widened.
-(void)setFrameSize:(NSSize)size{
    [super setFrameSize:size];
    if(size.height>0)[self setBoundsSize:NSMakeSize(size.width*pageH/size.height,pageH)];
}
// The panel opens to the right of the player by widening the window.
-(void)page:(id)sender{
    detail=!detail;
    NSWindow *w=self.window;
    NSRect f=w.frame,screen=(w.screen?:NSScreen.mainScreen).visibleFrame;
    f.size.width=round(self.frame.size.height*pageW/pageH*(detail?2:1));
    if(detail){
        double x=std::max(NSMinX(screen),std::min(NSMinX(f),NSMaxX(screen)-f.size.width));
        nudge=NSMinX(f)-x;opened=f.origin.x=x;
    }else if(fabs(NSMinX(f)-opened)<1)f.origin.x+=nudge; // go back unless the user moved it
    if(detail)[self layoutPage];
    [w setFrame:f display:YES animate:!reduced && !demo];
    if(!detail)[self layoutPage];
}
-(void)sample:(Song*)value{bridge.snapshot=value;}
-(void)transport:(NSButton*)sender{
    const OSType commands[]={'Prev','PlPs','Next'};
    [bridge request:commands[sender.tag] position:0];lastPoll=0;
}
-(void)seek:(NSSlider*)sender{
    [bridge request:'setd' position:sender.doubleValue];lastPoll=0;
}
-(void)refreshIR{
    int hz=connected?(int)state.rate:44100;
    auto same=[&](const Mapping &a,const Mapping &b){
        return a.on==b.on && a.placement==b.placement && a.surface==b.surface && a.phones==b.phones && a.room==b.room && a.center==b.center && a.ear==b.ear;
    };
    if(!ir || int(ir->rate)!=hz || !same(irFor,mapping)){
        irFor=mapping;
        ir=std::make_unique<EffectiveIR>(NSBundle.mainBundle.resourcePath.fileSystemRepresentation,hz,mapping);
        for(int p=0;p<4;p++){
            auto &v=ir->path[p];
            auto it=std::max_element(v.begin(),v.end(),[](float a,float b){return fabsf(a)<fabsf(b);});
            pos[p]=(it-v.begin())*1000./hz;height[p]=fabsf(*it);
        }
        [self rebuild];
    }
    irGain=(connected && state.room?state.room->level.applied.load():state.gain.load())*ir->trim;
}
-(void)rebuild{
    unsigned length=ir->path[0].size();
    unsigned n=zoomIndex==2?std::max(length,ir->rate/50):ir->rate/(zoomIndex?10:50);
    span=round(1000.*n/ir->rate);
    for(int p=0;p<4;p++){
        curves[p].assign(760,Extrema{});
        for(unsigned i=0;i<n;i++)curves[p][i*760/n].add(0,i<length?ir->path[p][i]:0);
    }
    self.needsDisplay=YES;
}
-(void)zoom:(NSSegmentedControl*)sender{
    charts=sender.selectedSegment>0;
    if(charts)zoomIndex=(int)sender.selectedSegment-1;
    [self layoutPage];
    [self rebuild];
}
// Runs while the window is hidden too, for the title in the menu bar.
-(void)listen:(double)now visible:(BOOL)visible{
    if(!demo && (visible || connected) && now-lastPoll>(visible?.8:2)){[bridge request:0 position:0];lastPoll=now;}
    heard=bridge.snapshot;
    if(!demo)[finder follow:heard.title artist:heard.artist album:heard.album length:heard.length];
}
// @[title, artist] as shown in the window, nil unless a song is playing through Auralis.
-(NSArray<NSString*>*)playing{
    if((!connected && !demo) || !heard.playing || !heard.title.length)return nil;
    NSArray<NSString*> *names=finder.names;
    return names?@[names[0],names[1]]:@[heard.title,heard.artist?:@""];
}
// Bar heights in half points. The middle bar is the newest 90 ms of both channels. Older
// slices move outward, the left channel to the left and the right channel to the right.
-(std::array<int,statusBars>)bars{
    constexpr int middle=statusBars/2,slice=72;
    if((!connected && !demo) || reduced)return {10,18,28,18,10}; // resting shape, like the app icon
    std::array<int,statusBars> h;h.fill(4);
    if(NSProcessInfo.processInfo.systemUptime-lastSignal>.25)return h;
    auto mean=[&](int c,size_t from,size_t to){
        double sum=0;
        for(size_t j=from;j<to;j++)sum+=std::max(fabsf(live[j].hi[c]),fabsf(live[j].lo[c]));
        return sum/(to-from);
    };
    double top=0,floor_=1e9;
    for(size_t j=0;j+slice<=live.size();j+=slice)for(int c=0;c<2;c++){
        double v=mean(c,j,j+slice);
        top=std::max(top,v);floor_=std::min(floor_,v);
    }
    if(top<1e-4)return h;
    // Stretch the contrast, since mastered music has a nearly flat envelope.
    for(int k=0;k<statusBars;k++){
        size_t to=live.size()-abs(k-middle)*slice;
        double v=k<middle?mean(0,to-slice,to):k>middle?mean(1,to-slice,to):std::max(mean(0,to-slice,to),mean(1,to-slice,to));
        h[k]=4+(int)lround(24*std::clamp((v-floor_*.85)/(top-floor_*.85),0.,1.));
    }
    return h;
}
-(void)updateSong:(double)now{
    Song *s=heard;
    if(s!=song){
        if(s.art!=song.art){
            cover=s.art?[[NSImage alloc] initWithData:s.art]:nil;
            card=nil;
            ambience.set(cover,now);
            auto cell=(BarCell*)slider.cell;
            cell.left=tinted(pale(ambience.to[1],.25));cell.right=tinted(pale(ambience.to[0],.5));
        }
        if(s.playing!=song.playing)
            [self symbol:s.playing?@"pause.fill":@"play.fill" title:s.playing?@"Pause":@"Play" index:1];
        for(int j=0;j<3;j++)buttons[j].enabled=s.available;
        slider.enabled=s.available && s.length>0;
        slider.maxValue=std::max(1.,s.length);
        song=s; self.needsDisplay=YES;
    }
    if(!demo && [quality follow:song.title.length?@[song.title,song.artist,song.album,@(song.length)]:nil kind:song.kind
                 rate:song.rate bitrate:song.bitrate playing:song.playing])self.needsDisplay=YES;
    current=std::clamp(song.seconds+(song.playing?now-song.when:0.),0.,std::max(0.,song.length));
    if(fabs(slider.doubleValue-current)>.08){slider.doubleValue=current;self.needsDisplay=YES;}
}
-(void)weave:(double)now fresh:(unsigned)count{
    double dt=std::clamp(now-lastWeave,.001,.1);
    lastWeave=now;
    auto ease=[&](double &v,double goal,double up,double down){v+=(goal-v)*(1-exp(-dt/(goal>v?up:down)));};
    if(reduced){
        for(auto &side:envelope)std::fill(side,side+48,.35);
        std::fill(pulse,pulse+pulses,0);
        kick=air=phase=0;level=.3;
        return;
    }
    // Each entry spans 1.25 ms. Its midpoint, low-passed near 130 Hz, follows the
    // bass; the spread between its extremes follows the higher frequencies.
    double b=0,h=0;
    size_t n=std::min<size_t>(count,live.size());
    for(size_t i=live.size()-n;i<live.size();i++){
        auto &e=live[i];
        low+=.64*((e.hi[0]+e.lo[0]+e.hi[1]+e.lo[1])/4-low);
        b=std::max(b,fabs(low));
        h+=(e.hi[0]-e.lo[0]+e.hi[1]-e.lo[1])/4;
    }
    if(n)h/=n;
    double top=std::max({peak[0],peak[1],.03});
    ease(bass,b/top,.012,.09);
    ease(bassMean,bass,.7,.7);
    ease(air,std::min(1.,1.6*h/top),.02,.12);
    ease(level,n?std::min(1.,(b+h)/top):0,.05,.35);
    // Only a rise above the recent average counts as a beat, so sustained bass does not pin it.
    ease(kick,std::clamp((bass-bassMean*1.05)*2.6,0.,1.),.012,.13);
    // Beats leave the cover and run outward to both edges.
    static double carry=0;
    carry+=dt/.02;
    int step=std::min(pulses,(int)carry);carry-=(int)carry;
    for(int i=pulses-1;i>=step;i--)pulse[i]=pulse[i-step];
    for(int i=0;i<step;i++)pulse[i]=kick;
    for(int c=0;c<2;c++){
        double e[48],lo=1e9,hi=0;
        for(int i=0;i<48;i++){
            double sum=0;
            size_t from=i*live.size()/48,to=(i+1)*live.size()/48;
            for(size_t j=from;j<to;j++)sum+=std::max(fabsf(live[j].hi[c]),fabsf(live[j].lo[c]));
            e[i]=sum/(to-from);lo=std::min(lo,e[i]);hi=std::max(hi,e[i]);
        }
        // Stretch the contrast, since mastered music has a nearly flat envelope.
        for(int i=0;i<48;i++){
            double shape=hi>1e-5?(e[i]-lo*.85)/(hi-lo*.85):0;
            ease(envelope[c][i],.08+.92*shape*std::min(1.,1.5*hi/top),.035,.16);
        }
    }
    phase+=dt*(.45+1.5*level+5.5*kick);
}
-(void)tick{
    BOOL following=tracker.running || (demo && headYaw.load()!=0);
    if(scene.tracked!=following){scene.tracked=following;scene.needsDisplay=YES;}
    [scene refresh];
    Extrema v;
    unsigned count=0;
    double now=NSProcessInfo.processInfo.systemUptime;
    while(scope.pop(v)){live[count%live.size()]=v;count++;}
    if(count){
        std::rotate(live.begin(),live.begin()+count%live.size(),live.end());
        lastSignal=now;
    }
    BOOL staged=self.stage && (self.stage.window.occlusionState&NSWindowOcclusionStateVisible);
    BOOL visible=demo || staged || (self.window.occlusionState&NSWindowOcclusionStateVisible);
    BOOL reduce=NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion;
    if(reduce!=reduced){reduced=reduce;ambience.last=-5;}
    [self listen:now visible:visible];
    if(!visible)return;
    [self updateSong:now];
    BOOL idle=!detail || !tracker.running;
    if(recenter.hidden!=idle)recenter.hidden=idle;
    [self refreshIR];
    if(ambience.update(now,reduce))self.needsDisplay=YES;
    [self weave:now fresh:count];
    if(staged)[self.stage frame:[self feed:now]];
    if((!connected && !demo) || now-lastSignal>.25){
        if(still && !count)return;
        still=true;
        for(auto &e:live)e={{0,0},{0,0}};
    }else still=false;
    for(int c=0;c<2;c++){
        peak[c]=0;
        for(auto &e:live)peak[c]=std::max(peak[c],double(std::max(fabsf(e.lo[c]),fabsf(e.hi[c]))));
    }
    self.needsDisplay=YES;
}
-(void)drawMesh{
    // Two ribbons woven from the live L/R input. Decorative; the rows below carry the measurements.
    auto &p=ambience.to;
    constexpr int points=130;
    constexpr double origin=250.5/pageW; // center of the cover
    for(int c=0;c<2;c++){
        Tint a=pale(p[c?2:0],.38+.25*kick),b=pale(p[c?1:4],.38+.25*kick);
        double amount[points+1];
        for(int i=0;i<=points;i++){
            double x=double(i)/points,e=x*47;
            int k=std::min(46,(int)e);
            double f=e-k;f=f*f*(3-2*f);
            double env=envelope[c][k]*(1-f)+envelope[c][k+1]*f;
            double d=fabs(x-origin)/origin*22;
            int q=std::min(pulses-2,(int)d);
            double beat=pulse[q]+(pulse[q+1]-pulse[q])*std::min(1.,d-q);
            amount[i]=.12+env*(.45+.55*level)+1.9*beat;
        }
        for(int s=0;s<26;s++){
            double u=s/25.,w=1-u;
            auto path=[NSBezierPath bezierPath];
            for(int i=0;i<=points;i++){
                double x=double(i)/points;
                // Cubing sharpens the crests into isolated peaks.
                double m=sin(x*(15+c*6)+phase+c*2),n=sin(x*(23-c*6)-phase*.8+1.3*c+u*.9);
                double y=w*m*(.35+.65*m*m)*(.7+.3*sin(x*5-phase*.6))-u*n*n*n*.9+.10*sin(x*9+u*5+phase);
                y=y*amount[i]*1.25+.10*air*(.3+amount[i])*sin(x*88+u*7-phase*3.1);
                NSPoint q=NSMakePoint(x*pageW,246-192*tanh(y));
                if(i)[path lineToPoint:q];else [path moveToPoint:q];
            }
            Tint t=a*w+b*u;
            if(s%5==0){
                path.lineWidth=3.5;
                [tinted(t,.05+.22*kick) setStroke];[path stroke];
            }
            path.lineWidth=.6+.35*kick;
            [tinted(t,.50+.38*kick) setStroke];[path stroke];
        }
    }
}
-(void)section:(NSString*)title y:(double)y state:(NSString*)state lit:(BOOL)lit{
    auto &p=ambience.to;
    NSColor *a=tinted(pale(p[1],.62)),*b=tinted(pale(p[0],.62));
    for(int j=0;j<5;j++)line(L+j*3.6,y,L+4+j*3.6,y-9,a);
    text(title,inset,y,14,a,0,0,b);
    if(!state)return;
    NSRect box=NSMakeRect(R-50,y-13,50,17);
    auto path=[NSBezierPath bezierPathWithRoundedRect:box xRadius:4 yRadius:4];
    if(lit){[tinted(pale(p[1],.68),.92) setFill];[path fill];}
    else{[ink(.12) setFill];[path fill];}
    text(state,NSMidX(box),y-.5,11,lit?[NSColor colorWithSRGBRed:.10 green:.05 blue:.32 alpha:1]:ink(.85),1);
}
-(void)drawPlayer{
    auto &p=ambience.to;
    Tint cool=pale(p[1],.6),warm=pale(p[0],.6);
    [self drawMesh];
    if(!card)card=coverCard(cover);
    [card drawInRect:NSMakeRect(107-coverMargin,118-coverMargin,coverSide+2*coverMargin,coverSide+2*coverMargin)
        fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1 respectFlipped:YES hints:nil];
    wordmark(L,44.5,15,ink(1));
    BOOL has=song.title.length>0;
    NSArray<NSString*> *names=finder.names;
    NSString *artist=names?names[1]:song.artist,*album=names?names[2]:song.album;
    NSString *title=has?(names?names[0]:song.title):@"Auralis";
    double size=70;
    double natural=widthOf(title,size);
    if(natural>R-L)size=std::max(34.,floor(size*(R-L)/natural));
    [NSGraphicsContext saveGraphicsState];
    NSShadow *shadow=[NSShadow new];
    shadow.shadowColor=[NSColor colorWithWhite:0 alpha:.35];shadow.shadowBlurRadius=9;shadow.shadowOffset=NSZeroSize;
    [shadow set];
    NSUInteger cut=0;
    double now=NSProcessInfo.processInfo.systemUptime;
    if(![title isEqual:rolled]){rolled=title;rolledAt=now;}
    double t=still || reduced?0:now-rolledAt; // back at the start while nothing plays
    if(natural*36/70>R-L){ // too long for one large line: wrap once
        size=36;
        auto setter=CTTypesetterCreateWithAttributedString((__bridge CFAttributedStringRef)[[NSAttributedString alloc] initWithString:title
            attributes:@{(id)kCTFontAttributeName:face(size)}]);
        cut=CTTypesetterSuggestLineBreak(setter,0,R-L);
        CFRelease(setter);
    }
    if(cut && !reduced && widthOf([title substringFromIndex:cut],size)>R-L){ // two lines are not enough either
        cut=0;size=50;
    }
    if(cut){
        NSString *head=[[title substringToIndex:cut] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet];
        text(head,L-bearing(head,size),356,size,NSColor.whiteColor,0,R-L);
    }
    NSString *tail=[title substringFromIndex:cut];
    if(reduced)text(tail,L-bearing(tail,size),398,size,NSColor.whiteColor,0,R-L);
    else ticker(tail,L-bearing(tail,size),398,size,NSColor.whiteColor,R-L+2,t);
    [NSGraphicsContext restoreGraphicsState];
    NSString *sub=artist.length && album.length?[NSString stringWithFormat:@"%@ - %@",artist,album]:
                  artist.length?artist:album;
    if(!has)sub=demo?@"Offline test":(song.reason?:@"Loading track info…");
    if(reduced)text(sub,L,435,20,tinted(cool),0,R-L,tinted(pale(warm,.6)));
    else ticker(sub?:@"",L,435,20,tinted(cool),R-L,t,tinted(pale(warm,.6)));

    double f=slider.maxValue>0?slider.doubleValue/slider.maxValue:0;
    double half=widthOf(timeText(current),12)/2;
    text(timeText(current),std::clamp(L+(R-L)*f,L+half,R-54.),474,12,ink(.95),1);
    text(song.length>0?timeText(song.length):@"–:––",R,474,12,ink(.95),2);

    // Source quality on the left, how the output is attached on the right.
    Format q=demo && has?formatOf(@"tier: HighResolutionLossless; groupID: audio-alac-stereo-96000-24; bitDepth: 24-bit"):quality.format;
    if(q.label){
        double w=widthOf(q.label,12)+16;
        NSBezierPath *pill=[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(L,572,w,19) xRadius:4 yRadius:4];
        if(q.lossless){[tinted(warm) setFill];[pill fill];}
        else{[ink(.55) setStroke];[pill stroke];}
        text(q.label,L+w/2,586,12,q.lossless?[NSColor colorWithSRGBRed:.1 green:.07 blue:.2 alpha:1]:ink(.95),1);
        text(q.detail,L+w+8,586,13,ink(.95));
    }
    text(demo?@"Bluetooth AAC  ·  44.1 kHz":song.output,R,586,13,ink(.95),2);

    BOOL live_=connected || demo;
    [self section:demo?@"TEST SIGNAL INPUT":@"SOURCE INPUT PROCESSING" y:624 state:live_?@"ACTIVE":@"STANDBY" lit:live_];
    double scale=.95/std::max({peak[0],peak[1],.05});
    for(int c=0;c<2;c++){
        double y=655+c*27;
        text([NSString stringWithFormat:@"Channel %d",c+1],inset,y,13,tinted(warm));
        text(c?@"Right":@"Left",118,y,14,ink(1));
        trace(live,c,NSMakeRect(158,y-16,172,22),scale,tinted(c?cool:warm));
        text(levelText(peak[c]),363,y,14,ink(1),2);
        text(@"dBFS",R,y,12,tinted(cool),2);
    }
    BOOL processed=live_ && mapping.on;
    [self section:@"SPATIAL AUDIO MAPPING PROCESSING" y:722 state:!live_?@"STANDBY":processed?@"ACTIVE":@"OFF" lit:processed];
    text(@"Mapping",inset,757,13,tinted(warm));
    text(mapping.on?[NSString stringWithFormat:@"%@  ·  %@ walls",placementNames()[mapping.placement],surfaceNames()[mapping.surface]]:@"Off, original sound",
        158,757,14,ink(1),0,R-158-50);
    text(@"Level",inset,790,13,tinted(warm));
    text([NSString stringWithFormat:@"%+.1f dB",20*log10(std::max(1e-8,irGain/ir->trim))],158,790,14,ink(1));
    const bool peaks=connected && state.room && state.room->level.lowered.load()<.944f;
    text(!mapping.on?@"Original level":peaks?@"Lowered for peaks":@"Matched to source",R,790,12,tinted(cool),2);

    panel(NSMakeRect(inset,812,R-inset,48),6,.5);
    NSRect orb=NSMakeRect(82,821,30,30);
    NSBezierPath *ball=[NSBezierPath bezierPathWithOvalInRect:orb];
    auto glow=[[NSGradient alloc] initWithColors:@[tinted(pale(p[2],.55)),tinted(p[0]),tinted(p[1]*.55),tinted(p[1]*.2)]];
    double turn=phase*.7;
    [glow drawInBezierPath:ball relativeCenterPosition:NSMakePoint(.5*cos(turn),.5*sin(turn))];
}
-(void)drawDetail{
    auto &p=ambience.to;
    Tint cool=pale(p[1],.6),warm=pale(p[0],.6);
    text(@"Spatial Mapping",L-bearing(@"Spatial Mapping",44),124,44,ink(1));
    [self section:@"YOUR LISTENING ROOM" y:162 state:nil lit:NO];
    const BOOL on=mapping.on;
    auto row=[&](NSString *name,double y,BOOL used){text(name,L,y,14,tinted(warm,used?1:.55));};
    auto amount=[&](double v,double y){text(on?[NSString stringWithFormat:@"%.0f %%",v]:@"–",R,y,13,ink(on?1:.7),2);};
    row(@"Spatial Mapping",192,YES);
    row(@"Speaker Placement",224,on);
    row(@"Wall Surface",256,on);
    row(@"Room Reflections",288,on);amount(mapping.room*50,288);
    row(@"Center Speaker",320,on);amount(mapping.center*100,320);
    row(@"Headphones",352,on);
    row(@"Ear Profile",384,on);
    text(!on?@"Needs Spatial Mapping":tracker.running?tracker.status:@"Uses the camera",tracker.running?R-66:R,426,13,ink(on?1:.7),2,tracker.running?160:170);
    if(tracker.running)panel(NSMakeRect(R-58,409,58,24),6,.45);

    if(!charts){
        [self section:@"ROOM, SPEAKERS AND HEAD" y:496 state:nil lit:NO];
        text(@"What the current settings simulate",L,515,12,ink(.9));
        scene.warm=warm;scene.cool=cool;
        return;
    }
    [self section:connected?@"IMPULSE RESPONSE — ACTIVE":@"IMPULSE RESPONSE — OFFLINE" y:496 state:nil lit:NO];
    text([NSString stringWithFormat:@"%.1f kHz  /  %zu taps  ·  Incl. EQ & gain",ir->rate/1000.,ir->path[0].size()],L,515,12,ink(.9));
    NSArray *names=@[@"Left speaker → Left ear",@"Left speaker → Right ear",@"Right speaker → Left ear",@"Right speaker → Right ear"];
    NSArray *codes=@[@"LL",@"LR",@"RL",@"RR"];
    double vertical=1.;
    double maxPeak=*std::max_element(height,height+4)*irGain;
    if(maxPeak<.25)vertical=4.;
    else if(maxPeak<.5)vertical=2.;
    for(int j=0;j<4;j++){
        double y=568+j*80;
        panel(NSMakeRect(L,y,R-L,75),8,.38);
        text(codes[j],L+13,y+18,14,ink(1));
        text(names[j],L+37,y+18,12,tinted(j%2?cool:warm));
        NSString *pk=height[j]>0 && irGain>0?[NSString stringWithFormat:@"%.2f ms  /  %.1f dB",pos[j],20*log10(height[j]*irGain)]:@"—";
        text(pk,R-13,y+18,13,ink(.95),2);
        for(int k=0;k<=4;k++){
            double x=L+13+(R-L-26)*k/4;
            line(x,y+23,x,y+57,ink(.13));
            text([NSString stringWithFormat:@"%.0f",span*k/4.],x,y+69,11,ink(.85),k==0?0:k==4?2:1);
        }
        trace(curves[j],0,NSMakeRect(L+13,y+23,R-L-26,34),irGain*vertical,tinted(j%2?cool:warm));
    }
    text([NSString stringWithFormat:@"Time in ms  ·  Scale ×%.0f  ·  %@  %+.1f dB",vertical,@"Level",20*log10(std::max(1.e-8,irGain/ir->trim))],L,908,12,ink(.95));
}
-(void)drawLoad{
    if(connected && state.room){ // footer, right column
        unsigned clips=state.room->clips.load();
        text([NSString stringWithFormat:@"Max I/O %.2f ms    CLIP  %u",state.maxTicks.load()*state.room->msPerTick,clips],R,908,12,
            clips?[NSColor colorWithSRGBRed:1 green:.75 blue:.55 alpha:1]:ink(.95),2);
    }
}
-(void)drawRect:(NSRect)dirty{
    if(ambience.last<0)ambience.update(NSProcessInfo.processInfo.systemUptime,reduced);
    ambience.draw(self.bounds);
    [NSGraphicsContext saveGraphicsState];
    NSRectClip(NSMakeRect(0,0,pageW,pageH));
    [self drawPlayer];
    [NSGraphicsContext restoreGraphicsState];
    if(self.bounds.size.width>pageW+1){
        [[NSColor colorWithSRGBRed:.07 green:.05 blue:.13 alpha:.22] setFill];
        NSRectFillUsingOperation(NSMakeRect(pageW,0,pageW,pageH),NSCompositingOperationSourceOver);
        line(pageW,0,pageW,pageH,ink(.16));
        [NSGraphicsContext saveGraphicsState];
        auto move=[NSAffineTransform transform];
        [move translateXBy:pageW yBy:0];[move concat];
        [self drawDetail];
        [NSGraphicsContext restoreGraphicsState];
    }
    panel(NSMakeRect(R-118,38,118,28),14,connected?.5:.36);
    text(route,L,891,12,ink(1),0,R-L);
    text(notice,L,908,12,ink(.9),0,R-L);
    if(detail)[self drawLoad];
}
@end
