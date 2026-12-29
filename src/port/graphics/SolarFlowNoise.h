#pragma once
#include <array>
#include <cmath>
#include <algorithm>
// The MIT License
// Copyright (c) 2013 Inigo Quilez; substantial refactoring by 2021 Alalalat.
// Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
// The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
// CPU translation of the user's domain-warped shader, with a molten palette.
namespace SolarFlow {
using V=std::array<float,2>;using C=std::array<float,3>;
inline float fract(float x){return x-std::floor(x);}
inline V hash(V p){return {-1+2*fract(std::sin(p[0]*127.1f+p[1]*311.7f)*43758.5453123f),-1+2*fract(std::sin(p[0]*269.5f+p[1]*183.3f)*43758.5453123f)};}
inline V rotate(V p,float a){return {std::cos(a)*p[0]-std::sin(a)*p[1],std::sin(a)*p[0]+std::cos(a)*p[1]};}
inline float noise(V p){constexpr float k1=.366025404f,k2=.211324865f;float skew=(p[0]+p[1])*k1;V i={std::floor(p[0]+skew),std::floor(p[1]+skew)};float unskew=(i[0]+i[1])*k2;V a={p[0]-i[0]+unskew,p[1]-i[1]+unskew};float m=a[0]>=a[1]?1.0f:0.0f;V o={m,1-m},b={a[0]-o[0]+k2,a[1]-o[1]+k2},c={a[0]-1+2*k2,a[1]-1+2*k2};float sum=0;
 for(int n=0;n<3;n++){V q=n==0?a:n==1?b:c;V cell={i[0]+(n==0?0:n==1?o[0]:1),i[1]+(n==0?0:n==1?o[1]:1)};auto g=hash(cell);float h=std::max(0.0f,.5f-q[0]*q[0]-q[1]*q[1]);sum+=h*h*h*h*(q[0]*g[0]+q[1]*g[1]);}return sum*70;}
inline float fbm(V uv,float time){float f=.5f,frequency=1.75f,amplitude=.5f;V drift=rotate({std::log(time+3),std::log(time+3)/999},time/9999);for(int n=0;n<7;n++){f+=amplitude*noise({frequency*uv[0]-drift[0],frequency*uv[1]-drift[1]});frequency*=2;amplitude*=.5f;}return f;}
inline C normalize(C c){for(auto& v:c)v=v*v*v;float denom=*std::max_element(c.begin(),c.end())+*std::min_element(c.begin(),c.end());for(auto& v:c)v/=std::max(denom,.00001f);return c;}
inline C color(float x,float y,float time){time=std::max(time,.001f);V uv=rotate({x,y*.8f},std::log(time)/-7);C colors[3]={normalize({24,3,.2f}),normalize({26,12,.7f}),normalize({26,22,8})},c={.75f,.75f,.75f};float n=fbm(uv,time),warp=std::log(time+1)+time/60;float f=fbm({uv[0]+n*warp,uv[1]+n*warp},time);for(int a=0;a<3;a++)c[a]+=f*colors[0][a];
 V r=rotate(uv,std::sin(time/11));n=fbm({f*uv[0],f*uv[1]},time);f=fbm({f*r[0]+f*n,f*r[1]+f*n},time);for(int a=0;a<3;a++)c[a]+=f*colors[1][a];
 r=rotate(uv,time/7);n=fbm(uv,time);f=fbm({f*r[0]+f*n*n,f*r[1]+f*n*n},time);for(int a=0;a<3;a++)c[a]+=f*colors[2][a];return normalize(c);}
}
