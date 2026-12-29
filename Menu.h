#include <array>
#include "Music.h"
#include "EffectiveIR.hpp"
#include "Artwork.h"
#include "Scope.hpp"
#include "Head.h"
static Scope scope;
static bool connected=false,requested=false,demo=false;
static int selected=0; // profile at launch
static NSString *route=@"Not connected";
static NSString *notice=@"Play something in Music, then connect";
static bool matching=true;
static float centerAmount=0; // percent of the shared signal from the front speaker, profile E only
static float earFit=0,frontCue=0; // percent, shape of the front speaker's cue, needs Center
static float roomAmount=0; // percent of added room
static float headShift=0; // us added to the interaural delay, profile E only
#include "Wordmark.h"
static NSColor *ink(double alpha){return [NSColor colorWithWhite:1 alpha:alpha];}
static NSColor *tinted(Tint c,double alpha=1){return [NSColor colorWithSRGBRed:c.r green:c.g blue:c.b alpha:alpha];}
// Pale version of a cover color, light enough for text and traces.
static Tint pale(Tint c,double k=.55){return c*(1-k)+Tint{1,1,1}*k;}
static NSFont *face(double size){
    return [NSFont fontWithName:@"Futura-CondensedMedium" size:size]?:
           [NSFont fontWithName:@"AvenirNextCondensed-Medium" size:size]?:[NSFont systemFontOfSize:size];
}
static double widthOf(NSString *str,double size,NSFont *(*type)(double)=face){
    return [str sizeWithAttributes:@{NSFontAttributeName:type(size)}].width;
}
// Text is placed by baseline so that Japanese fallback fonts do not shift rows.
// align: 0 left, 1 center, 2 right. A second color makes a horizontal gradient.
static void text(NSString *str,double x,double base,double size,NSColor *color,int align=0,double limit=0,NSColor *second=nil){
    if(!str.length)return;
    auto make=[&](NSString *s){
        return CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)[[NSAttributedString alloc] initWithString:s
            attributes:@{(id)kCTFontAttributeName:face(size),(id)kCTForegroundColorAttributeName:(id)color.CGColor}]);
    };
    CTLineRef line=make(str);
    double w=CTLineGetTypographicBounds(line,nullptr,nullptr,nullptr);
    if(limit>0 && w>limit){
        CTLineRef dots=make(@"…"),cut=CTLineCreateTruncatedLine(line,limit,kCTLineTruncationEnd,dots);
        CFRelease(dots);
        if(cut){CFRelease(line);line=cut;w=CTLineGetTypographicBounds(line,nullptr,nullptr,nullptr);}
    }
    x-=w*align/2;
    CGContextRef c=NSGraphicsContext.currentContext.CGContext;
    CGContextSaveGState(c);
    CGRect box=CGRectMake(x-3,base-size*1.3,w+6,size*1.8);
    if(second)CGContextBeginTransparencyLayerWithRect(c,box,nullptr);
    CGContextSetTextMatrix(c,CGAffineTransformMakeScale(1,-1));
    CGContextSetTextPosition(c,x,base);
    CTLineDraw(line,c);
    if(second){
        CGContextSetBlendMode(c,kCGBlendModeSourceIn);
        auto space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        auto g=CGGradientCreateWithColors(space,(__bridge CFArrayRef)@[(id)color.CGColor,(id)second.CGColor],nullptr);
        CGContextDrawLinearGradient(c,g,CGPointMake(x,0),CGPointMake(x+w,0),kCGGradientDrawsBeforeStartLocation|kCGGradientDrawsAfterEndLocation);
        CGGradientRelease(g);CGColorSpaceRelease(space);
        CGContextEndTransparencyLayer(c);
    }
    CGContextRestoreGState(c);
    CFRelease(line);
}
// Empty space before the first glyph, noticeable in large type.
static double bearing(NSString *str,double size,NSFont *(*type)(double)=face){
    if(!str.length)return 0;
    CTLineRef line=CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)[[NSAttributedString alloc] initWithString:str
        attributes:@{(id)kCTFontAttributeName:type(size)}]);
    double x=CTLineGetBoundsWithOptions(line,kCTLineBoundsUseGlyphPathBounds).origin.x;
    CFRelease(line);
    return std::clamp(x,0.,size*.12);
}
static void panel(NSRect box,double radius=6,double alpha=.34){
    [[NSColor colorWithSRGBRed:.07 green:.05 blue:.13 alpha:alpha] setFill];
    [[NSBezierPath bezierPathWithRoundedRect:box xRadius:radius yRadius:radius] fill];
}
static void line(double x,double y,double xx,double yy,NSColor *color){
    [color setStroke];[NSBezierPath strokeLineFromPoint:NSMakePoint(x,y) toPoint:NSMakePoint(xx,yy)];
}
static void trace(const std::vector<Extrema>& data,int ch,NSRect box,double scale,NSColor *color){
    double mid=NSMidY(box),amp=box.size.height*.49;
    line(NSMinX(box),mid,NSMaxX(box),mid,[color colorWithAlphaComponent:.55]);
    auto path=[NSBezierPath bezierPath];
    // Merge samples per half point, the finest column a Retina display can show.
    unsigned n=(unsigned)std::min<double>(data.size(),box.size.width*2);
    double last=mid;
    for(unsigned i=0;i<n;i++){
        float hi=-1e9,lo=1e9;
        for(size_t j=i*data.size()/n;j<(i+1)*data.size()/n;j++){hi=std::max(hi,data[j].hi[ch]);lo=std::min(lo,data[j].lo[ch]);}
        double x=box.origin.x+box.size.width*i/n;
        double a=mid-amp*std::clamp(hi*scale,-1.,1.);
        double b=mid-amp*std::clamp(lo*scale,-1.,1.);
        if(i){[path moveToPoint:NSMakePoint(x-box.size.width/n,last)];[path lineToPoint:NSMakePoint(x,(a+b)/2)];}
        [path moveToPoint:NSMakePoint(x,a)];[path lineToPoint:NSMakePoint(x,b)];
        last=(a+b)/2;
    }
    [color setStroke];path.lineWidth=.8;[path stroke];
}
static NSString *timeText(double seconds){
    int total=(int)std::clamp(seconds,0.,359999.);
    return [NSString stringWithFormat:@"%d:%02d",total/60,total%60];
}
static NSString *levelText(double v){return v>1e-6?[NSString stringWithFormat:@"%.1f",20*log10(v)]:@"−∞";}

