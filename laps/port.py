"""Python copy of generate.rs's choice of points (launcher main a19e383f), checked against the nodes of the nine built levels."""
import sys, os, json, math; sys.dont_write_bytecode=True
import numpy as np, bisect
H=os.path.dirname(os.path.abspath(__file__))
ids=dict(sepang=39,hockenheim=35,hanoi=34,adelaide=41,nurburgring=38,anderstorp=42,korea=37,delhi=33,autopolis=31); ALL=list(ids)+['fuji','jerez','sokol']
def m3(a,b): return math.dist(a,b)/100
def off(q,a,b):
    dx,dy=b[0]-a[0],b[1]-a[1]; l=dx*dx+dy*dy; u=0 if l<1e-9 else min(max(((q[0]-a[0])*dx+(q[1]-a[1])*dy)/l,0),1); return math.hypot(q[0]-a[0]-u*dx,q[1]-a[1]-u*dy)/100,u
def project(P,closed,q):
    best=(1e18,0,0)
    for i in range(len(P) if closed else len(P)-1):
        a,b=P[i],P[(i+1)%len(P)]; d,u=off(q,a,b)
        if d<best[0]: best=(d,i,u*m3(a,b))
    return best[1],best[2],best[0]
def along(a,b,d):
    l=m3(a,b); return a if l<1e-9 else tuple(a[i]+(b[i]-a[i])*d/l for i in range(3))
def radius(a,b,c):
    ab,bc,ca=math.hypot(b[0]-a[0],b[1]-a[1]),math.hypot(c[0]-b[0],c[1]-b[1]),math.hypot(a[0]-c[0],a[1]-c[1]); cr=abs((b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])); return math.inf if cr<1e-6 else ab*bc*ca/(2*cr)/100
def corners(P):
    t=len(P); at=[0.]
    for k in range(t): at.append(at[-1]+m3(P[k],P[(k+1)%t]))
    lap=at[t]
    def pt(s):
        s%=lap; k=min(max(bisect.bisect_right(at,s)-1,0),t-1); return along(P[k],P[(k+1)%t],s-at[k])
    r=[radius(pt(at[k]-15),P[k],pt(at[k]+15)) for k in range(t)]; fwd=lambda a,b:(at[b]-at[a])%lap
    ap=sorted((k for k in range(t) if r[k]<250 and r[k]<=r[k-1] and r[k]<r[(k+1)%t]),key=lambda k:r[k]); kept=[]
    for a in ap:
        if all(min(fwd(a,b),fwd(b,a))>30 for b in kept): kept.append(a)
    sp=[400.]*t; ty=[0]*t; st=[False]*t; apex={a for a in kept if 14*r[a]**.6<300}
    for a in kept:
        s=14*r[a]**.6
        if s>=300: continue
        first=a; ty[a]=0; sp[a]=min(sp[a],s); k=(a-1)%t
        while k!=a and k not in apex and fwd(k,a)<=45:
            v=s*(1+fwd(k,a)/35)
            if v>=400: break
            sp[k]=min(sp[k],v); ty[k]=1; first=k; k=(k-1)%t
        st[first]=True
    return sp,ty,st,at
def turns(st,at,fin,T):
    t=len(st); lap=at[t]; ff=lambda k:(at[k]-at[fin])%lap; order=[(fin+i)%t for i in range(1,t)]; first=[]
    for i,c in enumerate(T):
        b=T[-1]['at']-lap if i==0 else T[i-1]['at']; half=(b+c['at'])/2; fl=ff(first[-1]) if first else 0; aft=lambda k,f:ff(k)>fl and ff(k)>=f
        a=next((k for k in order if st[k] and aft(k,half) and ff(k)<=c['at']),None)
        if a is None: a=next(k for k in order if aft(k,max(c['at']-45,half)))
        first.append(a)
    return first
class T: pass
def load(n):
    L=json.load(open(f'{H}/l/{n}.json')); P=[tuple(q) for q in L['lap']]; W=[tuple(w) for w in L['widths']]; o=T(); o.n=n
    def ins(q):
        k,d,_=project(P,True,q); nx=(k+1)%len(P); l=m3(P[k],P[nx])
        if d<2: return k
        if l-d<2: return nx
        P.insert(k+1,along(P[k],P[nx],d)); W.insert(k+1,W[k]); return k+1
    sq=P[ins(L['start'])]; fq=P[ins(L.get('finish') or L['start'])]; near=lambda P,q:min(range(len(P)),key=lambda k:m3(P[k],q)); pit=[tuple(q) for q in L['pit']]
    o.ends=[near(P,sq),near(P,fq),near(P,pit[0]),near(P,pit[-1])]; sp,ty,st,at=corners(P)
    if L.get('corners'):
        for k in turns(st,at,o.ends[1],L['corners']): st[k]=True
    o.anch=sorted(set(o.ends)|{k for k in range(len(P)) if st[k] or (sp[k]<400 and ty[k]==0)}); o.P,o.W,o.pit,o.at=P,W,pit,at
    la=[0.]
    for a,b in zip(pit,pit[1:]): la.append(la[-1]+m3(a,b))
    s=[near(pit,q) for q in L.get('pit_stops',[])]; z=[(lambda r:la[r[0]]+r[1])(project(pit,False,q)) for q in L.get('pit_stops',[])]; lo,hi=(min(z)-37,max(z)+37) if z else (la[-1]*.3,la[-1]*.7)
    s+=[next(j for j in range(len(pit)) if la[j]>=lo),next(j for j in reversed(range(len(pit))) if la[j]<=hi)]; o.stops=sorted(set(s)); o.la=la; return o
def simplify(P,anch,closed,tol,gap):
    n=len(P); keep=set(anch)|(set() if closed else {0,n-1}); f=sorted(keep); todo=list(zip(f,f[1:]))+([(f[-1],f[0]+n)] if closed else [])
    while todo:
        lo,hi=todo.pop()
        if hi<=lo+1: continue
        at=lambda i:P[i%n]; arcs=[]; s=0
        for i in range(lo,hi): s+=m3(at(i),at(i+1)); arcs.append(s)
        far,w=max(((off(at(i),at(lo),at(hi))[0],i) for i in range(lo+1,hi)),key=lambda x:x[0])
        if far>tol: mid=w
        elif s>gap: mid=min(range(lo+1,hi),key=lambda a:abs(arcs[a-lo-1]-s/2))
        else: continue
        keep.add(mid%n); todo+=[(lo,mid),(mid,hi)]
    return sorted(keep)
def today(o):
    tol=1.5
    while 1:
        k,l=simplify(o.P,o.anch,True,tol,150),simplify(o.pit,o.stops,False,tol,60)
        if len(k)+len(l)+2<=150 or tol>40: return k,l
        tol*=1.5
def ctrl(o,k,l):
    t=len(k); e,x=k.index(o.ends[2]),k.index(o.ends[3]); return [o.P[i] for i in k],[o.P[k[e-1]],o.P[k[e]]]+[o.pit[j] for j in l[1:-1]]+[o.P[k[x]],o.P[k[(x+1)%t]]]
