from pathlib import Path
import numpy as np
p=Path(__file__).resolve().parent.parent/'build'
hz,raw,sm,eq,pred=np.loadtxt(p/'XM6-response.csv',delimiter=',',skiprows=1).T
def x(f): return 75+836*np.log10(f/20)/3
def y(v): return 347-15*v
svg=['<svg xmlns="http://www.w3.org/2000/svg" width="960" height="560" viewBox="0 0 960 560"><rect width="960" height="560" fill="#111b28"/><g font-family="Helvetica Neue, sans-serif" fill="#deebf7">']
def label(a,b,t,size=13,anchor='start',color='#c0cedd'):
    svg.append(f'<text x="{a}" y="{b}" text-anchor="{anchor}" font-size="{size}" fill="{color}">{t}</text>')
label(36,43,'WH-1000XM6   /   ANC ON',24,color='#ffffff')
label(36,69,'Kuulokenurkka · IEC 711 + KB501X   /   1 kHz reference   /   BRIR excluded',15)
for v in range(-9,16,3):
    svg.append(f'<path d="M75 {y(v)}h836" stroke="{("#8c9eb3" if v==0 else "#304050")}"/>')
    label(62,y(v)+5,f'{v:+} dB',12,'end')
for f in [20,50,100,200,500,1000,2000,5000,10000,20000]:
    svg.append(f'<path d="M{x(f)} 122v360" stroke="#304050"/>')
    label(x(f),504,f'{f/1000:g}k' if f>=1000 else str(f),13,'middle')
for curve,color,a,name in [(sm,'#85b5fb',75,'Measured (smoothed)'),(eq,'#eca861',365,'Correction'),(pred,'#4bdbb6',600,'Predicted at coupler')]:
    points=" ".join(f"{x(f):.1f},{y(v):.1f}" for f,v in zip(hz,curve) if f<=20000)
    svg.append(f'<polyline points="{points}" fill="none" stroke="{color}" stroke-width="2.8"/>')
    label(a,103,'━  '+name,15,color=color)
label(490,539,'Frequency (Hz)',14,'middle')
(p/'XM6.svg').write_text(''.join(svg)+'</g></svg>')
