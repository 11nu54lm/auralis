// Feature overview in the app's own look. Usage: intro out.png [cover image for the colors]
#define main auralis_main
#include "../Auralis.mm"
#undef main
static Tint warm,cool;
static NSColor *W(double a=1){return tinted(warm,a);}
static NSColor *K(double a=1){return tinted(cool,a);}
static void heading(NSString *s,double y,Palette &p){
    NSColor *a=tinted(pale(p[1],.62)),*b=tinted(pale(p[0],.62));
    for(int j=0;j<5;j++)line(L+j*3.6,y,L+4+j*3.6,y-9,a);
    text(s,inset,y,14,a,0,0,b);
}
static void symbol(NSString *name,NSRect box,double size,NSColor *color){
    auto c=[[NSImageSymbolConfiguration configurationWithPointSize:size weight:NSFontWeightMedium]
        configurationByApplyingConfiguration:[NSImageSymbolConfiguration configurationWithPaletteColors:@[color]]];
    NSImage *m=[[NSImage imageWithSystemSymbolName:name accessibilityDescription:nil] imageWithSymbolConfiguration:c];
    NSSize s=m.size;
    [m drawInRect:NSMakeRect(NSMidX(box)-s.width/2,NSMidY(box)-s.height/2,s.width,s.height) fromRect:NSZeroRect
        operation:NSCompositingOperationSourceOver fraction:1 respectFlipped:YES hints:nil];
}
static void stroke(std::vector<NSPoint> v,NSColor *c,double w=1,bool dash=false,bool closed=false){
    auto p=[NSBezierPath bezierPath];
    for(size_t i=0;i<v.size();i++)i?[p lineToPoint:v[i]]:[p moveToPoint:v[i]];
    if(closed)[p closePath];
    const CGFloat gap[]={3,3};
    if(dash)[p setLineDash:gap count:2 phase:0];
    p.lineWidth=w;p.lineJoinStyle=NSLineJoinStyleRound;if(!dash)p.lineCapStyle=NSLineCapStyleRound;
    [c setStroke];[p stroke];
}
static void arrow(NSPoint a,NSPoint b,NSColor *c,double w=1.3,double h=4.5){
    stroke({a,b},c,w);
    double t=atan2(b.y-a.y,b.x-a.x);
    stroke({{b.x-h*cos(t-.55),b.y-h*sin(t-.55)},b,{b.x-h*cos(t+.55),b.y-h*sin(t+.55)}},c,w);
}
static void ring(double x,double y,double r,NSColor *c,double w=1,NSColor *fill=nil){
    auto p=[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x-r,y-r,2*r,2*r)];
    if(fill){[fill setFill];[p fill];}
    p.lineWidth=w;[c setStroke];[p stroke];
}
// Head from above: circle, ears and nose, turned by degrees (positive to the left).
static void topHead(double x,double y,double r,double degrees,NSColor *c){
    double a=degrees*M_PI/180;
    auto at=[&](double s,double f){return NSMakePoint(x+s*cos(a)-f*sin(a),y-s*sin(a)-f*cos(a));};
    ring(x,y,r,c,1.2,ink(.12));
    stroke({at(-r*.28,r*.96),at(0,r*1.38),at(r*.28,r*.96)},c,1.2);
    for(int e:{-1,1})stroke({at(e*r*1.0,r*.28),at(e*r*1.22,r*.15),at(e*r*1.22,-r*.15),at(e*r*1.0,-r*.28)},c,1.2);
}
// Speaker from above, facing (tx,ty).
static void topSpeaker(double x,double y,double tx,double ty,NSColor *c,double k=1){
    double a=atan2(ty-y,tx-x),u=cos(a),v=sin(a),w=5.5*k,d=7*k;
    auto at=[&](double f,double s){return NSMakePoint(x+f*u-s*v,y+f*v+s*u);};
    stroke({at(0,-w),at(0,w),at(-d,w),at(-d,-w)},c,1.2,false,true);
    stroke({at(0,-w*.6),at(2.5*k,0),at(0,w*.6)},c,1);
}
@interface SceneView (Intro)
-(void)intro;
@end
@implementation SceneView (Intro)
-(void)intro{
    NSRect box=self.bounds;
    panel(box,8,.38);
    [self fit:NSMakeRect(14,22,box.size.width-28,box.size.height-50)];
    [self room];
    [self speaker:0 name:@"C" strength:1];
    [self speaker:30 name:@"L" strength:1];
    [self speaker:-30 name:@"R" strength:1];
    [self head];
}
@end
static void ribbons(Palette &p){
    for(int c=0;c<2;c++){
        Tint a=pale(p[c?2:0],.42),b=pale(p[c?1:4],.42);
        for(int s=0;s<26;s++){
            double u=s/25.,w=1-u;
            auto path=[NSBezierPath bezierPath];
            for(int i=0;i<=260;i++){
                double x=i/260.,env=.10+1.05*exp(-pow((x-.97)/.27,2))+.35*exp(-pow((x+.02)/.10,2));
                double m=sin(x*(15+c*6)+2.2+c*2),n=sin(x*(23-c*6)-1.7+1.3*c+u*.9);
                double y=(w*m*(.35+.65*m*m)*(.7+.3*sin(x*5-1.2))-u*n*n*n*.9+.10*sin(x*9+u*5+2))*env;
                NSPoint q=NSMakePoint(x*pageW,132-96*tanh(y));
                i?[path lineToPoint:q]:[path moveToPoint:q];
            }
            path.lineWidth=.65;[tinted(a*w+b*u,.6) setStroke];[path stroke];
        }
    }
}
static void draw(Palette &p){
    // The ribbons fade out before they reach the headline.
    CGContextRef g=NSGraphicsContext.currentContext.CGContext;
    CGContextSaveGState(g);
    CGContextBeginTransparencyLayerWithRect(g,CGRectMake(0,0,pageW,230),nullptr);
    ribbons(p);
    CGContextSetBlendMode(g,kCGBlendModeDestinationIn);
    auto space=CGColorSpaceCreateDeviceRGB();
    const CGFloat mask[]={0,0,0,0, 0,0,0,1};
    auto fade=CGGradientCreateWithColorComponents(space,mask,nullptr,2);
    CGContextDrawLinearGradient(g,fade,CGPointMake(272,0),CGPointMake(375,0),kCGGradientDrawsBeforeStartLocation|kCGGradientDrawsAfterEndLocation);
    CGGradientRelease(fade);CGColorSpaceRelease(space);
    CGContextEndTransparencyLayer(g);CGContextRestoreGState(g);
    wordmark(L,44.5,15,ink(1));
    panel(NSMakeRect(R-118,38,118,28),14,.42);
    text(@"macOS  ·  WH-1000XM6",R-59,56.5,13,ink(1),1);
    text(@"Virtual speakers",L-bearing(@"Virtual speakers",48),122,48,ink(1));
    text(@"for your headphones",L-bearing(@"for your headphones",48),173,48,ink(1));
    text(@"Plays Apple Music through speakers in front of you",L,199,15,W(),0,R-L,K());

    heading(@"HOW IT WORKS",234,p);
    // Two channels, four measured paths, two ears.
    NSRect f=NSMakeRect(L,246,R-L,86);
    panel(f,8,.38);
    double y=280,cx=NSMidX(f);
    symbol(@"music.note",NSMakeRect(L+20,y-18,44,36),25,ink(1));
    text(@"Music",L+42,320,13,ink(1),1);
    symbol(@"headphones",NSMakeRect(R-64,y-18,44,36),27,ink(1));
    text(@"Your ears",R-42,320,13,ink(1),1);
    for(int i:{-1,1}){
        NSColor *c=i<0?W():K();
        arrow({L+72,y+i*13.},{cx-64,y+i*13.},c);
        text(i<0?@"L":@"R",L+88,y+i*13.-(i<0?4:-12),11,c,1);
        topSpeaker(cx-46,y+i*13.,cx,y+i*13.,c);
        for(int j:{-1,1})stroke({{cx-39,y+i*13.},{cx+39,y+j*13.}},c,i==j?1.4:1,i!=j);
        ring(cx+44,y+i*13.,4,ink(.95),1.2,ink(.25));
        arrow({cx+54,y+i*13.},{R-72,y+i*13.},ink(.95));
    }
    text(@"Speaker, room and head responses",cx,320,13,W(),1);

    heading(@"THE SPACE YOU HEAR",362,p);
    NSRect box=NSMakeRect(L,374,R-L,206);
    SceneView *scene=[[SceneView alloc] initWithFrame:NSMakeRect(0,0,box.size.width,box.size.height)];
    scene.warm=warm;scene.cool=cool;scene.tracked=YES;
    [NSGraphicsContext saveGraphicsState];
    auto move=[NSAffineTransform transform];[move translateXBy:NSMinX(box) yBy:NSMinY(box)];[move concat];
    [scene intro];
    [NSGraphicsContext restoreGraphicsState];
    text(@"Three speakers, 2 m away",L+13,568,12,ink(.95));
    text(@"Head  22° left",L+13,394,13,[NSColor colorWithSRGBRed:.55 green:1 blue:.8 alpha:1]);
    text(@"Room 40 %",R-13,394,13,K(),2);
    text(@"Live 3D view",R-13,568,12,K(),2);

    heading(@"SHAPE IT",610,p);
    NSArray *names=@[@"Head tracking",@"Room",@"Center",@"Ear fit & Front cue",@"Profiles",@"Source & output"];
    NSArray *lines=@[@[@"Speakers stay put",@"as you turn, to ±40°"],@[@"Adds modeled wall",@"reflections and tail"],
        @[@"Moves centered vocals",@"to a front speaker"],@[@"Adjusts the front",@"sound to your ears"],
        @[@"A–E, 8030A, Bypass,",@"matched in loudness"],@[@"Shows the format",@"and connection"]];
    const double cw=174,ch=82,gap=8;
    for(int i=0;i<6;i++){
        double x=L+(i%2)*(cw+gap),t=622+(i/2)*(ch+gap);
        panel(NSMakeRect(x,t,cw,ch),8,.38);
        double tx=x+76;
        text(names[i],tx,t+29,15,ink(1),0,cw-82);
        text(lines[i][0],tx,t+47,12.5,W(),0,cw-80);text(lines[i][1],tx,t+62,12.5,W(),0,cw-80);
        double mx=x+37,my=t+ch/2;
        NSColor *green=[NSColor colorWithSRGBRed:.55 green:1 blue:.8 alpha:1];
        if(i==0){
            double hy=my+14;
            for(int e:{-1,1}){double sx=mx+e*20,sy=hy-36;topSpeaker(sx,sy,mx,hy,W());stroke({{mx+e*15.5,hy-28},{mx+e*7.5,hy-14}},W(.6),1,true);}
            topHead(mx,hy,9,28,ink(1));
            auto arc=[NSBezierPath bezierPath];
            [arc appendBezierPathWithArcWithCenter:NSMakePoint(mx,hy) radius:17.5 startAngle:-78 endAngle:-132 clockwise:YES];
            arc.lineWidth=1.6;[green setStroke];[arc stroke];
            double a=-132*M_PI/180;NSPoint q={mx+17.5*cos(a),hy+17.5*sin(a)};
            stroke({{q.x+5.2,q.y-1.2},q,{q.x+.6,q.y-5.3}},green,1.6);
        }else if(i==1){
            NSRect r=NSMakeRect(mx-25,my-27,50,54);
            stroke({{NSMinX(r),NSMinY(r)},{NSMaxX(r),NSMinY(r)},{NSMaxX(r),NSMaxY(r)},{NSMinX(r),NSMaxY(r)}},K(),1.3,false,true);
            NSPoint s={mx-9,my-14},h={mx+3,my+12};
            stroke({s,h},W(),1.4);
            stroke({s,{NSMinX(r),my+1},h},W(.75),1,true);
            stroke({s,{NSMaxX(r),my-4},h},W(.75),1,true);
            stroke({s,{mx-4,NSMaxY(r)},h},W(.75),1,true);
            ring(s.x,s.y,3.5,W(),1.2,W());topHead(h.x,h.y,6.5,0,ink(1));
        }else if(i==2){
            double hy=my+17;
            topSpeaker(mx,my-20,mx,hy,W(),1.35);
            for(int e:{-1,1}){topSpeaker(mx+e*20,my-10,mx,hy,ink(.45));}
            for(int k=0;k<3;k++){
                auto a=[NSBezierPath bezierPath];
                [a appendBezierPathWithArcWithCenter:NSMakePoint(mx,my-20) radius:9+k*5.5 startAngle:55 endAngle:125];
                a.lineWidth=1.4;[W(1-.22*k) setStroke];[a stroke];
            }
            topHead(mx,hy,8.5,0,ink(1));
        }else if(i==3){
            // The dip that Ear fit moves and Front cue deepens.
            line(mx-27,my+24,mx+27,my+24,ink(.45));
            for(int k=0;k<3;k++){
                std::vector<NSPoint> v;
                double at=(k-1)*9.,deep=k==1?30:25;
                for(double q=-27;q<=27;q+=.75)v.push_back({mx+q,my-13-3*sin((q+27)/12)+deep*exp(-pow((q-at)/4.6,2))});
                stroke(v,k==1?W():ink(.35),k==1?1.8:1,k!=1);
            }
            arrow({mx-3,my-25},{mx-18,my-25},green,1.4,4);arrow({mx+3,my-25},{mx+18,my-25},green,1.4,4);
        }else if(i==4){
            NSArray *k=@[@"A",@"B",@"C",@"D",@"E"];
            for(int j=0;j<5;j++){
                double bx=mx-27+(j%3)*19+(j/3)*9.5,by=my-19+(j/3)*20;
                NSRect b=NSMakeRect(bx,by,16,17);
                auto q=[NSBezierPath bezierPathWithRoundedRect:b xRadius:4 yRadius:4];
                [(j==4?W():ink(.14)) setFill];[q fill];
                text(k[j],NSMidX(b),by+13,12,j==4?[NSColor colorWithSRGBRed:.1 green:.07 blue:.2 alpha:1]:ink(.95),1);
            }
        }else{
            NSRect b=NSMakeRect(mx-29,my-24,58,17);
            [W() setFill];[[NSBezierPath bezierPathWithRoundedRect:b xRadius:4 yRadius:4] fill];
            text(@"LOSSLESS",mx,my-11.5,11.5,[NSColor colorWithSRGBRed:.1 green:.07 blue:.2 alpha:1],1);
            arrow({mx,my-3},{mx,my+6},ink(.9));
            text(@"Bluetooth",mx,my+21,13,ink(1),1);
        }
    }
    text(@"Colors follow the album artwork",L,908,12,ink(.95));
    text(@"Camera video never leaves your Mac",R,908,12,ink(.95),2);
}
int main(int argc,char **argv){
    @autoreleasepool {
        [NSApplication sharedApplication];
        if(argc<2)return 1;
        constexpr int k=4;
        selected=6;roomAmount=40;centerAmount=100;headYaw=22;
        Ambience a;
        a.set(argc>2?[[NSImage alloc] initWithContentsOfFile:@(argv[2])]:nil,0);
        a.update(100,true);
        auto &p=a.to;
        warm=pale(p[0],.6);cool=pale(p[1],.6);
        auto rep=bitmap(pageW*k,pageH*k);
        auto g=[NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
        CGContextTranslateCTM(g.CGContext,0,pageH*k);CGContextScaleCTM(g.CGContext,k,-k);
        NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithCGContext:g.CGContext flipped:YES];
        a.draw(NSMakeRect(0,0,pageW,pageH));
        draw(p);
        [NSGraphicsContext.currentContext flushGraphics];
        for(auto c:p)printf("#%02X%02X%02X ",int(c.r*255),int(c.g*255),int(c.b*255));
        puts("");
        return ![[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(argv[1]) atomically:YES];
    }
}
