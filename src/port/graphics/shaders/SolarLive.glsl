// Solar material adaptation: Shane/Beautypi sun-surface reference supplied by user.
// https://www.shadertoy.com/view/4lBXzy ; https://www.shadertoy.com/view/MtsSRf
// Palette: https://www.shadertoy.com/view/4tlSzl
// CC BY-NC-SA 3.0 https://creativecommons.org/licenses/by-nc-sa/3.0/
// Generated noise replaces the reference's unavailable iChannel0 noise image.
#ifndef STARSHIP_SOLAR_LIVE
#define STARSHIP_SOLAR_LIVE
float solarHash(vec3 p){return fract(sin(dot(p,vec3(17,1527,113)))*43758.5453);}
float solarNoise(vec3 p){vec3 i=floor(p),f=fract(p);f=f*f*(3-2*f);return mix(mix(mix(solarHash(i),solarHash(i+vec3(1,0,0)),f.x),mix(solarHash(i+vec3(0,1,0)),solarHash(i+vec3(1,1,0)),f.x),f.y),mix(mix(solarHash(i+vec3(0,0,1)),solarHash(i+vec3(1,0,1)),f.x),mix(solarHash(i+vec3(0,1,1)),solarHash(i+vec3(1,1,1)),f.x),f.y),f.z);}
float solarFpn(vec3 p){return solarNoise(p*.06125)*.57+solarNoise(p*.125)*.28+solarNoise(p*.25)*.15;}
float solarSurface(vec2 p){float h=0,s=.5;vec2 q=p*.5;for(int i=0;i<6;i++){h+=s*.5*(sin(q.x)+sin(q.y));q=mat2(1.6,-1.2,1.2,1.6)*q*.85+vec2(2.41,8.13);s*=.48+.2*h;}return h*2;}
vec3 solarPalette(float intensity){float T=1400+1300*intensity;vec3 L=vec3(7.4,5.6,4.4);L=pow(L,vec3(5))*(exp(1.43876719683e5/(T*L))-1);return 1-exp(-5e8/L);}
void solarMaterial(vec3 world,float time,out vec3 color,out vec3 glow,out vec2 detail){
 vec3 p=world*.3;p.z-=time*2.16;
 // Slowly rolling large currents and fast fine turbulence have independent motion.
 vec2 current=p.xz+vec2(sin(p.z*.23+time*.27),cos(p.x*.2-time*.19))*.7;
 float surface=solarSurface(current),fine=solarFpn(p*50+vec3(time*4,time*6,time*25));
 float heat=clamp(.36+surface*.27+fine*.42,0,1);
 vec3 fire=solarPalette(heat);float hot=smoothstep(.55,.95,heat);
 color=fire*(.16+.28*heat)*.7225;glow=fire*(.2+pow(hot,2)*5.0)*.7225;
 float nx=solarFpn((p+vec3(.018,0,0))*50+time*25)-fine;
 float nz=solarFpn((p+vec3(0,0,.018))*50+time*25)-fine;
 detail=vec2(nx,nz)*.5;
}
#endif
