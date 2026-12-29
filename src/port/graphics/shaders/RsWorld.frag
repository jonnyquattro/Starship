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

layout( location = 0 ) in vec4 vertColor;
layout( location = 1 ) in vec2 vertTexCoord;
layout( location = 2 ) in vec3 effectWorldPosition;
layout( location = 3 ) flat in vec3 effectLocalCamera;
layout( location = 4 ) flat in mat4 effectProjection;

layout( location = 0 ) out vec4 outColor;
layout( location = 1 ) out vec3 outScreenEmission;
layout( location = 2 ) out float outReactivity;

#define DESC_SET_TEXTURES       0
#define DESC_SET_GLOBAL_UNIFORM 1
#define DESC_SET_TONEMAPPING    2
#define DESC_SET_VOLUMETRIC     3
#include "ShaderCommonGLSLFunc.h"
#include "Exposure.h"
#include "Volumetric.h"

layout( push_constant ) uniform RasterizerFrag_BT
{
    layout( offset = 64 ) uint  packedColor;
    layout( offset = 68 ) uint  textureIndex;
    layout( offset = 72 ) uint  emissiveTextureIndex;
    layout( offset = 76 ) float emissiveMult;
}
rasterizerFragInfo;

layout( constant_id = 0 ) const uint alphaTest = 0;

#define ALPHA_THRESHOLD 0.5

vec4 baseColor()
{
    return vertColor * unpackUintColor( rasterizerFragInfo.packedColor );
}

