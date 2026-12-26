# Left-eye cutout against the true outline of an .eqp model: cmp_shape.py <folder> <model.eqp> x y z yaw
import sys,struct,math,numpy as np,cv2
d,m,x,y,z,yaw=sys.argv[1],sys.argv[2],*map(float,sys.argv[3:7]);b=open(m,'rb').read();n=struct.unpack_from('<i',b,24)[0]
V=np.frombuffer(b,'<f4',n*9,28).reshape(-1,3);c,s=math.cos(yaw),math.sin(yaw);import os;a,e=(math.radians(float(os.environ.get(k,0))) for k in('LEAN_X','LEAN_Z'));Rx=np.array([[1,0,0],[0,math.cos(a),-math.sin(a)],[0,math.sin(a),math.cos(a)]]);Rz=np.array([[math.cos(e),-math.sin(e),0],[math.sin(e),math.cos(e),0],[0,0,1]])
P=V@(Rx@Rz@np.array([[c,0,s],[0,1,0],[-s,0,c]])).T+[x+.032,y,z]
im=cv2.imread(d+'/out.png');S=im.shape[0];k=im[:,S:,0]<128;f=S/2/math.tan(.785);u=np.stack([S/2+f*P[:,0]/-P[:,2],S/2-f*P[:,1]/-P[:,2]],1);t=np.zeros((S,S),np.uint8)
for i in range(0,len(u),3): cv2.fillConvexPoly(t,np.round(u[i:i+3]).astype(np.int32),1)
t=t>0;g=cv2.dilate(t.astype(np.uint8),np.ones((41,41)))>0;cov=(t&k).sum()/t.sum();out=(k&~g).sum()/max(1,k.sum())
print(f'item covered {100*cov:.1f}%, cutout away from the item {100*out:.1f}%');sys.exit(0 if cov>.97 and out<.02 else 1)
