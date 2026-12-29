// Warp Speed 2, David Hoskins, 2015; supplied by user.
// CC BY-NC-SA 3.0 https://creativecommons.org/licenses/by-nc-sa/3.0/
// Fork of https://www.shadertoy.com/view/Msl3WH
vec3 warpSpeed(vec2 uv,float age){float s=0,v=0;float time=(age-2)*58;vec3 col=vec3(0),init=vec3(sin(time*.0032)*.3,.35-cos(time*.005)*.3,time*.002);
 for(int r=0;r<100;r++){vec3 p=init+s*vec3(uv, .05);p.z=fract(p.z);for(int i=0;i<10;i++)p=abs(p*2.04)/max(dot(p,p),1e-7)-.9;v+=pow(dot(p,p),.7)*.06;col+=vec3(v*.2+.4,12-s*2,.1+v)*v*.00003;s+=.025;}
 return tanh(col);}