vec3 nativeSpriteColor(vec3 sampledLinear) {
    sampledLinear=max(sampledLinear,vec3(0));
    return mix(1.055 * pow(sampledLinear,vec3(1.0/2.4)) - .055,
               sampledLinear * 12.92,lessThanEqual(sampledLinear,vec3(.0031308)));
}
#include "ShogunExplosion.glsl"
#include "SmallEnemyExplosion.glsl"
#include "CorneriaBossExplosion.glsl"
#include "CitySmoke.glsl"
void main()
{
    gl_FragDepth=gl_FragCoord.z;
    if(rasterizerFragInfo.packedColor==0x02a11c1cu){
        if(dot(effectWorldPosition-vec3(0,.5,0),effectLocalCamera-effectWorldPosition)<0.)discard;
        vec3 ro=effectLocalCamera,rd=normalize(effectWorldPosition-ro);
        vec3 inv=1./(mix(vec3(-1),vec3(1),greaterThanEqual(rd,vec3(0)))*max(abs(rd),vec3(.00001)));
        vec3 a=(vec3(-1,0,-1)-ro)*inv,b=(vec3(1)-ro)*inv,lo=min(a,b),hi=max(a,b);
        float nearT=max(0.,max(lo.x,max(lo.y,lo.z))),farT=min(hi.x,min(hi.y,hi.z));if(farT<=nearT)discard;
        float energy=0.,stepSize=(farT-nearT)/24.;vec3 hit=effectWorldPosition;bool found=false;
        for(int i=0;i<24;i++){vec3 p=ro+rd*(nearT+(float(i)+.5)*stepSize);float radius=.03+.97*p.y;
            float radial=length(p.xz)/max(radius,.01),density=(1.-smoothstep(.35,1.,radial))*(1.-smoothstep(.75,1.,p.y));
            density*=.94+.06*sin(p.y*70.-globalUniform.time*1.5);
            if(density>.01 && !found){hit=p;found=true;}energy+=density*stepSize*.65;}
        if(!found)discard;vec4 clip=effectProjection*vec4(hit,1);gl_FragDepth=clip.z/clip.w;
        float visibility=1.-smoothstep(35.,110.,clip.w);vec3 rgb=vertColor.rgb*min(energy,1.5)*visibility;
        outColor=vec4(rgb/max(ev100ToLuminousExposure(getCurrentEV100()),.000001),1);outScreenEmission=rgb*.06;outReactivity=.5;return;
    }
    if(rasterizerFragInfo.packedColor==0x02a11c16u){
        if(length(effectLocalCamera)>1.75 && dot(effectWorldPosition,effectLocalCamera-effectWorldPosition)<0.)discard;
        vec3 hit;vec4 v=citySmoke(effectWorldPosition,effectLocalCamera,hit);if(v.a<.003)discard;
        vec4 clip=effectProjection*vec4(hit,1.);gl_FragDepth=clip.z/clip.w;
        float fogAmount=smoothstep(25.,90.,clip.w);
        // Native fog remains the final layer over the black smoke.
        vec3 rgb=mix(v.rgb,vec3(86.,99.,130.)/255.,fogAmount);outColor=vec4(rgb/max(ev100ToLuminousExposure(getCurrentEV100()),.000001),v.a);outScreenEmission=vec3(0);outReactivity=v.a;return;
    }

    if(rasterizerFragInfo.packedColor==0x02a11c12u){
        vec3 camera=effectLocalCamera;
        if(length(camera)>1. && dot(effectWorldPosition,camera-effectWorldPosition)<0.)discard;
        float age=vertColor.a*7.,bound=cbRadius(age)+.32*3.+.8;vec3 hit;vec4 v=corneriaBossExplosion3D(effectWorldPosition,camera,bound,age,hit);
        if(v.a<.001)discard;
        vec4 clip=effectProjection*vec4(hit,1.);gl_FragDepth=clip.z/clip.w;
        outColor=vec4(v.rgb/max(ev100ToLuminousExposure(getCurrentEV100()),.000001),v.a);outScreenEmission=v.rgb*v.a*.06;outReactivity=v.a;return;
    }

    if(rasterizerFragInfo.packedColor==0x02a11c11u){vec4 v=smallEnemyExplosion(vertTexCoord,vertColor.a*3.);float visibility=1.-smoothstep(25.,90.,length(effectWorldPosition-globalUniform.cameraPosition.xyz));outColor=vec4(v.rgb/max(ev100ToLuminousExposure(getCurrentEV100()),.000001),v.a*visibility);outScreenEmission=v.rgb*v.a*visibility*.025;outReactivity=v.a;return;}

    // Finite-segment inverse-square beam, adapted from the supplied laser study.
    // Bounds limit work to the captured projectile proxy; no demo camera or firing timer.
    if(rasterizerFragInfo.packedColor==0x02a11c13u || rasterizerFragInfo.packedColor==0x02a11c24u){
        if(!gl_FrontFacing)discard;
        vec3 ro=effectLocalCamera,rd=normalize(effectWorldPosition-ro);
        vec3 inv=1./(mix(vec3(-1),vec3(1),greaterThanEqual(rd,vec3(0)))*max(abs(rd),vec3(.00001)));
        vec3 t0=(vec3(-.4,-.4,-1.4)-ro)*inv,t1=(vec3(.4,.4,1.4)-ro)*inv;
        vec3 lo=min(t0,t1),hi=max(t0,t1);float nearT=max(max(lo.x,lo.y),max(lo.z,0.)),farT=min(hi.x,min(hi.y,hi.z));
        if(farT<=nearT)discard;
        float stepSize=(farT-nearT)/24.,energy=0.;
        for(int i=0;i<24;i++){vec3 p=ro+rd*(nearT+(float(i)+.5)*stepSize);vec3 nearest=vec3(0,0,clamp(p.z,-1.,1.));float d2=dot(p-nearest,p-nearest);energy+=.0015/max(d2,.002)*stepSize;}
        energy*=vertColor.a;vec3 rgb=mix(vertColor.rgb,vec3(1),clamp(energy*.12,0.,.7))*energy;
        outColor=vec4(rgb/max(ev100ToLuminousExposure(getCurrentEV100()),.000001),1);outScreenEmission=rgb*(rasterizerFragInfo.packedColor==0x02a11c24u?.64:.18);outReactivity=.8;return;
    }
    if(rasterizerFragInfo.packedColor==0x02a11c10u){vec4 v=shogunExplosion(vertTexCoord,rasterizerFragInfo.emissiveMult*5.);outColor=vec4(v.rgb/max(ev100ToLuminousExposure(getCurrentEV100()),.000001),v.a);outScreenEmission=v.rgb*.12;outReactivity=v.a;return;}
    // User-supplied 23-particle radial burst, animated once per actual impact.
    if(rasterizerFragInfo.packedColor==0x02a11c0du){
        vec2 uv=vertTexCoord-.5;float age=clamp(rasterizerFragInfo.emissiveMult,0.,1.);
        vec3 col=vec3(0);
        for(int i=0;i<23;i++){float seed=float(i+1);float angle=fract(sin(seed*674.3)*453.2)*6.2832;float radius=fract(sin((seed+angle)*714.3)*263.2);
            vec2 direction=vec2(sin(angle),cos(angle))*radius*.5;float d=length(uv-direction*age);
            float brightness=.005*(sin(age*20.+float(i))*.5+.5)*(1.-smoothstep(.5,1.,age));col+=brightness/max(d,.004)*vertColor.rgb;
        }
        float edge=1.-smoothstep(.42,.5,length(uv));col*=edge*2.;float alpha=clamp(max(col.r,max(col.g,col.b)),0.,1.);
        outColor=vec4(col/max(ev100ToLuminousExposure(getCurrentEV100()),.000001),alpha);outScreenEmission=vec3(0);outReactivity=alpha;return;
    }
    // Native unlit billboards retain their artwork brightness without world shading.
    // This is alpha blending, so smoke and wakes keep their original coverage.
    if(rasterizerFragInfo.packedColor == 0xfeffffffu || rasterizerFragInfo.packedColor == 0xfdffffffu || rasterizerFragInfo.packedColor == 0xfcffffffu || rasterizerFragInfo.packedColor == 0xfbffffffu) {
        vec4 sampled=getTextureSample(rasterizerFragInfo.textureIndex,vertTexCoord);
        vec4 nativeColor=vertColor * vec4(nativeSpriteColor(sampled.rgb),sampled.a);
        if(alphaTest != 0 && nativeColor.a < ALPHA_THRESHOLD)discard;
        bool engine=rasterizerFragInfo.packedColor==0xfdffffffu || rasterizerFragInfo.packedColor==0xfcffffffu;
        if(engine){
            // Recover artwork brightness before the native opacity fade. Whiten
            // only bright blue/white combustion pockets; retain colored edges.
            vec3 artwork=nativeColor.rgb/max(vertColor.a,.001);
            float peak=max(artwork.r,max(artwork.g,artwork.b));
            float cool=step(max(artwork.r,artwork.g)*.95,artwork.b);
            float core=smoothstep(.45,.9,peak)*cool;
            float strength=rasterizerFragInfo.packedColor==0xfdffffffu?1.6:1.35;
            nativeColor.rgb=mix(nativeColor.rgb,vec3(peak*vertColor.a),core*.85)*strength;
        }
        outColor=vec4(nativeColor.rgb / max(ev100ToLuminousExposure(getCurrentEV100()),.000001),nativeColor.a);
        outScreenEmission=nativeColor.rgb * nativeColor.a * (rasterizerFragInfo.packedColor==0xfbffffffu?.36:.06);
        outReactivity=.9 * nativeColor.a;
        return;
    }
    if(rasterizerFragInfo.packedColor==0xfaffffffu){
        vec4 sampleColor=getTextureSample(rasterizerFragInfo.textureIndex,vertTexCoord);
        vec3 artwork=nativeSpriteColor(sampleColor.rgb);
        float green=smoothstep(.025,.20,artwork.g-max(artwork.r,artwork.b)*1.12)*smoothstep(.12,.40,artwork.g);
        float alpha=green*sampleColor.a*vertColor.a*.7;if(alpha<.005)discard;
        vec3 glow=mix(artwork,vec3(.16,1.,.22),.35)*1.5;
        outColor=vec4(glow/max(ev100ToLuminousExposure(getCurrentEV100()),.000001),alpha);
        outScreenEmission=glow*alpha*.18;outReactivity=alpha;return;
    }
    // Native fog compatibility pass: vertex alpha is the original RSP fog factor.
    // Texture alpha masks cutout surfaces; texture RGB must never tint fog.
    if(rasterizerFragInfo.packedColor == 0x01f06f09u || rasterizerFragInfo.packedColor == 0x01f06f0au || rasterizerFragInfo.packedColor == 0x01f06f0bu || rasterizerFragInfo.packedColor == 0x01f06f0cu) {
        float mask=getTextureSample(rasterizerFragInfo.textureIndex,vertTexCoord).a;
        if(alphaTest != 0 && mask < ALPHA_THRESHOLD)discard;
        float coverage=vertColor.a * mask;
        if(rasterizerFragInfo.packedColor==0x01f06f0au || rasterizerFragInfo.packedColor==0x01f06f0bu || rasterizerFragInfo.packedColor==0x01f06f0cu){
            float depth=-(globalUniform.view*vec4(effectWorldPosition,1)).z/.995;
            coverage=(rasterizerFragInfo.packedColor==0x01f06f0cu?smoothstep(30.,95.,depth):rasterizerFragInfo.packedColor==0x01f06f0bu?smoothstep(35.,110.,depth):smoothstep(25.,90.,depth))*mask;
        }
        outColor=vec4(vertColor.rgb / max(ev100ToLuminousExposure(getCurrentEV100()),.000001),coverage);
        outScreenEmission=vec3(0);
        outReactivity=0;
        return;
    }
    vec4 ldrColor = baseColor() * getTextureSample( rasterizerFragInfo.textureIndex, vertTexCoord );

    outReactivity = 0.9 * ldrColor.a;
    outColor      = ldrColor;

    if( !classicShading( ivec2( gl_FragCoord ) ) )
    {
#if !SHIPPING_HACK
        if( globalUniform.illumVolumeEnable != 0 )
        {
            vec4 ndc = vec4( gl_FragCoord.xyz, 1.0 );
            ndc.xy /= vec2( globalUniform.renderWidth, globalUniform.renderHeight );
            ndc.xy = ndc.xy * 2.0 - 1.0;

            vec4 worldpos = globalUniform.invView * globalUniform.invProjection * ndc;
            worldpos.xyz /= worldpos.w;

            vec3 sp = volume_toSamplePosition_T(
                worldpos.xyz, globalUniform.volumeViewProj, globalUniform.cameraPosition.xyz );
            vec3 illum = textureLod( g_illuminationVolume_Sampler, sp, 0.0 ).rgb;

            outColor.rgb *= illum;
        }
        else
#endif
        {
            outColor.rgb *= max( vec3( 1 ), tonemapping.avgLuminance );
        }
    }

    {
        vec3 ldrEmis;
        if( rasterizerFragInfo.emissiveTextureIndex != MATERIAL_NO_TEXTURE )
        {
            ldrEmis = baseColor().rgb *
                      getTextureSample( rasterizerFragInfo.emissiveTextureIndex, vertTexCoord ).rgb;
        }
        else
        {
            ldrEmis = ldrColor.rgb;
        }
        ldrEmis *= rasterizerFragInfo.emissiveMult;

        outScreenEmission = ldrEmis;
    }

    if( alphaTest != 0 )
    {
        if( outColor.a < ALPHA_THRESHOLD )
        {
            discard;
        }
    }
}
