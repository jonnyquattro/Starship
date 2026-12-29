// Katina Option B: adapted from the user-supplied StillTravelling / BitOfGold /
// David Hoskins atmosphere and weather study. Anchored sun and native world rays.
// 16 view samples / 4 sun samples; no demo camera, reflected ground, or aurora.
const float kwR0=6360000.,kwRa=6380000.;
const vec3 kwCenter=vec3(0,-6360000.,0),kwBR=vec3(5.8e-6,13.5e-6,33.1e-6),kwBM=vec3(21e-6);
float kwEscape(vec3 p,vec3 d){vec3 v=p-kwCenter;float b=dot(v,d),c=dot(v,v)-kwRa*kwRa,h=b*b-c;if(h<0.)return -1.;float r=sqrt(h);return -b-r>=0.?-b-r:-b+r;}
float kwFnoise(vec3 p,float t){
 p*=.25;float f=.5*ccNoise(p);p=p*3.02;p.y-=t*.1;
 f+=.25*ccNoise(p);p=p*3.03;p.y+=t*.06;
 f+=.125*ccNoise(p);p*=3.01;f+=.0625*ccNoise(p);p*=3.03;
 f+=.03125*ccNoise(p);p*=3.02;return f+.015625*ccNoise(p);
}
vec2 kwDensity(vec3 p,float t,float cover,float rain){
 float h=max(0.,length(p-kwCenter)-kwR0),cloud=0.;
 if(h>5000. && h<8000.){
  vec3 flow=p+vec3(t*200.,0,t*300.);
  float n=kwFnoise(flow*18e-5,t)+cover*.1;
  float den=smoothstep(.44,.64,n);cloud=den*den*(5.*rain)*cover;
  cloud*=sin(3.14159265*(h-5000.)/3000.);
  cloud*=1.-smoothstep(25000.,41000.,length(p.xz));
 }
 return vec2(exp(-h/8000.),exp(-h/1200.)+cloud+cover*.0015);
}
vec3 katinaWeather(vec3 direction,float clock,vec3 sunDirection,vec3 horizon){
 vec3 rd=normalize(direction),sun=normalize(sunDirection);
 if(rd.y<-.02)return horizon;
 vec3 ray=normalize(vec3(rd.x,max(rd.y,.002),rd.z));
 vec3 origin=vec3(globalUniform.cameraPosition.x*8.,150.,globalUniform.cameraPosition.z*8.);
 float t=2140.+clock*.10;
 float cover=sin(t*.1)*sin(t*.42)*.35+.55;
 float rain=(sin(t*.2+1.)*.35+.35)*16.;
 float distance=kwEscape(origin,ray),mu=dot(ray,sun),mu2=1.+mu*mu;
 float phaseR=.0596831*mu2;
 float phaseM=.1193662*(1.-.25)*mu2/((2.+.25)*pow(max(.01,1.+.25-mu),1.5));
 vec2 depth=vec2(0);vec3 R=vec3(0),M=vec3(0);float stepSize=distance/16.;
 for(int i=0;i<16;i++){
  vec3 p=origin+ray*((float(i)+.5)*stepSize);
  vec2 local=kwDensity(p,t,cover,rain)*stepSize;depth+=local;
  float solarDistance=kwEscape(p,sun);vec2 shadow=vec2(0);
  for(int j=0;j<4;j++)shadow+=kwDensity(p+sun*((float(j)+.5)*solarDistance/4.),t,cover,rain)*(solarDistance/4.);
  vec3 A=exp(-(kwBR*(depth.x+shadow.x)+kwBM*(depth.y+shadow.y)));
  R+=A*local.x;M+=A*local.y;
 }
 vec3 color=10.*(R*kwBR*phaseR+M*kwBM*phaseM);
 // A fixed distant sun, attenuated by the same cloud/atmosphere column.
 vec3 transmission=exp(-(kwBR*depth.x+kwBM*depth.y));
 vec3 sunRight=normalize(cross(sun,vec3(0,1,0))),sunUp=cross(sunRight,sun);
 vec2 sunUV=vec2(dot(ray,sunRight),dot(ray,sunUp))/max(mu,.001);
 // Horizontally stratified air deforms each slice of the solar limb together.
 // A flattened disc and uneven shelves match a refracted low sunset, without a green flash.
 float air=ccNoise(vec3(sunUV.y*510.+7.,clock*.035,3.));
 float fineAir=ccNoise(vec3(sunUV.y*1500.+19.,clock*.06,11.));
 vec2 refracted=sunUV;refracted.x+=(air-.5)*.0016;
 refracted.y*=1.14;
 float radius=length(refracted);
 float shelf=(air-.5)*.0028+(fineAir-.5)*.0008;
 float edge=radius+shelf;
 float feather=max(.00055,fwidth(edge)*1.2);
 float disk=(1.-smoothstep(.028-feather,.028+feather,edge))*step(.95,mu);
 float sunVisibility=max(dot(transmission,vec3(1./3.)),.12);
 float vertical=clamp(sunUV.y/.05+.5,0.,1.);
 vec3 solarColor=mix(vec3(1.,.16,.008),vec3(1.,.79,.045),vertical);
 float bands=.78+.22*ccNoise(vec3(sunUV.y*620.+4.,clock*.018,6.));
 color+=solarColor*disk*12.*sunVisibility*bands;
 color+=vec3(1.,.55,.27)*pow(max(mu,0.),64.)*.18*transmission;
 color=1.-exp(-max(color,vec3(0))*.9);
 color=pow(color,vec3(1./1.2));
 // The sunset disc sits partly below the horizon, while its visible cap remains luminous.
 float sunCap=disk*smoothstep(.001,.006,rd.y);
 return mix(horizon,color,max(smoothstep(-.01,.11,rd.y),sunCap));
}
