#pragma once
// Settings of the full screen visualizer. Changes show at once behind the panel.
@interface OptionsView : NSView
@property(nonatomic,weak) Waves *source;    // for the background and the visualizer to update
@property(nonatomic,copy) NSString *device; // current output
@end
@implementation OptionsView{
    NSArray<NSButton*> *tiles;
    NSSegmentedControl *every,*effect,*longs;
    NSButton *output;
}
static const double holds[]={15,30,45,120};
// A small drawing of a layout, on a panel like the ones in the player.
static NSImage *tile(int i,bool on){
    return [NSImage imageWithSize:NSMakeSize(98,50) flipped:YES drawingHandler:^BOOL(NSRect box){
        panel(box,6,on?.6:.3);
        double a=on?1:.4;
        NSBezierPath *wave=[NSBezierPath bezierPath];
        for(int x=4;x<=94;x+=2){
            NSPoint p=NSMakePoint(x,24+9*sin(x*.33)*sin(x*.071));
            x==4?[wave moveToPoint:p]:[wave lineToPoint:p];
        }
        [ink(.45*a) setStroke];[wave stroke];
        [[NSColor colorWithSRGBRed:.80 green:.68 blue:.95 alpha:1] setFill];
        if(!on)[[NSColor colorWithSRGBRed:.42 green:.36 blue:.52 alpha:1] setFill];
        NSRectFill(i==0?NSMakeRect(36,8,28,28):i==1?NSMakeRect(52,4,42,42):NSMakeRect(8,7,11,11));
        [ink(a) setFill];
        NSRectFill(i==0?NSMakeRect(28,32,26,5):i==1?NSMakeRect(8,33,32,7):NSMakeRect(8,28,62,15));
        if(on){
            [ink(.9) setStroke];
            [[NSBezierPath bezierPathWithRoundedRect:NSInsetRect(box,.75,.75) xRadius:6 yRadius:6] stroke];
        }
        return YES;
    }];
}
constexpr double optionsW=380,optionsH=404,edge=28;
-(BOOL)isFlipped{return YES;}
-(instancetype)initWithFrame:(NSRect)frame{
    if((self=[super initWithFrame:frame])){
        NSArray *names=@[@"Center cover",@"Edge cover",@"Large title"];
        NSMutableArray *made=[NSMutableArray new];
        for(int i=0;i<layouts;i++){
            NSButton *b=[NSButton buttonWithImage:tile(i,false) target:self action:@selector(change:)];
            b.buttonType=NSButtonTypeToggle;b.alternateImage=tile(i,true);
            b.bordered=NO;b.imagePosition=NSImageOnly;b.tag=i;
            b.frame=NSMakeRect(edge+i*113,116,98,50);
            b.toolTip=names[i];[b setAccessibilityLabel:names[i]];
            [self addSubview:b];[made addObject:b];
        }
        tiles=made;
        auto segments=[&](NSArray *labels,double y,NSString *name){
            NSSegmentedControl *s=[NSSegmentedControl segmentedControlWithLabels:labels trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(change:)];
            s.frame=NSMakeRect(130,y,optionsW-edge-130,28);s.font=face(13);
            s.segmentDistribution=NSSegmentDistributionFillEqually;
            s.selectedSegmentBezelColor=[NSColor colorWithSRGBRed:.42 green:.36 blue:.62 alpha:1];
            [s setAccessibilityLabel:name];
            [self addSubview:s];
            return s;
        };
        every=segments(@[@"15 s",@"30 s",@"45 s",@"2 min"],207,@"Switch every");
        effect=segments(@[@"Random",@"Symbols",@"Outline"],245,@"Text effect");
        longs=segments(@[@"Scroll",@"Two lines"],283,@"Long titles");
        output=[NSButton checkboxWithTitle:@"Show output device" target:self action:@selector(change:)];
        output.font=face(14);output.frame=NSMakeRect(edge,340,150,26);
        [self addSubview:output];
        [self refresh];
    }
    return self;
}
-(void)refresh{
    for(NSButton *b in tiles)b.state=style.layouts>>b.tag&1;
    for(int i=0;i<4;i++)if(holds[i]==style.hold)every.selectedSegment=i;
    effect.selectedSegment=style.effect+1;
    longs.selectedSegment=style.scroll?0:1;
    output.state=style.device;
}
-(void)change:(id)sender{
    Choices old=style;
    if([tiles containsObject:sender]){
        int next=style.layouts^(1<<[sender tag]);
        if(next)style.layouts=next;else NSBeep(); // at least one stays on
    }
    if(every.selectedSegment>=0)style.hold=holds[every.selectedSegment];
    style.effect=(int)effect.selectedSegment-1;
    style.scroll=longs.selectedSegment==0;
    style.device=output.state==NSControlStateValueOn;
    if(!demo)style.save();
    if(style.effect!=old.effect || style.scroll!=old.scroll)[self.source.stage restyle];
    [self refresh];
    self.needsDisplay=YES;
}
-(void)drawRect:(NSRect)dirty{
    [self.source backdrop:self.bounds];
    text(@"Visualizer",edge-bearing(@"Visualizer",34),74,34,NSColor.whiteColor);
    text(@"LAYOUTS",edge,106,12,ink(.85));
    NSArray *names=@[@"Center cover",@"Edge cover",@"Large title"];
    for(int i=0;i<layouts;i++)text(names[i],edge+i*113+49,183,12,ink(style.layouts>>i&1?.95:.7),1);
    text(@"Switch every",edge,226,14,ink(1));
    text(@"Text effect",edge,264,14,ink(1));
    text(@"Long titles",edge,302,14,ink(1));
    line(edge,326,optionsW-edge,326,ink(.18));
    text(self.device.length?self.device:@"No output",optionsW-edge,358,13,ink(.8),2,150);
}
@end
@interface OptionsPanel : NSPanel
@end
@implementation OptionsPanel
-(BOOL)canBecomeKeyWindow{return YES;}
-(void)cancelOperation:(id)sender{[self close];}
@end
