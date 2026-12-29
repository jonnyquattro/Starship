#pragma once
#include <cmath>
#include <algorithm>
// Seascape, Alexander Alekseev/TDM (2014), supplied by user.
// CC BY-NC-SA 3.0 https://creativecommons.org/licenses/by-nc-sa/3.0/
namespace SeaWaves {
inline float hash(float x,float y){float h=std::sin(x*127.1f+y*311.7f)*43758.5453123f;return h-std::floor(h);}
inline float noise(float x,float y){float ix=std::floor(x),iy=std::floor(y),fx=x-ix,fy=y-iy;fx=fx*fx*(3-2*fx);fy=fy*fy*(3-2*fy);return -1+2*((hash(ix,iy)*(1-fx)+hash(ix+1,iy)*fx)*(1-fy)+(hash(ix,iy+1)*(1-fx)+hash(ix+1,iy+1)*fx)*fy);}
inline float octave(float x,float y,float choppy){float n=noise(x,y);x+=n;y+=n;float wx=1-std::abs(std::sin(x)),wy=1-std::abs(std::sin(y));wx=wx*(1-wx)+std::abs(std::cos(x))*wx;wy=wy*(1-wy)+std::abs(std::cos(y))*wy;return std::pow(1-std::pow(wx*wy,.65f),choppy);}
inline float height(float x,float z,float time){z-=time*6.0f;float calm=std::clamp((noise(x*.04f,z*.04f)+1)*.5f,0.0f,1.0f);calm=std::clamp((calm-.25f)/.45f,0.0f,1.0f);calm=.25f+.75f*calm*calm*(3-2*calm);x*=1.5f;z*=2;float frequency=.11f,amp=.6f,choppy=2.5f,h=0,t=1+time*.8f;for(int i=0;i<3;i++){h+=(octave((x+t)*frequency,(z+t)*frequency,choppy)+octave((x-t)*frequency,(z-t)*frequency,choppy))*amp;float nx=1.6f*x+1.2f*z,nz=-1.2f*x+1.6f*z;x=nx;z=nz;frequency*=1.9f;amp*=.14f;choppy=choppy*.8f+.2f;}return (h-.6f)*.24f*calm;}
}
