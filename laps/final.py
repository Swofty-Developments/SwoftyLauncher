"""The choice of points as the launcher will make it (generate/thin.rs is written from this)."""
import sys, os, math, time, json; H=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,H); sys.dont_write_bytecode=True
import numpy as np, port
from new import piece, signed, full
CAR=1.0; TIGHT=.05; LANE=.35; SUB=4; WIDES=(.6,.8,1.0,1.2)
class Row:
    def __init__(s,P,closed,fixed,gap,W=None):
        s.P=np.array(P); s.n=len(P); s.closed=closed; s.fixed=set(fixed)|(set() if closed else {0,s.n-1}); s.gap=gap; s.raw={}
        s.R=full(s.P,closed,'centri',SUB); d=np.linalg.norm(np.diff(np.vstack([s.P,s.P[:1]]),axis=0),axis=1)/100; s.at=np.concatenate([[0],np.cumsum(d)]); s.room=None
        if W is not None: W=np.array(W); f=np.arange(SUB)/SUB; s.room=np.concatenate([W[i]+(W[(i+1)%s.n]-W[i])*f[:,None] for i in range(s.n)])-CAR
    def wide(s,w): s.c={}; s.tr,s.tl=(np.clip(s.room[:,0],TIGHT,w),np.clip(s.room[:,1],TIGHT,w)) if s.closed else (np.full(len(s.R),LANE),)*2
    def reach(s,b,c): return s.at[c]-s.at[b] if c>=b else s.at[-1]-s.at[b]+s.at[c]
    def ok(s,b,c): return s.reach(b,c)<=s.gap or (c-b)%s.n==1
    def off(s,key,A,D):
        if key not in s.raw:
            a,b,c,d=key; c2=c if c>b else c+s.n; j=np.arange(b*SUB+1,c2*SUB)%len(s.R); s.raw[key]=(j,signed(s.R[j],piece(A,s.P[b],s.P[c],D)))
        return s.raw[key]
    def seg(s,key,A,D):
        v=s.c.get(key)
        if v is None: j,e=s.off(key,A,D); v=s.c[key]=float(np.where(e>0,e/s.tr[j],-e/s.tl[j]).max()) if len(e) else 0.
        return v
