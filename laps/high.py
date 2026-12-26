"""final.py's choice of points with the curve's height counted too: a piece's share is the worse of sideways/room and height/HIGH. Tries every WIDE with every HIGH."""
import sys, os, time, json, math; H=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,H); sys.dont_write_bytecode=True
import numpy as np, port, final
from new import piece
HIGHS=(.15,.2,.25,.35,.5,1e9); AIM=.25; TRIES=(.15,.3,math.inf); NEAR=.2
def both(Q,C):
    """sideways as new.signed, and how far the curve is over (+) or under (-) the point where it passes it, m"""
    a=C[:-1]; ab=C[1:]-a; L=np.maximum((ab[:,:2]**2).sum(1),1e-9); r=Q[:,None,:2]-a[None,:,:2]; t=np.clip((r*ab[None,:,:2]).sum(2)/L,0,1); g=r-t[...,None]*ab[None,:,:2]; d=np.hypot(g[...,0],g[...,1]); k=d.argmin(1); i=np.arange(len(Q))
    s=ab[k,0]*g[i,k,1]-ab[k,1]*g[i,k,0]; return np.where(s>0,-1,1)*d[i,k]/100,(a[k,2]+t[i,k]*ab[k,2]-Q[:,2])/100
class Row(final.Row):
    high=.15
    def off3(s,key,A,D):
        if key not in s.raw:
            a,b,c,d=key; c2=c if c>b else c+s.n; j=np.arange(b*final.SUB+1,c2*final.SUB)%len(s.R); s.raw[key]=(j,*both(s.R[j],piece(A,s.P[b],s.P[c],D)))
        return s.raw[key]
    def off(s,key,A,D): return s.off3(key,A,D)[:2]
    def seg(s,key,A,D):
        v=s.c.get(key)
        if v is None: j,e,h=s.off3(key,A,D); v=s.c[key]=float(max(np.where(e>0,e/s.tr[j],-e/s.tl[j]).max(),np.abs(h).max()/s.high)) if len(e) else 0.
        return v
final.Row=Row
class Two(final.Two):
    def tall(s,K): return [max((float(np.abs(s.R[w].off3(*s.key(w,K,i))[2]).max(initial=0)) for i in range(s.count(w,K))),default=0) for w in (0,1)]
    def wide_pit(s,K): return max(float(np.abs(s.R[1].off(*s.key(1,K,i))[1]).max(initial=0)) for i in range(s.count(1,K)))
    def judge(s,K):
        """edge first (to 0.1 m of lap), then height beyond 0.2 m, then sideways"""
        over,side=s.verdict(K); return float(np.floor(over*10+.5)),max(max(s.tall(K)),NEAR),side
    def best(s,highs=TRIES):
        b=None
        for h in highs:
            for w in final.WIDES:
                for r in s.R: r.high=h
                K,n=s.solve(w); v=s.judge(K)
                if b is None or v<b[0]: b=(v,K,w,h)
        return b
    def all(s):
        out=[]
        for h in HIGHS:
            for w in final.WIDES:
                for r in s.R: r.high=h
                K,n=s.solve(w); v=s.verdict(K); t=s.tall(K); out.append((round(v[0],1),max(round(max(t),3),AIM),v[1],w,h,t,s.wide_pit(K),K))
        return out
