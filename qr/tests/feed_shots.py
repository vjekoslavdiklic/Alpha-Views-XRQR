# Sends pictures saved by "QRTracker debug" through the real QRTracker again, with their head poses, as if live.
# feed_shots.py <AlphaViewsXR folder of the running tracker> <seconds per picture> shot_0.bin ...
import socket,struct,sys,time,threading
d,per,files=sys.argv[1],float(sys.argv[2]),sys.argv[3:]
now=lambda:time.clock_gettime(time.CLOCK_MONOTONIC);cur=[0,0,0,0,0,0,1.];seq=0
def head():
    global seq
    f=open(d+'/qr_head.bin','r+b',buffering=0)
    while True: seq+=1;f.seek(0);f.write(struct.pack('<8sId7fI',b'AVQRHD1\0',seq,now(),*cur,seq));time.sleep(.01)
u=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
def hello():
    n=0
    while True: n+=1;t=int(now()*1e9);u.sendto(b'AVQR1 %d %d %d 1 0 0 0 0 0 0 0'%(n,t,t),('127.0.0.1',47991));time.sleep(.2)
s=socket.socket();s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1);s.bind(('0.0.0.0',47991));s.listen(1)
for t in(head,hello): threading.Thread(target=t,daemon=True).start()
c,_=s.accept()
for p in files:
    b=open(p,'rb').read();cur[:]=struct.unpack_from('<7f',b,76);print(p.split('/')[-1],flush=True);time.sleep(.3);e=now()+per
    while now()<e:
        t=int(now()*1e9);h=bytearray(b[:76]);struct.pack_into('<qq',h,16,t,int(now()*1e9))
        try: c.sendall(bytes(h)+b[104:])
        except OSError: sys.exit()
        time.sleep(.3)
