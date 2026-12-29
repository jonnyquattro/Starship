// Star Nest by Pablo Roman Andrioli. MIT License.
// Warp-zone adaptation: no mouse animation; native game camera supplies the view.
// Lens Flare Example by peterekepeter, public domain (Unlicense).
float wnNoise(float t){return getTextureSample(rasterizerFragInfo.textureIndex,vec2(t,0)/256.).r;}
vec3 wnRotate(vec3 v,vec2 r){vec4 t=sin(vec4(r,r+1.5707963268));float g=dot(v.yz,t.yw);return vec3(v.x*t.z-g*t.x,v.y*t.w-v.z*t.y,v.x*t.x+g*t.z);}
vec3 wnFlare(vec2 uv,vec2 pos){
 vec2 main=uv-pos,uvd=uv*length(uv);float ang=atan(main.x,main.y),dist=pow(length(main),.1);
 float f0=1./(length(main)*16.+1.);f0+=f0*(sin(wnNoise(sin(ang*2.+pos.x)*4.-cos(ang*3.+pos.y))*16.)*.1+dist*.1+.8);
 float f2=.25/(1.+32.*pow(length(uvd+.8*pos),2.)),f22=.23/(1.+32.*pow(length(uvd+.85*pos),2.)),f23=.21/(1.+32.*pow(length(uvd+.9*pos),2.));
 vec2 x=mix(uv,uvd,-.5);float f4=max(.01-pow(length(x+.4*pos),2.4),0.)*6.,f42=max(.01-pow(length(x+.45*pos),2.4),0.)*5.,f43=max(.01-pow(length(x+.5*pos),2.4),0.)*3.;
 x=mix(uv,uvd,-.4);float f5=max(.01-pow(length(x+.2*pos),5.5),0.)*2.,f52=max(.01-pow(length(x+.4*pos),5.5),0.)*2.,f53=max(.01-pow(length(x+.6*pos),5.5),0.)*2.;
 x=mix(uv,uvd,-.5);float f6=max(.01-pow(length(x-.3*pos),1.6),0.)*6.,f62=max(.01-pow(length(x-.325*pos),1.6),0.)*3.,f63=max(.01-pow(length(x-.35*pos),1.6),0.)*5.;
 vec3 c=vec3(f2+f4+f5+f6,f22+f42+f52+f62,f23+f43+f53+f63)*1.3-vec3(length(uvd)*.05)+vec3(f0);
 return max(c,vec3(0));
}
vec3 warpNest(vec2 coord,float clock){
 float aspect=globalUniform.renderWidth/max(globalUniform.renderHeight,1.);vec2 uv=coord-.5;uv.y/=aspect;
 vec3 dir=vec3(uv*1.2,1.);float time=clock*.01+.25;vec3 center=vec3(time*2.,time,-2.);vec3 from=vec3(0,0,-15)+center;
 vec3 normal=normalize(center-from);float denom=dot(dir,normal);vec3 hit=from+dir*(dot(center-from,normal)/max(denom,.00001));vec3 pos=center-hit;float intensity=dot(pos,pos);vec3 v=vec3(0);
 if(intensity>1.2*1.2){intensity=1./max(intensity,.000001);dir=mix(dir,pos*sqrt(intensity),intensity);
 float s=.1,fade=1.;for(int r=0;r<10;r++){vec3 p=from+s*dir*.5;p=abs(vec3(1)-mod(p,vec3(2)));float pa=0,a=0;
 for(int i=0;i<12;i++){p=abs(p)/max(dot(p,p),1e-7)-.57;a+=abs(length(p)-pa);pa=length(p);}
 float dm=max(0.,1.-a*a*.001);a*=a*a;if(r>6)fade*=1.-dm;v+=fade;v+=vec3(s,s*s,s*s*s*s)*a*.0015*fade;fade*=.73;s+=.2;}
 }
 vec2 flareUV=coord-.5;flareUV.x*=aspect;
 // The source shares the exact vortex center. White mist fills the dark core,
 // fading locally so the surrounding lensed stars retain their existing color.
 vec3 flare=wnFlare(flareUV,vec2(0))*vec3(.6,.8,1.)*.11;
 float radius=length(flareUV)/1.69; // Scale white core and existing blue envelope together.
 float mist=1.-smoothstep(.09,.28,radius);
 mist=mist*mist*(3.-2.*mist);
 // Broader blue envelope outside the white core; zero contribution at the edges.
 float blueHalo=1.-smoothstep(.14,.36,radius);
 vec3 background=v*.01+flare;
 background=mix(background,vec3(.12,.38,.95),blueHalo*.65);
 return mix(background,vec3(1.35,1.4,1.45),mist);
}
