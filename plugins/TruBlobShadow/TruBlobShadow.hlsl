float4 I0:register(c0);float4 I1:register(c1);float4 I2:register(c2);float4 I3:register(c3);
float4 Lp:register(c4);float4 Foot:register(c5);float4 Opt:register(c6);
float4 A[25]:register(c70);float4 B[25]:register(c100);
sampler Z:register(s0);
float4 F[5]:register(c56);float4 Bk[5]:register(c61); sampler Att:register(s1);
// light reaching P, as the game computes it: falloff texture, cone, facing
float lit(float4 p0,float4 p1,float4 p2,float4 p3,float4 p4,float3 P,float3 N,float spot){
 float3 v=p0.xyz-P; float d=length(v); float3 l=v/d; float c=1;
 if(spot>0){ float ca=dot(l,-p1.xyz); c=saturate(ca*p3.x+p3.y); if(ca*d-p3.z<0) c=0; }
 float a=tex2Dlod(Att,float4(d*p2.x+p2.z,d*p2.y+p2.w,0,0)).r;
 return a*c*saturate(abs(dot(N,l)))*dot(p4.rgb,float3(0.3,0.59,0.11)); }
void vs(float4 p:POSITION,float2 t:TEXCOORD0,out float4 o:POSITION,out float2 u:TEXCOORD0){o=p;u=t;}
float3 world(float2 uv){ float d=tex2Dlod(Z,float4(uv,0,0)).r;
 float4 h=(uv.x*2-1)*I0+(1-uv.y*2)*I1+d*I2+I3; return h.xyz/h.w; }
float segd(float3 p,float3 a,float3 b){ float3 ab=b-a; float s=saturate(dot(p-a,ab)/max(dot(ab,ab),1e-3)); return length(p-a-ab*s); }
float4 ps(float2 uv:TEXCOORD0):COLOR{
 float3 P=world(uv);
 float3 L=Lp.xyz-P; float len=length(L); if(len>Lp.w) return 1;
 float3 dir=L/len;
 // skip pixels whose line to the bulb passes nowhere near her (sphere of 450 around her middle)
 { float3 C=Foot.xyz+float3(0,0,230)-P; float h=saturate(dot(C,L)/(len*len)); if(length(C-L*h)>450) return 1; }
 // Foot.xyz = pelvis-height centre of the figure, Foot.w = height of the lowest foot bone
 float vis=1; float self=0;
 [loop] for(int i=0;i<25;i++){
  float3 a=A[i].xyz; float3 b=B[i].xyz; float rad=A[i].w;
  float3 m=(a+b)*0.5-P; float hm=saturate(dot(m,L)/(len*len));
  if(length(m-L*hm)<length(b-a)*0.5+rad*1.25+20){
  if(segd(P,a,b)<rad*1.25+12) self=1;
  float3 v=b-a; float3 w=P-a; float uu=dot(L,L),uvd=dot(L,v),vv=max(dot(v,v),1e-3),uw=dot(L,w),vw=dot(v,w);
  float den=uu*vv-uvd*uvd; float t=den>1e-4?saturate((uvd*vw-vv*uw)/den):0;
  float s=saturate((uvd*t+vw)/vv); t=saturate((uvd*s-uw)/uu);
  float d=length(w+L*t-v*s)-rad; float pen=min(3*t/max(1-t,0.25)+2,8);
  if(t>0.002) vis=min(vis,smoothstep(-pen,pen,d));
  }
 }
 if(Opt.y<0.5 && vis>0.999) return 1;
 float3 r=world(uv+float2(Opt.z,0))-P; float3 l=P-world(uv-float2(Opt.z,0));
 float3 dn=world(uv+float2(0,Opt.w))-P; float3 up=P-world(uv-float2(0,Opt.w));
 float3 dx=dot(r,r)<dot(l,l)?r:l; float3 dy=dot(dn,dn)<dot(up,up)?dn:up;
 float3 N=normalize(cross(dy,dx)); float facing=saturate(abs(dot(N,dir))*8);
 // share of this spot's direct light that comes from the bulb (1 with the flashlight off)
 float share=1;
 if(F[0].w>0.5&&Bk[0].w>0.5){ float bl=lit(Bk[0],Bk[1],Bk[2],Bk[3],Bk[4],P,N,0); float fl=lit(F[0],F[1],F[2],F[3],F[4],P,N,1); share=bl/max(bl+fl,1e-4); }
 if(Opt.y>0.5&&Opt.y<1.5) return float4(1,vis,vis,1);
 if(Opt.y>1.5&&Opt.y<2.5){ float rr=length(P.xy-Foot.xy); float hh=P.z-Foot.w; if(rr>100||hh<-100||hh>600) return 1;
  return hh<20?float4(1,0.2,0.2,1):hh<200?float4(0.2,1,0.2,1):hh<400?float4(0.3,0.3,1,1):float4(1,1,0.2,1); }
 if(Opt.y>2.5&&Opt.y<3.5) return float4(share,share,share,1);
 if(Opt.y>3.5) return self>0?float4(0.2,1,0.2,1):float4(1,1,1,1);
 // the game already shades her: leave her own surfaces alone, but keep the floor under her feet
 if(self>0 && (P.z>Foot.w+14 || abs(N.z)<0.75)) return 1;
 float fade=saturate((Lp.w-len)/(Lp.w*0.4));
 float k=(1-vis)*fade*facing*share;
 float m=1-k*Opt.x; return float4(m,m,m,1);
}
