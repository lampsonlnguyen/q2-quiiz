#!/usr/bin/env python3
"""Rasterize the QUIIZ icon for Q2 Pod, including the monochrome Home pane."""
import math
import struct
import sys
import zlib
from pathlib import Path

def chunk(kind, data):
    return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data)&0xffffffff)

def curve(a,b,c,d):
    return [tuple((1-t)**3*a[k]+3*(1-t)**2*t*b[k]+3*(1-t)*t*t*c[k]+t**3*d[k] for k in range(2)) for t in (i/24 for i in range(25))]

points=curve((25,31),(25,9),(69,9),(69,31))+curve((69,31),(69,46),(47,46),(47,61))[1:]
segments=list(zip(points,points[1:]))

def sample(x,y,pane):
    hook=False
    for (ax,ay),(bx,by) in segments:
        dx,dy=bx-ax,by-ay
        t=max(0,min(1,((x-ax)*dx+(y-ay)*dy)/(dx*dx+dy*dy)))
        if (x-ax-t*dx)**2+(y-ay-t*dy)**2<=36:
            hook=True
            break
    a=math.radians(-20)
    u=(x-39)*math.cos(a)+(y-75)*math.sin(a)
    v=-(x-39)*math.sin(a)+(y-75)*math.cos(a)
    note=(u/12)**2+(v/8)**2<=1 or (43<=x<=51 and 55<=y<=75) or (47<=x<=70 and 55-(x-47)*6/23<=y<=65-(x-47)*6/23)
    if pane:
        return (255,255,255,255 if hook or note else 0)
    if note:return (255,152,80,255)
    if hook:return (228,201,163,255)
    if (x-78)**2+(y-19)**2<=16:return (185,165,229,255)
    dx=max(24-x,0,x-72);dy=max(24-y,0,y-72)
    return (57,47,71,255 if dx*dx+dy*dy<=22*22 else 0)

def render(path,size,pane=False):
    rows=[]
    for j in range(size):
        row=bytearray([0])
        for i in range(size):
            pixels=[sample((i+(a+.5)/3)*96/size,(j+(b+.5)/3)*96/size,pane) for a in range(3) for b in range(3)]
            alpha=sum(p[3] for p in pixels)
            row.extend([round(sum(p[k]*p[3] for p in pixels)/alpha) if alpha else (255 if pane else 0) for k in range(3)]+[round(alpha/9)])
        rows.append(row)
    path.write_bytes(b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",size,size,8,6,0,0,0))+chunk(b"IDAT",zlib.compress(b"".join(rows),9))+chunk(b"IEND",b""))

if __name__=="__main__":
    out=Path(sys.argv[1])
    out.mkdir(parents=True,exist_ok=True)
    for name,size,pane in (("icon.png",52,False),("icon-40.png",40,False),("pane.png",96,True)):
        render(out/name,size,pane)
