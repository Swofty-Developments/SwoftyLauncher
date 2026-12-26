"""laps.py <out file> <from> <to>: 200 made-up laps from a fixed seed, with the points the older rule and the newer one keep, for the launcher's
tests/made_laps.txt. Its test makes the same laps from the same seed. No real track in it."""
import sys,os,math; H=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,H); sys.dont_write_bytecode=True
import json, port, final, high
LAPS=200; MASK=2**64-1; tau=math.tau; r1=lambda v:math.floor(v*10+.5)/10
class Dice:
    def __init__(s,k): s.x=(0x9E3779B97F4A7C15*(k+1))&MASK
    def below(s,n):
        x=s.x; x^=(x<<13)&MASK; x^=x>>7; x^=(x<<17)&MASK; s.x=x; return (x>>16)%n
def lap(k):
    d=Dice(k); kind=k%5; lo,more=[(60,30),(150,60),(200,100),(250,100),(300,140)][kind]; n=lo+d.below(more); step=500+d.below(900); R=n*step/tau; waves=[]
    for i in range(3+d.below(3)): h=2+d.below(24); waves.append((h,R*d.below(1100)/1000/h,d.below(6283)/1000))
    hill=d.below(1500); a0=d.below(6283)/1000; inside=1500+d.below(1500); m=[25,40,50,60,60][kind]+d.below(15); at=5+d.below(n-m-10); w=[(17+d.below(110))/16 for _ in range(8)]; crests=6+d.below(24); crest=d.below(150)
    def q(i,off): a=tau*i/n; r=R+sum(b*math.sin(h*a+p) for h,b,p in waves)-off; return [r1(r*math.cos(a)),r1(r*math.sin(a)),r1(hill*math.sin(2*a+a0)+crest*math.sin(crests*a+a0))]
    P=[q(i,0.) for i in range(n)]; pit=[q(at+i,inside*min(1.,min(i,m-i)/8)) for i in range(m+1)]
    mid=lambda i,f:[P[i][j]+(P[(i+1)%n][j]-P[i][j])*f/8 for j in range(3)]; s=d.below(n); f=d.below(8); o=dict(lap=P,pit=pit,start=mid(s,f),widths=[[w[i*4//n],w[4+i*4//n]] for i in range(n)])
    if d.below(3): e=d.below(n); o['finish']=mid(e,d.below(8))
    if d.below(4): b=m//3+d.below(4); o['pit_stops']=[pit[b],pit[b+m//4]]
    return o
def bits(n,on): v=[0]*((n+3)//4); [v.__setitem__(i//4,v[i//4]|1<<i%4) for i in on]; return ''.join('%x'%x for x in v)
def show(T,K): v=T.verdict(K); return [round(float(v[0]),1),round(float(v[1]),2),round(T.wide_pit(K),2),round(max(T.tall(K)),2)]
def table(o,old,new):
    T=high.Two(o,153); flat=T.best((math.inf,))[1]; return [show(T,old),show(T,flat),show(T,new)]
def row(k):
    L=lap(k); json.dump(L,open(H+f'/l/made{os.getpid()}.json','w')); o=port.load(f'made{os.getpid()}'); own={tuple(q):i for i,q in enumerate(L['lap'])}; total=len(o.P)+len(o.pit)+2
    assert o.ends[2]!=o.ends[3],k
    if total<=150: old=new=(list(range(len(o.P))),list(range(len(o.pit)))); size=(total,total)
    else: old=port.today(o); v,new,wide,limit=high.Two(o,153).best(); size=tuple(len(a)+len(b)+2 for a,b in (old,new)); print('TABLE',k,json.dumps(table(o,old,new)+[limit if limit<9 else 'none']),flush=True)
    pts=lambda K:bits(len(L['lap']),[own[o.P[i]] for i in K[0] if o.P[i] in own])+' '+bits(len(L['pit']),K[1])
    return f'{size[0]} {pts(old)} {size[1]} {pts(new)}',total,size,len(o.anch)
if __name__=='__main__':
    A,B=map(int,sys.argv[2:4])
    with open(sys.argv[1],'w') as f:
        for k in range(A,B):
            r,total,size,anchors=row(k); f.write(r+'\n'); print(k,'points',total,'must stay',anchors,'old',size[0],'new',size[1],flush=True)
    os.remove(H+f'/l/made{os.getpid()}.json')
