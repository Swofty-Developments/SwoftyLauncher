"""the crested winding lap of tests/thinning.rs by both rules and by the newer one without height"""
import sys,os,json,math; H=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,H); sys.dont_write_bytecode=True
import port,high
fl=lambda v:math.floor(v*10+.5)/10
def wind(amp,n,W=(3.,3.)):
    def at(i,ins): a=math.tau*i/640; r=80000+12000*math.sin(4*a)+6000*math.sin(9*a)+1200*math.sin(23*a)-ins; return [fl(r*math.cos(a)),fl(r*math.sin(a)),fl(amp*math.sin(n*a))]
    lap=[at(i,0) for i in range(640)]; pit=[at(20+i,2000*min(min(i,60-i)/8,1)) for i in range(61)]; return dict(start=lap[0],pit_stops=[pit[25],pit[35]],widths=[list(W)]*640,lap=lap,pit=pit)
for amp,n in ((100,31),(150,31),(200,31),(150,47)):
    json.dump(wind(amp,n),open(H+'/l/crest.json','w')); o=port.load('crest'); os.remove(H+'/l/crest.json'); T=high.Two(o,153)
    for nm,K in (('old',port.today(o)),('flat',T.best((math.inf,))[1]),('new',T.best()[1])): v=T.verdict(K); print(amp,n,nm,round(v[0],1),round(v[1],2),'height',[round(x,2) for x in T.tall(K)],len(K[0])+len(K[1])+2,flush=True)
