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

#include "SolarLive.glsl"

#ifdef DESC_SET_VERTEX_DATA
#ifdef DESC_SET_GLOBAL_UNIFORM
#ifdef DESC_SET_TEXTURES



#if defined( HITINFO_INL_PRIM )
vec3 processAlbedoGrad(
    uint geometryInstanceFlags,
    const vec2 texCoords[ 4 ], const uint layerColorTextures[ 4 ], const uint layerColors[ 4 ],
    const vec2 dPdx[ 4 ], const vec2 dPdy[ 4 ] )

#elif defined( HITINFO_INL_RFL )
vec3 processAlbedoRayConeDeriv(
    uint geometryInstanceFlags,
    const vec2 texCoords[ 4 ], const uint layerColorTextures[ 4 ], const uint layerColors[ 4 ],
    const DerivativeSet derivSet )

#elif defined( HITINFO_INL_INDIR )
vec3 processAlbedo(
    uint geometryInstanceFlags,
    const vec2 texCoords[ 4 ], const uint layerColorTextures[ 4 ], const uint layerColors[ 4 ],
    float lod )
#endif
{
    #if GEOM_INST_FLAG_BLENDING_LAYER_COUNT != 4
        #error
    #endif
    #if MATERIAL_MAX_ALBEDO_LAYERS > GEOM_INST_FLAG_BLENDING_LAYER_COUNT
        #error
    #endif

    vec3 dst                 = vec3( 1.0 );
    bool hasAnyAlbedoTexture = false;

    [[unroll]] for( int i = 0; i < MATERIAL_MAX_ALBEDO_LAYERS; i++ )
    {
        if( i == 1 )
        {
            if( ( geometryInstanceFlags & GEOM_INST_FLAG_EXISTS_LAYER1 ) == 0 )
            {
                continue;
            }
        }
        else if( i == 2 )
        {
            if( ( geometryInstanceFlags & GEOM_INST_FLAG_EXISTS_LAYER2 ) == 0 )
            {
                continue;
            }
        }
        else if( i == 3 )
        {
            if( ( geometryInstanceFlags & GEOM_INST_FLAG_EXISTS_LAYER3 ) == 0 )
            {
                continue;
            }
        }

    #if defined( HITINFO_INL_CLASSIC_SHADING )
        if( !classicShading_PRIM() )
        {
            if( i == MATERIAL_LIGHTMAP_LAYER_INDEX )
            {
                // ignore lightmap layer, if using RT illumination
                continue;
            }
        }
    #endif

        if( layerColorTextures[ i ] != MATERIAL_NO_TEXTURE )
        {
            const vec4 src = unpackUintColor( layerColors[ i ] ) *
    #if defined( HITINFO_INL_PRIM )
                getTextureSampleGrad( layerColorTextures[ i ], texCoords[ i ], dPdx[ i ], dPdy[ i ] );
    #elif defined( HITINFO_INL_RFL )
                getTextureSampleDerivSet( layerColorTextures[ i ], texCoords[ i ], derivSet, i );
    #elif defined( HITINFO_INL_INDIR )
                getTextureSampleLod( layerColorTextures[ i ], texCoords[ i ], lod );
    #endif

            uint layerBlendType =
                ( geometryInstanceFlags >> ( MATERIAL_BLENDING_TYPE_BIT_COUNT * i ) )
                    & MATERIAL_BLENDING_TYPE_BIT_MASK;

            bool opq = ( layerBlendType == MATERIAL_BLENDING_TYPE_OPAQUE );
            bool alp = ( layerBlendType == MATERIAL_BLENDING_TYPE_ALPHA );
            bool add = ( layerBlendType == MATERIAL_BLENDING_TYPE_ADD );
            bool shd = ( layerBlendType == MATERIAL_BLENDING_TYPE_SHADE );

            // simple fix for layerColorTextures that have alpha-tested blending for the first layer
            // (just makes "opq" instead of "alp" for that partuicular case);
            // without this fix, alpha-tested geometry will have white color around borders
            opq = opq || ( alp && i == 0 );
            alp = alp && !opq;

            dst = float(opq) * (src.rgb) +
                  float(alp) * (src.rgb * src.a + dst * (1 - src.a)) +
                  float(add) * (src.rgb + dst) +
                  float(shd) * (src.rgb * dst * 2);

            hasAnyAlbedoTexture = true;
        }
    }

    // if no albedo textures, use primary color
    dst = mix( unpackUintColor( layerColors[ 0 ] ).rgb, dst, float( hasAnyAlbedoTexture ) );

    return clamp( dst, vec3( 0 ), vec3( 1 ) );
}


