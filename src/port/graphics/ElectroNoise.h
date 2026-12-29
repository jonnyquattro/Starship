#pragma once
#include <array>
#include <cmath>
#include <algorithm>
// CPU translation of the user-supplied Humus Electro Shadertoy port (WscyWB).
// Simplex noise by Nikita Miropolskiy: https://www.shadertoy.com/view/XsX3zB
// This derivative noise implementation is CC BY-NC-SA 3.0:
// https://creativecommons.org/licenses/by-nc-sa/3.0/
// Attribution required; noncommercial use only; derivatives under the same license.
namespace Electro {
using V=std::array<float,3>;
inline float fract(float x){return x-std::floor(x);}
inline float dot(V a,V b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline V random3(V c){float j=4096*std::sin(dot(c,{17,59.4f,15}));V r;r[2]=fract(512*j);j*=.125f;r[0]=fract(512*j);j*=.125f;r[1]=fract(512*j);for(auto& x:r)x-=.5f;return r;}
inline float simplex(V p){
 constexpr float F=.3333333f,G=.1666667f;float skew=(p[0]+p[1]+p[2])*F;V s,x;
 for(int a=0;a<3;a++)s[a]=std::floor(p[a]+skew);
 float unskew=(s[0]+s[1]+s[2])*G;for(int a=0;a<3;a++)x[a]=p[a]-s[a]+unskew;
 V e,i1,i2;for(int a=0;a<3;a++)e[a]=x[a]-x[(a+1)%3]>=0?1.0f:0.0f;
 for(int a=0;a<3;a++){i1[a]=e[a]*(1-e[(a+2)%3]);i2[a]=1-e[(a+2)%3]*(1-e[a]);}
 float result=0;
 for(int corner=0;corner<4;corner++){
  V offset,local,cell;for(int a=0;a<3;a++){offset[a]=corner==0?0:corner==1?i1[a]:corner==2?i2[a]:1;local[a]=x[a]-offset[a]+corner*G;cell[a]=s[a]+offset[a];}
  float w=std::max(0.0f,.6f-dot(local,local));w*=w;w*=w;result+=w*dot(random3(cell),local);
 }
 return result*52;
}
inline float noise(V p){float sum=0,weight=.5333333f;for(int i=0;i<4;i++){sum+=weight*simplex(p);for(auto& x:p)x*=2;weight*=.5f;}return sum;}
inline V color(float x,float y,float time){
 // mainImage, with fragCoord/resolution inputs normalized for the atlas tile.
 float ux=x*2-1,uy=y*2-1;
 float intensity=noise({x*12+12,y*.5f*12+12,time*.4f*12+12});
 float t=std::clamp(-ux*ux*.16f+.15f,0.0f,1.0f);
 float g=std::pow(std::abs(-intensity*t*2.0f+uy),.2f);
 float value=std::max(0.0f,1-g)*1.78f;value*=value;value*=value;
 float hot=std::clamp(value/2.5f,0.0f,1.0f);
 return {value*(.12f+.88f*hot),value*(.4f+.6f*hot),value};
}
}