// Thin progress bar. Tracking, keyboard and accessibility stay NSSlider's own.
@interface BarCell : NSSliderCell
@property(strong) NSColor *left,*right;
@end
@implementation BarCell
-(void)drawWithFrame:(NSRect)frame inView:(NSView*)view{
    double f=self.maxValue>self.minValue?(self.doubleValue-self.minValue)/(self.maxValue-self.minValue):0;
    NSRect bar=NSMakeRect(NSMinX(frame),NSMidY(frame)-2,NSWidth(frame),4);
    [[NSColor colorWithWhite:0 alpha:.34] setFill];NSRectFillUsingOperation(bar,NSCompositingOperationSourceOver);
    bar.size.width*=f;
    if(bar.size.width>0)[[[NSGradient alloc] initWithStartingColor:self.left?:ink(.6) endingColor:self.right?:ink(1)] drawInRect:bar angle:0];
    if(self.showsFirstResponder){
        [NSGraphicsContext saveGraphicsState];
        NSSetFocusRingStyle(NSFocusRingOnly);NSRectFill(NSInsetRect(NSMakeRect(NSMinX(frame),NSMidY(frame)-2,NSWidth(frame),4),-1,-1));
        [NSGraphicsContext restoreGraphicsState];
    }
}
@end

#include "Space.h"

