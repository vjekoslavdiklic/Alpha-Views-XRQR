import local.avxr.qr.QrPose;import java.util.*;
public class Tilt{public static void main(String[] a){Random r=new Random(3);System.out.println("80 mm code, 55 cm away, by viewing angle");for(int d=0;d<=70;d+=10){int ok=0,n=24;double worst=0;for(int i=0;i<n;i++){double az=2*Math.PI*i/n,th=Math.toRadians(d);double c=Math.cos(az),s=Math.sin(az);
 double[] A={c,-s,0,s,c,0,0,0,1},B={1,0,0,0,Math.cos(th),-Math.sin(th),0,Math.sin(th),Math.cos(th)},C={c,s,0,-s,c,0,0,0,1};double[] R=Sim.mul(new double[]{1,0,0,0,-1,0,0,0,-1},Sim.mul(A,Sim.mul(B,C)));double[] t={(r.nextDouble()-.5)*3,(r.nextDouble()-.5)*2,.55/.08};
 for(QrPose.Tag g:QrPose.find(Sim.draw(new int[]{1+i%8},new double[][]{R},new double[][]{t},r,3),1280,960,870,870,640,480))if(g.id==1+i%8){ok++;double e=0;for(int k=0;k<3;k++)e+=Math.pow((g.t[k]-t[k])*80,2);worst=Math.max(worst,Math.sqrt(e));}}
 System.out.printf("%d deg: %d/%d, worst %.1f mm%n",d,ok,n,worst);}}}
