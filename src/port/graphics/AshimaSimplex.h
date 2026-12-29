#pragma once
#include <array>
#include <cmath>
#include <algorithm>
// Copyright (C) 2011 Ashima Arts. Ian McEwan; maintained by stegu.
// https://github.com/ashima/webgl-noise ; https://github.com/stegu/webgl-noise
// MIT License: Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the Software), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions: The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software. THE SOFTWARE IS PROVIDED AS IS, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
namespace Ashima {
using V=std::array<float,3>;
inline float mod289(float x){return x-std::floor(x/289)*289;}
inline float permute(float x){return mod289(((x*34)+1)*x);}
inline float simplex(V v){float skew=(v[0]+v[1]+v[2])/3;V i,x,g,l,i1,i2;for(int a=0;a<3;a++)i[a]=std::floor(v[a]+skew);float unskew=(i[0]+i[1]+i[2])/6;for(int a=0;a<3;a++)x[a]=v[a]-i[a]+unskew;
 for(int a=0;a<3;a++){g[a]=x[a]>=x[(a+1)%3]?1.0f:0.0f;l[a]=1-g[a];}
 for(int a=0;a<3;a++){i1[a]=std::min(g[a],l[(a+2)%3]);i2[a]=std::max(g[a],l[(a+2)%3]);i[a]=mod289(i[a]);}
 float sum=0;for(int corner=0;corner<4;corner++){V off,p;float d=0;for(int a=0;a<3;a++){off[a]=corner==0?0:corner==1?i1[a]:corner==2?i2[a]:1;p[a]=x[a]-off[a]+corner/6.0f;d+=p[a]*p[a];}
 float h=permute(permute(permute(i[2]+off[2])+i[1]+off[1])+i[0]+off[0]);float j=h-49*std::floor(h/49),xx=std::floor(j/7),yy=std::floor(j-7*xx);float gx=xx*(2.0f/7)-13.0f/14,gy=yy*(2.0f/7)-13.0f/14,gz=1-std::abs(gx)-std::abs(gy);float sh=gz<=0?-1.0f:0.0f;gx+=(std::floor(gx)*2+1)*sh;gy+=(std::floor(gy)*2+1)*sh;float norm=1.792842914f-.853734721f*(gx*gx+gy*gy+gz*gz);float m=std::max(.6f-d,0.0f);sum+=m*m*m*m*(gx*p[0]+gy*p[1]+gz*p[2])*norm;}return 42*sum;
}
inline float tile(float x,float y,float size){float ax=std::max(0.0f,x*size-(size-1)),ay=std::max(0.0f,y*size-(size-1));float a=simplex({x*size,y*size,0}),b=simplex({x*size-size,y*size,0}),c=simplex({x*size,y*size-size,0}),d=simplex({x*size-size,y*size-size,0});return (a+(b-a)*ax)*(1-ay)+(c+(d-c)*ax)*ay;}
inline float texture(float x,float y){float value=0,maxValue=0;for(int i=0;i<6;i++){float amp=std::pow(2.0f,-float(i));value+=amp*tile(x,y,8*float(1<<i));maxValue+=amp;}return std::clamp(.5f*(1+value/(maxValue*.5f)),0.0f,1.0f);}
}
