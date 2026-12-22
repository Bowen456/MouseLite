# Generate the application resource with supersampled rounded rectangles.
import struct as st
def box(x,y,w,h,r):
    a,b=abs(x)-w+r,abs(y)-h+r
    return max(0,a)**2+max(0,b)**2<=r*r
def pixel(x,y):
    if not box(x,y,31,31,15): return (0,0,0,0)
    if (box(x-1,y,15,22,14) and not box(x-1,y,10,17,10)) or box(x-1,y+9,2.5,6,2.5):
        return (255,255,255,255)
    if box(x+21,y+2,2,8,2): return (102,252,213,255)
    return (int(71+y*.47),int(83+y*.4),225,255)
def icon(n):
    data=bytearray()
    for i in reversed(range(n)):
        for j in range(n):
            a=[pixel((j+(u+.5)/4)*64/n-32,(i+(v+.5)/4)*64/n-32) for u in range(4) for v in range(4)]
            p=[c for c in a if c[3]]
            data.extend([sum(c[k] for c in p)//max(len(p),1) for k in (2,1,0)]+[round(255*len(p)/16)])
    return st.pack('<IIIHH6I',40,n,n*2,1,32,0,len(data),0,0,0,0)+data+bytes(((n+31)//32)*4*n)
sizes=[16,24,32,48]
h=st.pack('<HHH',0,1,len(sizes))
d=b''
for n in sizes:
    z=icon(n)
    h+=st.pack('<BBBBHHII',n,n,0,0,1,32,len(z),6+16*len(sizes)+len(d))
    d+=z
open('mouse.ico','wb').write(h+d)
