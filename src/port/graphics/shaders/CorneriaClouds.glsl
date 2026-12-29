// Original Corneria cloud study. Layered value noise, bounded volume integration.
float ccHash(vec3 p){p=fract(p*.1031);p+=dot(p,p.yzx+33.33);return fract((p.x+p.y)*p.z);}
float ccNoise(vec3 p){vec3 b=floor(p),f=fract(p);f=f*f*(3.-2.*f);return mix(mix(mix(ccHash(b),ccHash(b+vec3(1,0,0)),f.x),mix(ccHash(b+vec3(0,1,0)),ccHash(b+vec3(1,1,0)),f.x),f.y),mix(mix(ccHash(b+vec3(0,0,1)),ccHash(b+vec3(1,0,1)),f.x),mix(ccHash(b+vec3(0,1,1)),ccHash(b+vec3(1)),f.x),f.y),f.z);}
float ccDensity(vec3 p,float clock){
 vec3 q=p*1.3+vec3(clock*.0018,0,clock*.0035);float n=ccNoise(q)*.57+ccNoise(q*2.1+7.)*.28+ccNoise(q*4.3+19.)*.15;
 float profile=smoothstep(-1.4,-.6,p.y)*(1.-smoothstep(.3,1.4,p.y));
 return clamp((n-.46)*3.5,0.,1.)*profile;
}
// Titania: separated elevated dust banks, with broad clear gaps and soft sunlit rims.
float tiCloudDensity(vec3 p,float clock){
 vec3 q=p*1.65+vec3(clock*.004,0,clock*.002);
 float broad=ccNoise(vec3(p.x*.50,1.7,p.z*.50));
 float n=ccNoise(q)*.57+ccNoise(q*2.03+11.)*.29+ccNoise(q*4.11+27.)*.14;
 float profile=smoothstep(1.1,1.42,p.y)*(1.-smoothstep(1.85,2.65,p.y));
 float cover=smoothstep(.32,.66,broad);
 return max(0.,n-(.60-cover*.19))*3.8*profile;
}
vec3 layeredPlanetClouds(vec3 ray,float clock,vec3 horizon,vec3 sunlight,vec3 upperSky,uint palette,float flight){
 bool storm=palette==1u,katina=palette==2u,industrial=palette==3u;
 vec3 rd=normalize(ray),sun=normalize(sunlight);
 vec3 sky=mix(horizon,upperSky,smoothstep(0.,.65,max(rd.y,0.)));
 if(rd.y<=.015)return sky;
 vec3 ro=globalUniform.cameraPosition.xyz*.025;
 // Clouds stay above the landscape as the Landmaster bounces and turns.
 ro.y=min(ro.y,.8);ro.xz+=vec2(clock*.004,-clock*.006);
 if(storm)ro.z-=flight;
 float start=max(0.,(1.1-ro.y)/rd.y),finish=min(120.,(2.65-ro.y)/rd.y);
 vec4 accum=vec4(0.);
 if(finish>start){
  float stride=(finish-start)/40.;
  for(int i=0;i<40;i++){
   vec3 p=ro+rd*(start+(float(i)+.5)*stride);float den=tiCloudDensity(p,clock)*(storm?1.35:katina?.8:1.);
   if(den>.001){
    float shadow=tiCloudDensity(p+sun*.22,clock)+tiCloudDensity(p+sun*.55,clock)*.5;
    float lighting=exp(-shadow*2.8);
    vec3 shade=mix(vec3(.16,.105,.065),vec3(.62,.45,.29),lighting);
    if(industrial)shade=mix(vec3(.16,.16,.17),vec3(.58,.55,.49),lighting);
    if(katina)shade=mix(vec3(.25,.23,.27),vec3(.94,.65,.43),lighting);
    if(storm)shade=mix(vec3(.018,.012,.009),vec3(.20,.115,.060),lighting);
    shade+=(storm?vec3(.035,.018,.008):vec3(.14,.10,.055))*pow(max(dot(rd,sun),0.),8.)*exp(-den*3.);
    float haze=1.-exp(-(start+float(i)*stride)*.012);shade=mix(shade,sky,haze*.7);
    float alpha=1.-exp(-den*stride*2.2);
    accum.rgb+=(1.-accum.a)*shade*alpha;accum.a+=(1.-accum.a)*alpha;
    if(accum.a>.98)break;
   }
  }
 }
 // A second, higher layer of broken cream-colored wisps, visible through gaps.
 float travel=(3.7-ro.y)/rd.y;vec3 p=ro+rd*min(travel,150.);
 vec3 q=p*1.05+vec3(17.,clock*.001,31.);
 float n=ccNoise(q)*.65+ccNoise(q*2.3+9.)*.25+ccNoise(q*5.1)*.10;
 float thin=smoothstep(.56,.74,n)*.38*smoothstep(.02,.16,rd.y);
 sky=mix(sky,industrial?vec3(.62,.62,.60):storm?vec3(.24,.17,.115):katina?vec3(.94,.83,.73):vec3(.73,.64,.51),thin);
 vec3 col=sky*(1.-accum.a)+accum.rgb;
 return mix(horizon,col,smoothstep(.015,.14,rd.y));
}
vec3 corneriaClouds(vec3 ray,float clock,vec3 horizon,vec3 sunlight,vec3 upperSky,bool polluted,bool dusty){
 if(dusty)return layeredPlanetClouds(ray,clock,horizon,sunlight,upperSky,0u,0.);
 vec3 rd=normalize(ray);float height=clamp(rd.y,0.,1.);vec3 sky=mix(horizon,upperSky,smoothstep(0.,.3,height));
 vec3 sun=normalize(sunlight);sky+=vec3(1.,.9,.72)*pow(max(dot(rd,sun),0.),80.)*.3;
 // World-relative cloud bank: camera translation gives parallax, forward flow
 // carries clouds past the ships instead of only changing their internal noise.
 vec3 origin=globalUniform.cameraPosition.xyz*.025;
 origin.y=globalUniform.cameraPosition.y*.05-2.;
 origin.z-=clock*.065;vec4 accumulated=vec4(0);float distance=.15;
 for(int step=0;step<48;step++){
  float stride=.12+distance*.045;vec3 p=origin+rd*distance;
  float density=ccDensity(p,clock);
  if(density>.005){float towardSun=ccDensity(p+sun*.32,clock);float light=clamp(.65+(density-towardSun)*1.8,.25,1.25);
   vec3 cloud=mix(polluted?vec3(.19,.20,.10):vec3(.29,.35,.45),polluted?vec3(.74,.68,.18):vec3(.75,.8,.86),light);cloud=mix(cloud,sky,1.-exp(-distance*.06));
   float alpha=1.-exp(-density*stride*1.8);accumulated.rgb+=(1.-accumulated.a)*cloud*alpha;accumulated.a+=(1.-accumulated.a)*alpha;
  }
  distance+=stride;if(accumulated.a>.985 || distance>24.)break;
 }
 // Keep the cloud bank below the native clear upper sky rather than enclosing
 // every cinematic camera in a uniformly opaque cloud volume.
 float bank=1.-smoothstep(.02,.30,rd.y);accumulated*=bank;
 vec3 color=sky*(1.-accumulated.a)+accumulated.rgb;
 if(polluted){
  // Sparse higher sheets: gray-yellow toxic wisps with open sky between them.
  // Three cheap height samples keep this separate from the dense lower cloud bank.
  for(int layer=0;layer<3;layer++){
   float l=float(layer),travel=(2.2+l*.65-origin.y)/max(rd.y,.06);
   vec3 p=origin+rd*min(travel,70.);p.xz+=vec2(l*11.7,l*7.9);
   vec3 q=p*.36+vec3(clock*.002,0,-clock*.003);
   float n=ccNoise(q)*.6+ccNoise(q*2.1+13.)*.3+ccNoise(q*4.3+29.)*.1;
   float alpha=smoothstep(.56,.73,n)*.22*smoothstep(.025,.20,rd.y);
   vec3 wisp=mix(vec3(.32,.33,.23),vec3(.78,.73,.22),smoothstep(.55,.74,n));
   color=mix(color,wisp,alpha);
  }
 }
 return mix(color,horizon,1.-smoothstep(0.,.16,abs(rd.y)));
}
