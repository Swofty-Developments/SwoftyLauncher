import sys, os, math; H=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,H); sys.dont_write_bytecode=True
import numpy as np
CAR=1.0; MOST=.5; LEAST=.1; N=16
def piece(p0,p1,p2,p3,kind='centri',n=N):
    u=np.linspace(0,1,n+1)[:,None]; p0,p1,p2,p3=map(np.asarray,(p0,p1,p2,p3)); e=dict(centri=.5,uniform=0,chord=1)[kind]; k=lambda a,b:max(np.linalg.norm(a-b)/100,1e-9)**e
    a,b,c=k(p0,p1),k(p1,p2),k(p2,p3); m1=((p1-p0)/a-(p2-p0)/(a+b)+(p2-p1)/b)*b if np.any(p0!=p1) else (p2-p1); m2=((p2-p1)/b-(p3-p1)/(b+c)+(p3-p2)/c)*b if np.any(p3!=p2) else (p2-p1)
    return (2*u**3-3*u**2+1)*p1+(u**3-2*u**2+u)*m1+(-2*u**3+3*u**2)*p2+(u**3-u**2)*m2
def signed(Q,C):
    """per point of Q: how far the curve C runs to its right (+) or left (-), m"""
    a=C[:-1,:2]; ab=C[1:,:2]-a; L=np.maximum((ab**2).sum(1),1e-9); r=Q[:,None,:2]-a[None]; t=np.clip((r*ab[None]).sum(2)/L,0,1); g=r-t[...,None]*ab[None]; d=np.hypot(g[...,0],g[...,1]); k=d.argmin(1); i=np.arange(len(Q)); s=ab[k,0]*g[i,k,1]-ab[k,1]*g[i,k,0]; return np.where(s>0,-1,1)*d[i,k]/100
def full(P,closed,kind='centri',n=4):
    m=len(P); g=(lambda k:P[k%m]) if closed else (lambda k:P[min(max(k,0),m-1)]); out=[piece(g(k-1),g(k),g(k+1),g(k+2),kind,n)[:-1] for k in range(m if closed else m-1)]
    if not closed: out.append(np.array(P[-1:]))
    return np.concatenate(out)
