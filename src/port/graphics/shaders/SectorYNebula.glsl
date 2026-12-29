// User-supplied Sector Y nebula shader, adapted to world-oriented sky directions.
// Integer hash keeps shared noise-cell corners identical after GPU optimization.
float syHash(vec2 p){uvec2 q=uvec2(ivec2(p));uint h=q.x*1597334677u+q.y*3812015801u;h^=h>>16;h*=2246822519u;h^=h>>13;h*=3266489917u;h^=h>>16;return float(h>>8)*(1./16777216.);}
float syNoise(vec2 p){vec2 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);return mix(mix(syHash(i),syHash(i+vec2(1,0)),f.x),mix(syHash(i+vec2(0,1)),syHash(i+vec2(1)),f.x),f.y);}
float syFbm(vec2 p){float v=0.,a=.5;mat2 r=mat2(.8,-.6,.6,.8);for(int i=0;i<6;i++){v+=a*syNoise(p);p=r*p*2.03+vec2(12.7,7.3);a*=.5;}return v;}
float syStars(vec2 uv){vec2 g=uv*110.,id=floor(g),f=fract(g)-.5,offset=vec2(syHash(id+17.),syHash(id+31.))-.5;float d=length(f-offset*.7);return (1.-smoothstep(0.,.045,d))*step(.985,syHash(id));}
float syBezier(vec2 p,vec2 a,vec2 b,vec2 c,out float position){float d=100.;position=0.;for(int i=0;i<=48;i++){float t=float(i)/48.,s=1.-t;vec2 q=s*s*a+2.*s*t*b+t*t*c;float v=length(p-q);if(v<d){d=v;position=t;}}return d;}
// Continuous distance along a sampled curve keeps tapered flame tips smooth.
float syStroke(vec2 p,vec2 a,vec2 b,vec2 c,out float position){
 float best=100.;position=0.;vec2 previous=a;
 for(int i=1;i<=32;i++){float t=float(i)/32.,s=1.-t;vec2 q=s*s*a+2.*s*t*b+t*t*c,segment=q-previous;
  float along=clamp(dot(p-previous,segment)/max(dot(segment,segment),1e-8),0.,1.);
  float d=length(p-mix(previous,q,along));if(d<best){best=d;position=(float(i-1)+along)/32.;}previous=q;
 }return best;
}
vec3 sectorNebula(vec3 direction,float clock,float approach,uint sector){
 bool sectorX=sector==1u,sectorZ=sector==2u;
 vec3 rd=normalize(direction);vec2 uv=vec2(atan(rd.x,-rd.z),asin(clamp(rd.y,-1.,1.)))/1.6;
 vec2 starUV=uv;float progress=clamp(approach,0.,1.);progress=progress*progress*(3.-2.*progress);
 uv*=2./mix(.35,1.,progress); // Approach the nebula without moving or enlarging the stars.
 if(sectorZ){float a=-.34,c=cos(a),s=sin(a);uv=mat2(c,s,-s,c)*uv;uv*=vec2(1./1.18,1.22)/.75;}
 float t=clock*(sectorZ?.22:.10);vec2 warp=vec2(syFbm(uv*3.2+vec2(t,-t*.4)),syFbm(uv*3.2+vec2(8.4,3.1)+vec2(-t*.5,t)));
 vec2 p=uv+(warp-.5)*(sectorZ?.13:.075);float n1=syFbm(p*4.+vec2(t*.2,0)),n2=syFbm(p*13.+vec2(0,-t)),n3=syFbm(p*34.+vec2(t,-t));
 float envelope=exp(-dot(p*vec2(1.1,1.4),p*vec2(1.1,1.4))*3.5);float cloud=envelope*(.35+n1*.9+n2*.25);
 float cavities=syFbm(p*6.+warp*2.+vec2(t*.2,-t*.3));cloud*=smoothstep(.18,.72,cavities);
 vec2 joint=sectorX?vec2(0):vec2(.015,-.035);float s0,s1,s2;
 float d0,d1,d2;
 if(sectorX){
  d0=syBezier(p,vec2(-.32,-.30),vec2(.025,.015),vec2(.32,.30),s0);
  d1=syBezier(p,vec2(-.32,.30),vec2(-.025,-.015),vec2(.32,-.30),s1);
  d2=100.;s2=0.;
 }else if(sectorZ){
  // Three connected, gently curved plasma streams form the letter Z.
  d0=syStroke(p,vec2(-.38,.22),vec2(-.02,.40),vec2(.38,.28),s0);
  d1=syStroke(p,vec2(.38,.28),vec2(-.01,-.04),vec2(-.38,-.24),s1);
  d2=syStroke(p,vec2(-.38,-.24),vec2(.03,-.38),vec2(.40,-.21),s2);
 }else{
  d0=syBezier(p,vec2(-.33,-.35),vec2(-.04,-.17),joint,s0);
  d1=syBezier(p,joint,vec2(-.015,.17),vec2(-.17,.33),s1);
  d2=syBezier(p,joint,vec2(.19,.065),vec2(.36,.27),s2);
 }
 float w0=mix(.006,.037,smoothstep(0.,.8,s0)),w1=mix(.042,.004,smoothstep(.05,1.,s1)),w2=mix(.045,.007,smoothstep(0.,1.,s2));
 if(sectorX){w0=mix(.006,.070,pow(max(sin(s0*3.14159265),0.),2.));w1=mix(.006,.070,pow(max(sin(s1*3.14159265),0.),2.));w2=.006;}
 if(sectorZ){
  float textureWidth=.55+n2*.8;
  // Stroke travel: top thin -> thick; diagonal and bottom thick -> thin -> thick.
  // Broad flame ribbons retain the independently reduced 75% angular scale.
  const float widthGain=1.6875;
  w0=mix(.006,.070,smoothstep(.02,1.,s0))*textureWidth*widthGain;
  w1=(.024+.046*pow(abs(s1*2.-1.),1.35))*textureWidth*widthGain;
  w2=(.024+.046*pow(abs(s2*2.-1.),1.35))*textureWidth*widthGain;
 }
 float distortion=(n2-.5)*.022+(n3-.5)*.012;d0=max(0.,d0+distortion);d1=max(0.,d1+distortion);d2=max(0.,d2+distortion);
 float energy=max(exp(-pow(d0/max(w0,.002),2.)),max(exp(-pow(d1/max(w1,.002),2.)),exp(-pow(d2/max(w2,.002),2.))));
 float junction=exp(-dot(p-joint,p-joint)*90.);energy*=.55+n2*.65+n3*.25;
 if(sectorZ)energy*=.30+1.05*smoothstep(.25,.74,n2*.65+n3*.35);
 float halo=(exp(-d0*d0*65.)*.7+exp(-d1*d1*65.)*.65+exp(-d2*d2*65.)*.75)*(.5+n1*.8);
 if(sectorZ){
  // Curl the two free ends away into diffuse nebular tails.
  float topT,bottomT;
  float topD=syStroke(p,vec2(-.38,.22),vec2(-.57,.29),vec2(-.49,.43),topT);
  float bottomD=syStroke(p,vec2(.40,-.21),vec2(.59,-.28),vec2(.50,-.43),bottomT);
  float topFade=pow(1.-topT,1.3),bottomFade=pow(1.-bottomT,1.3);
  float topWidth=mix(.015,.05,topT),bottomWidth=mix(.10,.055,bottomT);
  float tailEnergy=max(exp(-pow(topD/topWidth,2.))*topFade*.7,exp(-pow(bottomD/bottomWidth,2.))*bottomFade);
  energy=max(energy,tailEnergy*(.45+n2*.65));
  halo+=exp(-topD*topD*100.)*topFade*.45+exp(-bottomD*bottomD*100.)*bottomFade*.55;
 }
 float wisps=pow(smoothstep(.4,.8,syFbm(p*25.+warp*4.)),2.);vec3 col=vec3(.001,.002,.001);
 col+=vec3(.015,.19,.012)*cloud*1.6;
 col+=vec3(.045,.42,.018)*pow(max(cloud,0.),1.8);
 float dust=syFbm(p*4.5+vec2(7.,11.));col+=vec3(.13,.11,.012)*cloud*dust*.55;
 col+=vec3(.06,.40,.015)*halo*.7;col+=vec3(.48,.82,.025)*halo*.45;
 col+=vec3(.85,1.,.06)*energy*1.6;col+=vec3(1.,1.,.65)*pow(max(energy,0.),2.1)*1.4;
 col+=vec3(.7,.9,.10)*junction*cloud*.8;col+=vec3(.13,.42,.025)*wisps*cloud*.45;
 if(sectorX)col=vec3(col.r*.3+col.b*.4,col.g*.52+col.r*.22,col.g+col.r*.25);
 if(sectorZ){
  // Orange combustion, amber glow, and a yellow-white hot core.
  col=vec3(.001,.0003,.0001)+vec3(.15,.015,.002)*cloud*clamp(halo*.5,0.,1.);
  col+=vec3(.75,.12,.008)*halo*.30+vec3(1.0,.24,.012)*energy*1.5;
  col+=vec3(1.0,.82,.52)*pow(max(energy,0.),1.4)*.85;
  col+=vec3(.8,.08,.003)*wisps*cloud*.55*clamp(halo*.65,0.,1.);
 }
 float twinkle=sectorZ?(.94+.06*sin(clock*.5+dot(starUV,vec2(37,71)))):1.;
 col+=vec3(.8,.9,1.)*syStars(starUV)*1.2*twinkle;
 return 1.-exp(-col*1.15);
}
