// User-supplied fractal planet studies, adapted to anchored world sky geometry.
// No demo camera, independent starfield, or uninitialized march/noise state.
#ifndef STARSHIP_PROCEDURAL_PLANETS
#define STARSHIP_PROCEDURAL_PLANETS
bool plVenom,plCloudWorld;float plTime,plId,plCol,plCoast;
mat2 plRot(float a){float s=sin(a),c=cos(a);return mat2(c,s,-s,c);}
float plKset(int count,vec3 p,vec3 q,float scale,float c){
 p.xz*=plRot(plTime*(plVenom?.025:.015));p=(p+q)*scale;float sum=0.,previous=0.;
 for(int i=0;i<count;i++){p=abs(p)/max(dot(p,p),.00001)-c;float lengthNow=length(p);sum+=exp(-abs(lengthNow-previous));previous=lengthNow;}return sum*.08;
}
float plClouds(vec3 p,vec3 direction){p-=.1*direction;p.y*=3.;float a=0.,b=0.;for(int i=0;i<15;i++){p-=.05*direction;a+=plKset(20,p,vec3(1.7,3,.54),.3,.95);b+=plKset(18,p,vec3(1.2,1.7,1.4),.2,.85);}return pow(max(a*.045,0.),10.)-pow(max(b*.055,0.),15.);}
float plDE(vec3 p){float a=plKset(6,p,vec3(.523,1.547,.754),.2,.9),b=plKset(8,p,vec3(.723,1.247,.354),.2,.8)*.7,c=plKset(10,p,vec3(1.723,.347,.754),.3,.6)*.5;plCol=pow(max(a+b+c,0.),5.);float land=length(p)-3.-a*.8-b*.1,water=length(p)-3.31,d=min(land,water);plId=step(water,d)+step(land,d)*2.;plCoast=max(0.,.03-abs(land-water))/.03;return d*.8;}
vec3 plNormal(vec3 p){float d=plDE(p);return normalize(vec3(plDE(p+vec3(.001,0,0)),plDE(p+vec3(0,.001,0)),plDE(p+vec3(0,0,.001)))-d);}
float plCloudDE(vec3 p,vec3 dir){return length(p)-plClouds(p,dir)*.05;}
vec3 plCloudNormal(vec3 p,vec3 dir){float d=plCloudDE(p,dir);return normalize(vec3(plCloudDE(p+vec3(.05,0,0),dir),plCloudDE(p+vec3(0,.05,0),dir),plCloudDE(p+vec3(0,0,.05),dir))-d);}
float plShadow(vec3 p){vec3 l=normalize(vec3(2,.5,-.5));float t=.1,s=1.;for(int i=0;i<10;i++){float d=plDE(p+l*t);t+=max(d,.001);s=min(s,20.*d/max(t,.001));if(s<.001)break;}return clamp(s,0.,1.);}
vec3 plColor(float id,vec3 p,float surfaceColor,float coast){
 float k=smoothstep(0.,.7,plKset(9,p,vec3(.63,.7,.54),.1,.8));float polar=pow(min(1.,abs(p.y*.4+k*.3-.1)),10.);
 vec3 land,water;
 if(plVenom){land=mix(vec3(.025,.028,.009),vec3(.09,.065,.008),k);water=vec3(.012,.018,.006)*(surfaceColor+.5);land+=vec3(.32,.13,.012)*smoothstep(.35,.75,k)*.65+vec3(.85,.45,.025)*smoothstep(.6,.93,k)*1.25;water+=vec3(.25,.16,.012)*smoothstep(.05,.75,coast)*.35;land=mix(land,vec3(.025,.025,.008),polar*.7);water=mix(water,vec3(.012,.018,.006),polar*.7);}
 else if(plCloudWorld){land=mix(vec3(.16,.23,.20),vec3(.42,.47,.35),k);water=vec3(.065,.20,.24)*(surfaceColor+.65);land=mix(land,vec3(.56,.62,.58),polar*.6);water=mix(water,vec3(.32,.45,.47),polar*.5);}
 else{land=mix(vec3(.6,1,.5),vec3(.6,.2,0),k);water=vec3(0,.4,.8)*(surfaceColor+.5)+coast*.7;land=mix(land,vec3(1),polar);water=mix(water,vec3(1.5),polar);land*=surfaceColor*3.;}
 return water*step(abs(id-1.),.1)+land*step(abs(id-2.),.1);
}
vec4 proceduralPlanet(vec2 uv,float clock,uint style){
 bool venom=style==1u;plCloudWorld=style==2u;plVenom=venom;plTime=clock;vec3 from=vec3(0,0,-10),dir=normalize(vec3(uv*.4,1.1));float t=0.,d=1.,g=0.;vec3 p=from;
 for(int i=0;i<60;i++){p=from+dir*t;d=plDE(p);t+=max(d,.001);if(t>50. || d<.001)break;g+=smoothstep(-4.,1.,p.x);}
 vec3 color=vec3(0);float alpha=0.;
 if(d<.001){p-=dir*.002;float id=plId,surfaceColor=plCol,coast=plCoast;vec3 base=plColor(id,p,surfaceColor,coast),n=plNormal(p),l=normalize(vec3(2,.5,-.5));float sh=plShadow(p),diff=max(0.,dot(l,n))*(venom?.75:.7)*sh;float spec=pow(max(0.,dot(reflect(l,n),dir)),venom?12.:10.)*(venom?.08:.5*(.3+step(abs(id-1.),.1)));color=base*((venom?.025:.05)+diff)+spec;
 float cloud=plClouds(p,dir);vec3 cn=plCloudNormal(p,dir);float lit=max(0.,dot(l,cn));
 if(venom){float detail=plKset(8,p,vec3(.8,1.4,.6),.22,.85),v=smoothstep(.15,.65,detail);vec3 c=mix(vec3(.012,.018,.004),vec3(.48,.19,.012),smoothstep(.2,.6,v));c=mix(c,vec3(.95,.62,.045),smoothstep(.5,.85,v));c*= (.28+lit*1.25)*1.65;color=mix(color,c,clamp(cloud*.72,0.,1.));float rim=pow(1.-max(0.,dot(n,-dir)),3.5);color+=vec3(.36,.24,.018)*rim*.42;}
 else if(plCloudWorld){
  float detail=plKset(8,p,vec3(.8,1.4,.6),.22,.85);
  float coverage=clamp(cloud*1.1+smoothstep(.25,.65,detail)*.35,0.,1.);
  vec3 cloudColor=mix(vec3(.28,.40,.44),vec3(.88,.88,.73),clamp(lit*.75+.25,0.,1.));
  color=mix(color+base*.12,cloudColor*(.5+lit*.55),coverage);
 }else color=mix(color,vec3(.1)+vec3(1.3)*lit,clamp(cloud,0.,1.));alpha=1.;
 }
 g/=60.;vec3 atmosphere=(venom?vec3(.48,.3,.018):plCloudWorld?vec3(.24,.40,.45):vec3(.4,.65,.9))*(pow(g,1.3)+pow(g,1.7)*.5)*(venom?.12:plCloudWorld?.18:.5);color+=atmosphere;alpha=max(alpha,clamp(length(atmosphere)*2.,0.,.7));return vec4(color*.85,alpha);
}
#endif