constexpr int pulses=96; // beat history, 20 ms per slot, enough for the width of the full screen view
constexpr int statusBars=5; // menu bar glyph
#include "Stage.h"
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
    float irShift,irRoom,irCenter;
    int irEar;
    double peak[2],lastSignal,pos[4],height[4],lastPoll,current,irGain;
    double envelope[2][48],phase,lastWeave;
    double low,bass,bassMean,air,level,kick,pulse[pulses];
    int span,irMode,zoomIndex;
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
        edit.toolTip=@"Profile, level and impulse response details";
        back=[self plain:@"‹   Close" frame:NSMakeRect(pageW+L,35,80,34) action:@selector(page:)];
        back.font=face(19);back.alignment=NSTextAlignmentLeft;back.keyEquivalent=@"\033";
        tracker=[HeadTracker new];
        recenter=[self plain:@"Recenter" frame:NSMakeRect(pageW+R-58,445,58,24) action:@selector(recenter:)];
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
    edit.toolTip=detail?@"Close the panel on the right":@"Profile, level and impulse response details";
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
    if(!ir || irMode!=selected || int(ir->rate)!=hz || irShift!=headShift || irRoom!=roomAmount || irCenter!=centerAmount || irEar!=Ear::index(earFit,frontCue)){
        irMode=selected;irShift=headShift;irRoom=roomAmount;irCenter=centerAmount;irEar=Ear::index(earFit,frontCue);
        ir=std::make_unique<EffectiveIR>(NSBundle.mainBundle.resourcePath.fileSystemRepresentation,hz,irMode,irShift,irCenter/100,irEar);
        if(irMode && irRoom>0)ir->furnish(NSBundle.mainBundle.resourcePath.fileSystemRepresentation,irRoom/50);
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
    BOOL processed=live_ && selected!=0;
    [self section:@"SPATIAL AUDIO MAPPING PROCESSING" y:722 state:!live_?@"STANDBY":processed?@"ACTIVE":@"BYPASS" lit:processed];
    text(@"Profile",inset,757,13,tinted(warm));
    panel(NSMakeRect(146,738,R-146,28));
    text(@"Level",inset,790,13,tinted(warm));
    text([NSString stringWithFormat:@"%+.1f dB",20*log10(std::max(1e-8,irGain/ir->trim))],158,790,14,ink(1));
    text(matching?@"A-weighted + Preamp":@"Preamp",R,790,12,tinted(cool),2);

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
    [self section:@"PROFILE" y:162 state:nil lit:NO];
    panel(NSMakeRect(L,176,R-L,30));
    text(@"Preamp",L,238,14,tinted(warm));

    BOOL e=selected==6;
    text(@"Room",L,313,14,tinted(warm,selected?1:.55));
    text(selected?[NSString stringWithFormat:@"%.0f %%",roomAmount]:@"–",R,313,13,ink(selected?1:.7),2);
    text(@"Center",L,342,14,tinted(warm,e?1:.55));
    text(e?[NSString stringWithFormat:@"%.0f %%",centerAmount]:@"E only",R,342,13,ink(e?1:.7),2);
    BOOL shaped=e && centerAmount>0;
    NSString *needs=e?@"Needs Center":@"E only";
    text(@"Ear fit",L,371,14,tinted(warm,shaped?1:.55));
    text(shaped?[NSString stringWithFormat:@"%+.0f %%",earFit]:needs,R,371,13,ink(shaped?1:.7),2);
    text(@"Front cue",L,400,14,tinted(warm,shaped?1:.55));
    text(shaped?[NSString stringWithFormat:@"%.0f %%",frontCue]:needs,R,400,13,ink(shaped?1:.7),2);
    text(@"Head size",L,429,14,tinted(warm,e?1:.55));
    text(e?[NSString stringWithFormat:@"%+.0f %%",headShift/Focus::itd*100]:@"E only",R,429,13,ink(e?1:.7),2);

    text(!selected?@"Not in Bypass":tracker.running?tracker.status:@"Uses the camera",tracker.running?R-66:R,462,13,ink(selected?1:.7),2,175);
    if(tracker.running)panel(NSMakeRect(R-58,445,58,24),6,.45);

    if(!charts){
        [self section:@"ROOM, SPEAKERS AND HEAD" y:496 state:nil lit:NO];
        text(@"What the current settings simulate",L,515,12,ink(.9));
        scene.warm=warm;scene.cool=cool;
        return;
    }
    [self section:connected?@"IMPULSE RESPONSE — ACTIVE":@"IMPULSE RESPONSE — PRESET" y:496 state:nil lit:NO];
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
    text([NSString stringWithFormat:@"Time in ms  ·  Scale ×%.0f  ·  %@  %+.1f dB",vertical,matching?@"A-weighted + Preamp":@"Preamp",20*log10(std::max(1.e-8,irGain/ir->trim))],L,908,12,ink(.95));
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
// Menu bar glyph, heights in half points. A template image, so macOS picks the color.
static NSImage *statusGlyph(std::array<int,statusBars> h){
    NSImage *im=[NSImage imageWithSize:NSMakeSize(statusBars*3.5-1.5,16) flipped:NO drawingHandler:^BOOL(NSRect box){
        [NSColor.blackColor setFill];
        for(int k=0;k<statusBars;k++)
            [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(k*3.5,NSMidY(box)-h[k]/4.,2,h[k]/2.) xRadius:1 yRadius:1] fill];
        return YES;
    }];
    [im setTemplate:YES];
    return im;
}
// Cut to a width, so a long title does not push other menu bar items away.
static NSString *fitted(NSString *str,NSFont *font,double limit){
    auto wide=[&](NSString *t){return [t sizeWithAttributes:@{NSFontAttributeName:font}].width>limit;};
    if(!wide(str))return str;
    NSUInteger n=str.length;
    NSString *cut=@"…";
    while(n>0){
        n=[str rangeOfComposedCharacterSequenceAtIndex:n-1].location;
        cut=[[[str substringToIndex:n] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet] stringByAppendingString:@"…"];
        if(!wide(cut))break;
    }
    return cut;
}
#include "Options.h"
// Hosts the full screen view. Esc and ⌃⌘F leave it.
@interface StageWindow : NSWindow
@end
@implementation StageWindow
-(BOOL)canBecomeKeyWindow{return YES;}
-(BOOL)canBecomeMainWindow{return YES;}
-(void)cancelOperation:(id)sender{if(self.styleMask&NSWindowStyleMaskFullScreen)[self toggleFullScreen:nil];}
-(void)keyDown:(NSEvent*)event{
    if(event.keyCode==53)[self cancelOperation:nil];
    else [super keyDown:event];
}
-(BOOL)performKeyEquivalent:(NSEvent*)event{
    auto mods=event.modifierFlags&NSEventModifierFlagDeviceIndependentFlagsMask;
    if((mods&(NSEventModifierFlagCommand|NSEventModifierFlagControl))==(NSEventModifierFlagCommand|NSEventModifierFlagControl) &&
       [event.charactersIgnoringModifiers.lowercaseString isEqualToString:@"f"]){[self cancelOperation:nil];return YES;}
    return [super performKeyEquivalent:event];
}
@end
@interface Monitor : NSObject <NSApplicationDelegate,NSWindowDelegate> {
    NSPoint pointer;
    double pointed; // when the pointer last moved
    id awake;       // keeps the display on
    double due;     // next frame of the full screen view
    double moved;   // last move, for the settings button
    BOOL waiting;   // the window was open and comes back afterwards
    std::array<int,statusBars> drawn;
    double refreshed;
    NSString *shownTip;
}
@property(nonatomic,strong) NSStatusItem *item;
@property(nonatomic,strong) NSWindow *window;
@property(nonatomic,strong) StageWindow *theater;
@property(nonatomic,strong) Waves *view;
@property(nonatomic,strong) OptionsPanel *options;
@property(nonatomic,strong) NSButton *titles; // English titles, also in the visualizer's settings
@property(nonatomic,strong) NSButton *gear; // over the visualizer while the pointer moves
@property(nonatomic,strong) NSPopUpButton *profiles,*panelProfiles; // same choice, player and panel
@property(nonatomic,strong) NSSegmentedControl *gain;
@property(nonatomic,strong) NSSlider *head;
@property(nonatomic,strong) NSButton *track;
@property(nonatomic,strong) NSSlider *roomy,*voice,*fit,*cue;
@property(nonatomic) BOOL resume; // Bypass paused head tracking
@property(nonatomic,strong) NSButton *connect;
@end
static Monitor *controls;
@implementation Monitor
-(void)show:(id)sender {
    if(self.theater){waiting=YES;[self.theater cancelOperation:nil];return;} // comes back once it has closed
    [NSApp activateIgnoringOtherApps:YES];
    [self.window makeKeyAndOrderFront:nil];
}
-(void)full:(id)sender{
    if(self.theater){[self.theater cancelOperation:nil];return;}
    NSScreen *screen=(self.window.visible?self.window.screen:nil)?:NSScreen.mainScreen;
    Stage *stage=[[Stage alloc] initWithFrame:NSMakeRect(0,0,screen.frame.size.width,screen.frame.size.height)];
    if(!stage){NSBeep();return;}
    self.theater=[[StageWindow alloc] initWithContentRect:screen.frame
        styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskResizable|NSWindowStyleMaskClosable|NSWindowStyleMaskFullSizeContentView
        backing:NSBackingStoreBuffered defer:NO];
    self.theater.title=@"Auralis";
    self.theater.titleVisibility=NSWindowTitleHidden;
    self.theater.titlebarAppearsTransparent=YES;
    self.theater.releasedWhenClosed=NO;
    self.theater.appearance=self.window.appearance;
    self.theater.collectionBehavior=NSWindowCollectionBehaviorFullScreenPrimary;
    self.theater.delegate=self;
    NSView *both=[[NSView alloc] initWithFrame:stage.frame];
    both.wantsLayer=YES;
    stage.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;
    self.gear=[NSButton buttonWithImage:[[NSImage imageWithSystemSymbolName:@"gearshape.fill" accessibilityDescription:@"Visualizer Settings"]
        imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPointSize:18 weight:NSFontWeightMedium]] target:self action:@selector(adjust:)];
    self.gear.bordered=NO;self.gear.contentTintColor=NSColor.whiteColor;self.gear.toolTip=@"Visualizer Settings (⌘,)";
    self.gear.frame=NSMakeRect(stage.frame.size.width-64,24,40,40);
    self.gear.autoresizingMask=NSViewMinXMargin|NSViewMaxYMargin;
    self.gear.wantsLayer=YES;self.gear.layer.backgroundColor=CGColorCreateSRGB(.07,.05,.13,.5);self.gear.layer.cornerRadius=20;
    [both addSubview:stage];[both addSubview:self.gear];
    self.theater.contentView=both;
    [self.theater setFrame:screen.frame display:NO];
    self.view.stage=stage;
    waiting=self.window.visible;
    [NSApp activateIgnoringOtherApps:YES];
    [self.theater makeKeyAndOrderFront:nil];
    [self.theater makeFirstResponder:stage];
    [self.theater toggleFullScreen:nil];
}
-(void)leave{
    if(!self.theater)return;
    self.view.stage=nil;
    self.theater.delegate=nil;
    [self.theater orderOut:nil];
    self.theater=nil;self.gear=nil;
    [self.options close];
    [self keepAwake:NO];
    self.view.needsDisplay=YES;
    if(waiting)[self show:nil];
}
-(void)windowDidEnterFullScreen:(NSNotification*)note{
    [self.window orderOut:nil];
    [NSApp activateIgnoringOtherApps:YES];
    [self.theater makeKeyAndOrderFront:nil]; // so that Esc arrives here
    [self.theater makeFirstResponder:self.view.stage];
}
-(void)adjust:(id)sender{ // settings, over the visualizer if it is open
    if(self.options.visible){[self.options close];return;}
    if(!self.options){
        self.options=[[OptionsPanel alloc] initWithContentRect:NSMakeRect(0,0,optionsW,optionsH)
            styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskFullSizeContentView
            backing:NSBackingStoreBuffered defer:NO];
        self.options.title=@"Visualizer Settings";
        self.options.titleVisibility=NSWindowTitleHidden;self.options.titlebarAppearsTransparent=YES;
        self.options.releasedWhenClosed=NO;self.options.hidesOnDeactivate=NO;
        self.options.appearance=self.window.appearance;
        self.options.movableByWindowBackground=YES;
        self.options.level=NSFloatingWindowLevel;
        self.options.collectionBehavior=NSWindowCollectionBehaviorFullScreenAuxiliary|NSWindowCollectionBehaviorMoveToActiveSpace;
        OptionsView *v=[[OptionsView alloc] initWithFrame:NSMakeRect(0,0,optionsW,optionsH)];
        v.source=self.view;
        v.english.target=self;v.english.action=@selector(translate:);
        v.english.state=self.titles.state;v.english.toolTip=self.titles.toolTip;
        self.options.contentView=v;
    }
    ((OptionsView*)self.options.contentView).device=self.view.device;
    self.options.contentView.needsDisplay=YES;
    NSRect in=self.theater?self.theater.frame:self.window.visible?self.window.frame:NSScreen.mainScreen.visibleFrame;
    [self.options setFrameOrigin:NSMakePoint(NSMidX(in)-optionsW/2,NSMidY(in)-optionsH/2)];
    [NSApp activateIgnoringOtherApps:YES];
    [self.options makeKeyAndOrderFront:nil];
}
-(void)windowDidExitFullScreen:(NSNotification*)note{[self leave];}
-(void)windowDidFailToEnterFullScreen:(NSWindow*)window{[self leave];}
-(void)windowWillClose:(NSNotification*)note{[self leave];}
-(void)keepAwake:(BOOL)on{
    if(on==(awake!=nil))return;
    if(on)awake=[NSProcessInfo.processInfo beginActivityWithOptions:NSActivityIdleDisplaySleepDisabled|NSActivityUserInitiatedAllowingIdleSystemSleep reason:@"Full screen view"];
    else{[NSProcessInfo.processInfo endActivity:awake];awake=nil;}
}
-(void)attend{ // while the full screen view is open
    if(!self.theater)return;
    double now=NSProcessInfo.processInfo.systemUptime;
    NSPoint p=NSEvent.mouseLocation;
    if(!NSEqualPoints(p,pointer)){pointer=p;pointed=moved=now;}
    else if(pointed>0 && now-pointed>2 && self.theater.keyWindow && NSPointInRect(p,self.theater.frame)){[NSCursor setHiddenUntilMouseMoves:YES];pointed=0;}
    CGFloat seen=now-moved<2.2 || self.options.visible?1:0;
    if(self.gear.alphaValue!=seen)self.gear.alphaValue=seen;
    if(self.gear.hidden!=(seen==0))self.gear.hidden=seen==0;
    if(self.options.visible){
        OptionsView *v=(OptionsView*)self.options.contentView;
        if(![v.device isEqual:self.view.device]){v.device=self.view.device;v.needsDisplay=YES;}
    }
    [self keepAwake:(self.theater.occlusionState&NSWindowOcclusionStateVisible) && [self.view feed:now].playing];
}
-(BOOL)applicationShouldHandleReopen:(NSApplication*)app hasVisibleWindows:(BOOL)visible{
    [self show:nil];return YES;
}
-(void)toggle:(id)sender{
    requested=!requested;
    self.connect.title=requested?@"Disconnect":@"Connect to Music";
}
-(void)matching:(NSButton*)button{
    matching=button.state==NSControlStateValueOn;
    if(state.room)state.room->level.enabled=matching;
    self.view.needsDisplay=YES;
}
-(void)track:(NSButton*)button{
    if(button.state==NSControlStateValueOn)[self.view.tracker start];
    else [self.view.tracker stop];
    self.view.needsDisplay=YES;
}
-(void)translate:(NSButton*)button{
    self.view.finder.enabled=button.state==NSControlStateValueOn;
    [NSUserDefaults.standardUserDefaults setBool:self.view.finder.enabled forKey:@"englishTitles"];
    self.titles.state=((OptionsView*)self.options.contentView).english.state=button.state;
    self.view.needsDisplay=YES;
}
-(void)front:(NSSlider*)slider{
    centerAmount=round(slider.doubleValue);
    if(state.room)state.room->middle=centerAmount/100;
    if(!demo)[NSUserDefaults.standardUserDefaults setDouble:centerAmount forKey:@"center"];
    self.fit.enabled=self.cue.enabled=selected==6 && centerAmount>0;
    self.view.needsDisplay=YES;
}
-(void)adapt:(NSSlider*)slider{
    double step=slider==self.fit?1:10; // the filters exist in these steps
    double v=step*round(slider.doubleValue/step);
    slider.doubleValue=v;
    (slider==self.fit?earFit:frontCue)=v;
    if(state.room)state.room->ear.choice=Ear::index(earFit,frontCue);
    if(!demo)[NSUserDefaults.standardUserDefaults setDouble:v forKey:slider==self.fit?@"earFit":@"frontCue"];
    self.view.needsDisplay=YES;
}
-(void)furnish:(NSSlider*)slider{
    roomAmount=round(slider.doubleValue);
    if(state.room)state.room->ambience=roomAmount/50;
    if(!demo)[NSUserDefaults.standardUserDefaults setDouble:roomAmount forKey:@"room"];
    self.view.needsDisplay=YES;
}
-(void)resize:(NSSlider*)slider{
    double v=slider.doubleValue;
    if(fabs(v)<1)slider.doubleValue=v=0;
    headShift=round(v)/100*Focus::itd;
    if(state.room)state.room->focus.shift=headShift;
    if(!demo)[NSUserDefaults.standardUserDefaults setDouble:round(v) forKey:@"headSize"];
    self.view.needsDisplay=YES;
}
-(void)choose:(id)sender {
    self.view.needsDisplay=YES;
    int k=[sender isKindOfClass:NSMenuItem.class]?(int)[sender tag]:
          sender==self.gain?Calypso::modes+(int)self.gain.selectedSegment:(int)(sender==self.panelProfiles?self.panelProfiles:self.profiles).indexOfSelectedItem;
    if(k==Calypso::modes+3){done=1;requested=false;return;}
    if(k<Calypso::modes){
        selected=k;
        [self.profiles selectItemAtIndex:k];[self.panelProfiles selectItemAtIndex:k];
        self.head.enabled=k==6;
        self.track.enabled=self.roomy.enabled=k!=0;
        self.voice.enabled=k==6;
        self.fit.enabled=self.cue.enabled=k==6 && centerAmount>0;
        if(!k && self.view.tracker.running){ // do not leave the camera on for nothing
            self.track.state=NSControlStateValueOff;[self.view.tracker stop];
            self.resume=YES;
        }else if(k && self.resume){
            self.resume=NO;
            self.track.state=NSControlStateValueOn;[self.view.tracker start];
        }
        if(state.room)state.room->selection=k;
    }else{
        self.gain.selectedSegment=k-Calypso::modes;
        const float g[]={.25f,.5f,1.f};
        state.gain=g[k-Calypso::modes];
    }
    for(NSMenuItem *entry in self.item.menu.itemArray)
        if(entry.action==@selector(choose:))
            entry.state=(entry.tag==selected || entry.tag==Calypso::modes+self.gain.selectedSegment);
}
-(void)install{
    [NSApplication sharedApplication];
    NSApp.delegate=self;
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    [NSApp finishLaunching];
    self.item=[NSStatusBar.systemStatusBar statusItemWithLength:NSVariableStatusItemLength];
    self.item.button.font=[NSFont menuBarFontOfSize:0];
    self.item.button.accessibilityLabel=@"Auralis";
    NSMenu *menu=[NSMenu new];
    [menu addItemWithTitle:@"Show Window" action:@selector(show:) keyEquivalent:@""].target=self;
    NSMenuItem *wide=[menu addItemWithTitle:@"Full Screen Visualizer" action:@selector(full:) keyEquivalent:@"f"];
    wide.keyEquivalentModifierMask=NSEventModifierFlagCommand|NSEventModifierFlagControl;wide.target=self;
    NSMenuItem *adjust=[menu addItemWithTitle:@"Visualizer Settings…" action:@selector(adjust:) keyEquivalent:@","];
    adjust.target=self;
    [menu addItem:NSMenuItem.separatorItem];
    NSArray *names=@[@"Bypass",@"8030A (No EQ)",@"A   XM6 Reference",@"B   Warmer Bass, Softer Treble",
                     @"C   More Reflections (from B)",@"D   Extended Bass (from B)",@"E   Centered & Clearer (from D)"];
    int k=0;
    for(NSString *name in [names arrayByAddingObjectsFromArray:@[@"−12 dB",@"−6 dB",@"0 dB",@"Quit Auralis"]]){
        if(k==Calypso::modes || k==Calypso::modes+3)[menu addItem:NSMenuItem.separatorItem];
        NSMenuItem *entry=[menu addItemWithTitle:name action:@selector(choose:) keyEquivalent:@""];
        entry.tag=k++;entry.target=self;
    }
    self.item.menu=menu;
    self.window=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,pageW,pageH)
        styleMask:NSWindowStyleMaskFullSizeContentView|NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable
        backing:NSBackingStoreBuffered defer:NO];
    self.window.title=@"Auralis";
    self.window.titleVisibility=NSWindowTitleHidden;
    self.window.titlebarAppearsTransparent=YES;
    self.window.releasedWhenClosed=NO;
    self.window.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    self.view=[[Waves alloc] initWithFrame:NSMakeRect(0,0,pageW,pageH)];
    self.window.contentView=self.view;
    auto popup=[&](NSRect frame){
        NSPopUpButton *b=[[NSPopUpButton alloc] initWithFrame:frame pullsDown:NO];
        b.bordered=NO;b.font=face(14);
        [b setAccessibilityLabel:@"Profile"];
        [b addItemsWithTitles:names];
        b.target=self;b.action=@selector(choose:);
        return b;
    };
    self.profiles=popup(NSMakeRect(150,737,R-156,30));
    self.panelProfiles=popup(NSMakeRect(L+6,176,R-L-12,30));
    self.gain=[NSSegmentedControl segmentedControlWithLabels:@[@"−12 dB",@"−6 dB",@"0 dB"] trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(choose:)];
    self.gain.frame=NSMakeRect(R-222,218,222,30);
    [self.gain setAccessibilityLabel:@"Preamp"];
    self.gain.selectedSegment=2;
    self.connect=[NSButton buttonWithTitle:@"Connect to Music" target:self action:@selector(toggle:)];
    self.connect.frame=NSMakeRect(R-118,38,118,28);
    self.connect.bordered=NO;self.connect.font=face(13);self.connect.contentTintColor=NSColor.whiteColor;
    NSButton *expand=[NSButton buttonWithTitle:@"" target:self action:@selector(full:)];
    expand.image=[[NSImage imageWithSystemSymbolName:@"arrow.up.left.and.arrow.down.right" accessibilityDescription:@"Full Screen Visualizer"]
        imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPointSize:13 weight:NSFontWeightMedium]];
    expand.frame=NSMakeRect(R-118-38,38,28,28);expand.imagePosition=NSImageOnly;
    expand.bordered=NO;expand.contentTintColor=NSColor.whiteColor;
    expand.toolTip=@"Full Screen Visualizer (⌃⌘F)";[expand setAccessibilityLabel:@"Full Screen Visualizer"];
    expand.keyEquivalent=@"f";expand.keyEquivalentModifierMask=NSEventModifierFlagCommand|NSEventModifierFlagControl;
    [self.view addSubview:expand];
    NSSegmentedControl *zoom=[NSSegmentedControl segmentedControlWithLabels:@[@"Room 3D",@"20 ms",@"100 ms",@"Full"] trackingMode:NSSegmentSwitchTrackingSelectOne target:self.view action:@selector(zoom:)];
    zoom.frame=NSMakeRect(L,526,R-L,30);zoom.selectedSegment=0;
    [zoom setAccessibilityLabel:@"Room view or impulse response range"];
    NSButton *match=[NSButton checkboxWithTitle:@"A-weighted level matching" target:self action:@selector(matching:)];
    match.frame=NSMakeRect(L,258,200,26);match.font=face(14);match.state=NSControlStateValueOn;
    NSButton *titles=self.titles=[NSButton checkboxWithTitle:@"English titles" target:self action:@selector(translate:)];
    titles.frame=NSMakeRect(R-104,258,104,26);titles.font=face(14);
    titles.frame=NSMakeRect(R-ceil(titles.fittingSize.width),258,ceil(titles.fittingSize.width),26);
    titles.toolTip=@"Shows Japanese songs under their English catalog names. Sends the title and artist to Apple.";
    if(!demo){
        [NSUserDefaults.standardUserDefaults registerDefaults:@{@"englishTitles":@YES}];
        self.view.finder.enabled=[NSUserDefaults.standardUserDefaults boolForKey:@"englishTitles"];
    }
    titles.state=demo || self.view.finder.enabled?NSControlStateValueOn:NSControlStateValueOff;
    self.head=[NSSlider sliderWithValue:0 minValue:-20 maxValue:20 target:self action:@selector(resize:)];
    self.head.frame=NSMakeRect(108,412,R-108-64,24);
    self.head.trackFillColor=[NSColor colorWithSRGBRed:.62 green:.56 blue:.82 alpha:1];
    self.head.toolTip=@"Scales the time difference between the ears. Pick the setting where voices sit in front and sides feel natural.";
    [self.head setAccessibilityLabel:@"Head size"];
    self.roomy=[NSSlider sliderWithValue:0 minValue:0 maxValue:100 target:self action:@selector(furnish:)];
    self.roomy.frame=NSMakeRect(108,296,R-108-64,24);
    self.roomy.trackFillColor=self.head.trackFillColor;
    self.roomy.toolTip=@"Adds wall reflections and reverberation to move the sound out of your head. Start near 50 %.";
    [self.roomy setAccessibilityLabel:@"Room"];
    self.voice=[NSSlider sliderWithValue:0 minValue:0 maxValue:100 target:self action:@selector(front:)];
    self.voice.frame=NSMakeRect(108,325,R-108-64,24);
    self.voice.trackFillColor=self.head.trackFillColor;
    self.voice.toolTip=@"Plays vocals and other centered sounds from a measured speaker straight ahead. Start near 70 %.";
    [self.voice setAccessibilityLabel:@"Center"];
    self.fit=[NSSlider sliderWithValue:0 minValue:-20 maxValue:20 target:self action:@selector(adapt:)];
    self.fit.frame=NSMakeRect(108,354,R-108-64,24);
    self.fit.toolTip=@"Matches the front cue to your ears. Move slowly and stop where the voice jumps forward.";
    [self.fit setAccessibilityLabel:@"Ear fit"];
    self.cue=[NSSlider sliderWithValue:0 minValue:0 maxValue:100 target:self action:@selector(adapt:)];
    self.cue.frame=NSMakeRect(108,383,R-108-64,24);
    self.cue.toolTip=@"Exaggerates what tells your ears that a sound is in front.";
    [self.cue setAccessibilityLabel:@"Front cue"];
    self.fit.trackFillColor=self.cue.trackFillColor=self.head.trackFillColor;
    self.track=[NSButton checkboxWithTitle:@"Head tracking" target:self action:@selector(track:)];
    self.track.frame=NSMakeRect(L,444,112,26);self.track.font=face(14);
    self.track.toolTip=@"Keeps the speakers in place while you turn your head. Video is analyzed on this Mac and never saved.";
    if(!demo){
        style.load();
        self.roomy.doubleValue=roomAmount=[NSUserDefaults.standardUserDefaults doubleForKey:@"room"];
        self.voice.doubleValue=centerAmount=[NSUserDefaults.standardUserDefaults doubleForKey:@"center"];
        self.fit.doubleValue=earFit=[NSUserDefaults.standardUserDefaults doubleForKey:@"earFit"];
        self.cue.doubleValue=frontCue=[NSUserDefaults.standardUserDefaults doubleForKey:@"frontCue"];
        self.head.doubleValue=[NSUserDefaults.standardUserDefaults doubleForKey:@"headSize"];
        headShift=self.head.doubleValue/100*Focus::itd;
    }
    self.view.settings=@[self.panelProfiles,self.gain,zoom,match,self.head,self.track,self.roomy,self.voice,self.fit,self.cue,titles];
    for(NSView *v in self.view.settings)[v setFrameOrigin:NSMakePoint(v.frame.origin.x+pageW,v.frame.origin.y)];
    for(NSView *v in [self.view.settings arrayByAddingObjectsFromArray:@[self.profiles,self.connect]])[self.view addSubview:v];
    self.gain.font=zoom.font=face(13);
    self.gain.selectedSegmentBezelColor=zoom.selectedSegmentBezelColor=[NSColor colorWithSRGBRed:.42 green:.36 blue:.62 alpha:1];
    [self.view layoutPage];
    [self.profiles selectItemAtIndex:selected];[self choose:self.profiles];[self choose:self.gain];
    CGFloat available=NSScreen.mainScreen.visibleFrame.size.height-40;
    if(available<pageH){
        CGFloat scale=available/pageH;
        [self.window setContentSize:NSMakeSize(pageW*scale,pageH*scale)];
    }
    [self.window center];
    if(!demo)[self show:nil]; // previews stay off screen and never take the keyboard

}
-(void)updateStatus{ // 10 times a second, touching the menu bar only on a change
    double now=NSProcessInfo.processInfo.systemUptime;
    if(now-refreshed<.1)return;
    refreshed=now;
    NSStatusBarButton *b=self.item.button;
    auto h=[self.view bars];
    if(!b.image || h!=drawn){drawn=h;b.image=statusGlyph(h);}
    BOOL off=!connected && !demo;
    if(b.appearsDisabled!=off)b.appearsDisabled=off;
    NSArray<NSString*> *song=[self.view playing];
    NSString *tip=song?(song[1].length?[NSString stringWithFormat:@"%@ - %@",song[0],song[1]]:song[0]):
                  off?@"Auralis: not connected":@"Auralis";
    if([tip isEqual:shownTip])return;
    shownTip=tip;
    b.toolTip=tip;
    b.accessibilityLabel=song?[@"Auralis, " stringByAppendingString:tip]:tip;
    b.title=song?[@" " stringByAppendingString:fitted(song[0],b.font,150)]:@"";
    b.imagePosition=song?NSImageLeading:NSImageOnly;
}
-(void)pump{@autoreleasepool{
    NSDate *until=[NSDate dateWithTimeIntervalSinceNow:1./30];
    BOOL halfway=self.theater!=nil;
    // Fixed deadlines at 60 fps, so the time spent drawing does not add up.
    auto next=[&]{
        double now=NSProcessInfo.processInfo.systemUptime;
        due=std::max(due+1./60,now-1./60);
        return [NSDate dateWithTimeIntervalSinceNow:std::max(.001,due-now)];
    };
    if(halfway)until=next();
    while(!done && until.timeIntervalSinceNow>0){
        NSEvent *event=[NSApp nextEventMatchingMask:NSEventMaskAny untilDate:until inMode:NSDefaultRunLoopMode dequeue:YES];
        if(event){
            if(event.type==NSEventTypeKeyDown && (event.modifierFlags&NSEventModifierFlagCommand) &&
               [event.charactersIgnoringModifiers isEqualToString:@"q"]){done=1;break;}
            if(event.type==NSEventTypeKeyDown && (event.modifierFlags&NSEventModifierFlagCommand) &&
               [event.charactersIgnoringModifiers isEqualToString:@","]){[self adjust:nil];continue;}
            [NSApp sendEvent:event];
        }
        if(halfway && until.timeIntervalSinceNow<=0){ // one extra frame between two ticks
            halfway=NO;[self.view coast];
            until=next();
        }
    }
    [self attend];
    [self.view tick];[self updateStatus];[NSApp updateWindows];
}}
@end
