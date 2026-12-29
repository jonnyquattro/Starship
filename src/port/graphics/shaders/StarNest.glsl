// Star Nest by Pablo Roman Andrioli, MIT. Blue-white localized warp-star adaptation.
vec4 blueStarNest(vec2 uv,float clock){
 vec2 q=(uv-.5)*2.;float radius=length(q);if(radius>1.)return vec4(0);
 vec3 dir=vec3(q*.8,1),from=vec3(1,.5,.5)+vec3(clock*.02,clock*.01,-2);
 float a1=.5,a2=.8;mat2 r1=mat2(cos(a1),sin(a1),-sin(a1),cos(a1)),r2=mat2(cos(a2),sin(a2),-sin(a2),cos(a2));dir.xz*=r1;dir.xy*=r2;from.xz*=r1;from.xy*=r2;
 float s=.1,fade=1.;vec3 v=vec3(0);
 for(int r=0;r<20;r++){vec3 p=from+s*dir*.5;p=abs(vec3(.85)-mod(p,vec3(1.7)));float pa=0,a=0;
 for(int i=0;i<17;i++){p=abs(p)/max(dot(p,p),1e-6)-.53;a+=abs(length(p)-pa);pa=length(p);}
 float dm=max(0.,.3-a*a*.001);a*=a*a;if(r>6)fade*=1.-dm;v+=fade;v+=vec3(s,s*s,s*s*s*s)*a*.0015*fade;fade*=.73;s+=.1;}
 float detail=clamp(length(v)*.012,0.,2.);float core=exp(-radius*radius*24.);float halo=exp(-radius*radius*4.);float mask=1.-smoothstep(.6,1.,radius);
 return vec4((vec3(.12,.4,1)*detail+vec3(.7,.9,1)*core*2.)*mask,clamp((halo*.75+core)*mask,0.,1.));
}
