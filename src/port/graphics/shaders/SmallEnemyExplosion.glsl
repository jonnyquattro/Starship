// User-provided volumetric explosion, based on Roman Komary and huwb.
// Game adaptation: bounded marching, one-shot age, no demo camera/background.
float seHash(float n){return fract(cos(n)*41415.92653);}
vec2 seHash2(float n){return fract(sin(vec2(n,n+1.))*vec2(13.5453123,31.1459123));}
float seNoise(vec3 x){vec3 p=floor(x),f=fract(x);f=f*f*(3.-2.*f);vec2 uv=p.xy+vec2(37,17)*p.z+f.xy;vec2 rg=getTextureSample(rasterizerFragInfo.textureIndex,(uv+.5)/256.).yx;return mix(rg.x,rg.y,f.z);}
float seFbm(vec3 p,vec3 dir){float f=0.,amp=.5;vec3 q=p-dir;for(int i=0;i<5;i++){f+=amp*seNoise(q);q=q*(i==1?2.03:i==2?2.01:2.02)-dir;amp*=.5;}return f;}
vec4 smallEnemyExplosion(vec2 uv,float age){
 float time=.18+age*.36; /* Visible ignition from the first native explosion frame. */if(time>1.25)return vec4(0);vec3 offsets[5],directions[5];float delays[5];offsets[0]=vec3(0);directions[0]=vec3(0,.7,0);delays[0]=0.;float maxDelay=0.;
 for(int k=1;k<5;k++){float seed=3.*float(k-1);vec2 phi=seHash2(seed)*vec2(6.283185,3.14159265*.75);vec3 d=vec3(sin(phi.y)*cos(phi.x),cos(phi.y),sin(phi.y)*sin(phi.x));offsets[k]=.7*d;directions[k]=normalize(d);delays[k]=.25*seHash(seed);maxDelay=max(maxDelay,delays[k]);}
 for(int k=1;k<5;k++)delays[k]*=.25/max(maxDelay,.0001);
 vec3 ro=vec3(0,0,-5),rd=normalize(vec3((uv-.5)*5.,1.3));float b=dot(ro,rd),disc=b*b-dot(ro,ro)+6.25;if(disc<0.)return vec4(0);float near=-b-sqrt(disc),far=-b+sqrt(disc),stride=(far-near)/40.;float dist=max(near,0.);vec4 sum=vec4(0);
 float normalizedTime=clamp(time/1.25,0.,1.),cooling=1.-normalizedTime;float bright=1.6+3.6*cooling*cooling+7.*exp(-38.*normalizedTime);
 for(int step=0;step<40;step++){
  if(dist>=far || sum.a>=.98)break;vec3 pos=ro+rd*dist;vec4 sampleColor=vec4(0);
  for(int k=0;k<5;k++){
   float localTime=time-delays[k];if(localTime<=0. || localTime>1.)continue;
   vec3 p=pos-offsets[k]*sin(clamp(time/1.25,0.,1.)*2.1);float r=1.18*length(p)/1.75;if(r>=1.)continue;r=max(r,.001);
   float den=1.45+(1.65+1.45)*log(max(localTime,.001))*r-(2.5+1.45)*pow(localTime,1.9)/r;if(den<=-3.)continue;
   vec3 dir=directions[k]*(33.7*float(k)-2.6/(sin(min(localTime*3.,1.57))+.3));p=-2.55*p/max(dot(p,p)*1.18,.0001);float raw=(den+4.*seFbm(p,dir))*1.2*(1.-smoothstep(.7,1.,r));den=clamp(raw,0.,1.);if(den<=.001)continue;
   float radiusLight=clamp(r*(1.3+raw),0.,1.);float smoke=clamp(smoothstep(.2,.95,radiusLight)+smoothstep(.4,1.,localTime)*.45,0.,1.);
   vec3 color=mix(vec3(1.25,.60,.14),vec3(.065,.072,.075),smoke);color+=vec3(1.,.9,.55)*exp(-38.*time)*3.;color*=mix(1.,.17,den*smoke);color+=vec3(1.,.42,.035)*pow(max(1.-radiusLight,0.),3.)*(1.-smoke)*.8;color*=bright;
   float alpha=den*.68*(1.-r*r);alpha*=.4+alpha;sampleColor.rgb+=color*alpha*(1.-sampleColor.a);sampleColor.a+=alpha*(1.-sampleColor.a);
  }
  sum.rgb+=sampleColor.rgb*(1.-sum.a);sum.a+=sampleColor.a*(1.-sum.a);dist+=stride;
 }
 float fade=1.-smoothstep(2.4,2.98,age);vec3 color=sum.rgb/max(sum.a,.001);color=1.-exp(-max(color,vec3(0))*1.12);return vec4(color,sum.a*fade);
}
