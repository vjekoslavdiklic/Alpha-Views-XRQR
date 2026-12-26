import local.avxr.qr.QrPose;import java.util.*;import java.net.*;
/** Pretend Quest: draws what the headset camera would see for a code at a known place, measures it with the app's code, sends it to QRTracker. */
public class Chain{
  static double[] q2(double[] q){double x=q[0],y=q[1],z=q[2],w=q[3];return new double[]{1-2*(y*y+z*z),2*(x*y-w*z),2*(x*z+w*y),2*(x*y+w*z),1-2*(x*x+z*z),2*(y*z-w*x),2*(x*z-w*y),2*(y*z+w*x),1-2*(x*x+y*y)};}
  static double[] ap(double[] m,double[] v){return new double[]{m[0]*v[0]+m[1]*v[1]+m[2]*v[2],m[3]*v[0]+m[4]*v[1]+m[5]*v[2],m[6]*v[0]+m[7]*v[1]+m[8]*v[2]};}
  public static void main(String[] a)throws Exception{
    if(a[0].equals("print")){java.awt.image.BufferedImage b=javax.imageio.ImageIO.read(new java.io.File(a[1]));int w=b.getWidth(),h=b.getHeight();byte[] p=new byte[w*h];for(int i=0;i<w*h;i++)p[i]=(byte)(b.getRGB(i%w,i/w)&255);
      for(QrPose.Tag t:QrPose.find(p,w,h,3000,3000,w/2.,h/2.))System.out.printf("printed page: code %d, width %.2f mm at 150 dpi, fit %.2f px%n",t.id,3000/t.t[2]*25.4/150,t.err);return;}
    double side=.08,tilt=Math.toRadians(6);double[] q={Math.cos(tilt),0,0,Math.sin(tilt)},T={-.032,-.018,-.066}; // head->camera: half a turn about x, plus a tilt
    double[] camR=q2(q); double yaw=Double.parseDouble(a[1]),pit=Double.parseDouble(a[2]);double[] pos={Double.parseDouble(a[3]),Double.parseDouble(a[4]),Double.parseDouble(a[5])};
    double cy=Math.cos(yaw),sy=Math.sin(yaw),cp=Math.cos(pit),sp=Math.sin(pit);double[] world=Sim.mul(new double[]{cy,0,sy,0,1,0,-sy,0,cy},new double[]{1,0,0,0,cp,-sp,0,sp,cp}); // code -> head
    double[] R=Sim.mul(camR,world),t=ap(camR,new double[]{pos[0]-T[0],pos[1]-T[1],pos[2]-T[2]});for(int i=0;i<3;i++)t[i]/=side;
    DatagramSocket s=new DatagramSocket();Random r=new Random(2);
    int N=Integer.parseInt(a[6]);for(int n=1;n<=N;n++){if(a.length>7&&n==12){double[] p2={Double.parseDouble(a[7]),pos[1],pos[2]};t=ap(camR,new double[]{p2[0]-T[0],p2[1]-T[1],p2[2]-T[2]});for(int i=0;i<3;i++)t[i]/=side;System.out.println("item moved");}
      if(a.length>7&&n>26){Thread.sleep(200);if(n==27)System.out.println("code hidden");}
      boolean hide=a.length>7&&n>26;byte[] im=Sim.draw(new int[]{1},new double[][]{R},new double[][]{t},r,3);long cap=System.nanoTime()+5_000_000_000L;
      List<QrPose.Tag> f=hide?new ArrayList<>():QrPose.find(im,1280,960,870,870,640,480);StringBuilder b=new StringBuilder("AVQR1 "+n+" "+cap+" "+(System.nanoTime()+5_000_000_000L));for(double v:q)b.append(" "+v);for(double v:T)b.append(" "+v);b.append(" "+f.size());
      for(QrPose.Tag g:f){b.append(" "+g.id);for(double v:QrPose.quat(g.R))b.append(" "+(float)v);for(double v:g.t)b.append(" "+(float)v);b.append(" "+(float)g.err);}
      byte[] d=b.toString().getBytes();s.send(new DatagramPacket(d,d.length,InetAddress.getLoopbackAddress(),47991));if(n==1)System.out.println("camera saw "+f.size()+" code(s)");}}}
