# Sends pictures saved by "QRTracker debug" through the real QRTracker again, with their head poses, as if live.
# feed_shots.py <AlphaViewsXR folder of the running tracker> <seconds per picture> shot_0.bin ...
# JPEG=1: as the app sends them (needs OpenCV). LATE=0.4: seconds each picture takes over slow Wi-Fi.
import os,socket,struct,sys,time,threading
J,LATE=os.environ.get('JPEG'),float(os.environ.get('LATE','0'))
d,per,files=sys.argv[1],float(sys.argv[2]),sys.argv[3:]
now=lambda:time.clock_gettime(time.CLOCK_MONOTONIC);cur=[0,0,0,0,0,0,1.];seq=0
def head():
    global seq
    f=open(d+'/qr_head.bin','r+b',buffering=0)
    while True: seq+=1;f.seek(0);f.write(struct.pack('<8sId7fI',b'AVQRHD1\0',seq,now(),*cur,seq));time.sleep(.01)
u=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
def hello():
    n=0
    while True: n+=1;t=int(now()*1e9);u.sendto(b'AVQR1 %d %d %d 1 0 0 0 0 0 0 0'%(n,t,t),('127.0.0.1',47991));u.sendto(b'AVQR2 app 0.5, both cameras',('127.0.0.1',47991));time.sleep(.2)
s=socket.socket();s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1);s.bind(('0.0.0.0',47991));s.listen(1)
for t in(head,hello): threading.Thread(target=t,daemon=True).start()
c,_=s.accept()
def send(p,t,first):
    b=open(p,'rb').read();h=bytearray(b[:76]);body=b[104:]
    if J:
        import cv2,numpy as np
        w,q=struct.unpack_from('<2i',h,4);body=cv2.imencode('.jpg',np.frombuffer(body,np.uint8).reshape(q,w),[1,85])[1].tobytes();h[3]=ord('J');struct.pack_into('<i',h,12,len(body))
    h[2]=ord('L' if first else 'I');struct.pack_into('<qq',h,16,t,int(now()*1e9));c.sendall(bytes(h)+body)
for p in files: # with shot_<n>_r.bin beside it (and unless ONE=1): from both cameras
    b=open(p,'rb').read(104);cur[:]=struct.unpack_from('<7f',b,76);print(p.split('/')[-1],flush=True);time.sleep(.3);e=now()+per;r=p[:-4]+'_r.bin';two=os.path.exists(r) and not os.environ.get('ONE')
    while now()<e:
        t=int(now()*1e9);time.sleep(LATE)
        try:
            send(p,t,two)
            if two: send(r,t,False)
        except OSError: sys.exit()
        time.sleep(float(os.environ.get('EVERY','.3')))
