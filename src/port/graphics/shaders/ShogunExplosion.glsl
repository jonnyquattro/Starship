// User-supplied supernova adaptation based on Duke MdKXzc, MsVXWW, MdtGRl,
// otaviogood ld2SzK and Shane Xsc3R4. CC BY-NC-SA 3.0.
// https://creativecommons.org/licenses/by-nc-sa/3.0/
// Standalone stars/keyboard/mouse omitted; procedural coherent noise replaces iChannel0/2.
float sgHash(vec3 p){uvec3 q=uvec3(ivec3(p));uint h=q.x*1597334677u+q.y*3812015801u+q.z*2798796415u;h^=h>>16;h*=2246822519u;h^=h>>13;return float(h>>8)/16777216.;}
float sgNoise(vec3 p){vec3 b=floor(p),f=fract(p);f=f*f*(3.-2.*f);return 1.-.82*mix(mix(mix(sgHash(b),sgHash(b+vec3(1,0,0)),f.x),mix(sgHash(b+vec3(0,1,0)),sgHash(b+vec3(1,1,0)),f.x),f.y),mix(mix(sgHash(b+vec3(0,0,1)),sgHash(b+vec3(1,0,1)),f.x),mix(sgHash(b+vec3(0,1,1)),sgHash(b+vec3(1)),f.x),f.y),f.z);}
float sgSpiral(vec3 p,float time){float n=1.1-mod(time*.1,-2.),frequency=1.;const float scale=1.1/sqrt(3.25);for(int i=0;i<8;i++){n-=abs(sin(p.y*frequency)+cos(p.x*frequency))/frequency;p.xy+=vec2(p.y,-p.x)*1.5;p.xy*=scale;p.xz+=vec2(p.z,-p.x)*1.5;p.xz*=scale;frequency*=1.45;}return n;}
float sgMap(vec3 p,float time){float a=time*.2;p.xz=cos(a)*p.xz+sin(a)*vec2(p.z,-p.x);float scale=sqrt(max(.05,1.+mod(time*.1,-1.)));vec3 q=p/scale;float d=length(q)-4.+sgNoise(q*20.)*.4+sgSpiral(q.zxy*.6+300.,time)*3.;return abs(d*scale)+.06+scale*.0175;}
vec3 sgColor(float density,float radius){return mix(vec3(2.4,.2,.8),vec3(.4,.15,.1),density)*mix(2.*vec3(.53,2.04,2.55),1.8*vec3(.48,.53,.5),min((radius+.05)/.9,1.6));}
vec4 shogunExplosion(vec2 uv,float age){
 vec3 ro=vec3(0,0,-5),rd=normalize(vec3((uv-.5)*3.,1.3));float b=dot(rd,ro),delta=b*b-dot(ro,ro)+10.;if(delta<0.)return vec4(0);
 float near=-b-sqrt(delta),far=-b+sqrt(delta),t=max(0.,near),density=0.,ld=0.;vec4 sum=vec4(0);
 for(int i=0;i<64;i++){
  if(t>far || t>20. || sum.a>.99 || density>.99)break;
  vec3 pos=ro+t*rd;float d=sgMap(pos,age+.5),radius=max(length(pos),.01);
  sum.rgb+=vec3(.67,.95,1.)/(radius*radius*13.)/85.+vec3(.2,.7,.9)*exp(-radius*radius*radius*.06)/25.;
  if(d<.11){ld=.11-d;float weight=(1.-density)*ld;density+=weight+1./500.;vec4 col=vec4(sgColor(density,radius),density);sum+=sum.a*vec4(sum.rgb,.2)*.9/radius;col.a*=.25;col.rgb*=col.a;sum+=col*(1.-sum.a);}
  density+=1./70.;float jitter=.8+.08*sgHash(vec3(floor(uv*vec2(280,120)),float(i)+floor(age*30.)));t+=max(abs(d)*jitter*.1*max(min(radius,length(ro)),.1),.01);
 }
 sum*=exp(-ld*1.2)*.9;sum=clamp(sum,0.,1.);sum.rgb=sum.rgb*sum.rgb*(3.-2.*sum.rgb);
 vec3 color=max(vec3(0),sum.rgb*2.2-.004);color=(color*(6.5*color+.2))/(color*(5.5*color+2.7)+.6);
 float fade=smoothstep(0.,.12,age)*(1.-smoothstep(3.5,5.,age));float edge=1.-smoothstep(.42,.5,length(uv-.5));
 return vec4(color*fade*edge,clamp(max(sum.a,max(color.r,max(color.g,color.b))),0.,1.)*fade*edge);
}
