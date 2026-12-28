# Auralis wordmarks. Every letter is a centre line on one grid, stroked afterwards.
import pathlib
OUT=pathlib.Path(__file__).parent
def lower(w,H,gap,asc):
    """a u r a l i s; w stroke, H x-height, gap between inked edges."""
    h=w/2; r=(H-w)/2; x=0; d=[]; dots=[]
    def a():
        nonlocal x
        d.append(f'M{x+h+2*r} {H/2}A{r} {r} 0 1 0 {x+h} {H/2}A{r} {r} 0 1 0 {x+h+2*r} {H/2}M{x+h+2*r} 0V{H}'); x+=2*r+w+gap
    def u():
        nonlocal x
        q=r*.8; d.append(f'M{x+h} 0V{H-h-q}A{q} {q} 0 0 0 {x+h+2*q} {H-h-q}M{x+h+2*q} 0V{H}'); x+=2*q+w+gap
    def rr():
        nonlocal x
        q=r*.8; d.append(f'M{x+h} 0V{H}M{x+h} {h+q}A{q} {q} 0 0 1 {x+h+q} {h}H{x+h+q*1.25}'); x+=h+q*1.25+gap*.6
    def l():
        nonlocal x
        d.append(f'M{x+h} {-asc}V{H}'); x+=w+gap
    def i():
        nonlocal x
        d.append(f'M{x+h} 0V{H}'); dots.append((x+h,-asc+w*.62)); x+=w+gap
    def s():
        nonlocal x
        q=(H-w)/4; m=q*.75
        d.append(f'M{x+q+h+m+q*.8} {h}H{x+h+q}A{q} {q} 0 0 0 {x+h+q} {H/2}H{x+h+q+m}A{q} {q} 0 0 1 {x+h+q+m} {H-h}H{x+h*.4}'); x+=2*q+m+w
    for f in (a,u,rr,a,l,i,s): f()
    return ''.join(d),dots,x
def upper(w,H,gap):
    """A without crossbar, wide capitals."""
    h=w/2; x=0; d=[]
    def A():
        nonlocal x
        W=H*.98; e=.15; d.append(f'M{x+h-W/2*e} {H*(1+e)}L{x+W/2} {h*.9}L{x+W-h+W/2*e} {H*(1+e)}'); x+=W+gap
    def U():
        nonlocal x
        q=H*.36; d.append(f'M{x+h} 0V{H-h-q}A{q} {q} 0 0 0 {x+h+2*q} {H-h-q}V0'); x+=2*q+w+gap
    def R():
        nonlocal x
        q=(H*.58-w)/2; m=H*.26
        d.append(f'M{x+h} {H}V{h}H{x+h+m}A{q} {q} 0 0 1 {x+h+m} {h+2*q}H{x+h}M{x+h+m*.9} {h+2*q}L{x+h+m*.9+(m*.1+q*1.05)*1.3} {h+2*q+(H-h-2*q)*1.3}'); x+=w+m+q+gap*.72
    def L():
        nonlocal x
        d.append(f'M{x+h} 0V{H-h}H{x+H*.55}'); x+=H*.55+gap
    def I():
        nonlocal x
        d.append(f'M{x+h} 0V{H}'); x+=w+gap
    def Sx():
        nonlocal x
        q=(H-w)/4; m=H*.22
        d.append(f'M{x+h+2*q+m} {h}H{x+h+q}A{q} {q} 0 0 0 {x+h+q} {H/2}H{x+h+q+m}A{q} {q} 0 0 1 {x+h+q+m} {H-h}H{x+h*.4}'); x+=2*q+m+w
    for f in (A,U,R,A,L,I,Sx): f()
    return ''.join(d),x
def save(name,x0,y0,W,H,body,defs=''):
    p=8
    (OUT/f'{name}.svg').write_text(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{x0-p:.2f} {y0-p:.2f} {W+2*p:.2f} {H+2*p:.2f}" width="{W+2*p:.2f}" height="{H+2*p:.2f}">{defs}{body}</svg>\n')
# 1 Orbit: the dot of the i is a sound source, arcs travel from it
d,dots,W=lower(15,120,17,52)
cx,cy=dots[0]
save('auralis-orbit',0,-52,W,172,f'<path d="{d}" fill="none" stroke="#fff" stroke-width="15"/>'+f'<circle cx="{cx}" cy="{cy}" r="10.5" fill="#fff"/>')
# 2 Horizon: wide capitals
d,W=upper(9,100,34)
save('auralis-horizon',0,0,W,100,f'<path clip-path="url(#c)" d="{d}" fill="none" stroke="#fff" stroke-width="9" stroke-miterlimit="9"/>',f'<defs><clipPath id="c"><rect x="-9" y="0" width="{W+18}" height="100"/></clipPath></defs>')
# 3 Contour: each stroke is a bundle of lines, like the waveform behind the artwork
w=36; d,dots,W=lower(w,170,15,64)
cx,cy=dots[0]
layers=[(36,'#fff'),(28,'#000'),(20,'#fff'),(12,'#000'),(4,'#fff')]
m=''.join(f'<path d="{d}" fill="none" stroke="{c}" stroke-width="{t}"/><circle cx="{cx}" cy="{cy}" r="{t/2}" fill="{c}"/>' for t,c in layers)
save('auralis-contour',0,-64,W,234,f'<rect x="0" y="-70" width="{W}" height="246" fill="#fff" mask="url(#m)"/>',f'<defs><mask id="m" maskUnits="userSpaceOnUse" x="0" y="-70" width="{W}" height="246">{m}</mask></defs>')