class Two:
    def __init__(s,o,most):
        lp=list(o.pit); lp[0],lp[-1]=o.P[o.ends[2]],o.P[o.ends[3]]; s.lap=Row(o.P,True,o.anch,150,o.W); s.pit=Row(lp,False,o.stops,60); s.R=(s.lap,s.pit); s.e=o.ends[2:4]; s.most=most
        s.start=[port.simplify(o.P,o.anch,True,1e9,150),port.simplify(o.pit,o.stops,False,1e9,60)]
    def key(s,w,K,i):
        k=K[w]; m=len(k)
        if w==0: a,b,c,d=k[i-1],k[i],k[(i+1)%m],k[(i+2)%m]; return (a,b,c,d),s.lap.P[a],s.lap.P[d]
        L=K[0]; big=10**6
        if i: a,A=k[i-1],s.pit.P[k[i-1]]
        else: q=L[L.index(s.e[0])-1]; a,A=big+q,s.lap.P[q]
        if i+2<m: d,D=k[i+2],s.pit.P[k[i+2]]
        else: q=L[(L.index(s.e[1])+1)%len(L)]; d,D=big+q,s.lap.P[q]
        return (a,k[i],k[i+1],d),A,D
    def seg(s,w,K,i): return s.R[w].seg(*s.key(w,K,i))
    def count(s,w,K): return len(K[w])-(w==1)
    def segs(s,w,K): return [s.seg(w,K,i) for i in range(s.count(w,K))]
    @staticmethod
    def p8(v): v*=v; v*=v; return v*v
    def cost(s,K): return sum(map(s.p8,s.segs(0,K)))+sum(map(s.p8,s.segs(1,K)))
    def part(s,w,K,lo,hi):
        """the cost of pieces lo..hi of row w, and of the lane's two end pieces, which hang on the lap"""
        n=s.count(w,K); I={i%n for i in range(lo,hi+1)} if w==0 else {i for i in range(max(lo,0),min(hi,n-1)+1)}; v=sum(s.p8(s.seg(w,K,i)) for i in sorted(I))
        return v+sum(s.p8(s.seg(1,K,i)) for i in sorted({0,s.count(1,K)-1})) if w==0 else v
    def solve(s,wide):
        for r in s.R: r.wide(wide)
        K=[list(s.start[0]),list(s.start[1])]; free=lambda w,k,i:[j%s.R[w].n for j in range(k[i]+1,k[(i+1)%len(k)]+(0 if k[(i+1)%len(k)]>k[i] else s.R[w].n))]
        def worst(K,n):
            out=[]; seen=set()
            for v,w,i in sorted((-v,w,i) for w in (0,1) for i,v in enumerate(s.segs(w,K)) if v>0):
                m=s.count(w,K); own=[(w,i,j) for j in free(w,K[w],i)]
                near=[i] if own else [q%m for q in (i-1,i+1) if w==0 or 0<=q<m]          # a piece with no point left out bends with its neighbours
                near=[q for q in near if (w,q) not in seen and free(w,K[w],q)]; seen|={(w,q) for q in near}
                if near: out+=[(w,q,j) for q in near for j in free(w,K[w],q)]; n-=1
                if not n: break
            return out
        def put(K,w,j): X=list(K); X[w]=sorted(K[w]+[j]); return X
        def cut(K,w,i): X=list(K); X[w]=K[w][:i]+K[w][i+1:]; return X
        def added(K,now,w,i,j): X=put(K,w,j); q=X[w].index(j); p=q-1; o=K[w].index(X[w][p]); return now-s.part(w,K,o-1,o+1)+s.part(w,X,p-1,p+2),X   # pieces by where they start
        now=s.cost(K)
        while len(K[0])+len(K[1])+2<s.most:
            c=worst(K,1)
            if not c: break
            best=None
            for x in c:
                t=added(K,now,*x)
                if best is None or t[0]<best[0]: best=t
            K=best[1]; now=s.cost(K)
        for n in range(400):
            best=(now*(1-1e-4),None); rem=[]
            for w in (0,1):
                k=K[w]; r=s.R[w]; m=len(k)
                for i,j in enumerate(k):
                    if j in r.fixed: continue
                    lo,hi=k[i-1],k[(i+1)%m]; old=s.part(w,K,i-2,i+1); span=(hi-lo)%r.n
                    for d in (-3,-2,-1,1,2,3):
                        x=(j+d)%r.n
                        if not 0<(j-lo)%r.n+d<span or not r.ok(lo,x) or not r.ok(x,hi): continue
                        X=put(cut(K,w,i),w,x); q=X[w].index(x); t=now-old+s.part(w,X,q-2,q+1)
                        if t<best[0]: best=(t,X)
                    if r.ok(lo,hi): Y=cut(K,w,i); q=Y[w].index(lo); rem.append((now-old+s.part(w,Y,q-1,q+1),w,i))
            for t,w,i in sorted(rem):
                Y=cut(K,w,i)
                for x in worst(Y,4):
                    t2,X=added(Y,t,*x)
                    if t2<best[0]: best=(t2,X)
            if best[1] is None: break
            K=best[1]; now=s.cost(K)
        return K,n
    def verdict(s,K):
        """metres a car hangs over an edge by more than 2 cm where the track's own line keeps it on; then the worst metre and the metres over half a metre"""
        q=s.lap; step=np.linalg.norm(np.diff(np.vstack([q.R,q.R[:1]]),axis=0),axis=1)/100; over=far=0.; worst=0.
        for i in range(len(K[0])):
            j,e=q.off(*s.key(0,K,i))
            if len(e): x=np.where(e>0,e-np.maximum(q.room[j,0],0),-e-np.maximum(q.room[j,1],0)); over+=step[j][x>.02].sum(); far+=step[j][np.abs(e)>.5].sum(); worst=max(worst,np.abs(e).max())
        return over,worst+far/1000
    def best(s):
        b=None
        for w in WIDES:
            K,n=s.solve(w); v=s.verdict(K)
            if b is None or v<b[0]: b=(v,K,w)
        return b
