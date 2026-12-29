// Adapted from the user's folded-fractal background study.
// Fixed scene parameters: native game camera supplies the world ray.
// No demo camera, timeline cuts, vignette, or screen-space texture.
float abFractalDistance(vec3 p){
 p*=.5;const float fold=1./3.;int count=0;
 for(int i=0;i<16;i++){
  if(dot(p,p)>=10000.)break;
  p.xy=abs(p.xy);if(p.y>p.x)p.xy=p.yx;
  p.y=.735-abs(p.y-.735);p.x+=fold;
  if(p.z>p.x)p.xz=p.zx;p.x-=2.*fold;
  if(p.z>p.x)p.xz=p.zx;p.x+=fold;
  p=1.75*(p-vec3(2.8,.5,.025))+vec3(2.8,.5,.025);count++;
 }
 return abs(length(p)-length(vec3(2.8,.5,.025)))*pow(1.75,-float(count));
}
vec3 androssBrainFractal(vec3 direction){
 vec3 rd=normalize(direction),ro=vec3(1.5,-2.25,3.5);
 float depth=0.;int steps=0;
 for(int i=0;i<80;i++){
  float d=abFractalDistance(ro+rd*depth);steps=i+1;
  if(d<max(.0005,.001*depth) || depth>20.)break;
  depth+=max(d,.0002);
 }
 vec3 pos=ro+rd*depth;
 float glow=clamp(float(steps)/128.*3.,0.,1.);
 float hot=pow(glow,3.2);
 float pointDistance=clamp(distance(pos,vec3(0,0,1))/2.,0.,1.);
 vec3 col=mix(vec3(.2,.7,.5),vec3(.2,.5,.5),pointDistance)*glow;
 col+=mix(vec3(0,.5,.5),vec3(.2,.9,0),clamp(rd.y*.5+.5,0.,1.))*hot*5.;
 // Retain the colored iteration glow without washing out enemies or the HUD.
 col=1.-exp(-col*.65);
 return max(vec3(0),pow(col,vec3(.4545))*.80-.035);
}
