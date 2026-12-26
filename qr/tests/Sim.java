import local.avxr.qr.QrPose; import java.util.*;
public class Sim { // draws codes as the camera would see them, with blur and noise, and compares the measured place with the true one
    static final int W=1280,H=960; static final double F=870;
    static double[] rot(double yaw,double pitch,double roll){ // code -> camera; faces the camera at 0,0,0
        double cy=Math.cos(yaw),sy=Math.sin(yaw),cp=Math.cos(pitch),sp=Math.sin(pitch),cr=Math.cos(roll),sr=Math.sin(roll);
        return mul(new double[]{1,0,0,0,-1,0,0,0,-1},mul(new double[]{cy,0,sy,0,1,0,-sy,0,cy},mul(new double[]{1,0,0,0,cp,-sp,0,sp,cp},new double[]{cr,-sr,0,sr,cr,0,0,0,1})));}
    static double[] mul(double[] a,double[] b){double[] r=new double[9];for(int i=0;i<3;i++)for(int j=0;j<3;j++)for(int k=0;k<3;k++)r[3*i+j]+=a[3*i+k]*b[3*k+j];return r;}
    static byte[] draw(int[] ids,double[][] R,double[][] t,Random rnd,double noise){
        float[] im=new float[W*H];boolean[][][] M=new boolean[9][][];for(int i:ids)M[i]=QrPose.matrix(i);
        for(int y=0;y<H;y++)for(int x=0;x<W;x++){double s=0;for(int a=0;a<16;a++){double dx=(x+(a%4+.5)/4-W/2.)/F,dy=(y+(a/4+.5)/4-H/2.)/F,v=95+25*Math.sin(x*.013)*Math.cos(y*.017);
            for(int k=0;k<ids.length;k++){double[] r=R[k],T=t[k];double nx=r[2],ny=r[5],nz=r[8],l=(nx*T[0]+ny*T[1]+nz*T[2])/(nx*dx+ny*dy+nz);if(!(l>0))continue;
                double px=l*dx-T[0],py=l*dy-T[1],pz=l-T[2],u=r[0]*px+r[3]*py+r[6]*pz,q=r[1]*px+r[4]*py+r[7]*pz;
                if(Math.abs(u)>.7||Math.abs(q)>.7)continue;int mx=(int)Math.floor((u+.5)*21),my=(int)Math.floor((.5-q)*21);v=mx>=0&&my>=0&&mx<21&&my<21&&M[ids[k]][my][mx]?45:200;}
            s+=v;}im[y*W+x]=(float)(s/16);}
        float[] b=new float[W*H];float[] g={.06f,.24f,.40f,.24f,.06f};float[] c=new float[W*H];
        for(int y=2;y<H-2;y++)for(int x=2;x<W-2;x++){float s=0;for(int i=-2;i<=2;i++)s+=g[i+2]*im[y*W+x+i];b[y*W+x]=s;}
        for(int y=2;y<H-2;y++)for(int x=2;x<W-2;x++){float s=0;for(int i=-2;i<=2;i++)s+=g[i+2]*b[(y+i)*W+x];c[y*W+x]=s;}
        byte[] o=new byte[W*H];for(int i=0;i<o.length;i++)o[i]=(byte)Math.max(0,Math.min(255,Math.round(c[i]+rnd.nextGaussian()*noise)));return o;}
    public static void main(String[] a){
        Random r=new Random(5);double side=.08;
        for(double dist:new double[]{.35,.5,.65,.8,1.0}){int seen=0,n=24,wrong=0;List<Double> mm=new ArrayList<>(),deg=new ArrayList<>();double ms=0;
            for(int i=0;i<n;i++){double[] R=rot((r.nextDouble()-.5)*1.6,(r.nextDouble()-.5)*1.6,(r.nextDouble()-.5)*1.0),t={(r.nextDouble()-.5)*.5*dist/side,(r.nextDouble()-.5)*.4*dist/side,dist/side};
                byte[] im=draw(new int[]{1+i%8},new double[][]{R},new double[][]{t},r,3);long s=System.nanoTime();List<QrPose.Tag> f=QrPose.find(im,W,H,F,F,W/2.,H/2.);ms+=(System.nanoTime()-s)/1e6;
                for(QrPose.Tag g:f){if(g.id!=1+i%8){wrong++;continue;}seen++;double e=0;for(int k=0;k<3;k++)e+=Math.pow((g.t[k]-t[k])*side*1000,2);mm.add(Math.sqrt(e));deg.add(Math.toDegrees(QrPose.angle(g.R,R)));}}
            Collections.sort(mm);Collections.sort(deg);
            System.out.printf("%.2f m: found %d/%d wrong %d  position median %.1f mm, worst %.1f mm  angle median %.2f, worst %.2f deg  %.0f ms%n",dist,seen,n,wrong,mm.isEmpty()?-1:mm.get(mm.size()/2),mm.isEmpty()?-1:mm.get(mm.size()-1),deg.isEmpty()?-1:deg.get(deg.size()/2),deg.isEmpty()?-1:deg.get(deg.size()-1),ms/n);}
        int got=0;double ms=0;for(int i=0;i<12;i++){double[][] R=new double[4][],T=new double[4][];for(int k=0;k<4;k++){R[k]=rot((r.nextDouble()-.5)*1.4,(r.nextDouble()-.5)*1.4,(r.nextDouble()-.5));double z=6+r.nextDouble()*3;T[k]=new double[]{(k-1.5)*z*.33,(r.nextDouble()-.5)*.5*z,z};}
            byte[] im=draw(new int[]{1,3,5,8},R,T,r,3);long s=System.nanoTime();got+=QrPose.find(im,W,H,F,F,W/2.,H/2.).size();ms+=(System.nanoTime()-s)/1e6;}
        System.out.printf("four codes in view, 12 pictures: found %d of 48, %.0f ms%n",got,ms/12);
        byte[] none=new byte[W*H];r.nextBytes(none);System.out.println("noise only: "+QrPose.find(none,W,H,F,F,W/2.,H/2.).size());
        for(int id=1;id<=8;id++){StringBuilder s=new StringBuilder();for(boolean[] l:QrPose.matrix(id)){int v=0;for(boolean b:l)v=v*2+(b?1:0);s.append(Integer.toHexString(v)).append(' ');}System.out.println("M"+id+" "+s);}
    }
}
