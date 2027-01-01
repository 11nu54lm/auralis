#pragma once
// The Horizon wordmark (logo/make.py) in a flipped view, capitals 100 units high before scaling.
// The stroke is a little heavier than in the logo files, for the small size in the header.
static void wordmark(double x,double top,double height,NSColor *color){
    NSBezierPath *p=[NSBezierPath bezierPath];
    auto M=[&](double a,double b){[p moveToPoint:NSMakePoint(a,b)];};
    auto L=[&](double a,double b){[p lineToPoint:NSMakePoint(a,b)];};
    // quarter circle from the current point to (a,b); it leaves vertically or horizontally
    auto Q=[&](double a,double b,bool vertical){
        const double k=.5523;NSPoint s=p.currentPoint;
        double dx=a-s.x,dy=b-s.y;
        [p curveToPoint:NSMakePoint(a,b)
          controlPoint1:vertical?NSMakePoint(s.x,s.y+k*dy):NSMakePoint(s.x+k*dx,s.y)
          controlPoint2:vertical?NSMakePoint(a-k*dx,b):NSMakePoint(a,b-k*dy)];
    };
    for(double o:{0.,330.98}){M(o-2.85,115);L(o+49,4.05);L(o+100.85,115);}              // A A
    M(136.5,0);L(136.5,59.5);Q(172.5,95.5,true);Q(208.5,59.5,false);L(208.5,0);          // U
    M(251.5,100);L(251.5,4.5);L(277.5,4.5);Q(302,29,false);Q(277.5,53.5,true);L(251.5,53.5); // R
    M(274.9,53.5);L(311.72,113.95);
    M(467.48,0);L(467.48,95.5);L(517.98,95.5);                                          // L
    M(556.48,0);L(556.48,100);                                                          // I
    M(666.98,4.5);L(622.23,4.5);Q(599.48,27.25,false);Q(622.23,50,true);L(644.23,50);   // S
    Q(666.98,72.75,false);Q(644.23,95.5,true);L(596.78,95.5);
    p.lineWidth=10.5;p.miterLimit=9;
    [NSGraphicsContext saveGraphicsState];
    NSAffineTransform *t=[NSAffineTransform transform];
    [t translateXBy:x yBy:top];[t scaleBy:height/100];[t concat];
    [NSBezierPath clipRect:NSMakeRect(-10,0,700,100)];
    [color setStroke];[p stroke];
    [NSGraphicsContext restoreGraphicsState];
}