#if defined( HITINFO_INL_INDIR )
vec3 getHitInfoAlbedoOnly( ShPayload pl )
{
    int instanceId, instCustomIndex;
    int geomIndex, primIndex;

    unpackInstanceIdAndCustomIndex( pl.instIdAndIndex, instanceId, instCustomIndex );
    unpackGeometryAndPrimitiveIndex( pl.geomAndPrimIndex, geomIndex, primIndex );

    const ShTriangle tr = getTriangle( instanceId, instCustomIndex, geomIndex, primIndex );

    const vec2 inBaryCoords = pl.baryCoords;
    const vec3 baryCoords   = vec3( 1.0f - inBaryCoords.x - inBaryCoords.y, inBaryCoords.x, inBaryCoords.y );

    vec2 texCoords[] = {
        tr.layerTexCoord[ 0 ] * baryCoords,
        tr.layerTexCoord[ 1 ] * baryCoords,
        tr.layerTexCoord[ 2 ] * baryCoords,
        tr.layerTexCoord[ 3 ] * baryCoords,
    };

    return processAlbedo( tr.geometryInstanceFlags, texCoords, tr.layerColorTextures, tr.layerColors, 0 );
}
#endif // HITINFO_INL_INDIR


#if defined( HITINFO_INL_PRIM )
// "Ray Traced Reflections in 'Wolfenstein: Youngblood'", Jiho Choi, Jim Kjellin, Patrik Willbo, Dmitry Zhdan
float getBounceLOD(float roughness, float viewDist, float hitDist, float screenWidth, float bounceMipBias)
{
    const float range = 300.0 * pow((1.0 - roughness) * 0.9 + 0.1, 4.0);

    vec2 f = vec2(viewDist, hitDist);
    f = clamp(f / range, vec2(0.0), vec2(1.0));
    f = sqrt(f);

    float mip = max(log2(3840.0 / screenWidth), 0.0);

    mip += f.x * 10.0;
    mip += f.y * 10.0;

    return mip + bounceMipBias;
}
#endif // HITINFO_INL_PRIM


#if defined(HITINFO_INL_PRIM)
// Fast, Minimum Storage Ray-Triangle Intersection, Moller, Trumbore
vec3 intersectRayTriangle(const mat3 positions, const vec3 orig, const vec3 dir)
{
    const vec3 edge1 = positions[1] - positions[0];
    const vec3 edge2 = positions[2] - positions[0];

    const vec3 pvec = cross(dir, edge2);

    const float det = dot(edge1, pvec);
    const float invDet = 1.0 / det;

    const vec3 tvec = orig - positions[0];
    const vec3 qvec = cross(tvec, edge1);

    const float u = dot(tvec, pvec) * invDet;
    const float v = dot(dir, qvec) * invDet;

    return vec3(1 - u - v, u, v);
}
#endif // HITINFO_INL_PRIM


#if defined(HITINFO_INL_PRIM)

ShHitInfo getHitInfoPrimaryRay(
    const ShPayload pl,
    const vec3 rayOrigin, const vec3 rayDirAX, const vec3 rayDirAY,
    out vec2 motion, out float motionDepthLinear,
    out vec2 gradDepth, out float depthNDC, out float depthLinear,
    out vec3 emission)

#elif defined(HITINFO_INL_RFL)

ShHitInfo getHitInfoWithRayCone_ReflectionRefraction(
    const ShPayload pl, const RayCone rayCone,
    const vec3 rayOrigin, const vec3 rayDir, const vec3 viewDir,
    in out vec3 virtualPosForMotion,
    out float rayLen,
    out vec2 motion, out float motionDepthLinear,
    out vec3 emission)

#elif defined(HITINFO_INL_INDIR)

ShHitInfo getHitInfoBounce(
    const ShPayload pl, const vec3 rayOrigin, float originRoughness, float bounceMipBias,
    out vec3 emission)

