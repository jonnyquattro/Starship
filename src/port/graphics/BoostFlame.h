#pragma once
#include <array>
#include <utility>
#include <cmath>
#include <algorithm>
// CPU atlas adaptation of the user-supplied 3cyBWR shader and Common tab.
// Fire: Trisomie21 (lsf3RH); Perlin: ikuto (lt3BWM);
// vesica SDF: Inigo Quilez (XtVfRW); Mach diamonds: xingyzt (WdGBDc).
namespace BoostFlame {
inline float fract(float x){return x-std::floor(x);}
inline float mix(float a,float b,float t){return a+(b-a)*t;}
inline float smooth(float a,float b,float x){float t=std::clamp((x-a)/(b-a),0.0f,1.0f);return t*t*(3-2*t);}
inline float hash(float p){float v=fract(p*.1031f);float d=3*v*(v+19.19f);v+=d;return fract(2*v*v);}
inline float perlin(float p){float i=std::floor(p),f=p-i,w=f*f*f*(f*(6*f-15)+10);auto grad=[](float h,float x){return (int(1e4f*h)&1)?-x:x;};return mix(grad(hash(i),f),grad(hash(i+1),f-1),w)*2;}
inline float snoise(std::array<float,3> uv,float res){
 float a[3],b[3],f[3];for(int i=0;i<3;i++){uv[i]*=res;a[i]=std::floor(uv[i]-res*std::floor(uv[i]/res));b[i]=std::floor(uv[i]+1-res*std::floor((uv[i]+1)/res));f[i]=fract(uv[i]);f[i]=f[i]*f[i]*(3-2*f[i]);}
 float layer[2];for(int z=0;z<2;z++){float v[4];
 for(int j=0;j<4;j++){float n=((j&1)?b[0]:a[0])+100*((j&2)?b[1]:a[1])+1000*(z?b[2]:a[2]);v[j]=fract(std::sin(n*.1f)*1000);}
 layer[z]=mix(mix(v[0],v[1],f[0]),mix(v[2],v[3],f[0]),f[1]);}return mix(layer[0],layer[1],f[2])*2-1;
}
inline float vesica(float x,float y,float r,float d){float px=std::abs(y),py=std::abs(x),b=std::sqrt(r*r-d*d);return (px-b)*d>py*b?std::hypot(px-b,py)*(d<0?-1:1):std::hypot(px,py+d)-r;}
inline float smin(float a,float b,float k){float h=std::clamp(.5f+.5f*(b-a)/k,0.0f,1.0f);return mix(b,a,h)-k*h*(1-h);}
inline float shell(float x,float y){return smin(vesica(x,y,1,.8f),std::min(vesica(x,y+.8f,1,.8f),vesica(x,y-.8f,1,.8f)),.15f);}
inline std::array<float,3> mach(float x,float y,float time){
 float top=y;float ux=(x*2-1)*.5f*1.8f,uy=-(y*2-1)*1.8f;
 for(auto pair:{std::pair{.5f,.03f},std::pair{7.0f,.01f},std::pair{67.0f,.01f},std::pair{101.0f,.01f}})uy+=pair.second*perlin(time*pair.first+top)*(.5f+top);
 ux+=.03f*(.2f-std::abs(uy))*perlin(time*3);
 float py=uy+.4f;py=py-.8f*std::floor(py/.8f)-.4f;
 float diamonds=std::max(smin(vesica(ux,py-.4f,.3f,.15f),std::max(vesica(ux,py+.4f,.85f,.7f),0.0f)+.05f*(1-2*std::abs(py-.1f)),.1f),0.0f);
 float exhaust=shell(ux,py),outside=exhaust>0?1.0f:0.0f,inside=1-outside;
 float soutside=smooth(-.1f,.1f,exhaust),sinside=1-soutside;
 float d=std::abs(smin(exhaust,-diamonds,-.03f));float lum=std::pow(std::clamp(1-d*(2*inside+5*outside/(top+.4f)),0.0f,1.0f),.9f*inside+1.5f*outside);
 if(y>=.75f)return {0,0,0};return {lum*(1.05f*sinside+1.4f*soutside)-diamonds,lum*(sinside+soutside-top*.2f)-diamonds,lum*(1.4f*sinside+1.8f*soutside-top*.6f)-diamonds};
}
inline std::array<float,3> color(float x,float y,float time){
 // Boost input owns thrust instead of the demo's automatic sine oscillation.
 constexpr float thrust=.9f;float px=(x-.5f)*.5f,py=y-.8f;
 float radius=std::hypot(px,py),value=3-6*radius;std::array<float,3> coord={std::atan2(px,py)/6.2832f+.5f,radius*.4f,.5f};
 for(int i=1;i<=7;i++){float power=float(1<<i);value+=1.5f/power*snoise({coord[0],coord[1]-time*std::pow(thrust,.2f),coord[2]+time*.2f*thrust},power*16);}
 float angle=.01f*(1-thrust*2),mask=1-smooth(angle,angle+.1f,coord[0])*smooth(1-angle,1-.1f-angle,coord[0]);
 mask=py<-.05f?mask:0;mask*=std::max(0.0f,thrust-coord[1]*3*thrust)*.9f*(2-thrust);value*=mask;
 auto m=mach(x,y,time*thrust*4);float pos=std::max(value,0.0f);
 return {value+m[0]*thrust*mask,pos*pos*(1-.25f*thrust)+std::pow(std::max(m[1],0.0f),2.0f)*(1-.25f*thrust)*thrust*mask,pos*pos*pos*(.15f+.65f*thrust)+std::pow(std::max(m[2],0.0f),3.0f)*(.15f+.65f*thrust)*thrust*mask};
}
}
