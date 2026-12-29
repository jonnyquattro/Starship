// afl_ext 2017-2024, MIT License. Precision-hardened wave field supplied by user.
// Uses Star Fox world/camera coordinates and existing scene lighting; no demo sun/sky.
#ifndef STARSHIP_CORNERIA_WATER
#define STARSHIP_CORNERIA_WATER
const float CW_TAU=6.28318530718;
bool cwZoness(){return distance(globalUniform.waterColorAndDensity.rgb,vec3(.32,.43,.12))<.02;}
bool cwAuthoredProfile(){return cwZoness() || distance(globalUniform.waterColorAndDensity.rgb,vec3(.308,.495,.792))<.02;}
vec2 cwWaveDx(vec2 position,vec2 direction,float frequency,float phase){
    float x=dot(direction,position)*frequency+phase;
    float wave=exp(sin(x)-1.);
    return vec2(wave,-wave*cos(x));
}
float cwWaves(vec2 position,int iterations){
    float wavePhaseShift=length(position)*.1,iter=0.,frequency=1.,timeMultiplier=2.,weight=1.,sum=0.,weights=0.;
    for(int i=0;i<iterations;i++){
        vec2 direction=vec2(sin(iter),cos(iter));
        // Camera offset and scrolling are constant across the three normal samples.
        // Wrap each large phase contribution before adding it to the small local coordinate.
        float tPhase=mod(globalUniform.time*timeMultiplier,CW_TAU);
        float cameraPhase=mod(dot(globalUniform.cameraPosition.xz,direction)*frequency,CW_TAU);
        float scrollPhase=mod(-globalUniform.time*6.*direction.y*frequency,CW_TAU);
        vec2 wave=cwWaveDx(position,direction,frequency,tPhase+cameraPhase+scrollPhase+wavePhaseShift);
        position+=direction*wave.y*weight*.38;
        sum+=wave.x*weight;weights+=weight;
        weight*=.8;frequency*=1.18;timeMultiplier*=1.07;
        iter=mod(iter+1232.399963,CW_TAU);
    }
    return sum/weights;
}
vec3 corneriaWaterShadingHit(vec3 planeHit,vec3 rayDirection){
    if(rayDirection.y>=-.02)return planeHit;
    vec3 p=vec3(planeHit.x-globalUniform.cameraPosition.x,0.,planeHit.z-globalUniform.cameraPosition.z);
    vec3 start=p;
    const float depth=1.;
    float maxDistance=depth/max(-rayDirection.y,.02);
    for(int i=0;i<64;i++){
        float height=cwWaves(p.xz,12)*depth-depth;
        if(height+.01>p.y)return planeHit+(p-start);
        p+=rayDirection*(p.y-height);
        if(distance(p,start)>maxDistance)break;
    }
    return planeHit;
}
vec3 cwLegacyNormal(vec3 position,vec3 baseNormal,float footprint){
 // Continuous world-space waves: no hash cells, tiled textures or finite differences.
 vec2 p=position.xz-vec2(0,globalUniform.time*6.);
 float detailWeight=1./(1.+max(footprint,0.)*.2);
 vec2 gradient=vec2(0);
 gradient+=vec2(.18,.31)*cos(dot(p,vec2(.18,.31)))*.16;
 gradient+=vec2(-.27,.23)*cos(dot(p,vec2(-.27,.23))+1.7)*.12;
 gradient+=vec2(.57,.81)*cos(dot(p,vec2(.57,.81))+.8)*.035*detailWeight;
 gradient+=vec2(-.72,1.13)*cos(dot(p,vec2(-.72,1.13))+2.3)*.018*detailWeight;
 return normalize(vec3(-gradient.x,1,-gradient.y));
}
vec3 corneriaWaterNormal(vec3 position,vec3 baseNormal,float footprint){
    if(!cwAuthoredProfile())return cwLegacyNormal(position,baseNormal,footprint);
    vec2 p=position.xz-globalUniform.cameraPosition.xz;
    // Zoness's grazing, bright cloud reflections need a filtered wave normal.
    // Keep the same drag-wave motion, omitting subpixel octaves that sparkle.
    float e=cwZoness()?clamp(footprint*.5,.04,.2):.01;
    int octaves=cwZoness()?12:36;
    float h=cwWaves(p,octaves),hx=cwWaves(p-vec2(e,0),octaves),hz=cwWaves(p+vec2(0,e),octaves);
    vec3 n=normalize(cross(vec3(e,h-hx,0),vec3(0,h-hz,-e)));
    float dist=length(position-globalUniform.cameraPosition.xyz);
    n=normalize(mix(n,vec3(0,1,0),.8*min(1.,sqrt(dist*.01)*1.1)));
    if(cwZoness()){
        // Fine ripples follow the real native rolling-wave slopes.
        vec3 base=normalize(baseNormal);if(base.y<0.)base=-base;
        vec3 tangent=normalize(vec3(base.y,-base.x,0)),forward=cross(tangent,base);
        n=normalize(tangent*n.x+base*n.y+forward*n.z);
    }
    return n;
}
#endif
