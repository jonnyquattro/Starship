// Copyright (c) 2021 Sultim Tsyrendashiev
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#version 460

layout (location = 0) in vec4 vertColor;
layout (location = 1) in vec2 vertTexCoord;
layout (location = 2) in vec3 skyWorldPosition;

layout (location = 0) out vec4 outColor;


#define DESC_SET_TEXTURES 0
#define DESC_SET_GLOBAL_UNIFORM 1
#include "ShaderCommonGLSLFunc.h"

layout(push_constant) uniform RasterizerFrag_BT
{
    layout(offset = 64) uint packedColor;
    layout(offset = 68) uint textureIndex;
    layout(offset = 72) uint emissiveTextureIndex;
    layout(offset = 76) uint emissiveMult;
} rasterizerFragInfo;

layout (constant_id = 0) const uint alphaTest = 0;

#define ALPHA_THRESHOLD 0.5


// Native DX11 background colors are linear UNORM; RTGL textures decode sRGB.
// Cancel that decode for backdrop RGB and match the preview's fixed EV100=7
// independently of the sky illumination multiplier (which still lights meshes).
vec3 nativeTextureColor(vec3 linearColor) {
    linearColor=max(linearColor,vec3(0));
    return mix(1.055 * pow(linearColor,vec3(1.0/2.4)) - .055,
               linearColor * 12.92,lessThanEqual(linearColor,vec3(.0031308)));
}
float nativeSkyScale() { return 1.2 * exp2(7.0) / max(globalUniform.skyColorMultiplier,.000001); }
#include "WarpSpeed.glsl"
#include "WarpNest.glsl"
#include "CorneriaClouds.glsl"
#include "SectorYNebula.glsl"
#include "ProceduralPlanet.glsl"
#include "AndrossBrainFractal.glsl"
#include "KatinaWeather.glsl"
void main()
{
    if(rasterizerFragInfo.packedColor==0x02a11c23u){outColor=vec4(katinaWeather(skyWorldPosition-globalUniform.cameraPosition.xyz,globalUniform.time,vec3(cos(vertTexCoord.y)*cos(vertTexCoord.x),sin(vertTexCoord.y),cos(vertTexCoord.y)*sin(vertTexCoord.x)),globalUniform.skyColorDefault.rgb)*nativeSkyScale(),1);return;}
    if(rasterizerFragInfo.packedColor==0x02a11c20u){outColor=vec4(androssBrainFractal(skyWorldPosition-globalUniform.cameraPosition.xyz)*nativeSkyScale(),1);return;}
    if(rasterizerFragInfo.packedColor==0x02a11c17u || rasterizerFragInfo.packedColor==0x02a11c18u || rasterizerFragInfo.packedColor==0x02a11c1au){
        vec3 center=normalize(vertColor.rgb*2.-1.),ray=normalize(skyWorldPosition-globalUniform.cameraPosition.xyz);
        vec3 right=normalize(cross(center,vec3(0,1,0))),up=cross(right,center);float forward=dot(ray,center);if(forward<=0.)discard;
        vec2 uv=vec2(dot(ray,right),dot(ray,up))/forward/max(vertTexCoord.x,.001);if(dot(uv,uv)>2.25)discard;
        vec4 planet=proceduralPlanet(uv,globalUniform.time,rasterizerFragInfo.packedColor==0x02a11c18u?1u:rasterizerFragInfo.packedColor==0x02a11c1au?2u:0u);if(planet.a<.001)discard;
        outColor=vec4(planet.rgb*nativeSkyScale(),planet.a);return;
    }

    if(rasterizerFragInfo.packedColor==0x02a11c14u || rasterizerFragInfo.packedColor==0x02a11c21u){
        bool escape=rasterizerFragInfo.packedColor==0x02a11c21u;
        vec3 rd=normalize(skyWorldPosition-globalUniform.cameraPosition.xyz);
        float t=globalUniform.time*.025;vec3 p=rd*3.2;
        p.xz=mat2(cos(t*.3),sin(t*.3),-sin(t*.3),cos(t*.3))*p.xz;
        vec3 warp=vec3(ccNoise(p*.7+vec3(t,0,0)),ccNoise(p*.7+vec3(7,0,t*.6)),ccNoise(p*.7+13.));
        p+=(warp-.5)*1.4;vec3 gas=vec3(.001,.006,.002);float transmission=1.;
        for(int layer=0;layer<4;layer++){
            vec3 q=p*(1.+float(layer)*.42)+vec3(11.7*float(layer),-t*.35,t*.2);
            float n=ccNoise(q)*.57+ccNoise(q*2.1+9.)*.29+ccNoise(q*4.3+21.)*.14;
            float density=smoothstep(.34,.73,n),filament=ccNoise(q*7.+warp*2.);
            vec3 shade=mix(vec3(.004,.025,.008),vec3(.08,.34,.035),smoothstep(.40,.73,n));
            shade+=vec3(.06,.16,.025)*pow(max(filament,0.),4.)*density;
            float alpha=density*.50;gas+=transmission*shade*alpha;transmission*=1.-alpha;
        }
        if(escape){float light=max(gas.g,max(gas.r,gas.b));gas=vec3(light*1.15,light*.31,light*.035)+vec3(.008,.001,0);}
        outColor=vec4(gas*vertColor.a*nativeSkyScale(),1);return;
    }

    if(rasterizerFragInfo.packedColor==0x02a11c1bu){outColor=vec4(sectorNebula(skyWorldPosition-globalUniform.cameraPosition.xyz,globalUniform.time,vertColor.a,2u)*nativeSkyScale(),1);return;}
    if(rasterizerFragInfo.packedColor==0x02a11c0fu){outColor=vec4(sectorNebula(skyWorldPosition-globalUniform.cameraPosition.xyz,globalUniform.time,vertColor.a,1u)*nativeSkyScale(),1);return;}
    if(rasterizerFragInfo.packedColor==0x02a11c0eu){outColor=vec4(sectorNebula(skyWorldPosition-globalUniform.cameraPosition.xyz,globalUniform.time,vertColor.a,0u)*nativeSkyScale(),1);return;}
    if(rasterizerFragInfo.packedColor==0x02a11c25u){outColor=vec4(layeredPlanetClouds(skyWorldPosition-globalUniform.cameraPosition.xyz,globalUniform.time,globalUniform.skyColorDefault.rgb,vec3(cos(vertTexCoord.y)*cos(vertTexCoord.x),sin(vertTexCoord.y),cos(vertTexCoord.y)*sin(vertTexCoord.x)),vertColor.rgb,3u,0.)*nativeSkyScale(),1);return;}
    if(rasterizerFragInfo.packedColor==0x02a11c22u){outColor=vec4(layeredPlanetClouds(skyWorldPosition-globalUniform.cameraPosition.xyz,globalUniform.time,globalUniform.skyColorDefault.rgb,vec3(cos(vertTexCoord.y)*cos(vertTexCoord.x),sin(vertTexCoord.y),cos(vertTexCoord.y)*sin(vertTexCoord.x)),vertColor.rgb,2u,0.)*nativeSkyScale(),1);return;}
    if(rasterizerFragInfo.packedColor==0x02a11c1fu){outColor=vec4(layeredPlanetClouds(skyWorldPosition-globalUniform.cameraPosition.xyz,globalUniform.time,globalUniform.skyColorDefault.rgb,normalize(vec3(-.35,.6,-.7)),vertColor.rgb,1u,vertTexCoord.x)*nativeSkyScale(),1);return;}
    if(rasterizerFragInfo.packedColor==0x02a11c0cu || rasterizerFragInfo.packedColor==0x02a11c1du || rasterizerFragInfo.packedColor==0x02a11c1eu){outColor=vec4(corneriaClouds(skyWorldPosition-globalUniform.cameraPosition.xyz,globalUniform.time,globalUniform.skyColorDefault.rgb,vec3(cos(vertTexCoord.y)*cos(vertTexCoord.x),sin(vertTexCoord.y),cos(vertTexCoord.y)*sin(vertTexCoord.x)),vertColor.rgb,rasterizerFragInfo.packedColor==0x02a11c1du,rasterizerFragInfo.packedColor==0x02a11c1eu)*nativeSkyScale(),1);return;}
    if(rasterizerFragInfo.packedColor==0x02a11c0au){outColor=vec4(warpNest(vertTexCoord,globalUniform.time)*nativeSkyScale(),1);return;}
    if(rasterizerFragInfo.packedColor==0x02a11c09u){outColor=vec4(warpSpeed(vertTexCoord*2-1,globalUniform.time)*nativeSkyScale()*.35,1);return;}
    // Same native-fog pass marker as RsWorld.frag. Backdrop fog stays in the sky pass.
    if(rasterizerFragInfo.packedColor == 0x01f06f09u) {
        float mask=getTextureSample(rasterizerFragInfo.textureIndex,vertTexCoord).a;
        if(alphaTest != 0 && mask < ALPHA_THRESHOLD)discard;
        outColor=vec4(vertColor.rgb * nativeSkyScale(),vertColor.a * mask);
        return;
    }
    // Brighter star cores preserve the existing soft edges, drift and twinkle.
    if(rasterizerFragInfo.packedColor==0x02a11c19u){outColor=vec4(vertColor.rgb*nativeSkyScale()*2.0,1.0);return;}
    vec4 albedoAlpha = getTextureSample(rasterizerFragInfo.textureIndex, vertTexCoord);


    outColor = unpackUintColor( rasterizerFragInfo.packedColor ) * vertColor *
               vec4(nativeTextureColor(albedoAlpha.rgb) * nativeSkyScale(),albedoAlpha.a);


    if (alphaTest != 0)
    {
        if (outColor.a < ALPHA_THRESHOLD)
        {
            discard;
        }
    }
}