#endif
{
    ShHitInfo h;

    int instanceId, instCustomIndex;
    int geomIndex, primIndex;

    unpackInstanceIdAndCustomIndex(pl.instIdAndIndex, instanceId, instCustomIndex);
    unpackGeometryAndPrimitiveIndex(pl.geomAndPrimIndex, geomIndex, primIndex);

    const ShTriangle tr = getTriangle(instanceId, instCustomIndex, geomIndex, primIndex);
    const ShGeometryInstance materialInst = geometryInstances[ getGeometryIndex( instanceId, geomIndex ) ];

    const float materialNormalStrength = materialRange( materialInst.materialParams0, 0u, 0.0, 2.0 );
    const float materialNormalScale    = materialRange( materialInst.materialParams0, 1u, 0.25, 8.0 );
    const vec2 materialNormalScaleXY = vec2(
        materialRange( materialInst.materialParams8, 0u, 0.25, 8.0 ),
        materialRange( materialInst.materialParams8, 1u, 0.25, 8.0 ) ) * materialNormalScale;
    const vec2 materialNormalOffsetXY = vec2(
        materialRange( materialInst.materialParams8, 2u, -1.0, 1.0 ),
        materialRange( materialInst.materialParams8, 3u, -1.0, 1.0 ) );

    const vec2 inBaryCoords = pl.baryCoords;
    const vec3 baryCoords = vec3(1.0f - inBaryCoords.x - inBaryCoords.y, inBaryCoords.x, inBaryCoords.y);

    vec2 texCoords[] = {
        tr.layerTexCoord[ 0 ] * baryCoords,
        tr.layerTexCoord[ 1 ] * baryCoords,
        tr.layerTexCoord[ 2 ] * baryCoords,
        tr.layerTexCoord[ 3 ] * baryCoords,
    };

    // CRT Geom: per-material UV curvature, applied before texture sampling.
    const uint crtModeUV = materialByte( materialInst.materialParams9, 0u );
    if( crtModeUV == 4u )
    {
        const float curve = materialRange( materialInst.materialParams9, 3u, 0.0, 0.5 );
        const vec2 tile = floor( texCoords[ 0 ] );
        const vec2 centered = fract( texCoords[ 0 ] ) * 2.0 - 1.0;
        const vec2 warped = centered * ( 1.0 + curve * vec2( centered.y * centered.y, centered.x * centered.x ) );
        texCoords[ 0 ] = tile + clamp( warped * 0.5 + 0.5, 0.0, 1.0 );
    }

    h.hitPosition = tr.positions * baryCoords;

    if( ( tr.geometryInstanceFlags & GEOM_INST_FLAG_EXACT_NORMALS ) == 0 )
    {
        h.normal = normalize( tr.normals * baryCoords );
    }
    else
    {
        h.normal = safeNormalize(
            cross( tr.positions[ 1 ] - tr.positions[ 0 ], tr.positions[ 2 ] - tr.positions[ 0 ] ) );

        // always face ray origin
        if( dot( h.normal, h.hitPosition - rayOrigin ) > 0 )
        {
            h.normal *= -1;
        }
    }


#if defined(HITINFO_INL_PRIM)
    // Tracing Ray Differentials, Igehy
    // instead of casting new rays, check intersections on the same triangle
    const vec3 baryCoordsAX = intersectRayTriangle(tr.positions, rayOrigin, rayDirAX);
    const vec3 baryCoordsAY = intersectRayTriangle(tr.positions, rayOrigin, rayDirAY);

    const vec4 viewSpacePosCur   = globalUniform.view     * vec4(h.hitPosition, 1.0);
    const vec4 viewSpacePosPrev  = globalUniform.viewPrev * vec4(tr.prevPositions * baryCoords, 1.0);
    const vec4 viewSpacePosAX    = globalUniform.view     * vec4(tr.positions     * baryCoordsAX, 1.0);
    const vec4 viewSpacePosAY    = globalUniform.view     * vec4(tr.positions     * baryCoordsAY, 1.0);

    const vec4 clipSpacePosCur   = globalUniform.projection     * viewSpacePosCur;
    const vec4 clipSpacePosPrev  = globalUniform.projectionPrev * viewSpacePosPrev;

    const float clipSpaceDepth   = clipSpacePosCur[2];
    const float clipSpaceDepthAX = dot(globalUniform.projection[2], viewSpacePosAX);
    const float clipSpaceDepthAY = dot(globalUniform.projection[2], viewSpacePosAY);

    const vec3 ndcCur            = clipSpacePosCur.xyz  / clipSpacePosCur.w;
    const vec3 ndcPrev           = clipSpacePosPrev.xyz / clipSpacePosPrev.w;

    const vec2 screenSpaceCur    = ndcCur.xy  * 0.5 + 0.5;
    const vec2 screenSpacePrev   = ndcPrev.xy * 0.5 + 0.5;
#endif // HITINFO_INL_PRIM


#if defined(HITINFO_INL_RFL)
    rayLen = length(h.hitPosition - rayOrigin);
#endif


#if defined(HITINFO_INL_RFL)
    virtualPosForMotion += viewDir * rayLen;

    const vec4 viewSpacePosCur   = globalUniform.view     * vec4(virtualPosForMotion, 1.0);
    const vec4 viewSpacePosPrev  = globalUniform.viewPrev * vec4(virtualPosForMotion, 1.0);
    const vec4 clipSpacePosCur   = globalUniform.projection     * viewSpacePosCur;
    const vec4 clipSpacePosPrev  = globalUniform.projectionPrev * viewSpacePosPrev;
    const vec3 ndcCur            = clipSpacePosCur.xyz  / clipSpacePosCur.w;
    const vec3 ndcPrev           = clipSpacePosPrev.xyz / clipSpacePosPrev.w;
    const vec2 screenSpaceCur    = ndcCur.xy  * 0.5 + 0.5;
    const vec2 screenSpacePrev   = ndcPrev.xy * 0.5 + 0.5;

    const float clipSpaceDepth   = clipSpacePosCur[2];
#endif // HITINFO_INL_RFL


#if defined(HITINFO_INL_PRIM)
    depthNDC = ndcCur.z;
    depthLinear = length(viewSpacePosCur.xyz);
#endif


#if defined(HITINFO_INL_PRIM) || defined(HITINFO_INL_RFL)
    // difference in screen-space
    motion = (screenSpacePrev - screenSpaceCur);
#endif


#if defined(HITINFO_INL_PRIM)
    motionDepthLinear = length(viewSpacePosPrev.xyz) - depthLinear;
#elif defined(HITINFO_INL_RFL)
    motionDepthLinear = length(viewSpacePosPrev.xyz) - length(viewSpacePosCur.xyz);
#endif


#if defined(HITINFO_INL_PRIM)
    // gradient of clip-space depth with respect to clip-space coordinates
    gradDepth = vec2(clipSpaceDepthAX - clipSpaceDepth, clipSpaceDepthAY - clipSpaceDepth);
#elif defined(HITINFO_INL_RFL)
    // don't touch gradDepth for reflections / refractions
#endif


#if defined( HITINFO_INL_PRIM )
    // pixel's footprint in texture space
    const vec2 dTdx[] = {
        ( tr.layerTexCoord[ 0 ] * baryCoordsAX - texCoords[ 0 ] ),
        ( tr.layerTexCoord[ 1 ] * baryCoordsAX - texCoords[ 1 ] ),
        ( tr.layerTexCoord[ 2 ] * baryCoordsAX - texCoords[ 2 ] ),
        ( tr.layerTexCoord[ 3 ] * baryCoordsAX - texCoords[ 3 ] ),
    };

    const vec2 dTdy[] = {
        ( tr.layerTexCoord[ 0 ] * baryCoordsAY - texCoords[ 0 ] ),
        ( tr.layerTexCoord[ 1 ] * baryCoordsAY - texCoords[ 1 ] ),
        ( tr.layerTexCoord[ 2 ] * baryCoordsAY - texCoords[ 2 ] ),
        ( tr.layerTexCoord[ 3 ] * baryCoordsAY - texCoords[ 3 ] ),
    };

    // POM v1: primary rays only, diffuse luminance is the height field.
    // Shift base-layer UV once so albedo, ORM, emissive and normal share the offset.
    // The height is sampled at the original UV; no extra textures or descriptor changes.
    const uint pomPacked = materialByte( materialInst.materialParams7, 3u );
    const uint pomDepthBits = pomPacked & 31u;
    if( pomDepthBits != 0u && tr.layerColorTextures[ 0 ] != MATERIAL_NO_TEXTURE )
    {
        const float pomDepth = float( pomDepthBits ) * ( 0.08 / 31.0 );
        const bool pomInvert = ( pomPacked & 32u ) != 0u;
        const int pomSteps = 8 + int( ( pomPacked >> 6u ) & 3u ) * 8;
        const vec3 pomView = safeNormalize( rayOrigin - h.hitPosition );
        const vec3 pomT = safeNormalize( tr.tangent.xyz );
        const vec3 pomB = safeNormalize( cross( h.normal, pomT ) * tr.tangent.w );
        const vec3 pomV = vec3( dot( pomView, pomT ), dot( pomView, pomB ), dot( pomView, h.normal ) );
        if( pomV.z > 0.10 )
        {
            const vec2 pomDelta = ( pomV.xy / max( pomV.z, 0.15 ) ) * pomDepth / float( pomSteps );
            vec2 pomUV = texCoords[ 0 ];
            vec2 pomPreviousUV = pomUV;
            float pomLayer = 0.0;
            float pomPreviousLayer = 0.0;
            float pomHeight = 1.0;
            float pomPreviousHeight = 1.0;
            for( int pomI = 0; pomI < pomSteps; ++pomI )
            {
                const vec3 pomRgb = getTextureSampleGrad( tr.layerColorTextures[ 0 ], pomUV, dTdx[ 0 ], dTdy[ 0 ] ).rgb;
                pomHeight = dot( pomRgb, vec3( 0.2126, 0.7152, 0.0722 ) );
                if( pomInvert ) pomHeight = 1.0 - pomHeight;
                if( pomLayer >= pomHeight ) break;
                pomPreviousUV = pomUV;
                pomPreviousLayer = pomLayer;
                pomPreviousHeight = pomHeight;
                pomUV -= pomDelta;
                pomLayer += 1.0 / float( pomSteps );
            }
            const float pomAfter = pomHeight - pomLayer;
            const float pomBefore = pomPreviousHeight - pomPreviousLayer;
            const float pomWeight = clamp( pomAfter / ( pomAfter - pomBefore + 0.00001 ), 0.0, 1.0 );
            texCoords[ 0 ] = mix( pomUV, pomPreviousUV, pomWeight );
        }
    }

    h.albedo = processAlbedoGrad( tr.geometryInstanceFlags,
                                  texCoords,
                                  tr.layerColorTextures,
                                  tr.layerColors,
                                  dTdx, dTdy );
#endif // HITINFO_INL_PRIM


#if defined(HITINFO_INL_RFL)
    DerivativeSet derivSet = getTriangleUVDerivativesFromRayCone(tr, h.normal, rayCone, rayDir);

    h.albedo = processAlbedoRayConeDeriv( tr.geometryInstanceFlags,
                                          texCoords,
                                          tr.layerColorTextures,
                                          tr.layerColors,
                                          derivSet );
#endif // HITINFO_INL_RFL


#if defined(HITINFO_INL_INDIR)
    const float viewDist = length(h.hitPosition - globalUniform.cameraPosition.xyz);
    const float hitDistance = length(h.hitPosition - rayOrigin);

    const float lod = getBounceLOD(originRoughness, viewDist, hitDistance, globalUniform.renderWidth, bounceMipBias);

    h.albedo = processAlbedo(tr.geometryInstanceFlags, texCoords, tr.layerColorTextures, tr.layerColors, lod);
#endif // HITINFO_INL_INDIR


    if( tr.occlusionRougnessMetallicTexture != MATERIAL_NO_TEXTURE )
    {
        const vec3 orm =
    #if defined( HITINFO_INL_PRIM )
            getTextureSampleGrad( tr.occlusionRougnessMetallicTexture, texCoords[ 0 ], dTdx[ 0 ], dTdy[ 0 ] ).xyz;
    #elif defined( HITINFO_INL_RFL )
            getTextureSampleDerivSet( tr.occlusionRougnessMetallicTexture, texCoords[ 0 ], derivSet, 0 ).xyz;
    #elif defined( HITINFO_INL_INDIR )
            getTextureSampleLod( tr.occlusionRougnessMetallicTexture, texCoords[ 0 ], lod ).xyz;
    #endif

        h.roughness = orm[ 1 ];
        h.metallic  = orm[ 2 ];
    }
    else
    {
        h.roughness = tr.roughnessDefault;
        h.metallic  = tr.metallicDefault;
    }
    h.roughness = max( h.roughness, max( globalUniform.minRoughness, MIN_GGX_ROUGHNESS ) );


    if( tr.emissiveTexture != MATERIAL_NO_TEXTURE )
    {
        emission =
    #if defined( HITINFO_INL_PRIM )
            getTextureSampleGrad( tr.emissiveTexture, texCoords[ 0 ], dTdx[ 0 ], dTdy[ 0 ] ).rgb;
    #elif defined( HITINFO_INL_RFL )
            getTextureSampleDerivSet( tr.emissiveTexture, texCoords[ 0 ], derivSet, 0 ).rgb;
    #elif defined( HITINFO_INL_INDIR )
            getTextureSampleLod( tr.emissiveTexture, texCoords[ 0 ], lod ).rgb;
    #endif
    }
    else
    {
        emission = h.albedo * tr.emissiveMult;
    }


#if defined(HITINFO_INL_INDIR)
    // ignore precise normals for indirect
#else
    if (tr.normalTexture != MATERIAL_NO_TEXTURE)
    {
        // Existing authored normal-map path.
        // Less details in normal maps for better denoising.
        const float suppressDetails = 5.0;

        vec2 nrm =
    #if defined( HITINFO_INL_PRIM )
            getTextureSampleGrad( tr.normalTexture, texCoords[ 0 ] * materialNormalScaleXY + materialNormalOffsetXY, dTdx[ 0 ] * suppressDetails * materialNormalScaleXY, dTdy[ 0 ] * suppressDetails * materialNormalScaleXY )
    #elif defined( HITINFO_INL_RFL )
            getTextureSampleDerivSet( tr.normalTexture, texCoords[ 0 ] * materialNormalScaleXY + materialNormalOffsetXY, derivSet, 0 )
    #endif
            .xy;
        nrm.xy = nrm.xy * 2.0 - vec2( 1.0 );

        const vec3 bitangent = cross(h.normal, tr.tangent.xyz) * tr.tangent.w;
        const vec3 newNormal = safeNormalize(tr.tangent.xyz * nrm.x + bitangent * nrm.y + h.normal);

        h.normal = safeNormalize( mix( h.normal, newNormal, clamp( globalUniform.normalMapStrength * materialNormalStrength, 0.0, 2.0 ) ) );
    }
    else if( ( tr.geometryInstanceFlags & GEOM_INST_FLAG_GENERATE_NORMALS ) != 0 &&
             tr.layerColorTextures[ 0 ] != MATERIAL_NO_TEXTURE )
    {
        // Generated detail-normal path for legacy materials that have no authored
        // normal map. The first albedo texture is treated as a height source.
        //
        // This deliberately reuses the existing Generate Normals checkbox and the
        // existing Normal Strength / Normal Scale material controls, so no new C++
        // metadata or JSON fields are required.
        const uint detailTexture = tr.layerColorTextures[ 0 ];
        const ivec2 detailTextureSizeI = textureSize( getTexture( detailTexture ), 0 );
        const vec2 detailTexel =
            vec2( 1.0 ) / max( vec2( detailTextureSizeI ), vec2( 1.0 ) );

        const vec2 detailUV = texCoords[ 0 ] * materialNormalScaleXY + materialNormalOffsetXY;

        vec3 detailCenter;
        vec3 detailRight;
        vec3 detailUp;

    #if defined( HITINFO_INL_PRIM )
        const vec2 detailDx = dTdx[ 0 ] * materialNormalScaleXY;
        const vec2 detailDy = dTdy[ 0 ] * materialNormalScaleXY;

        detailCenter = getTextureSampleGrad(
            detailTexture, detailUV, detailDx, detailDy ).rgb;
        detailRight = getTextureSampleGrad(
            detailTexture, detailUV + vec2( detailTexel.x, 0.0 ), detailDx, detailDy ).rgb;
        detailUp = getTextureSampleGrad(
            detailTexture, detailUV + vec2( 0.0, detailTexel.y ), detailDx, detailDy ).rgb;
    #elif defined( HITINFO_INL_RFL )
        detailCenter = getTextureSampleDerivSet(
            detailTexture, detailUV, derivSet, 0 ).rgb;
        detailRight = getTextureSampleDerivSet(
            detailTexture, detailUV + vec2( detailTexel.x, 0.0 ), derivSet, 0 ).rgb;
        detailUp = getTextureSampleDerivSet(
            detailTexture, detailUV + vec2( 0.0, detailTexel.y ), derivSet, 0 ).rgb;
    #endif

        // Perceptual luminance makes the diffuse texture act as a simple height map.
        const vec3 luminanceWeights = vec3( 0.2126, 0.7152, 0.0722 );
        const float heightCenter = dot( detailCenter, luminanceWeights );
        const float heightRight  = dot( detailRight,  luminanceWeights );
        const float heightUp     = dot( detailUp,     luminanceWeights );

        const float detailStrength =
            clamp( globalUniform.normalMapStrength * materialNormalStrength, 0.0, 2.0 );

        // Height derivatives become a tangent-space normal. Negative gradient makes
        // brighter neighboring texels rise toward the viewer instead of sink.
        const float gradX = ( heightRight - heightCenter ) * detailStrength * 8.0;
        const float gradY = ( heightUp    - heightCenter ) * detailStrength * 8.0;
        const vec3 detailNormalTS = safeNormalize( vec3( -gradX, -gradY, 1.0 ) );

        const vec3 tangent = safeNormalize( tr.tangent.xyz );
        const vec3 bitangent = safeNormalize( cross( h.normal, tangent ) * tr.tangent.w );
        const vec3 generatedNormal = safeNormalize(
            tangent * detailNormalTS.x +
            bitangent * detailNormalTS.y +
            h.normal * detailNormalTS.z );

        h.normal = generatedNormal;
    }
#endif // HITINFO_INL_INDIR

#if defined( HITINFO_INL_CLASSIC_SHADING )
    if( classicShading_PRIM() )
    {
        h.albedo *= (
            unpackUintColor(tr.vertexColors[0]).rgb * baryCoords[0] +
            unpackUintColor(tr.vertexColors[1]).rgb * baryCoords[1] +
            unpackUintColor(tr.vertexColors[2]).rgb * baryCoords[2]
        );
    }
#endif


    // Per-texture CRT approximations inspired by common CRT display techniques.
    // This is a material shader, not a full-frame post-process port.
    const uint crtMode = materialByte( materialInst.materialParams9, 0u );
    if( crtMode >= 1u && crtMode <= 4u )
    {
        const float scanStrength = materialRange( materialInst.materialParams9, 1u, 0.0, 1.0 );
        const float maskStrength = materialRange( materialInst.materialParams9, 2u, 0.0, 1.0 );
        const vec2 crtUV = texCoords[ 0 ];
        const float scanFreq = crtMode == 2u ? 180.0 : ( crtMode == 3u ? 240.0 : 320.0 );
        const float scan = 0.5 + 0.5 * cos( crtUV.y * scanFreq * 6.2831853 );
        const float scanMod = 1.0 - scanStrength * ( 1.0 - scan );
        const float triad = floor( fract( crtUV.x * 320.0 ) * 3.0 );
        const vec3 mask = vec3( triad == 0.0 ? 1.0 : 0.55,
                                triad == 1.0 ? 1.0 : 0.55,
                                triad == 2.0 ? 1.0 : 0.55 );
        const float maskAmount = crtMode == 3u ? maskStrength : maskStrength * 0.6;
        h.albedo *= scanMod * mix( vec3( 1.0 ), mask, maskAmount );
        if( crtMode == 1u )
        {
            h.albedo = pow( max( h.albedo, vec3( 0.0 ) ), vec3( 0.92 ) );
        }
        else if( crtMode == 3u )
        {
            h.albedo += h.albedo * h.albedo * 0.12; // Local diffusion approximation.
        }
    }

    // -------------------------------------------------------------------------
    // Optional texture material extensions, parameterized by Texture Inspector V2.
    // -------------------------------------------------------------------------
    {
        const bool useFresnel =
            ( tr.geometryInstanceFlags & GEOM_INST_FLAG_FRESNEL ) != 0;
        const bool useHologram =
            ( tr.geometryInstanceFlags & GEOM_INST_FLAG_HOLOGRAM ) != 0;

        const float fresnelPower = materialRange( materialInst.materialParams0, 2u, 0.25, 16.0 );
        const float fresnelIntensity = materialRange( materialInst.materialParams0, 3u, 0.0, 10.0 );
        const vec3 fresnelColor = materialRgb(
            materialByte( materialInst.materialParams1, 0u ),
            materialByte( materialInst.materialParams1, 1u ),
            materialByte( materialInst.materialParams1, 2u ) );

        const uint emissiveMode = materialByte( materialInst.materialParams1, 3u );

        const float holoScale = materialRange( materialInst.materialParams2, 0u, 0.1, 64.0 );
        const float holoSpeed = materialRange( materialInst.materialParams2, 1u, 0.0, 20.0 );
        const float holoIntensity = materialRange( materialInst.materialParams2, 2u, 0.0, 10.0 );
        const float holoTint = materialRange( materialInst.materialParams2, 3u, 0.0, 1.0 );
        const float holoScan = materialRange( materialInst.materialParams3, 0u, 0.0, 5.0 );
        const float holoRim = materialRange( materialInst.materialParams3, 1u, 0.0, 5.0 );
        const float holoPulse = materialRange( materialInst.materialParams3, 2u, 0.0, 20.0 );
        const vec3 holoColor = materialRgb(
            materialByte( materialInst.materialParams3, 3u ),
            materialByte( materialInst.materialParams4, 0u ),
            materialByte( materialInst.materialParams4, 1u ) );

        const vec2 emissiveDirection = vec2(
            materialRange( materialInst.materialParams4, 2u, -1.0, 1.0 ),
            materialRange( materialInst.materialParams4, 3u, -1.0, 1.0 ) );
        const float emissiveSpeed = materialRange( materialInst.materialParams5, 0u, 0.0, 20.0 );
        const float emissiveScale = materialRange( materialInst.materialParams5, 1u, 0.1, 20.0 );
        const float emissiveWidth = materialRange( materialInst.materialParams5, 2u, 0.01, 1.0 );
        const float emissiveSoftness = materialRange( materialInst.materialParams5, 3u, 0.001, 0.5 );
        const float emissiveAnimIntensity = materialRange( materialInst.materialParams6, 0u, 0.0, 10.0 );

        if( emissiveMode != 0u && emissiveAnimIntensity > 0.0 )
        {
            vec2 dir = emissiveDirection;
            const float dirLen = length( dir );
            dir = dirLen > 0.001 ? dir / dirLen : vec2( 0.0, 1.0 );
            const float coord = dot( texCoords[ 0 ], dir ) * emissiveScale;
            float pattern = 1.0;

            if( emissiveMode == 1u ) // Bars
            {
                const float f = abs( fract( coord + globalUniform.time * emissiveSpeed ) - 0.5 ) * 2.0;
                pattern = 1.0 - smoothstep( emissiveWidth, min( 1.0, emissiveWidth + emissiveSoftness ), f );
            }
            else if( emissiveMode == 2u ) // Pulse
            {
                pattern = 0.5 + 0.5 * sin( globalUniform.time * emissiveSpeed + coord );
            }
            else if( emissiveMode == 3u ) // Scan
            {
                const float scan = abs( fract( coord - globalUniform.time * emissiveSpeed ) - 0.5 ) * 2.0;
                pattern = 1.0 - smoothstep( emissiveWidth, min( 1.0, emissiveWidth + emissiveSoftness ), scan );
            }

            emission *= 1.0 + pattern * emissiveAnimIntensity;
        }

        // Isolated Solar test material marker: reserved Scan + high intensity.
        if(emissiveMode==3u && emissiveAnimIntensity>9.0) {
            vec3 liveColor,liveGlow;vec2 detail;
            solarMaterial(h.hitPosition,globalUniform.time,liveColor,liveGlow,detail);
            h.albedo=liveColor;emission=liveGlow;
            h.roughness=.38;h.metallic=0;
            h.normal=safeNormalize(h.normal+vec3(detail.x,0,detail.y));
        }
        if( useFresnel || useHologram )
        {
            const vec3 toRayOrigin = safeNormalize( rayOrigin - h.hitPosition );
            const float nDotV = clamp(
                abs( dot( safeNormalize( h.normal ), toRayOrigin ) ), 0.0, 1.0 );
            const float fresnel = pow( 1.0 - nDotV, max( fresnelPower, 0.001 ) );

            if( useFresnel )
            {
                emission += fresnelColor * fresnel * fresnelIntensity;
            }

            if( useHologram )
            {
                const float scanA =
                    0.5 + 0.5 * sin( h.hitPosition.z * holoScale - globalUniform.time * holoSpeed );
                const float scanB =
                    0.5 + 0.5 * sin( h.hitPosition.z * ( holoScale * 2.4 ) + globalUniform.time * ( holoSpeed * 0.44 ) );
                const float scanLines =
                    smoothstep( 0.62, 0.98, scanA ) +
                    smoothstep( 0.78, 0.99, scanB ) * 0.35;
                const float pulse = 0.85 + 0.15 * sin(
                    globalUniform.time * holoPulse +
                    h.hitPosition.x * 0.35 + h.hitPosition.y * 0.25 );

                h.albedo = mix( h.albedo, holoColor, holoTint );
                h.metallic = 0.0;
                h.roughness = max( h.roughness, 0.20 );
                emission += holoColor *
                            ( 0.35 * holoIntensity + scanLines * holoScan + fresnel * holoRim ) *
                            pulse;
            }
        }
    }

    h.instCustomIndex = instCustomIndex;
    h.geometryInstanceFlags = tr.geometryInstanceFlags;
    h.portalIndex = tr.portalIndex;

    return h;
}

#endif // DESC_SET_TEXTURES
#endif // DESC_SET_GLOBAL_UNIFORM
#endif // DESC_SET_VERTEX_DATA
