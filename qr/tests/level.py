# Lays an .eqp model flat on the face it rests on: level.py in.eqp out.eqp
import struct,sys,numpy as np
from scipy.spatial import ConvexHull
b=open(sys.argv[1],'rb').read();n=struct.unpack_from('<i',b,24)[0];v=np.frombuffer(b,'<f4',n*9,28).reshape(-1,3).astype(float)
h=ConvexHull(v);N=h.equations[:,:3];A=np.array([np.linalg.norm(np.cross(v[t[1]]-v[t[0]],v[t[2]]-v[t[0]]))/2 for t in h.simplices]);best=None
for i in np.where(N[:,1]<-.75)[0]:
    m=N@N[i]>np.cos(np.radians(4));s=A[m].sum()
    if best is None or s>best[0]: best=(s,(N[m]*A[m][:,None]).sum(0))
d=best[1]/np.linalg.norm(best[1]);t=np.array([0,-1,0.]);x=np.cross(d,t);c=d@t;K=np.array([[0,-x[2],x[1]],[x[2],0,-x[0]],[-x[1],x[0],0]]);w=v@(np.eye(3)+K+K@K/(1+c)).T
lo,hi=w.min(0),w.max(0);w-=(lo+hi)/2;open(sys.argv[2],'wb').write(b[:28]+w.astype('<f4').tobytes()+b[28+36*n:])
print('was tilted %.1f degrees; size now %s cm'%(np.degrees(np.arccos(-d[1])),((hi-lo)*100).round(1)))
