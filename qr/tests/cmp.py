# Compares the drawn cutout (left eye) with the true outline of panel.stl. cmp.py <folder> yaw pitch x y z
import sys,os,struct,numpy as np,cv2,math
d,yaw,pit,x,y,z=sys.argv[1],*map(float,sys.argv[2:7])
b=open(os.path.dirname(os.path.abspath(__file__))+'/panel.stl','rb').read();n=struct.unpack_from('<I',b,80)[0]
V=np.array([struct.unpack_from('<9f',b,84+50*i+12) for i in range(n)]).reshape(-1,3)
c=(V.min(0)+V.max(0))/2;p=np.array([-123.9046,6.0,-34.0118])   # code place from the page (model centred)
R=np.stack([[1,0,0],[0,0,1],[0,-1,0]]) # code axes on the model: right, up, out
T=((V-c-p)@R.T)/1000
cy,sy,cp,sp=math.cos(yaw),math.sin(yaw),math.cos(pit),math.sin(pit)
W=np.array([[cy,0,sy],[0,1,0],[-sy,0,cy]])@np.array([[1,0,0],[0,cp,-sp],[0,sp,cp]])
P=T@W.T+[x,y,z]
im=cv2.imread(d+'/out.png');S=im.shape[0];mask=im[:,S:,0]<128
ok=False
for eye,ex in (('left',-.032),):
    q=P-[ex,0,0];f=S/2/math.tan(.785);u=np.stack([S/2+f*q[:,0]/-q[:,2],S/2-f*q[:,1]/-q[:,2]],1)
    t=np.zeros((S,S),np.uint8)
    for k in range(0,len(u),3): cv2.fillConvexPoly(t,np.round(u[k:k+3]).astype(np.int32),1)
    t=t>0;m=int(15/1000/.62*f);big=cv2.dilate(t.astype(np.uint8),cv2.getStructuringElement(cv2.MORPH_ELLIPSE,(2*(m+8)+1,)*2))>0
    print(f'{eye}: equipment covered {100*(t&mask).sum()/t.sum():.1f}%  cutout beyond margin+8px {100*(mask&~big).sum()/max(1,mask.sum()):.1f}%  cutout px {mask.sum()}')
    ok=(t&mask).sum()>.995*t.sum() and (mask&~big).sum()<.01*mask.sum()
sys.exit(0 if ok else 1)
