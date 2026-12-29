#pragma once
#include <array>
#include <algorithm>
#include <cmath>
// Surface-material adaptation of the user-supplied Fiery Spikeball/SunSurface shader.
// Shane: https://www.shadertoy.com/view/4lBXzy
// Beautypi workshop: https://www.shadertoy.com/view/MtsSRf
// Fire palette: https://www.shadertoy.com/view/4tlSzl
// CC BY-NC-SA 3.0: https://creativecommons.org/licenses/by-nc-sa/3.0/
// Attribution required, noncommercial only, derivative under the same license.
// Uses generated value noise in place of the unavailable iChannel0 image.
// Uses the surface/temperature functions; does not reproduce the standalone camera ray marcher.
namespace SolarSun {
inline float hash(int x,int y,int z){unsigned h=unsigned(x)*374761393u+unsigned(y)*668265263u+unsigned(z)*2246822519u;h=(h^(h>>13))*1274126177u;return float(h^(h>>16))/4294967295.0f;}
inline float noise(float x,float y,float z){int ix=int(std::floor(x)),iy=int(std::floor(y)),iz=int(std::floor(z));float fx=x-ix,fy=y-iy,fz=z-iz;fx=fx*fx*(3-2*fx);fy=fy*fy*(3-2*fy);fz=fz*fz*(3-2*fz);float value=0;for(int k=0;k<2;k++)for(int j=0;j<2;j++)for(int i=0;i<2;i++)value+=hash(ix+i,iy+j,iz+k)*(i?fx:1-fx)*(j?fy:1-fy)*(k?fz:1-fz);return value;}
inline float relief(float x,float z){float qx=x*.5f,qy=z*.5f,h=0,s=.5f;for(int i=0;i<6;i++){h+=s*.5f*(std::sin(qx)+std::sin(qy));float nx=(1.6f*qx+1.2f*qy)*.85f+2.41f,ny=(-1.2f*qx+1.6f*qy)*.85f+8.13f;qx=nx;qy=ny;s*=.48f+.2f*h;}return h*2;}
inline std::array<float,3> color(float x,float z){
 float h=relief(x,z),fine=.57f*noise(x*3.0625f,1,z*3.0625f)+.28f*noise(x*6.25f,2,z*6.25f)+.15f*noise(x*12.5f,4,z*12.5f);
 float density=std::clamp(.3f+h*.4f+fine*.4f,0.0f,1.0f),temperature=1400+1300*density;
 std::array<float,3> wavelengths={7.4f,5.6f,4.4f},c;
 for(int a=0;a<3;a++){float w=wavelengths[a];float L=std::pow(w,5.0f)*(std::exp(1.43876719683e5f/(temperature*w))-1);c[a]=(1-std::exp(-5e8f/L))*(.35f+1.4f*density*density);}return c;
}
}
