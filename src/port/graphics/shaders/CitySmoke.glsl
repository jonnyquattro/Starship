// User-supplied column smoke field: coherent 3D noise, phase-shifted turbulence,
// exponential march. Each finite plume is rooted at a native city smoke emitter.
#ifndef STARSHIP_CITY_SMOKE
#define STARSHIP_CITY_SMOKE
vec4 csNoiseTex(vec2 uv){vec4 n=getTextureSample(rasterizerFragInfo.textureIndex,uv);return vec4(nativeSpriteColor(n.rgb),n.a);}
float csNoise(vec3 x){vec3 p=floor(x),f=fract(x);f=f*f*(3.-2.*f);vec2 uv=p.xy+vec2(37,17)*p.z+f.xy;vec2 rg=csNoiseTex((uv+.5)/256.).yx;return mix(rg.x,rg.y,f.z);}
vec2 csNoise2(vec3 x){vec3 p=floor(x),f=fract(x);vec2 uv=p.xy+vec2(37,17)*p.z+f.xy;vec4 n=csNoiseTex((uv+.5)/256.).yxwz;return mix(n.xz,n.yw,f.z);}
vec2 csTurbulence(vec3 p){vec2 t=vec2(0);float weight=1.;for(int i=0;i<5;i++){t+=abs(csNoise2(p))*weight;weight*=.5;p*=2.7;}return t-1.;}
float csDensity(vec3 p,float time){
    float height=smoothstep(-1.,-.82,p.y)*(1.-smoothstep(.65,1.,p.y));
    float turn=csNoise(p)*.2865*(p.y+2.);float sn=sin(turn),co=cos(turn);p.xz=mat2(co,-sn,sn,co)*p.xz;
    vec3 q=p*.4;float g=p.y+2.;q.x+=g*time*.02;q.y-=time*.35;
    p.xz+=csTurbulence(q)*g*.25;
    float radius=mix(.23,.7,clamp((p.y+1.)*.5,0.,1.));
    float radial=length(p.xz)/radius;
    float ring=pow(sin(3.14159265*clamp(radial,0.,1.)),4.);
    return (1.-smoothstep(.6,1.,radial))*(.45+.55*ring)*height;
}
vec4 citySmoke(vec3 surface,vec3 camera,out vec3 firstHit){
    vec3 rd=normalize(surface-camera);vec3 inv=1./(mix(vec3(-1),vec3(1),greaterThanEqual(rd,vec3(0)))*max(abs(rd),vec3(.00001)));
    vec3 a=(-vec3(1)-camera)*inv,b=(vec3(1)-camera)*inv,lo=min(a,b),hi=max(a,b);
    float nearT=max(0.,max(lo.x,max(lo.y,lo.z))),farT=min(hi.x,min(hi.y,hi.z));
    vec4 sum=vec4(0);firstHit=surface;if(farT<=nearT)return sum;
    float previous=nearT;bool found=false;
    for(int i=0;i<24;i++){
        float t=nearT+(exp2((float(i)+1.)/24.*2.)-1.)/3.*(farT-nearT);
        vec3 p=camera+rd*((previous+t)*.5);float density=csDensity(p,globalUniform.time);
        float alpha=1.-exp(-density*(t-previous)*16.);
        if(!found && alpha>.015){firstHit=p;found=true;}
        vec3 color=mix(vec3(.008,.009,.011),vec3(.027,.029,.032),clamp(p.y*.5+.5,0.,1.));
        sum.rgb+=(1.-sum.a)*color*alpha;sum.a+=(1.-sum.a)*alpha;previous=t;if(sum.a>.985)break;
    }
    if(sum.a>0.)sum.rgb/=sum.a;return sum;
}
#endif
