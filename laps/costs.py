"""made-up laps: what a fixed height limit alone does to the edge"""
import sys,os,json; H=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,H)
import numpy as np, port, high, laps
for k in map(int,sys.argv[1:]):
    json.dump(laps.lap(k),open(H+'/l/c.json','w')); o=port.load('c'); T=high.Two(o,153); q=T.R[0]
    for nm,h in (('0.15',(.15,)),('0.3',(.3,)),('none',(1e18,)),('rule',high.TRIES)):
        b=T.best(h); K=b[1]; most=0; own=0
        for i in range(len(K[0])):
            j,e=q.off(*T.key(0,K,i)); m=j%4==0
            if len(e): x=np.where(e>0,e-q.room[j,0],-e-q.room[j,1]); most=max(most,float(x.max())); own=max(own,float(x[m].max(initial=0)))
        print(k,nm,'edge',b[0][0]/10,'height',round(b[0][1],2),'most over the edge',round(most,2),'at a point of the file',round(own,2),flush=True)
