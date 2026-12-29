#include "RtxPreview.h"
#include "AshimaSimplex.h"
#include "SeaWaves.h"
#include "ElectroNoise.h"
#include "BoostFlame.h"
#include "port/network/CoopCustomization.h"
#include "port/network/CoopNetwork.h"


#ifdef STARSHIP_RTX_PREVIEW
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define RG_USE_SURFACE_WIN32
#include <RTGL1/RTGL1.h>
#include <Fast3D/interpreter.h>
#include <libultraship.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <spdlog/spdlog.h>
#include <chrono>
#include <filesystem>
#include <stdexcept>
#include <vector>
#include <cmath>
#include <algorithm>

extern "C" {
#include "sf64context.h"
#include "sf64event.h"
extern u8 gMissedZoSearchlight;
}
#include <map>
#include <string_view>


namespace RtxPreview {
namespace {
LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM w, LPARAM l) {
    const bool embedded=(GetWindowLongPtrW(window,GWL_STYLE)&WS_CHILD)!=0;
    if(embedded && message==WM_NCHITTEST)return HTTRANSPARENT;
    if(embedded && message==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
    if (message == WM_CLOSE) { CVarSetInteger("gRtxFullWindow",0);CVarSetInteger("gRtxPreview", 0); return 0; }
    return DefWindowProcW(window, message, w, l);
}
void Print(const char* message, RgMessageSeverityFlags, void*) { SPDLOG_INFO("[RTX] {}", message); }
template<typename T> T Load(HMODULE module, const char* name) {
    auto address = GetProcAddress(module, name);
    if (!address) throw std::runtime_error(std::string("Missing renderer function: ") + name);
    return reinterpret_cast<T>(address);
}
void Check(RgResult result, const char* operation) {
    if(result!=RG_RESULT_SUCCESS && result!=RG_RESULT_SUCCESS_FOUND_MESH)
        throw std::runtime_error(std::string(operation)+" failed ("+std::to_string(result)+")");
}
constexpr float KatinaSunDirection[3]={-.42f,0.0f,-.907f};
class Preview final : public Fast::GeometryObserver {
public:
    Fast::Interpreter* interpreter=nullptr;
    std::string status="Off. Original renderer is active.";
    bool IsCapturing() const override { return started; }
    void BeginFrame() override {
        cameraValid=false;
        batches.clear(); fogBatches.clear(); pointLights.clear(); sectorYHeadlights.clear(); bossAttachments.clear(); laserGeometry.clear(); planetNative.clear(); searchBeams.clear(); eyeBeams.clear(); katinaMothershipLights.clear(); citySmokeSources.clear();citySmokeSourcesReady=false; sunVisible=false; groundCount=0; triangleCount=0; waterCount=0; alphaCount=0; skyCount=0; fogFar=0; started=false;
        if(gGameState!=GSTATE_PLAY || gCurrentLevel!=LEVEL_VENOM_ANDROSS || gDrawBackdrop!=1)androssGasFrame=-1;
        if(CVarGetInteger("gRtxFullWindow",0))CVarSetInteger("gRtxPreview",1);
        if(!CVarGetInteger("gRtxPreview",0)) { Close();return; }
        try {
            if(instance && fullWindow!=bool(CVarGetInteger("gRtxFullWindow",0)))Close();
            if(!instance) Open();
            if(fullWindow)SyncMainWindow();
            MSG message;
            while(PeekMessageW(&message,window,0,0,PM_REMOVE)) {TranslateMessage(&message);DispatchMessageW(&message);}
            if(!CVarGetInteger("gRtxPreview",0)) {Close();return;}
            RgStartFrameInfo info={};info.pMapName="starship-live-preview";info.ignoreExternalGeometry=true;
            Check(start(instance,&info),"Start frame");started=true;
        } catch(const std::exception& error) { Fail(error.what()); }
    }
    void Triangle(const float positions[3][3],const uint8_t colors[3][4],const float uv[3][2],
                  const Fast::GeometryMaterial& material,float fov) override {
        if(!started || triangleCount>=100000) return;
        const uint32_t effectSlot=material.emissionEvent & 0xffffu;
        if(gCurrentLevel==LEVEL_SOLAR && material.emission==2 && effectSlot>=9410 && effectSlot<9414 && CVarGetInteger("gRtxSolarShockwave",1))return;
        if(material.effectIndex<ARRAY_COUNT(gEffects) && gEffects[material.effectIndex].obj.id==OBJ_EFFECT_SMOKE_2 && CitySmokeReplaces(gEffects[material.effectIndex]))return;
        if((gCurrentLevel==LEVEL_CORNERIA || gCurrentLevel==LEVEL_MACBETH) && material.emission==1 && effectSlot>=1000 && effectSlot<1000+ARRAY_COUNT(gEffects) &&
           gEffects[effectSlot-1000].obj.id==OBJ_EFFECT_383 && gEffects[effectSlot-1000].scale1>=30 && gPlayer && gPlayer[0].state==PLAYERSTATE_LEVEL_COMPLETE)return;

        if(gCurrentLevel==LEVEL_ZONESS && material.emission==2 && effectSlot>=10000 && effectSlot<10000+ARRAY_COUNT(gActors)){
            auto& beam=searchBeams[effectSlot];
            for(int a=0;a<3;a++){beam.origin[a]=material.lightPosition[a]*.01f;beam.axis[a]=material.lightUp[a];}
            for(int i=0;i<3;i++){float along=0,r2=0;for(int a=0;a<3;a++){float d=positions[i][a]*.01f-beam.origin[a];along+=d*beam.axis[a];r2+=d*d;}beam.length=std::max(beam.length,along);beam.radius=std::max(beam.radius,std::sqrt(std::max(0.0f,r2-along*along)));}
            return; // Native still draws its billboard; RTX uses the captured 3D cone below.
        }
        if(gCurrentLevel==LEVEL_VENOM_ANDROSS && material.emission==2 && (effectSlot==20003 || effectSlot==20004)){
            auto& eye=eyeBeams[effectSlot];
            // Eye sockets point along their animated limb's local +X axis (Y cross Z).
            const auto* y=material.lightUp;const auto* z=material.lightDirection;
            eye.axis[0]=y[1]*z[2]-y[2]*z[1];eye.axis[1]=y[2]*z[0]-y[0]*z[2];eye.axis[2]=y[0]*z[1]-y[1]*z[0];
        }
        if(AndrossFinalBlastActive() && material.emission==1 && effectSlot>=1000 && effectSlot<1000+ARRAY_COUNT(gEffects)){
            const auto id=gEffects[effectSlot-1000].obj.id;if(id==OBJ_EFFECT_383 || id==OBJ_EFFECT_384)return;
        }
        if(gCurrentLevel==LEVEL_KATINA && material.emission==2 && (effectSlot==22000 || effectSlot==22002)){
            auto& emitter=katinaMothershipLights[effectSlot];
            for(int a=0;a<3;a++){emitter.origin[a]=material.lightPosition[a]*.01f;emitter.axis[a]=material.lightUp[a];}
            for(int i=0;i<3;i++){float along=0;for(int a=0;a<3;a++)along+=(positions[i][a]*.01f-emitter.origin[a])*emitter.axis[a];if(std::abs(along)>emitter.length){emitter.length=std::abs(along);emitter.radius=along<0?-1.f:1.f;}}
            if(effectSlot==22000){
                // Keep the metal hull in the regular lighting path; only green texels glow.
                auto surface=material;surface.emission=0;surface.emissionEvent=0;Triangle(positions,colors,uv,surface,fov);
                const auto texture=Texture(material.texture,&surface);auto& glow=batches["katina-green-panels:"+texture];
                glow.texture=texture;glow.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;glow.greenPanels=true;
                for(int i=0;i<3;i++){RgPrimitiveVertex v={};for(int a=0;a<3;a++)v.position[a]=positions[i][a]*.00998f;
                    v.texCoord[0]=uv[i][0]/((material.texture.wrapS&G_TX_MIRROR)?2.f:1.f);v.texCoord[1]=uv[i][1]/((material.texture.wrapT&G_TX_MIRROR)?2.f:1.f);
                    v.color=0x00ffffffu | uint32_t(255-material.fogFactors[i])<<24;glow.vertices.push_back(v);}
                return;
            }
        }
        const bool planetEffects=ProceduralPlanetsActive();
        if(planetEffects && (gCurrentLevel==LEVEL_AREA_6 || (gCurrentLevel==LEVEL_METEO && gLevelPhase==0 && (gPathProgress>185668.0f || (gPlayer && gPlayer[0].state==PLAYERSTATE_LEVEL_COMPLETE && gCsFrameCount>260)))) && material.sky && !material.sun){for(int i=0;i<3;i++){RgPrimitiveVertex p={};for(int a=0;a<3;a++)p.position[a]=positions[i][a]*.01f;planetNative.push_back(p);}}
        if(planetEffects && material.texture.resourceName && std::string_view(material.texture.resourceName).find("ast_meteo/aMeCorneriaBg")!=std::string_view::npos)return;
        if((PlanetCloudsActive() || SectorNebulaActive()) && material.sky && !material.sun)return;
        if((WarpSkyActive() || WarpZoneSkyActive()) && material.sky)return;
        if((SpaceStarsActive() || AtmosphereSkyActive()) && material.sky && !material.sun)return;
        try {
        for(int point=0;point<3;++point) for(int axis=0;axis<3;++axis)
            if(!std::isfinite(positions[point][axis]))return;
        if(!material.screen && !material.sun && std::isfinite(fov) && fov>.05f && fov<3) fovY=fov;
        const bool water=(gCurrentLevel==LEVEL_ZONESS && material.ground && !material.sky) ||
            (material.texture.resourceName && std::string_view(material.texture.resourceName)=="ast_corneria/D_CO_6028A60");
        const bool aquasSurface=gCurrentLevel==LEVEL_AQUAS && gAqDrawMode==1 && material.texture.resourceName &&
            std::string_view(material.texture.resourceName)=="ast_aquas/D_AQ_602ACC0";
        const auto visualAge=material.emissionEvent & 0xffffu;
        const bool materializing=material.emission==1 && ((WarpZoneSkyActive() && visualAge>=12000 && visualAge<12015) || ((gCurrentLevel==LEVEL_CORNERIA || gCurrentLevel==LEVEL_SECTOR_Y || gCurrentLevel==LEVEL_ZONESS || (gCurrentLevel==LEVEL_SECTOR_X && gLevelPhase==0)) && visualAge>=12100 && visualAge<12130));
        const float reveal=materializing?MaterializationCoverage(visualAge):1.0f;
        const bool translucent=material.emission==2 || material.translucent && (colors[0][3]<255 || colors[1][3]<255 || colors[2][3]<255 || (material.textureAlpha && !material.texture.opaque));
        uint32_t flags=material.glass ? RG_MESH_PRIMITIVE_GLASS | RG_MESH_PRIMITIVE_THIN_MEDIA : (material.sky || material.sun) ? RG_MESH_PRIMITIVE_SKY : water ? RG_MESH_PRIMITIVE_WATER :
            (material.alphaTest ? RG_MESH_PRIMITIVE_ALPHA_TESTED :
             translucent ? RG_MESH_PRIMITIVE_TRANSLUCENT : 0);
        if(materializing){flags &= ~RG_MESH_PRIMITIVE_TRANSLUCENT;flags |= RG_MESH_PRIMITIVE_ALPHA_TESTED;}
        bool katinaLaser=false;
        if(gCurrentLevel==LEVEL_KATINA && material.emission==1){
            if(effectSlot<ARRAY_COUNT(gPlayerShots)){
                const auto id=gPlayerShots[effectSlot].obj.id;
                katinaLaser=id==PLAYERSHOT_SINGLE_LASER || id==PLAYERSHOT_TWIN_LASER || id==PLAYERSHOT_GFOX_LASER;
            }else if(effectSlot>=1000 && effectSlot<1000+ARRAY_COUNT(gEffects)){
                const auto id=gEffects[effectSlot-1000].obj.id;
                katinaLaser=id==OBJ_EFFECT_ENEMY_LASER_1 || id==OBJ_EFFECT_354 || id==OBJ_EFFECT_355 || id==OBJ_EFFECT_356 || id==OBJ_EFFECT_369 || id==OBJ_EFFECT_376 || id==OBJ_EFFECT_377 || id==OBJ_EFFECT_378 || id==OBJ_EFFECT_380;
            }
        }
        if(material.emission==1 && effectSlot<ARRAY_COUNT(gPlayerShots) && gPlayerShots[effectSlot].obj.id==PLAYERSHOT_TANK)katinaLaser=true;
        if(gCurrentLevel==LEVEL_MACBETH && material.emission==1 && effectSlot>=1000 && effectSlot<1000+ARRAY_COUNT(gEffects) && (gEffects[effectSlot-1000].obj.id==OBJ_EFFECT_378 || gEffects[effectSlot-1000].obj.id==OBJ_EFFECT_380))katinaLaser=true;
        const bool selfLit=!material.screen && (katinaLaser || material.unlitSprite || material.emission==2 || (material.sprite && material.emission==3));
        if(material.sun || (selfLit && !material.sky))flags |= RG_MESH_PRIMITIVE_TRANSLUCENT;
        RECT sunClient={};float sunAspect=1,sunScale=std::tan(fovY*.5f);
        if(material.sun) {
            GetClientRect(window,&sunClient);sunAspect=float(sunClient.right)/std::max<LONG>(1,sunClient.bottom);
            sunVisible |= std::isfinite(material.sunCenterNdc[0]) && std::isfinite(material.sunCenterNdc[1]) &&
                          std::abs(material.sunCenterNdc[0])<1.35f && std::abs(material.sunCenterNdc[1])<1.35f;
            sunViewPosition[0]=material.sunCenterNdc[0]*sunAspect*sunScale;
            sunViewPosition[1]=material.sunCenterNdc[1]*sunScale;sunViewPosition[2]=-1;
        }
        const auto texture=SolarLavaActive() && material.ground && !material.sky ? SolarLavaTexture() : Texture(material.texture, &material);
        const bool hotEngine=material.emission==2 && effectSlot>=1000;
        const uint8_t alpha=255; // Actual opacity belongs to each native vertex and texture.
        // Native combiner color is already carried by each vertex. Applying its
        // average as a second multiplier squares the color and darkens the scene.
        uint32_t tint=0xffffff;
        const std::string key=material.screen?"overlay:"+std::to_string(1000000+triangleCount):texture+":"+std::to_string(flags)+":"+std::to_string(alpha)+":"+std::to_string(tint)+":"+std::to_string(material.emission)+":"+std::to_string(selfLit)+":"+std::to_string(hotEngine)+":"+std::to_string(katinaLaser)+":"+std::to_string(material.metal)+":"+std::to_string(material.ground)+":"+std::to_string(material.screen)+(material.screen?":"+std::to_string(triangleCount):"");
        auto& batch=batches[key];batch.texture=texture;batch.flags=flags;batch.alpha=alpha;batch.tint=tint;batch.emission=materializing?0:material.emission;batch.selfLit=selfLit;batch.hotEngine=hotEngine;batch.laser=katinaLaser;batch.sun=material.sun;batch.overlay=material.screen;batch.metal=material.metal;batch.ground=material.ground;
        // Model attachment identity is independent of the point-light allocation budget.
        if(material.emission==1 && ((effectSlot>=9110 && effectSlot<=9114) || (effectSlot>=9120 && effectSlot<=9122))){
            RgPrimitiveVertex attachment={};for(int a=0;a<3;a++)attachment.position[a]=material.lightPosition[a]*.01f;
            bossAttachments.try_emplace(effectSlot,attachment);
        }
        if(material.emission && !materializing && !(gCurrentLevel==LEVEL_VENOM_ANDROSS && ((effectSlot>=17000 && effectSlot<17000+ARRAY_COUNT(gActors)) || (effectSlot>=18000 && effectSlot<18000+ARRAY_COUNT(gTexturedLines)))) && !(gCurrentLevel==LEVEL_VENOM_ANDROSS && (effectSlot==20003 || effectSlot==20004)) && !(gCurrentLevel==LEVEL_KATINA && effectSlot==22002) && pointLights.size()<192 && !pointLights.contains(material.emissionEvent)) {
            PointLight source={};source.kind=material.emission;source.laser=katinaLaser;
            // Player-attached charge stars are much closer to the ship than fired beams.
            const uint32_t sourceSlot=material.emissionEvent & 0xffffu;
            if(material.emission==1 && sourceSlot>=2000 && sourceSlot<2004)source.kind=4;
            for(int axis=0;axis<3;++axis)source.position.position[axis]=material.lightPosition[axis]*.01f;
            source.ion=material.emission==2 && gCurrentLevel==LEVEL_METEO &&
                       (sourceSlot==9000 || sourceSlot==9001 || sourceSlot==9020 || sourceSlot==9021);
            if(source.ion)std::copy_n(material.lightDirection,3,source.direction);
            uint8_t rgb[3]={material.lightColor[0],material.lightColor[1],material.lightColor[2]};
            // Textured legacy beams carry their hue in the texture, not primitive RGB.
            if((material.emission==1 || material.emission==2 || material.emission==3) && !material.colorLerp && material.texture.pixels && material.texture.width && material.texture.height) {
                uint64_t sums[3]={},weight=0;
                const size_t count=size_t(material.texture.width)*material.texture.height;
                const size_t step=std::max<size_t>(1,count/64);
                for(size_t pixel=0;pixel<count;pixel+=step) {
                    const auto* rgba=material.texture.pixels+pixel*4;weight+=rgba[3];
                    for(int axis=0;axis<3;++axis)sums[axis]+=uint64_t(rgba[axis])*rgba[3];
                }
                if(weight)for(int axis=0;axis<3;++axis)rgb[axis]=uint32_t(rgb[axis])*sums[axis]/weight/255;
            }
            if((material.emission==2 || material.emission==3) && !material.texture.revision) {
                // The native bomb sphere carries its blue lighting gradient in vertex shade.
                for(int axis=0;axis<3;++axis)rgb[axis]=std::max({colors[0][axis],colors[1][axis],colors[2][axis]});
            }
            if(material.emission==2 && material.colorLerp)for(int a=0;a<3;a++)rgb[a]=uint8_t(material.colorPrim[a]*.25f+material.colorEnv[a]*.75f);
            // A small white-hot component lights nearby hulls from Meteo's ion engines.
            // Keep both sides identical and preserve the yellow panel lights.
            if(material.emission==2 && gCurrentLevel==LEVEL_METEO &&
               (sourceSlot==9000 || sourceSlot==9001 || sourceSlot==9020 || sourceSlot==9021)) {
                const unsigned peak=std::max({rgb[0],rgb[1],rgb[2]});
                for(int a=0;a<3;a++)rgb[a]=uint8_t((unsigned(rgb[a])*3+peak)/4);
            }
            if(material.emission==2 && gCurrentLevel==LEVEL_METEO && sourceSlot>=9030 && sourceSlot<=9036)
                std::copy_n(material.colorPrim,3,rgb); // Yellow weak-point artwork uses primitive RGB, not stale environment blue.
            if(gCurrentLevel==LEVEL_VENOM_ANDROSS && material.emission==2 && (sourceSlot==16049 || sourceSlot==16050)){
                const uint8_t cycle[4][3]={{255,24,12},{24,255,48},{40,90,255},{255,255,255}};
                std::copy_n(cycle[gGameFrameCount%4],3,rgb);
            }
            if(gCurrentLevel==LEVEL_VENOM_ANDROSS && material.emission==2 && sourceSlot>=19000 && sourceSlot<19040){
                rgb[0]=200;rgb[1]=90;rgb[2]=255;
            }
            if(gCurrentLevel==LEVEL_ZONESS && material.emission==2 && sourceSlot>=11000 && sourceSlot<11000+ARRAY_COUNT(gActors)){rgb[0]=100;rgb[1]=175;rgb[2]=255;}
            if(gCurrentLevel==LEVEL_MACBETH && material.emission==2 && ((sourceSlot>=25100 && sourceSlot<25100+ARRAY_COUNT(gActors)) || (sourceSlot>=25200 && sourceSlot<25200+ARRAY_COUNT(gActors))))std::copy_n(material.colorPrim,3,rgb); // Authored red/yellow hatch cycle.
            source.color=uint32_t(rgb[0]) | uint32_t(rgb[1])<<8 | uint32_t(rgb[2])<<16 | 0xff000000u;
            pointLights.emplace(material.emissionEvent,source);
        }
        // Locate ion lights at the outward edge of the actual native exhaust,
        // rather than inside the opaque nozzle. This axis follows the boss, not the camera.
        if(material.emission==2){
            auto it=pointLights.find(material.emissionEvent);
            if(it!=pointLights.end() && it->second.ion){auto& source=it->second;
                for(int point=0;point<3;point++){float along=0;for(int a=0;a<3;a++)along+=(positions[point][a]*.01f-source.position.position[a])*source.direction[a];source.extent=std::max(source.extent,along);}
            }
        }
        if(material.ground)++groundCount;
        if((fogFar==0 || material.ground) && !material.sky && material.fog && std::isfinite(material.fogFar) && material.fogFar>material.fogNear && material.fogFar>0) {
            fogFar=material.fogFar*.01f;
            for(int axis=0;axis<3;++axis)fogColor[axis]=material.fogColor[axis]/255.0f;
        }
        ++triangleCount;if(water)++waterCount;if(flags & (RG_MESH_PRIMITIVE_ALPHA_TESTED|RG_MESH_PRIMITIVE_TRANSLUCENT))++alphaCount;
        if(material.sky || material.sun)++skyCount;
        for(int point=0;point<3;++point) {
            RgPrimitiveVertex vertex={};
            for(int axis=0;axis<3;++axis)vertex.position[axis]=positions[point][axis]*(material.screen?1.0f:.01f);
            if(material.sun) {
                // Place the orthographic disc in the sky using its actual screen direction.
                vertex.position[0]=material.sunNdc[point][0]*sunAspect*sunScale*5;
                vertex.position[1]=material.sunNdc[point][1]*sunScale*5;vertex.position[2]=-5;
            }
            const unsigned nativeOpacity=unsigned((water || material.glass ? 255 : colors[point][3]));
            const unsigned opacity=material.sprite && !material.overlay ? std::min(255u,nativeOpacity*5/4) : nativeOpacity;
            // The raster emission attachment is additive: fade emitted RGB as well as alpha.
            const unsigned fade=materializing?unsigned(reveal*255):(material.emission ? opacity : 255);
            vertex.color=uint32_t(colors[point][0]*fade/255) | uint32_t(colors[point][1]*fade/255)<<8 |
                         uint32_t(colors[point][2]*fade/255)<<16 | uint32_t(opacity)<<24;
            if(gCurrentLevel==LEVEL_VENOM_ANDROSS && material.emission==2 && effectSlot>=17000 && effectSlot<17000+ARRAY_COUNT(gActors))
                vertex.color=uint32_t(155*fade/255) | uint32_t(65*fade/255)<<8 | uint32_t(255*fade/255)<<16 | uint32_t(opacity)<<24;
            if(gCurrentLevel==LEVEL_VENOM_ANDROSS && material.emission==2 && effectSlot>=18000 && effectSlot<18000+ARRAY_COUNT(gTexturedLines))
                vertex.color=uint32_t(190*fade/255) | uint32_t(130*fade/255)<<8 | uint32_t(255*fade/255)<<16 | uint32_t(opacity)<<24;
            if(aquasSurface){
                // Preserve the authored surface and leave the seabed untouched.
                vertex.color=uint32_t(colors[point][0]*fade/255*0.30f) |
                    uint32_t(colors[point][1]*fade/255*0.65f)<<8 |
                    uint32_t(colors[point][2]*fade/255)<<16 | uint32_t(opacity)<<24;
            }
            if(materializing){
                const float shimmer=(1-reveal)*(.65f+.2f*std::sin(float(visualAge)*2.4f+positions[point][1]*.025f));
                const float blue[3]={70,165,255};uint32_t packed=uint32_t(opacity)<<24;
                for(int a=0;a<3;a++)packed|=uint32_t((colors[point][a]*(1-shimmer)+blue[a]*shimmer)*fade/255)<<(a*8);
                vertex.color=packed;
            }
            if(material.emission==1 && effectSlot<ARRAY_COUNT(gPlayerShots) &&
               (gPlayerShots[effectSlot].obj.id==PLAYERSHOT_SINGLE_LASER || gPlayerShots[effectSlot].obj.id==PLAYERSHOT_TWIN_LASER || gPlayerShots[effectSlot].obj.id==PLAYERSHOT_TANK))
                {auto glowVertex=vertex;glowVertex.color=(vertex.color & 0x00ffffffu) | uint32_t(255-material.fogFactors[point])<<24;laserGeometry[effectSlot].push_back(glowVertex);}
            vertex.texCoord[0]=uv[point][0]/((material.texture.wrapS & G_TX_MIRROR)?2.0f:1.0f);
            vertex.texCoord[1]=uv[point][1]/((material.texture.wrapT & G_TX_MIRROR)?2.0f:1.0f);
            batch.vertices.push_back(vertex);
            // Fog belongs to the native surface, not to an arbitrary global radius.
            // The separate depth-tested pass preserves both PBR shading and RSP fog.
            if((material.fog || WarpZoneSkyActive() || gCurrentLevel==LEVEL_CORNERIA || gCurrentLevel==LEVEL_ZONESS || gCurrentLevel==LEVEL_VENOM_1) && !material.screen && (!WarpZoneSkyActive() || !material.sky) && (!translucent || water || materializing) && !material.glass &&
               (WarpZoneSkyActive() || gCurrentLevel==LEVEL_CORNERIA || gCurrentLevel==LEVEL_ZONESS || gCurrentLevel==LEVEL_VENOM_1 || material.fogFactors[0] || material.fogFactors[1] || material.fogFactors[2])) {
                auto& fogBatch=fogBatches[key];fogBatch.texture=(material.textureAlpha || materializing)?texture:"";fogBatch.flags=(material.sky?RG_MESH_PRIMITIVE_SKY:0) | ((material.alphaTest || materializing)?RG_MESH_PRIMITIVE_ALPHA_TESTED:0);
                vertex.color=uint32_t(material.fogColor[0]) | uint32_t(material.fogColor[1])<<8 |
                             uint32_t(material.fogColor[2])<<16 | uint32_t(material.fogFactors[point])<<24;
                if(WarpZoneSkyActive()) {
                    float t=std::clamp((-positions[point][2]*.01f-30)/60,0.0f,1.0f);t=t*t*(3-2*t);
                    unsigned fogAlpha=std::max(unsigned(material.fogFactors[point]),unsigned(t*255));
                    vertex.color=28u | 52u<<8 | 92u<<16 | fogAlpha<<24;
                }
                if(gCurrentLevel==LEVEL_CORNERIA && !material.sky){
                    float t=std::clamp((-positions[point][2]*.01f-25)/65,0.0f,1.0f);t=t*t*(3-2*t);
                    unsigned alpha=std::max(unsigned(material.fogFactors[point]),unsigned(t*255));
                    vertex.color=86u | 99u<<8 | 130u<<16 | alpha<<24;
                }
                if(gCurrentLevel==LEVEL_ZONESS && !material.sky){
                    float t=std::clamp((-positions[point][2]*.01f-35)/75,0.0f,1.0f);t=t*t*(3-2*t);
                    unsigned alpha=std::max(unsigned(material.fogFactors[point]),unsigned(t*255));
                    vertex.color=5u|28u<<8|36u<<16|alpha<<24;
                }
                if(gCurrentLevel==LEVEL_VENOM_1 && !material.sky){
                    float t=std::clamp((-positions[point][2]*.01f-30)/65,0.0f,1.0f);t=t*t*(3-2*t);
                    vertex.color=uint32_t(std::max(unsigned(material.fogFactors[point]),unsigned(t*255)))<<24;
                }
                // Fog remains fully opaque at its authored distance throughout materialization.
                // It is the final layer over the transient blue emission and surface fade.
                // Half-percent camera-space bias covers the jittered ray/raster depth difference.
                for(int axis=0;axis<3;++axis)vertex.position[axis]*=.995f;
                fogBatch.vertices.push_back(vertex);
            }
        }
        CaptureSectorYLamps(positions,uv,material);
        } catch(const std::exception& error) { Fail(error.what()); }
    }
    void Camera(const float matrix[4][4]) override {
        cameraValid=false;
        for(int row=0;row<4;++row)for(int col=0;col<4;++col)if(!std::isfinite(matrix[row][col]))return;
        // Native row-vector matrix becomes the renderer's column-vector view.
        // General inversion also preserves the game's underwater distortion.
        float augmented[4][8]={};
        for(int row=0;row<4;++row)for(int col=0;col<4;++col) {
            float value=matrix[col][row];
            if(col==3 && row<3)value*=.01f;
            view[col*4+row]=value;augmented[row][col]=value;
            augmented[row][col+4]=(row==col?1.0f:0.0f);
        }
        for(int pivot=0;pivot<4;++pivot) {
            int best=pivot;
            for(int row=pivot+1;row<4;++row)if(std::abs(augmented[row][pivot])>std::abs(augmented[best][pivot]))best=row;
            if(!std::isfinite(augmented[best][pivot]) || std::abs(augmented[best][pivot])<1e-8f)return;
            for(int col=0;col<8;++col)std::swap(augmented[pivot][col],augmented[best][col]);
            float divisor=augmented[pivot][pivot];
            for(float& value:augmented[pivot])value/=divisor;
            for(int row=0;row<4;++row)if(row!=pivot) {
                float factor=augmented[row][pivot];
                for(int col=0;col<8;++col)augmented[row][col]-=factor*augmented[pivot][col];
            }
        }
        for(int row=0;row<4;++row)for(int col=0;col<4;++col)inverse[row][col]=augmented[row][col+4];
        cameraValid=true;
    }
    void ToWorld(RgPrimitiveVertex& vertex) const {
        if(!cameraValid)return;
        float source[3];std::copy_n(vertex.position,3,source);
        for(int row=0;row<3;++row) {
            vertex.position[row]=inverse[row][3];
            for(int col=0;col<3;++col)vertex.position[row]+=inverse[row][col]*source[col];
        }
    }
    void Burst(const float position[3],uint32_t source,float size) override {
        if(!started || !cameraValid)return;
        if(AndrossFinalBlastActive() && source<ARRAY_COUNT(gEffects) && (gEffects[source].obj.id==OBJ_EFFECT_383 || gEffects[source].obj.id==OBJ_EFFECT_384))return;
        auto p=RgPrimitiveVertex{};for(int axis=0;axis<3;++axis)p.position[axis]=position[axis]*.01f;ToWorld(p);
        const double now=Time();
        if(gCurrentLevel==LEVEL_MACBETH && source<ARRAY_COUNT(gEffects) && gEffects[source].obj.id==OBJ_EFFECT_383 && gEffects[source].scale1>=30 && gPlayer && gPlayer[0].state==PLAYERSTATE_LEVEL_COMPLETE){
            auto it=macbethBlasts.find(source);
            if(it==macbethBlasts.end() && macbethBlasts.size()>=8)return;
            auto& blast=macbethBlasts[source];
            if(blast.start<0 || now-blast.seen>.5){blast.start=now;blast.extent=1.5f*std::clamp(gEffects[source].scale1*.35f,10.0f,35.0f);}
            std::copy_n(p.position,3,blast.position);blast.seen=now;return;
        }
        if(gCurrentLevel==LEVEL_CORNERIA && source<ARRAY_COUNT(gEffects) && gEffects[source].obj.id==OBJ_EFFECT_383 && gEffects[source].scale1>=30 && gPlayer && gPlayer[0].state==PLAYERSTATE_LEVEL_COMPLETE){
            if(corneriaBossBlastSource!=int(source) || now-corneriaBossBlastSeen>.5){corneriaBossBlastStart=now;corneriaBossBlastSource=int(source);corneriaBossBlastExtent=1.5f*std::clamp(gEffects[source].scale1*.35f,10.0f,35.0f);std::copy_n(p.position,3,corneriaBossBlastPosition);}
            std::copy_n(p.position,3,corneriaBossBlastPosition);corneriaBossBlastSeen=now;return;
        }
        const bool smallVolume=!gBossActive && source<ARRAY_COUNT(gEffects) && (gEffects[source].obj.id==OBJ_EFFECT_386 || (gEffects[source].obj.id>=OBJ_EFFECT_FIRE_SMOKE_1 && gEffects[source].obj.id<=OBJ_EFFECT_FIRE_SMOKE_3));
        auto it=bursts.find(source);
        if(it==bursts.end() || (now-it->second.seen>.3 && now-it->second.start>.5)) {
            // A native explosion can spawn several adjacent fire-smoke effects.
            for(const auto& [id,burst]:bursts) {
                float d=0;for(int a=0;a<3;++a)d+=std::pow(p.position[a]-burst.position[a],2);
                if(burst.smallVolume==smallVolume && now-burst.start<.12 && d<4)return;
            }
            if(bursts.size()>=16 && it==bursts.end())return;
            FireBurst burst={};burst.smallVolume=smallVolume;
            burst.start=burst.seen=now;burst.size=std::clamp(size,.5f,12.0f);
            std::copy_n(p.position,3,burst.position);bursts[source]=burst;
        } else {
            auto& burst=it->second;double dt=now-burst.seen;
            if(dt>.001 && dt<.2)for(int a=0;a<3;++a)burst.velocity[a]=std::clamp(float((p.position[a]-burst.position[a])/dt),-80.0f,80.0f);
            std::copy_n(p.position,3,burst.position);burst.seen=now;
        }
    }
    void EndFrame() override {
        if(!started)return;
        try {
            if(nativeSunLevel!=int(gCurrentLevel)){nativeSunLevel=int(gCurrentLevel);nativeSunValid=false;}
            if(sunVisible && cameraValid){float length=0;for(int a=0;a<3;a++){nativeSunTo[a]=0;for(int k=0;k<3;k++)nativeSunTo[a]+=inverse[a][k]*sunViewPosition[k];length+=nativeSunTo[a]*nativeSunTo[a];}length=std::sqrt(length);if(length>.0001f){for(float& v:nativeSunTo)v/=length;nativeSunValid=true;}}
            if(PlanetCloudsActive() || SectorNebulaActive())UploadProceduralSky();
            else if(WarpSkyActive() || WarpZoneSkyActive())UploadWarpSky();
            else if(gGameState==GSTATE_MAP || SpaceStarsActive())UploadMeteoStars();
            else if(AtmosphereSkyActive())UploadAtmosphereSky();else UploadSkyFill();
            UploadPlanets();
            if(cameraValid)for(auto& [key,batch]:batches)if(!batch.overlay) {
                for(auto& vertex:batch.vertices){ToWorld(vertex);
                    if(gCurrentLevel==LEVEL_CORNERIA && (batch.flags & RG_MESH_PRIMITIVE_WATER))
                        vertex.position[1]+=.20f;
 // Twenty native units, visual water plane only.
                }
                // Keep the native continuous water plane; moving ripple normals supply
                // surface detail without exposing a displaced triangle grid.
                // Native flat ground is two-sided; preserve the upward lit face in RTX.
                if(batch.ground)for(size_t i=0;i+2<batch.vertices.size();i+=3) {
                    const auto& a=batch.vertices[i].position;const auto& b=batch.vertices[i+1].position;const auto& c=batch.vertices[i+2].position;
                    const float normalY=(b[2]-a[2])*(c[0]-a[0])-(b[0]-a[0])*(c[2]-a[2]);
                    if(normalY<0)std::swap(batch.vertices[i+1],batch.vertices[i+2]);
                }
            }
            // Water fog is evaluated per pixel; retain the native mesh instead of
            // rebuilding 256 subtriangles per source triangle on every frame.
            const bool nativeUI=!batches.empty() && std::all_of(batches.begin(),batches.end(),[](const auto& item){return item.second.overlay;});
            const bool nativeUIFrame = nativeUI && gGameState!=GSTATE_MAP && UploadNativeUIFrame();

            uint32_t primitiveIndex=0;
            for(const auto& [key,batch]:batches) {
                if(nativeUIFrame)break;
                if(batch.sun)continue; // Sun blends after backdrop and native sky fog.
                RgMeshInfo mesh={};mesh.uniqueObjectID=1;mesh.pMeshName="starship-view-geometry";
                for(int axis=0;axis<3;++axis)mesh.transform.matrix[axis][axis]=1;
                RgMeshPrimitiveInfo primitive={};primitive.pPrimitiveNameInMesh=key.c_str();
                primitive.primitiveIndexInMesh=primitiveIndex++;primitive.flags=batch.flags | RG_MESH_PRIMITIVE_FORCE_EXACT_NORMALS;
                primitive.pVertices=batch.vertices.data();primitive.vertexCount=uint32_t(batch.vertices.size());
                primitive.pTextureName=batch.texture.empty()?nullptr:batch.texture.c_str();
                primitive.color=batch.tint | (uint32_t(batch.alpha)<<24);primitive.emissive=batch.emission==3?.95f:batch.emission==1?.7f:batch.emission==2?.45f:0.0f;
                if(batch.greenPanels)primitive.color=0xfaffffffu;
                else if(batch.selfLit)primitive.color=batch.laser?0xfbffffffu:batch.hotEngine?0xfdffffffu:batch.emission==2?0xfcffffffu:0xfeffffffu; // RsWorld native self-lit sprite pass.
                RgEditorInfo editor={};editor.pbrInfoExists=true;
                editor.pbrInfo.roughnessDefault=(batch.flags & RG_MESH_PRIMITIVE_GLASS)?.05f:(batch.flags & RG_MESH_PRIMITIVE_WATER)?0.12f:batch.metal?0.32f:0.8f;
                editor.pbrInfo.metallicDefault=(batch.flags & RG_MESH_PRIMITIVE_GLASS)?0.0f:batch.metal?.65f:0.0f;
                if(SolarLavaActive() && batch.ground){primitive.emissive=1.2f;editor.pbrInfo.roughnessDefault=.3f;}
                primitive.pEditorInfo=&editor;
                if(batch.overlay) {
                    float identity[16]={};for(int axis=0;axis<4;++axis)identity[axis*5]=1;identity[5]=-1;
                    primitive.emissive=batch.emission?.15f:0;
                    Check(nonWorld(instance,&primitive,identity,nullptr),"Upload native HUD/reticle");
                } else Check(upload(instance,&mesh,&primitive),"Upload game geometry");
                if(batch.flags & RG_MESH_PRIMITIVE_WATER) UploadWaterBed(batch,primitiveIndex++);
            }
            if(!nativeUIFrame && cameraValid)for(auto& [key,batch]:fogBatches) {
                for(auto& vertex:batch.vertices){ToWorld(vertex);
                    if(gCurrentLevel==LEVEL_CORNERIA && key.find("starship/seascape-water-base")!=std::string::npos)
                        vertex.position[1]+=.20f;
 // Keep the water fog on the raised surface.
                }
                RgMeshInfo mesh={};mesh.uniqueObjectID=2;mesh.pMeshName="starship-native-fog";
                for(int axis=0;axis<3;++axis)mesh.transform.matrix[axis][axis]=1;
                RgMeshPrimitiveInfo primitive={};primitive.pPrimitiveNameInMesh=key.c_str();
                primitive.primitiveIndexInMesh=primitiveIndex++;primitive.flags=RG_MESH_PRIMITIVE_TRANSLUCENT | batch.flags;
                primitive.pVertices=batch.vertices.data();primitive.vertexCount=uint32_t(batch.vertices.size());
                primitive.pTextureName=batch.texture.empty()?nullptr:batch.texture.c_str();
                // Explicit compatibility-pass marker shared with RsWorld.frag.
                primitive.color=gCurrentLevel==LEVEL_VENOM_1?0x01f06f0cu:key.find("starship/zoness-toxic-water-base")!=std::string::npos?0x01f06f0bu:(gCurrentLevel==LEVEL_CORNERIA && key.find("starship/seascape-water-base")!=std::string::npos)?0x01f06f0au:0x01f06f09u;
                Check(upload(instance,&mesh,&primitive),"Upload native surface fog");
            }
            if(!nativeUIFrame)for(const auto& [key,batch]:batches)if(batch.sun) {
                RgMeshInfo mesh={};mesh.uniqueObjectID=6;mesh.pMeshName="native-sun-disc";
                for(int axis=0;axis<3;++axis)mesh.transform.matrix[axis][axis]=1;
                RgMeshPrimitiveInfo primitive={};primitive.pPrimitiveNameInMesh=key.c_str();
                primitive.primitiveIndexInMesh=primitiveIndex++;
                primitive.flags=RG_MESH_PRIMITIVE_SKY | RG_MESH_PRIMITIVE_TRANSLUCENT;
                primitive.pVertices=batch.vertices.data();primitive.vertexCount=uint32_t(batch.vertices.size());
                primitive.pTextureName=batch.texture.empty()?nullptr:batch.texture.c_str();primitive.color=0xffffffff;
                Check(upload(instance,&mesh,&primitive),"Blend native sun after backdrop");
            }
            std::vector<std::pair<float,std::pair<uint32_t,PointLight>>> visibleLights;
            for(const auto& [id,source]:pointLights){auto position=source.position;if(source.ion)for(int a=0;a<3;a++)position.position[a]+=source.direction[a]*(source.extent+.35f);ToWorld(position);float distance=0;for(int a=0;a<3;a++)distance+=std::pow(position.position[a]-inverse[a][3],2);PointLight world=source;world.position=position;visibleLights.push_back({distance*(source.laser?.35f:source.kind==2?.4f:source.kind==3?.1f:1.0f),{id,world}});}
            std::sort(visibleLights.begin(),visibleLights.end(),[](const auto& a,const auto& b){return a.first<b.first;});if(visibleLights.size()>64)visibleLights.resize(64);
            for(const auto& candidate:visibleLights) {
                const auto& [id,source]=candidate.second;auto position=source.position;
                RgSphericalLightUploadInfo lamp={};lamp.uniqueID=uint64_t(id)+100;
                lamp.color=source.color;lamp.intensity=(gCurrentLevel==LEVEL_MACBETH && source.kind==2 && (id&0xffffu)>=25200 && (id&0xffffu)<25200+ARRAY_COUNT(gActors))?32000.0f:(gCurrentLevel==LEVEL_MACBETH && source.kind==2 && (id&0xffffu)>=25100 && (id&0xffffu)<25100+ARRAY_COUNT(gActors))?32000.0f*std::clamp(-gActors[(id&0xffffu)-25100].fwork[2]/60.0f,0.0f,1.0f):(source.kind==2 && (id&0xffffu)>=24800 && (id&0xffffu)<24800+ARRAY_COUNT(gPlayerShots))?18000.0f:(gCurrentLevel==LEVEL_MACBETH && source.kind==2 && (id&0xffffu)>=24400 && (id&0xffffu)<24500)?24000.0f:(gCurrentLevel==LEVEL_MACBETH && source.kind==2 && (id&0xffffu)>=24500 && (id&0xffffu)<24500+ARRAY_COUNT(gEffects))?14000.0f:(gCurrentLevel==LEVEL_KATINA && source.kind==2 && (id&0xffffu)==22001)?80000.0f:(gCurrentLevel==LEVEL_KATINA && source.kind==2 && (id&0xffffu)>=23000 && (id&0xffffu)<23000+ARRAY_COUNT(gEffects))?4000.0f:source.laser?28000.0f:(gCurrentLevel==LEVEL_VENOM_ANDROSS && source.kind==2 && (id&0xffffu)>=19000 && (id&0xffffu)<19040)?((id&0xffffu)<19010?90000.0f:55000.0f)*((gGameFrameCount&1)?1.0f:.55f):(gCurrentLevel==LEVEL_VENOM_ANDROSS && source.kind==2 && ((id&0xffffu)==16049 || (id&0xffffu)==16050))?45000.0f:(gCurrentLevel==LEVEL_ZONESS && source.kind==2 && (id&0xffffu)>=11000 && (id&0xffffu)<11000+ARRAY_COUNT(gActors))?16000.0f:(source.kind==2 && (id&0xffffu)>=24000 && (id&0xffffu)<24400)?((id&0xffffu)>=24200?45000.0f:12000.0f):source.ion?12000.0f:source.kind==4?600.0f:source.kind==3?220000.0f:source.kind==1?18000.0f:((id&0xffffu)>=1000?3000.0f:1000.0f);
                if(source.kind==2 && (id&0xffffu)>=27000 && (id&0xffffu)<27024)lamp.intensity=22000.0f;
                lamp.radius=source.kind==1?.12f:source.kind==2?.7f:.25f;
                for(int axis=0;axis<3;++axis)lamp.position.data[axis]=position.position[axis];
                Check(pointLight(instance,&lamp),"Upload laser/exhaust light");
            }
            UploadAndrossSupernova();
            UploadShogunExplosion();
            UploadCorneriaBossExplosion();
            UploadSolarShockwave();
            UploadBoostPlumes();
            UploadSectorYThrusterVolumes();
            UploadSectorYRobotThrusters();
            UploadFireBursts();
            UploadSolarParticles();
            UploadCitySmoke();
            UploadZonessSearchlights();
            UploadAquasHeadlight();
            UploadAndrossEntranceLights();
            UploadAndrossArcLights();
            UploadRobotEyeBeams();
            UploadKatinaMothershipLights();
            UploadLaserHitSparks();
            UploadLaserVolumes();
            RgDirectionalLightUploadInfo sun={};sun.uniqueID=1;sun.color=0xffffffff;
            sun.intensity=4200;sun.direction={{-.25f,-1,-.15f}};sun.angularDiameterDegrees=1;
            const bool meteoSpace=gGameState==GSTATE_PLAY && (gCurrentLevel==LEVEL_METEO || gCurrentLevel==LEVEL_SECTOR_X);
            if(gCurrentLevel==LEVEL_AQUAS && gGameState==GSTATE_PLAY){sun.intensity=gAqDrawMode==1?2600.0f:600.0f;sun.color=gAqDrawMode==1?0xffeaf7ffu:(uint32_t(gLight1R)|uint32_t(gLight1G)<<8|uint32_t(gLight1B)<<16|0xff000000u);}
            if(meteoSpace){sun.intensity=2600;sun.direction={{-.35f,-.4f,-.8470537f}};}
            if(sunVisible && cameraValid) {
                float direction[3]={};float length=0;
                for(int row=0;row<3;++row){for(int col=0;col<3;++col)direction[row]-=inverse[row][col]*sunViewPosition[col];length+=direction[row]*direction[row];}
                if(length>.000001f)for(int axis=0;axis<3;++axis)sun.direction.data[axis]=direction[axis]/std::sqrt(length);
                sun.color=0xffd9f2ffu;
            }
            if(nativeSunValid){for(int a=0;a<3;a++)sun.direction.data[a]=-nativeSunTo[a];}
            if(gGameState==GSTATE_PLAY && gCurrentLevel==LEVEL_KATINA && CVarGetInteger("gRtxKatinaSky",1) && !nativeSunValid){for(int a=0;a<3;a++)sun.direction.data[a]=-KatinaSunDirection[a];sun.color=0xff65a5ffu;sun.intensity=2800;sun.angularDiameterDegrees=3.2f;}
            Check(light(instance,&sun),"Upload light");
            UploadBossLightning();
            const bool endingSunVolume=gCurrentLevel==LEVEL_CORNERIA && gPlayer && gPlayer[0].state==PLAYERSTATE_LEVEL_COMPLETE && sunVisible && cameraValid && CVarGetInteger("gRtxSunRays",1);
            const bool fortunaSunVolume=gCurrentLevel==LEVEL_FORTUNA && gLevelType==LEVELTYPE_PLANET && gPlayer && sunVisible && cameraValid &&
                (gPlayer[0].state==PLAYERSTATE_LEVEL_INTRO || gPlayer[0].state==PLAYERSTATE_STANDBY || gPlayer[0].state==PLAYERSTATE_LEVEL_COMPLETE) && CVarGetInteger("gRtxSunRays",1);
            const bool otherExitSunVolume=gGameState==GSTATE_PLAY && gLevelType==LEVELTYPE_PLANET && gCurrentLevel!=LEVEL_CORNERIA && gCurrentLevel!=LEVEL_FORTUNA && gPlayer && gPlayer[0].state==PLAYERSTATE_LEVEL_COMPLETE && sunVisible && cameraValid && CVarGetInteger("gRtxSunRays",1);
            const bool katinaSunVolume=gGameState==GSTATE_PLAY && gCurrentLevel==LEVEL_KATINA && cameraValid && CVarGetInteger("gRtxKatinaSky",1) && CVarGetInteger("gRtxSunRays",1);
            if(katinaSunVolume){
                RgSphericalLightUploadInfo lamp={};lamp.uniqueID=0x959000;lamp.color=0xff4080ffu;lamp.intensity=120000;lamp.radius=2.0f;
                for(int a=0;a<3;a++)lamp.position.data[a]=inverse[a][3]+(nativeSunValid?nativeSunTo[a]:KatinaSunDirection[a])*160;
                lamp.extra.exists=true;lamp.extra.isVolumetric=true;Check(pointLight(instance,&lamp),"Katina gentle sunset shafts");
            }
            const bool aquasVolume=gGameState==GSTATE_PLAY && gCurrentLevel==LEVEL_AQUAS && cameraValid && CVarGetInteger("gRtxSunRays",1);
            const bool aquasSky=aquasVolume && gPlayer && gPlayer[0].state==PLAYERSTATE_LEVEL_INTRO && gAqDrawMode==1;
            if(aquasVolume){
                RgSphericalLightUploadInfo lamp={};lamp.uniqueID=0x950001;lamp.color=aquasSky?0xffffe6c4u:0xff79c66au;
                lamp.intensity=aquasSky?240000.0f:900000.0f;lamp.radius=aquasSky?1.5f:3.0f;
                const float offset[3]={18,aquasSky?35.0f:18.0f,-30};for(int a=0;a<3;a++)lamp.position.data[a]=inverse[a][3]+offset[a];lamp.extra.exists=true;lamp.extra.isVolumetric=true;
                Check(pointLight(instance,&lamp),"Aquas sky/underwater volume");
            }
            if(gGameState==GSTATE_PLAY && gCurrentLevel==LEVEL_AQUAS && gAqDrawMode==0 && gLight3Brightness>0){
                // Native moving submarine/torpedo lamp, converted to world coordinates.
                RgSphericalLightUploadInfo lamp={};lamp.uniqueID=0x950002;
                lamp.color=uint32_t(std::clamp(gLight3R,0,255)) |
                    uint32_t(std::clamp(gLight3G,0,255))<<8 |
                    uint32_t(std::clamp(gLight3B,0,255))<<16 | 0xff000000u;
                lamp.position={{gLight3x*.01f,gLight3y*.01f,(gLight3z+gPathProgress)*.01f}};
                lamp.intensity=45000.0f*std::clamp(gLight3Brightness,0.0f,1.0f);lamp.radius=.25f;
                lamp.extra.exists=true;lamp.extra.isVolumetric=true;
                Check(pointLight(instance,&lamp),"Aquas native submarine/torpedo lamp");
            }
            if(endingSunVolume || fortunaSunVolume || otherExitSunVolume) {
                // c0a0c Point.088: authored orange color and candela-to-flux conversion.
                // Position relative to the native sun direction; map coordinates cannot be shared.
                RgSphericalLightUploadInfo lamp={};lamp.uniqueID=0x900001;
                lamp.color=0xff2478ffu;lamp.intensity=163054.2391976468f*12.56637061f*((fortunaSunVolume || otherExitSunVolume)?.25f:1.0f);lamp.radius=.35f;
                for(int axis=0;axis<3;++axis)lamp.position.data[axis]=inverse[axis][3]-sun.direction.data[axis]*60.0f;
                lamp.extra.exists=true;lamp.extra.isVolumetric=true;
                Check(pointLight(instance,&lamp),"Upload Corneria sun volume reference");
            }

            RgDrawFrameSkyParams sky={};sky.sType=RG_STRUCTURE_TYPE_SKY;
            sky.skyType=skyCount ? RG_SKY_TYPE_RASTERIZED_GEOMETRY : RG_SKY_TYPE_COLOR;
            if(cameraValid)for(int axis=0;axis<3;++axis)sky.skyViewerPosition.data[axis]=inverse[axis][3];
            // Native clear color is RGBA5551, not a universal blue daylight sky.
            const float clearScale=153.6f/350.0f;
            sky.skyColorDefault=nativeUI?RgFloat3D{{0,0,0}}:RgFloat3D{{((gBgColor>>11)&31)*8/255.0f*clearScale,((gBgColor>>6)&31)*8/255.0f*clearScale,((gBgColor>>1)&31)*8/255.0f*clearScale}};sky.skyColorMultiplier=350;sky.skyColorSaturation=1;
            if(gGameState==GSTATE_MAP || meteoSpace || SpaceStarsActive() || SectorNebulaActive()){sky.skyColorDefault={{0,0,0}};sky.skyColorMultiplier=12;}
            if(AtmosphereSkyActive()){sky.skyColorDefault={{0,0,0}};sky.skyColorMultiplier=25;}
            if(gGameState==GSTATE_PLAY && gCurrentLevel==LEVEL_AQUAS && gAqDrawMode!=1){sky.skyColorDefault={{0,0,0}};sky.skyColorMultiplier=12;}
            if(SolarLavaActive())sky.skyColorDefault={{0,0,0}};
            if(PlanetCloudsActive())sky.skyColorDefault=gCurrentLevel==LEVEL_VENOM_1?RgFloat3D{{0,0,0}}:gCurrentLevel==LEVEL_ZONESS?RgFloat3D{{5.0f/255,28.0f/255,36.0f/255}}:(gCurrentLevel==LEVEL_FORTUNA || gCurrentLevel==LEVEL_TITANIA || gCurrentLevel==LEVEL_KATINA)?RgFloat3D{{gFogRed/255.0f,gFogGreen/255.0f,gFogBlue/255.0f}}:RgFloat3D{{86.0f/255,99.0f/255,130.0f/255}};
            RgDrawFrameInfo info={};
            if(cameraValid)std::copy_n(view,16,info.view);
            else for(int axis=0;axis<4;++axis)info.view[axis*5]=1;
            info.fovYRadians=fovY;info.cameraNear=.1f;info.cameraFar=10000;info.rayLength=10000;
            info.rayCullMaskWorld=RG_DRAW_FRAME_RAY_CULL_WORLD_0_BIT;info.pParams=&sky;
            RgDrawFrameTonemappingParams tone={};tone.sType=RG_STRUCTURE_TYPE_TONEMAPPING;
            tone.disableEyeAdaptation=false;tone.ev100Min=7.0f;tone.ev100Max=7.0f;
            tone.luminanceWhitePoint=10;tone.crosstalk={{1,1,1}};sky.pNext=&tone;
            RgDrawFrameReflectRefractParams reflect={};reflect.sType=RG_STRUCTURE_TYPE_REFLECTREFRACT;
            reflect.maxReflectRefractDepth=std::clamp(CVarGetInteger("gRtxReflectionDepth",2),1,3);reflect.typeOfMediaAroundCamera=RG_MEDIA_TYPE_VACUUM;
            reflect.indexOfRefractionGlass=1.52f;reflect.indexOfRefractionWater=1.33f;
            reflect.waterColor=gCurrentLevel==LEVEL_ZONESS?RgFloat3D{{.32f,.43f,.12f}}:gCurrentLevel==LEVEL_CORNERIA?RgFloat3D{{.308f,.495f,.792f}}:RgFloat3D{{.85f,.93f,.98f}};reflect.waterWaveSpeed=.65f;reflect.waterTextureAreaScale=3;
            reflect.waterWaveTextureDerivativesMultiplier=1;reflect.waterWaveNormalStrength=1.0f;
            tone.pNext=&reflect;
            RgDrawFrameVolumetricParams fog={};fog.sType=RG_STRUCTURE_TYPE_VOLUMETRIC;
            // Native fog is rendered per surface above. Volumetric sunlight is an
            // optional, separate atmosphere effect, never a replacement distance ramp.
            const float fogDistance=std::clamp(fogFar>0?fogFar:100.0f,30.0f,200.0f);
            const bool sunRays=endingSunVolume || fortunaSunVolume || otherExitSunVolume || aquasVolume || katinaSunVolume;
            fog.enable=!nativeUI && (CVarGetInteger("gRtxVolumetric",0) || sunRays);fog.useSimpleDepthBased=false;
            // Hard-Life reference atmosphere. Native per-surface fog remains independent.
            fog.volumetricFar=1000.0f;fog.maxHistoryLength=8;
            fog.scaterring=1.0f;fog.assymetry=.75f;
            fog.ambientColor=aquasVolume?(aquasSky?RgFloat3D{{.025f,.03f,.04f}}:RgFloat3D{{.015f,.05f,.025f}}):RgFloat3D{{.5f,.5f,.5f}};
            fog.lightMultiplier=std::clamp(CVarGetFloat("gRtxVolumetricStrength",1),0.0f,3.0f)*(sunRays?.6375f:1.0f);
            if(aquasVolume){fog.scaterring=aquasSky?.08f:.18f;fog.assymetry=.65f;fog.volumetricFar=aquasSky?200.0f:100.0f;fog.lightMultiplier*=.5f;}
            fog.fallbackSourceDirection={{0,-1,0}};fog.fallbackSourceColor={{0,0,0}};
            fog.useIlluminationVolume=false;
            if(katinaSunVolume){fog.scaterring=.025f;fog.assymetry=.78f;fog.volumetricFar=180;fog.ambientColor={{.008f,.006f,.004f}};fog.lightMultiplier*=.2f;}
            reflect.pNext=&fog;
            RgDrawFrameRenderResolutionParams resolution={};resolution.sType=RG_STRUCTURE_TYPE_RENDER_RESOLUTION;
            resolution.upscaleTechnique=RG_RENDER_UPSCALE_TECHNIQUE_LINEAR;
            resolution.resolutionMode=RG_RENDER_RESOLUTION_MODE_CUSTOM;
            RECT client={};GetClientRect(window,&client);
            const int scale=std::clamp(CVarGetInteger("gRtxResolutionPercent",125),25,150);
            resolution.customRenderSize={uint32_t(std::max<LONG>(64,(client.right-client.left)*scale/100)),uint32_t(std::max<LONG>(64,(client.bottom-client.top)*scale/100))};
            fog.pNext=&resolution;
            RgDrawFrameTexturesParams textureParams={};textureParams.sType=RG_STRUCTURE_TYPE_TEXTURES;
            textureParams.normalMapStrength=1;textureParams.emissionMapBoost=SolarLavaActive()?1.5f:0;
            textureParams.emissionMaxScreenColor=SolarLavaActive()?4.0f:2.0f;textureParams.minRoughness=.08f;
            resolution.pNext=&textureParams;
            RgDrawFrameBloomParams bloom={};bloom.sType=RG_STRUCTURE_TYPE_BLOOM;
            bloom.bloomIntensity=SolarLavaActive()?.18f:.12f;bloom.inputThreshold=SolarLavaActive()?1.2f:4;bloom.bloomEmissionMultiplier=SolarLavaActive()?3.0f:1;bloom.lensDirtIntensity=0;
            textureParams.pNext=&bloom;
            info.currentTime=std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();
            UploadAndrossWhiteFade();
            Check(draw(instance,&info),"Trace game geometry");
            for(auto it=textures.begin();it!=textures.end();) {
                if(frames>it->second+30) {Check(deleteTexture(instance,it->first.c_str()),"Release preview texture");it=textures.erase(it);}
                else ++it;
            }
            status="Tracing "+std::to_string(triangleCount)+" triangles, "+std::to_string(waterCount)+
                " water, "+std::to_string(alphaCount)+" transparent, "+std::to_string(skyCount)+" sky, "+std::to_string(groundCount)+" ground, "+std::to_string(pointLights.size())+" dynamic lights. "+(cameraValid?"World camera. ":"Camera unavailable. ")+
                (CVarGetInteger("gRtxVolumetric",0)?"Volumetric light. ":sunVisible && CVarGetInteger("gRtxSunRays",1)?"Sun rays. ":"Native surface fog. ")+"Native HUD/reticle overlay.";
            if(frames++%300==0)SPDLOG_INFO("[RTX live] {}",status);
        } catch(const std::exception& error) { Fail(error.what()); }
        started=false;
    }
    void Close() {
        started=false;
        if (instance && status.starts_with("Tracing ")) status="Off. Original renderer is active.";
        if(instance && destroy) {destroy(instance);instance=nullptr;}
        textures.clear();batches.clear();fogBatches.clear();pointLights.clear();bursts.clear();
        if(window && IsWindow(window))DestroyWindow(window);window=nullptr;
        mainWindow=nullptr;fullWindow=false;
        if(module) {FreeLibrary(module);module=nullptr;}
    }
private:
    HMODULE module=nullptr;HWND window=nullptr,mainWindow=nullptr;bool fullWindow=false;RgInstance instance=nullptr;
    bool cameraValid=false;float view[16]={},inverse[4][4]={};
    bool started=false;float fovY=1.04719755f;uint64_t frames=0;
    struct Batch {std::vector<RgPrimitiveVertex> vertices;std::string texture;uint32_t flags=0;uint8_t alpha=255;uint32_t tint=0xffffff;uint8_t emission=0;bool overlay=false,metal=false,ground=false,selfLit=false,sun=false,hotEngine=false,laser=false,greenPanels=false;};
    struct SearchBeam {float origin[3]={},axis[3]={},length=0,radius=0;};
    std::map<uint32_t,SearchBeam> searchBeams,eyeBeams,katinaMothershipLights;
    std::vector<RgPrimitiveVertex> sectorYHeadlights;
    struct PointLight {RgPrimitiveVertex position={};uint32_t color=0xffffffff;uint8_t kind=0;float direction[3]={},extent=0;bool ion=false,laser=false;};
    std::map<uint32_t,PointLight> pointLights;
    std::map<unsigned,RgPrimitiveVertex> bossAttachments;
    std::vector<RgPrimitiveVertex> planetNative;int planetLevel=-1;bool venomDirectionValid=false;float venomDirection[3]={0,0,-1};
    std::map<uint32_t,std::vector<RgPrimitiveVertex>> laserGeometry;
    struct FireBurst {float position[3]={},velocity[3]={},size=1;double start=0,seen=0;bool smallVolume=false;};
    std::map<uint32_t,FireBurst> bursts;
    double Time() const {return std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();}
    uint32_t groundCount=0;
    std::map<std::string,Batch> batches, fogBatches;
    std::map<std::string,uint64_t> textures;
    uint32_t triangleCount=0,waterCount=0,alphaCount=0,skyCount=0;
    float fogFar=0,fogColor[3]={};
    bool sunVisible=false;float sunViewPosition[3]={};
    int androssGasFrame=-1;
    bool nativeSunValid=false;int nativeSunLevel=-1;float nativeSunTo[3]={-.35f,.6f,-.7f};
    std::chrono::steady_clock::time_point began=std::chrono::steady_clock::now();
    decltype(&rgDestroyInstance) destroy=nullptr;
    decltype(&rgStartFrame) start=nullptr;
    decltype(&rgUploadMeshPrimitive) upload=nullptr;
    decltype(&rgUploadNonWorldPrimitive) nonWorld=nullptr;
    decltype(&rgUploadDirectionalLight) light=nullptr;
    decltype(&rgUploadSphericalLight) pointLight=nullptr;
    decltype(&rgUploadSpotLight) spotLight=nullptr;
    decltype(&rgDrawFrame) draw=nullptr;
    decltype(&rgProvideOriginalTexture) provideTexture=nullptr;
    decltype(&rgMarkOriginalTextureAsDeleted) deleteTexture=nullptr;
    std::vector<uint8_t> nativeFramePixels;
    bool UploadNativeUIFrame() {
        uint32_t width=0,height=0;
        if(!interpreter || !interpreter->ReadNativeColorFrame(nativeFramePixels,width,height))return false;
        const std::string name="starship/native-ui-frame-"+std::to_string(frames%3);
        if(textures.contains(name)) {Check(deleteTexture(instance,name.c_str()),"Replace native UI frame");textures.erase(name);}
        RgOriginalTextureInfo texture={};texture.pTextureName=name.c_str();texture.pPixels=nativeFramePixels.data();texture.size={width,height};
        texture.filter=RG_SAMPLER_FILTER_LINEAR;texture.addressModeU=texture.addressModeV=RG_SAMPLER_ADDRESS_MODE_CLAMP;
        Check(provideTexture(instance,&texture),"Upload original UI color frame");textures[name]=frames;
        RgPrimitiveVertex vertices[6]={};
        constexpr float positions[6][2]={{-1,1},{-1,-1},{1,-1},{-1,1},{1,-1},{1,1}};
        for(int i=0;i<6;++i) {
            vertices[i].position[0]=positions[i][0];vertices[i].position[1]=positions[i][1];
            vertices[i].texCoord[0]=(positions[i][0]+1)*.5f;vertices[i].texCoord[1]=(1-positions[i][1])*.5f;vertices[i].color=0xffffffff;
        }
        RgMeshPrimitiveInfo primitive={};primitive.pVertices=vertices;primitive.vertexCount=6;primitive.color=0xffffffff;primitive.pTextureName=name.c_str();
        float matrix[16]={};for(int i=0;i<4;++i)matrix[i*5]=1;matrix[5]=-1;
        Check(nonWorld(instance,&primitive,matrix,nullptr),"Present original UI with native depth and shading");return true;
    }
    void UploadFireBursts() {
        if(!cameraValid){bursts.clear();return;}
        const bool cinematic=CVarGetInteger("gRtxCinematicExplosions",1)!=0;
        const double now=Time();
        const std::string texture="starship/cinematic-fire-atlas-v2";
        if(!textures.contains(texture)) {
            // Animated procedural atlas: rolling fire detail cools and breaks apart over its lifetime.
            // The atlas technique is inspired by memo1918/drcd1's Godot Explosion VFX.
            constexpr int tile=64,width=tile*8;
            std::vector<uint8_t> pixels(width*width*4);
            for(int frame=0;frame<64;++frame)for(int y=0;y<tile;++y)for(int x=0;x<tile;++x) {
                const float t=frame/63.0f,u=(x+.5f)/tile*2-1,v=(y+.5f)/tile*2-1;
                const float n=.6f*std::sin(u*7+t*5)*std::sin(v*9-t*4);
                const float radius=std::sqrt(u*u+v*v);
                const float density=std::clamp((1-radius)*2.5f+n*(.3f+t*.25f)-t*.15f,0.0f,1.0f);
                const float mask=density*density*std::clamp((1-radius)*8,0.0f,1.0f);
                const float heat=std::clamp(density*(1-t*.6f)+n*.12f,0.0f,1.0f);
                const size_t at=(((frame/8)*tile+y)*width+(frame%8)*tile+x)*4;
                pixels[at]=uint8_t((170+85*heat)*mask);
                pixels[at+1]=uint8_t((25+220*heat*heat)*mask);
                pixels[at+2]=uint8_t((4+190*std::pow(heat,5))*mask);
                pixels[at+3]=uint8_t(255*mask);
            }
            RgOriginalTextureInfo info={};info.pTextureName=texture.c_str();info.pPixels=pixels.data();info.size={width,width};
            info.filter=RG_SAMPLER_FILTER_LINEAR;info.addressModeU=info.addressModeV=RG_SAMPLER_ADDRESS_MODE_CLAMP;
            Check(provideTexture(instance,&info),"Upload soft fire particle");
        }
        textures[texture]=frames;
        std::vector<RgPrimitiveVertex> fire;unsigned lamps=unsigned(pointLights.size()),smallVolumes=0;
        for(auto it=bursts.begin();it!=bursts.end();) {
            const auto& burst=it->second;const float age=float(now-burst.start);
            if(age>(burst.smallVolume?3.0f:1.1f)){it=bursts.erase(it);continue;}
            const uint32_t seed=it->first;
            float center[3];for(int a=0;a<3;++a)center[a]=burst.position[a]+burst.velocity[a]*float(now-burst.seen);
            const float size=.45f+burst.size*.09f;
            const bool volume=cinematic && burst.smallVolume && smallVolumes<4;
            if(volume)UploadSmallEnemyExplosion(center,age,size,smallVolumes++);
            for(int particle=0;cinematic && !volume && particle<4;++particle) {
                const bool spark=particle>=2;const float angle=particle*2.399963f+seed*.37f;
                const float life=std::clamp(1-age/(spark?.8f:1.1f),0.0f,1.0f);
                const float spread=age*size*(spark?5.0f:1.9f);
                const float ox=std::cos(angle)*spread,oy=std::sin(angle)*spread+age*age*size*2;
                const float sx=spark?.025f*size:size*(.35f+age*.65f)*(1+(particle%3)*.17f);
                const float sy=spark?size*(.12f+age*.25f):sx;
                RgPrimitiveVertex quad[4]={};
                for(int corner=0;corner<4;++corner) {
                    const float dx=corner==0 || corner==3?-sx:sx,dy=corner<2?-sy:sy;
                    for(int a=0;a<3;++a)quad[corner].position[a]=center[a]+inverse[a][0]*(ox+dx)+inverse[a][1]*(oy+dy)+inverse[a][2]*.3f;
                    const int atlasFrame=std::clamp(int(age/1.1f*63)+particle%3,0,63);
                    quad[corner].texCoord[0]=(atlasFrame%8+(corner==0 || corner==3?.5f/64:1-.5f/64))/8;
                    quad[corner].texCoord[1]=(atlasFrame/8+(corner<2?.5f/64:1-.5f/64))/8;
                    const uint32_t alpha=uint32_t(life*life*35),green=uint32_t(130+125*life);
                    quad[corner].color=uint32_t(255*life*life) | uint32_t(green*life*life)<<8 | uint32_t(100*life*life*life)<<16 | alpha<<24;
                }
                for(int corner:{0,1,2,0,2,3})fire.push_back(quad[corner]);
            }
            if(age<.9f && lamps++<64) {
                RgSphericalLightUploadInfo lamp={};lamp.uniqueID=0x400000u+seed;lamp.color=0xff2060ffu;
                lamp.intensity=250000*std::pow(1-age/.9f,2)*size;lamp.radius=.15f;
                for(int a=0;a<3;++a)lamp.position.data[a]=center[a];
                Check(pointLight(instance,&lamp),"Upload explosion flash");
            }
            ++it;
        }
        if(!fire.empty()) {
            RgMeshInfo mesh={};mesh.uniqueObjectID=4;mesh.pMeshName="cinematic-fire-bursts";
            for(int a=0;a<3;++a)mesh.transform.matrix[a][a]=1;
            RgMeshPrimitiveInfo primitive={};primitive.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;
            primitive.pVertices=fire.data();primitive.vertexCount=uint32_t(fire.size());primitive.pTextureName=texture.c_str();
            primitive.color=0xffffffff;primitive.emissive=.2f;
            Check(upload(instance,&mesh,&primitive),"Upload cinematic fire and sparks");
        }
    }
    std::vector<std::pair<float,const Sprite*>> citySmokeSources;bool citySmokeSourcesReady=false;
    void FindCitySmokeSources(){
        if(citySmokeSourcesReady || !cameraValid)return;citySmokeSourcesReady=true;citySmokeSources.clear();
        if(gGameState!=GSTATE_PLAY || gCurrentLevel!=LEVEL_CORNERIA || !CVarGetInteger("gRtxCitySmoke",1))return;
        for(const auto& source:gSprites)if((source.obj.status==OBJ_ACTIVE || source.obj.status==OBJ_INIT) && source.obj.id==OBJ_SPRITE_CO_SMOKE){float p[3]={source.obj.pos.x*.01f,(source.obj.pos.y+900)*.01f,(source.obj.pos.z+gPathProgress)*.01f};float distance=0;for(int a=0;a<3;a++)distance+=std::pow(p[a]-inverse[a][3],2);if(distance<10000)citySmokeSources.emplace_back(distance,&source);}
        std::sort(citySmokeSources.begin(),citySmokeSources.end(),[](auto a,auto b){return a.first<b.first;});if(citySmokeSources.size()>4)citySmokeSources.resize(4);
    }
    bool CitySmokeReplaces(const Effect& effect){
        FindCitySmokeSources();for(const auto& [distance,source]:citySmokeSources){float dx=effect.obj.pos.x-source->obj.pos.x,dz=effect.obj.pos.z-source->obj.pos.z,dy=effect.obj.pos.y-source->obj.pos.y;if(dx*dx+dz*dz<600*600 && dy>=-20 && dy<3000)return true;}return false;
    }
    void UploadCitySmoke(){
        if(gGameState!=GSTATE_PLAY || gCurrentLevel!=LEVEL_CORNERIA || !cameraValid || !CVarGetInteger("gRtxCitySmoke",1))return;
        FindCitySmokeSources();const auto& emitters=citySmokeSources;if(emitters.empty())return;
        const std::string texture="starship/city-smoke-noise";
        if(!textures.contains(texture)){
            constexpr uint32_t side=256;std::vector<uint8_t> pixels(side*side*4);
            auto hash=[](uint32_t x,uint32_t y,uint32_t seed){uint32_t h=(x%256)*1597334677u+(y%256)*3812015801u+seed;h^=h>>16;h*=2246822519u;h^=h>>13;return uint8_t(h>>24);};
            for(uint32_t y=0;y<side;y++)for(uint32_t x=0;x<side;x++){size_t at=(size_t(y)*side+x)*4;pixels[at]=hash(x+37,y+17,0);pixels[at+1]=hash(x,y,0);pixels[at+2]=hash(x+37,y+17,173);pixels[at+3]=hash(x,y,173);}
            RgOriginalTextureInfo t={};t.pTextureName=texture.c_str();t.pPixels=pixels.data();t.size={side,side};t.filter=RG_SAMPLER_FILTER_LINEAR;t.addressModeU=t.addressModeV=RG_SAMPLER_ADDRESS_MODE_REPEAT;Check(provideTexture(instance,&t),"City smoke coherent noise");
        }
        textures[texture]=frames;
        for(auto emitter=emitters.rbegin();emitter!=emitters.rend();++emitter){const auto& [distance,source]=*emitter;
            constexpr float corners[8][3]={{-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},{-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1}};
            constexpr int order[36]={0,3,2,0,2,1,4,5,6,4,6,7,0,4,7,0,7,3,1,2,6,1,6,5,3,7,6,3,6,2,0,1,5,0,5,4};
            std::vector<RgPrimitiveVertex> vertices;for(int i:order){RgPrimitiveVertex p={};std::copy_n(corners[i],3,p.position);p.color=0xffffffff;vertices.push_back(p);}
            RgMeshInfo mesh={};mesh.uniqueObjectID=0x951000+uint32_t(source-gSprites);mesh.pMeshName="corneria-city-smoke";
            mesh.transform.matrix[0][0]=5;mesh.transform.matrix[1][1]=9;mesh.transform.matrix[2][2]=5;
            mesh.transform.matrix[0][3]=source->obj.pos.x*.01f;mesh.transform.matrix[1][3]=(source->obj.pos.y+gCameraShakeY)*.01f+9;mesh.transform.matrix[2][3]=(source->obj.pos.z+gPathProgress)*.01f;
            RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;p.pVertices=vertices.data();p.vertexCount=uint32_t(vertices.size());p.pTextureName=texture.c_str();p.color=0x02a11c16u;p.emissive=0;
            Check(upload(instance,&mesh,&p),"Anchored city smoke volume");
        }
    }
    void UploadKatinaMothershipLights(){
        if(!cameraValid || gGameState!=GSTATE_PLAY || gCurrentLevel!=LEVEL_KATINA)return;
        for(const auto& [id,captured]:katinaMothershipLights){
            auto origin=RgPrimitiveVertex{};std::copy_n(captured.origin,3,origin.position);ToWorld(origin);
            float axis[3]={};for(int a=0;a<3;a++)for(int k=0;k<3;k++)axis[a]+=inverse[a][k]*captured.axis[k];
            const bool beam=id==22002;float length=std::clamp(captured.length,1.0f,60.0f);
            if(beam && captured.radius<0)for(float& v:axis)v=-v;
            for(int i=0;i<(beam?3:1);i++){
                RgSphericalLightUploadInfo lamp={};lamp.uniqueID=0x95a000+(beam?10:0)+i;lamp.color=beam?0xffffdf90u:0xff66ff55u;
                lamp.intensity=beam?(i==2?650000.0f:220000.0f):28000.0f;lamp.radius=beam?1.5f:2.f;
                const float along=beam?length*(.15f+i*.4f):5.f;
                for(int a=0;a<3;a++)lamp.position.data[a]=origin.position[a]+axis[a]*along;
                if(beam && i==2 && gBosses[0].obj.id==OBJ_BOSS_KA_FLBASE){
                    lamp.position={{gBosses[0].obj.pos.x*.01f,(gBosses[0].obj.pos.y+150)*.01f,(gBosses[0].obj.pos.z+gPathProgress)*.01f}};
                }
                lamp.extra.exists=true;lamp.extra.isVolumetric=true;Check(pointLight(instance,&lamp),"Katina mothership core/beam lighting");
            }
        }
    }
    void UploadRobotEyeBeams(){
        if(!cameraValid || gGameState!=GSTATE_PLAY || gCurrentLevel!=LEVEL_VENOM_ANDROSS || gLevelPhase!=0 || eyeBeams.empty())return;
        constexpr float corners[8][3]={{-1,0,-1},{1,0,-1},{1,1,-1},{-1,1,-1},{-1,0,1},{1,0,1},{1,1,1},{-1,1,1}};
        constexpr int order[36]={0,3,2,0,2,1,4,5,6,4,6,7,0,4,7,0,7,3,1,2,6,1,6,5,3,7,6,3,6,2,0,1,5,0,5,4};
        bool spotUsed=false;
        for(const auto& [id,captured]:eyeBeams){
            const auto& boss=gBosses[0];if(boss.obj.status!=OBJ_ACTIVE || boss.obj.id!=OBJ_BOSS_AND_ANDROSS)continue;
            const auto& native=boss.vwork[id==20003?2:3];
            float axis[3]={};for(int a=0;a<3;a++)for(int k=0;k<3;k++)axis[a]+=inverse[a][k]*captured.axis[k];
            float norm=std::sqrt(axis[0]*axis[0]+axis[1]*axis[1]+axis[2]*axis[2]);if(norm<.001f)continue;for(float& v:axis)v/=norm;
            float origin[3]={native.x*.01f,native.y*.01f,(native.z+gPathProgress)*.01f};for(int a=0;a<3;a++)origin[a]+=axis[a]*.3f;
            RgSphericalLightUploadInfo lamp={};lamp.uniqueID=0x958000+id;lamp.color=0xff40f2ffu;lamp.intensity=45000;lamp.radius=.28f;
            std::copy_n(origin,3,lamp.position.data);lamp.extra.exists=true;lamp.extra.isVolumetric=true;Check(pointLight(instance,&lamp),"Robot Andross eye illumination");
            if(!spotUsed){RgSpotLightUploadInfo spot={};spot.uniqueID=0x958100;spot.color=lamp.color;spot.intensity=65000;spot.radius=.2f;spot.angleInner=.25f;spot.angleOuter=.48f;
                std::copy_n(origin,3,spot.position.data);std::copy_n(axis,3,spot.direction.data);Check(spotLight(instance,&spot),"Robot eye forward light");spotUsed=true;}
            float side[3]={axis[2],0,-axis[0]};float n=std::sqrt(side[0]*side[0]+side[2]*side[2]);if(n<.001f){side[0]=1;n=1;}for(float& v:side)v/=n;
            float up[3]={side[1]*axis[2]-side[2]*axis[1],side[2]*axis[0]-side[0]*axis[2],side[0]*axis[1]-side[1]*axis[0]};
            RgPrimitiveVertex vertices[36]={};for(int i=0;i<36;i++){std::copy_n(corners[order[i]],3,vertices[i].position);vertices[i].color=0xff0b383bu;}
            RgMeshInfo mesh={};mesh.uniqueObjectID=0x958200+id;mesh.pMeshName="robot-andross-wide-eye-volume";
            for(int a=0;a<3;a++){mesh.transform.matrix[a][0]=side[a]*9.f;mesh.transform.matrix[a][1]=axis[a]*18.f;mesh.transform.matrix[a][2]=up[a]*9.f;mesh.transform.matrix[a][3]=origin[a];}
            RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;p.pVertices=vertices;p.vertexCount=36;p.color=0x02a11c1cu;p.emissive=.08f;
            Check(upload(instance,&mesh,&p),"Robot wide volumetric eye beam");
        }
    }
    void UploadAndrossEntranceLights(){
        if(!cameraValid || gGameState!=GSTATE_PLAY || gCurrentLevel!=LEVEL_VENOM_ANDROSS)return;
        for(unsigned i=0;i<ARRAY_COUNT(gActors);i++){
            const auto& actor=gActors[i];
            if(actor.obj.status!=OBJ_ACTIVE || actor.obj.id!=OBJ_ACTOR_AND_LASER_EMITTER || actor.health<=0)continue;
            RgSphericalLightUploadInfo lamp={};lamp.uniqueID=0x956000+i;lamp.color=0xffff419bu;
            lamp.position={{actor.obj.pos.x*.01f,actor.obj.pos.y*.01f,(actor.obj.pos.z+gPathProgress)*.01f}};
            // Steady base survives between electrical flashes; the pulse adds a purple strobe.
            lamp.intensity=18000.0f+(actor.timer_0BC?((gGameFrameCount&1)?22000.0f:4000.0f):0.0f);
            lamp.radius=.30f;lamp.extra.exists=true;lamp.extra.isVolumetric=true;
            Check(pointLight(instance,&lamp),"Andross persistent purple electrical emitter");
        }
    }
    void UploadAndrossArcLights(){
        if(!cameraValid || gGameState!=GSTATE_PLAY || gCurrentLevel!=LEVEL_VENOM_ANDROSS)return;
        for(unsigned i=0;i<ARRAY_COUNT(gTexturedLines);i++){
            const auto& line=gTexturedLines[i];
            if(line.mode!=50 || line.timer<=0 || i>=ARRAY_COUNT(gActors))continue;
            const auto& actor=gActors[i];
            if(actor.obj.status!=OBJ_ACTIVE || actor.obj.id!=OBJ_ACTOR_AND_LASER_EMITTER || actor.health<=0)continue;
            const float pulse=(gGameFrameCount&1)?1.0f:.38f;
            for(unsigned j=0;j<3;j++){
                const float t=(j+1)*.25f;
                RgSphericalLightUploadInfo lamp={};lamp.uniqueID=0x957000+i*3+j;lamp.color=0xffff62b2u;
                lamp.position={{(line.posAA.x+(line.posBB.x-line.posAA.x)*t)*.01f,
                    (line.posAA.y+(line.posBB.y-line.posAA.y)*t)*.01f,
                    (line.posAA.z+(line.posBB.z-line.posAA.z)*t+gPathProgress)*.01f}};
                lamp.intensity=10000.0f*pulse;lamp.radius=.18f;lamp.extra.exists=true;lamp.extra.isVolumetric=true;
                Check(pointLight(instance,&lamp),"Andross connecting electrical arc light");
            }
        }
    }
    void UploadAquasHeadlight(){
        if(!cameraValid || gGameState!=GSTATE_PLAY || gCurrentLevel!=LEVEL_AQUAS || gAqDrawMode!=0 || !gPlayer)return;
        const auto& player=gPlayer[std::clamp(CoopNetwork_LocalView(),0,3)];
        if(player.state!=PLAYERSTATE_ACTIVE || !player.draw)return;
        // Same yaw/pitch and forward axis as Blue Marine's native targeting ray.
        const float yaw=(player.rot.y+player.yRot_114)*.0174532925f,pitch=player.rot.x*.0174532925f;
        const float axis[3]={-std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch)};
        const float side[3]={std::cos(yaw),0,-std::sin(yaw)};
        const float up[3]={-axis[1]*side[2],axis[0]*side[2]-axis[2]*side[0],axis[1]*side[0]};
        float origin[3]={player.pos.x*.01f,player.pos.y*.01f,(player.trueZpos+gPathProgress)*.01f};
        for(int a=0;a<3;a++)origin[a]+=axis[a]*.85f;
        RgSpotLightUploadInfo lamp={};lamp.uniqueID=0x950003;lamp.color=0xffffebc9u;
        lamp.intensity=112000;lamp.radius=.12f;lamp.angleInner=.16f;lamp.angleOuter=.28f;
        for(int a=0;a<3;a++){lamp.position.data[a]=origin[a];lamp.direction.data[a]=axis[a];}
        Check(spotLight(instance,&lamp),"Aquas forward submarine headlight");
        // Reuse the bounded, depth-tested 24-sample cone with a much softer tint.
        constexpr float corners[8][3]={{-1,0,-1},{1,0,-1},{1,1,-1},{-1,1,-1},{-1,0,1},{1,0,1},{1,1,1},{-1,1,1}};
        constexpr int order[36]={0,3,2,0,2,1,4,5,6,4,6,7,0,4,7,0,7,3,1,2,6,1,6,5,3,7,6,3,6,2,0,1,5,0,5,4};
        RgPrimitiveVertex vertices[36]={};for(int i=0;i<36;i++){std::copy_n(corners[order[i]],3,vertices[i].position);vertices[i].color=0xff242018u;}
        RgMeshInfo mesh={};mesh.uniqueObjectID=0x950004;mesh.pMeshName="aquas-submarine-headlight-volume";
        constexpr float length=22.0f,radius=6.3f;
        for(int a=0;a<3;a++){mesh.transform.matrix[a][0]=side[a]*radius;mesh.transform.matrix[a][1]=axis[a]*length;mesh.transform.matrix[a][2]=up[a]*radius;mesh.transform.matrix[a][3]=origin[a];}
        RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;p.pVertices=vertices;p.vertexCount=36;p.color=0x02a11c1cu;p.emissive=.03f;
        Check(upload(instance,&mesh,&p),"Aquas gentle headlight volume");
    }
    void UploadZonessSearchlights(){
        if(gGameState!=GSTATE_PLAY || gCurrentLevel!=LEVEL_ZONESS || !cameraValid)return;
        std::vector<std::pair<float,SearchBeam>> visible;
        for(const auto& [id,captured]:searchBeams){
            if(captured.length<.2f || captured.radius<.05f)continue;
            auto beam=captured;RgPrimitiveVertex origin={};std::copy_n(beam.origin,3,origin.position);ToWorld(origin);std::copy_n(origin.position,3,beam.origin);
            for(int a=0;a<3;a++){beam.axis[a]=0;for(int k=0;k<3;k++)beam.axis[a]+=inverse[a][k]*captured.axis[k];}
            float distance=0;for(int a=0;a<3;a++)distance+=std::pow(beam.origin[a]-inverse[a][3],2);if(distance<180*180)visible.push_back({distance,beam});
        }
        std::sort(visible.begin(),visible.end(),[](const auto& a,const auto& b){return a.first<b.first;});if(visible.size()>8)visible.resize(8);
        const uint32_t color=gMissedZoSearchlight?0xff1018ffu:0xff80e8ffu;
        constexpr float corners[8][3]={{-1,0,-1},{1,0,-1},{1,1,-1},{-1,1,-1},{-1,0,1},{1,0,1},{1,1,1},{-1,1,1}};
        constexpr int order[36]={0,3,2,0,2,1,4,5,6,4,6,7,0,4,7,0,7,3,1,2,6,1,6,5,3,7,6,3,6,2,0,1,5,0,5,4};
        for(size_t i=0;i<visible.size();i++){
            const auto& beam=visible[i].second;float side[3]={beam.axis[1],-beam.axis[0],0};float n=std::sqrt(side[0]*side[0]+side[1]*side[1]);
            if(n<.001f){side[0]=1;side[1]=0;n=1;}for(float& v:side)v/=n;
            float forward[3]={side[1]*beam.axis[2]-side[2]*beam.axis[1],side[2]*beam.axis[0]-side[0]*beam.axis[2],side[0]*beam.axis[1]-side[1]*beam.axis[0]};
            std::vector<RgPrimitiveVertex> vertices;for(int c:order){RgPrimitiveVertex v={};std::copy_n(corners[c],3,v.position);v.color=color;vertices.push_back(v);}
            RgMeshInfo mesh={};mesh.uniqueObjectID=0x953000+i;mesh.pMeshName="zoness-searchlight-volume";
            for(int a=0;a<3;a++){mesh.transform.matrix[a][0]=side[a]*beam.radius;mesh.transform.matrix[a][1]=beam.axis[a]*beam.length;mesh.transform.matrix[a][2]=forward[a]*beam.radius;mesh.transform.matrix[a][3]=beam.origin[a];}
            RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;p.pVertices=vertices.data();p.vertexCount=uint32_t(vertices.size());p.color=0x02a11c1cu;p.emissive=.2f;
            Check(upload(instance,&mesh,&p),"Zoness volumetric searchlight beam");
            // The renderer supports one physical spotlight; all visible cones still render in volume.
            if(i==0){RgSpotLightUploadInfo lamp={};lamp.uniqueID=0x953100;lamp.color=color;lamp.intensity=240000;lamp.radius=.2f;
                for(int a=0;a<3;a++){lamp.position.data[a]=beam.origin[a]+beam.axis[a]*.2f;lamp.direction.data[a]=beam.axis[a];}
                lamp.angleOuter=std::clamp(std::atan(beam.radius/beam.length)+.02f,.02f,.7f);lamp.angleInner=lamp.angleOuter*.7f;
                Check(spotLight(instance,&lamp),"Zoness searchlight surface illumination");}
        }
    }
    void UploadSmallEnemyExplosion(const float center[3],float age,float size,uint32_t index){
        const std::string texture="starship/explosion-coherent-noise";
        if(!textures.contains(texture)){
            constexpr uint32_t side=256;std::vector<uint8_t> pixels(side*side*4);
            auto hash=[](uint32_t x,uint32_t y){uint32_t h=x*1597334677u+y*3812015801u;h^=h>>16;h*=2246822519u;h^=h>>13;return uint8_t(h>>24);};
            for(uint32_t y=0;y<side;y++)for(uint32_t x=0;x<side;x++){size_t at=(size_t(y)*side+x)*4;pixels[at]=hash(x,y);pixels[at+1]=hash((x+37)%side,(y+17)%side);pixels[at+2]=0;pixels[at+3]=255;}
            RgOriginalTextureInfo t={};t.pTextureName=texture.c_str();t.pPixels=pixels.data();t.size={side,side};t.filter=RG_SAMPLER_FILTER_LINEAR;t.addressModeU=t.addressModeV=RG_SAMPLER_ADDRESS_MODE_REPEAT;Check(provideTexture(instance,&t),"Upload explosion noise");
        }
        textures[texture]=frames;RgPrimitiveVertex corners[4]={};constexpr float uv[4][2]={{0,0},{1,0},{1,1},{0,1}};
        float extent=size*8.8f; // Four times the previous enemy explosion diameter.
        float distance=0;for(int a=0;a<3;a++)distance+=std::pow(center[a]-inverse[a][3],2);distance=std::sqrt(distance);float fog=std::clamp((distance-25)/65,0.0f,1.0f);fog=fog*fog*(3-2*fog);
        for(int c=0;c<4;c++){for(int a=0;a<3;a++)corners[c].position[a]=center[a]+inverse[a][0]*(uv[c][0]-.5f)*extent*2+inverse[a][1]*(uv[c][1]-.5f)*extent*2;corners[c].texCoord[0]=uv[c][0];corners[c].texCoord[1]=uv[c][1];corners[c].color=0xffffffu | uint32_t(std::clamp(age/3,0.0f,1.0f)*255)<<24;}
        std::vector<RgPrimitiveVertex> vertices;for(int c:{0,1,2,0,2,3})vertices.push_back(corners[c]);
        RgMeshInfo mesh={};mesh.uniqueObjectID=0x94a000+index;mesh.pMeshName="small-enemy-volumetric-explosion";for(int a=0;a<3;a++)mesh.transform.matrix[a][a]=1;
        RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;p.pVertices=vertices.data();p.vertexCount=6;p.pTextureName=texture.c_str();p.color=0x02a11c11u;p.emissive=0;Check(upload(instance,&mesh,&p),"Draw small enemy explosion");
    }
    struct LaserHit {float position[3];uint8_t rgb[3];double born;int level,phase;};
    std::vector<LaserHit> laserHits;
public:
    void LaserImpact(float x,float y,float z,int tier){
        if(!CVarGetInteger("gRtxPreview",0))return;
        // Match the native beam/water-contact band; retain native splashes instead of sparks.
        if(gGroundSurface==SURFACE_WATER && y<gGroundHeight+50.0f)return;
        double now=Time();
        for(const auto& hit:laserHits)if(now-hit.born<.08 && std::abs(hit.position[0]-x)<10 && std::abs(hit.position[1]-y)<10 && std::abs(hit.position[2]-z)<10)return;
        if(laserHits.size()>=24)laserHits.erase(laserHits.begin());
        LaserHit hit={{x,y,z},{},now,int(gCurrentLevel),gLevelPhase};CoopLaser_Color(tier,&hit.rgb[0],&hit.rgb[1],&hit.rgb[2]);laserHits.push_back(hit);
    }
private:
    void UploadLaserVolumes(){
        if(!cameraValid || !CVarGetInteger("gRtxLaserVolumes",1))return;
        for(const auto& [slot,source]:laserGeometry){
            if(source.size()<3)continue;
            std::vector<RgPrimitiveVertex> points=source;float center[3]={},axis[3]={0,0,1};
            for(auto& p:points){ToWorld(p);for(int a=0;a<3;a++)center[a]+=p.position[a]/float(points.size());}
            float farthest=0;for(const auto& p:points){float d=0;for(int a=0;a<3;a++)d+=std::pow(p.position[a]-center[a],2);if(d>farthest){farthest=d;for(int a=0;a<3;a++)axis[a]=p.position[a]-center[a];}}
            // Principal direction follows the captured native beam, including bank and aim.
            for(int i=0;i<12;i++){float next[3]={};for(const auto& p:points){float d=0;for(int a=0;a<3;a++)d+=(p.position[a]-center[a])*axis[a];for(int a=0;a<3;a++)next[a]+=(p.position[a]-center[a])*d;}
                float n=std::sqrt(next[0]*next[0]+next[1]*next[1]+next[2]*next[2]);if(n<1e-8f)break;for(int a=0;a<3;a++)axis[a]=next[a]/n;}
            float halfLength=.01f;for(const auto& p:points){float d=0;for(int a=0;a<3;a++)d+=(p.position[a]-center[a])*axis[a];halfLength=std::max(halfLength,std::abs(d));}
            float thickness=.05f;for(const auto& p:points){float along=0,r2=0;for(int a=0;a<3;a++)along+=(p.position[a]-center[a])*axis[a];for(int a=0;a<3;a++)r2+=std::pow(p.position[a]-center[a]-along*axis[a],2);thickness=std::max(thickness,std::sqrt(r2));}
            const float glowScale=std::max(.35f,thickness*3.0f);
            float right[3]={axis[2],0,-axis[0]},n=std::sqrt(right[0]*right[0]+right[2]*right[2]);if(n<.001f){right[0]=1;right[2]=0;n=1;}for(float& a:right)a/=n;
            float up[3]={axis[1]*right[2]-axis[2]*right[1],axis[2]*right[0]-axis[0]*right[2],axis[0]*right[1]-axis[1]*right[0]};
            uint8_t r,g,b;CoopLaser_Color(gPlayerShots[slot].laserTier,&r,&g,&b);unsigned fogCoverage=255;for(const auto& p:source)fogCoverage=std::min(fogCoverage,unsigned(p.color>>24));uint32_t color=uint32_t(fogCoverage)<<24|r|uint32_t(g)<<8|uint32_t(b)<<16;
            std::vector<RgPrimitiveVertex> vertices;constexpr int sides=12;
            auto v=[&](int i,float z){float angle=float(i)*6.2831853f/sides;RgPrimitiveVertex p={};p.position[0]=std::cos(angle)*.4f;p.position[1]=std::sin(angle)*.4f;p.position[2]=z;p.color=color;return p;};
            for(int i=0;i<sides;i++){auto a=v(i,-1.4f),b=v(i+1,-1.4f),c=v(i+1,1.4f),d=v(i,1.4f);for(auto p:{a,b,c,a,c,d})vertices.push_back(p);
                RgPrimitiveVertex lo={},hi={};lo.position[2]=-1.4f;hi.position[2]=1.4f;lo.color=hi.color=color;for(auto p:{lo,b,a,hi,d,c})vertices.push_back(p);}
            RgMeshInfo mesh={};mesh.uniqueObjectID=0x94c000+slot;mesh.pMeshName="finite-laser-glow";
            for(int a=0;a<3;a++){mesh.transform.matrix[a][0]=right[a]*glowScale;mesh.transform.matrix[a][1]=up[a]*glowScale;mesh.transform.matrix[a][2]=axis[a]*halfLength;mesh.transform.matrix[a][3]=center[a];}
            RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;p.pVertices=vertices.data();p.vertexCount=uint32_t(vertices.size());p.color=gCurrentLevel==LEVEL_KATINA?0x02a11c24u:0x02a11c13u;p.emissive=1;
            Check(upload(instance,&mesh,&p),"Upload finite laser glow");
        }
    }
    void UploadLaserHitSparks(){
        const double now=Time();
        std::erase_if(laserHits,[&](const auto& h){return now-h.born>.45 || h.level!=gCurrentLevel || h.phase!=gLevelPhase;});
        if(!cameraValid)return;
        uint32_t index=0;
        for(const auto& hit:laserHits){
            const float age=float((now-hit.born)/.45);float center[3]={hit.position[0]*.01f,hit.position[1]*.01f,(hit.position[2]+gPathProgress)*.01f};
            float distance=0;for(int a=0;a<3;a++)distance+=std::pow(center[a]-inverse[a][3],2);distance=std::sqrt(distance);
            float fog=std::clamp((distance-25)/65,0.0f,1.0f);fog=fog*fog*(3-2*fog);
            RgPrimitiveVertex corners[4]={};constexpr float uv[4][2]={{0,0},{1,0},{1,1},{0,1}};
            for(int c=0;c<4;c++){for(int a=0;a<3;a++)corners[c].position[a]=center[a]+inverse[a][0]*(uv[c][0]-.5f)*3+inverse[a][1]*(uv[c][1]-.5f)*3;corners[c].texCoord[0]=uv[c][0];corners[c].texCoord[1]=uv[c][1];corners[c].color=0xff000000u;for(int a=0;a<3;a++)corners[c].color|=uint32_t(hit.rgb[a]*(1-fog))<<(a*8);}
            std::vector<RgPrimitiveVertex> vertices;for(int c:{0,1,2,0,2,3})vertices.push_back(corners[c]);
            RgMeshInfo mesh={};mesh.uniqueObjectID=0x948000+index++;mesh.pMeshName="laser-impact-sparks";for(int a=0;a<3;a++)mesh.transform.matrix[a][a]=1;
            RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;p.pVertices=vertices.data();p.vertexCount=6;p.color=0x02a11c0du;p.emissive=age;
            Check(upload(instance,&mesh,&p),"Upload laser-colored impact sparks");
        }
    }
    float MaterializationCoverage(uint32_t age) const {
        float t=std::clamp(((age%100)+1)/(age>=12100?30.0f:15.0f),0.0f,1.0f);
        return t*t*(3-2*t);
    }
    // Scene type can change during an outro without changing the level ID.
    // Keep the native Andross chamber/tunnel and underwater backdrops intact.
    bool AndrossExitStarsActive() const {
        return gGameState==GSTATE_PLAY && gPlayer && gPlayer[0].state==PLAYERSTATE_LEVEL_COMPLETE &&
            ((gCurrentLevel==LEVEL_VENOM_2 && gLevelPhase==1) || (gCurrentLevel==LEVEL_VENOM_ANDROSS && gDrawBackdrop==6));
    }
    bool SpaceStarsActive() const {
        return AndrossExitStarsActive() || (gGameState==GSTATE_PLAY && (gLevelType==LEVELTYPE_SPACE || gCurrentLevel==LEVEL_TRAINING) && gCurrentLevel!=LEVEL_VERSUS && gDrawBackdrop!=0 &&
               gCurrentLevel!=LEVEL_VENOM_ANDROSS && !SectorNebulaActive() && !WarpSkyActive() && !WarpZoneSkyActive());
    }
    bool AtmosphereSkyActive() const {
        return gGameState==GSTATE_PLAY && gLevelType==LEVELTYPE_PLANET &&
               (gCurrentLevel==LEVEL_FORTUNA || gCurrentLevel==LEVEL_MACBETH);
    }
    bool ProceduralPlanetsActive() const {
        if(gGameState!=GSTATE_PLAY || !CVarGetInteger("gRtxProceduralPlanets",1))return false;
        // Meteo's backdrop actor can outlive the normal level. Warp owns the whole sky,
        // including the white fade/reveal after WarpSkyActive stops at csState 5.
        if(WarpSkyActive() || WarpZoneSkyActive())return false;
        return gCurrentLevel!=LEVEL_METEO ||
            (gLevelPhase==0 && (!gPlayer || gPlayer[0].state!=PLAYERSTATE_ENTER_WARP_ZONE));
    }
    void UploadPlanets(){
        if(!cameraValid || !ProceduralPlanetsActive())return;
        if(planetLevel!=gCurrentLevel){planetLevel=gCurrentLevel;venomDirectionValid=false;}
        const bool venom=gCurrentLevel==LEVEL_AREA_6,cloudWorld=gCurrentLevel==LEVEL_METEO && !planetNative.empty();float center[3]={},angle=std::atan(std::tan(14.0f*.0174532925f)*.75f)/.0174532925f;bool active=false;
        if(venom){
            if(!venomDirectionValid && !planetNative.empty()){
                float viewCenter[3]={};for(const auto& p:planetNative)for(int a=0;a<3;a++)viewCenter[a]+=p.position[a]/float(planetNative.size());
                float length=0;for(int a=0;a<3;a++){venomDirection[a]=0;for(int k=0;k<3;k++)venomDirection[a]+=inverse[a][k]*viewCenter[k];length+=venomDirection[a]*venomDirection[a];}
                if(length>.0001f){for(float& v:venomDirection)v/=std::sqrt(length);venomDirectionValid=true;}
            }
            active=venomDirectionValid;std::copy_n(venomDirection,3,center);float t=std::clamp(gPathProgress/75000.0f,0.0f,1.0f);t=t*t*(3-2*t);angle=6.0f+8.0f*t;
        }else if(cloudWorld){
            // Match the native late-Meteo planet's camera-dependent backdrop placement,
            // including the wider/higher framing in the outro. Never render it per texture strip.
            float lo[3]={1e9f,1e9f,1e9f},hi[3]={-1e9f,-1e9f,-1e9f};
            for(const auto& p:planetNative)for(int a=0;a<3;a++){lo[a]=std::min(lo[a],p.position[a]);hi[a]=std::max(hi[a],p.position[a]);}
            float viewCenter[3];for(int a=0;a<3;a++)viewCenter[a]=(lo[a]+hi[a])*.5f;
            for(int a=0;a<3;a++)for(int k=0;k<3;k++)center[a]+=inverse[a][k]*viewCenter[k];
            const float halfWidth=(hi[0]-lo[0])*.5f,halfHeight=(hi[1]-lo[1])*.5f;
            angle=std::atan(std::max(halfWidth,halfHeight)/std::max(std::abs(viewCenter[2]),.01f))/.0174532925f;active=true;
        }else if(gCurrentLevel==LEVEL_METEO || gCurrentLevel==LEVEL_CORNERIA){
            for(const auto& a:gActors)if(a.obj.status!=OBJ_FREE && a.obj.id==OBJ_ACTOR_CUTSCENE && a.animFrame==ACTOR_CS_ME_CORNERIA_BG){
                center[0]=a.obj.pos.x*.01f-inverse[0][3];center[1]=a.obj.pos.y*.01f-inverse[1][3];center[2]=(a.obj.pos.z+gPathProgress)*.01f-inverse[2][3];active=true;break;
            }
        }
        if(!active)return;float n=std::sqrt(center[0]*center[0]+center[1]*center[1]+center[2]*center[2]);if(n<.001f)return;for(float& v:center)v/=n;
        float right[3]={-center[2],0,center[0]};n=std::sqrt(right[0]*right[0]+right[2]*right[2]);if(n<.001f)return;for(float& v:right)v/=n;
        float up[3]={right[1]*center[2]-right[2]*center[1],right[2]*center[0]-right[0]*center[2],right[0]*center[1]-right[1]*center[0]};
        float tangent=std::tan(angle*.0174532925f);uint32_t packed=0xff000000u;for(int a=0;a<3;a++)packed|=uint32_t(std::clamp((center[a]+1)*127.5f,0.0f,255.0f))<<(8*a);
        std::vector<RgPrimitiveVertex> vertices;const float coords[4][2]={{-1,-1},{1,-1},{1,1},{-1,1}};
        for(int c:{0,1,2,0,2,3}){RgPrimitiveVertex p={};for(int a=0;a<3;a++)p.position[a]=inverse[a][3]+center[a]*500+(right[a]*coords[c][0]+up[a]*coords[c][1])*tangent*750;p.color=packed;p.texCoord[0]=tangent;vertices.push_back(p);}
        RgMeshInfo mesh={};mesh.uniqueObjectID=0x952000;mesh.pMeshName=venom?"distant-venom-planet":cloudWorld?"distant-meteo-cloud-world":"distant-corneria-planet";for(int a=0;a<3;a++)mesh.transform.matrix[a][a]=1;
        RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_SKY;p.pVertices=vertices.data();p.vertexCount=6;p.color=venom?0x02a11c18u:cloudWorld?0x02a11c1au:0x02a11c17u;Check(upload(instance,&mesh,&p),"Anchored procedural planet");skyCount+=2;
    }
    bool PlanetCloudsActive() const {
        return gGameState==GSTATE_PLAY && gLevelType==LEVELTYPE_PLANET && (gCurrentLevel==LEVEL_CORNERIA || gCurrentLevel==LEVEL_FORTUNA || gCurrentLevel==LEVEL_ZONESS || gCurrentLevel==LEVEL_TITANIA || gCurrentLevel==LEVEL_VENOM_1 || gCurrentLevel==LEVEL_KATINA || gCurrentLevel==LEVEL_MACBETH) && gPlayer &&
               CVarGetInteger("gRtxCorneriaClouds",1);
    }
    bool SectorYNebulaActive() const {return gGameState==GSTATE_PLAY && gCurrentLevel==LEVEL_SECTOR_Y;}
    bool SectorXNebulaActive() const {return gGameState==GSTATE_PLAY && gCurrentLevel==LEVEL_SECTOR_X && gLevelPhase==0 && !WarpSkyActive();}
    bool AndrossFractalActive() const {return gGameState==GSTATE_PLAY && gCurrentLevel==LEVEL_VENOM_ANDROSS && gLevelPhase==1 && (gDrawBackdrop==3 || gDrawBackdrop==4);}
    bool AndrossNebulaActive() const {return gGameState==GSTATE_PLAY && gCurrentLevel==LEVEL_VENOM_ANDROSS && (gDrawBackdrop==1 || gDrawBackdrop==5);}
    bool SectorZNebulaActive() const {return gGameState==GSTATE_PLAY && gCurrentLevel==LEVEL_SECTOR_Z;}
    bool SectorNebulaActive() const {return SectorYNebulaActive() || SectorXNebulaActive() || SectorZNebulaActive() || AndrossNebulaActive() || AndrossFractalActive();}
    void UploadProceduralSky(){
        if(!cameraValid)return;
        // Sector Y's rail objects end around 204170 units; retain full size in the all-range boss arena.
        float gasFade=1;
        if(AndrossNebulaActive() && gDrawBackdrop==1){
            if(androssGasFrame<0)androssGasFrame=gGameFrameCount;
            gasFade=std::clamp((gGameFrameCount-androssGasFrame)/75.0f,0.0f,1.0f);gasFade=gasFade*gasFade*(3-2*gasFade);
        }
        const float approach=SectorNebulaActive()?(gLevelMode==LEVELMODE_ALL_RANGE?1.0f:std::clamp(gPathProgress/(SectorXNebulaActive()?226773.5f:204170.0f),0.0f,1.0f)):1.0f;
        float sunTo[3]={-.35f,.6f,-.7f};if(nativeSunValid)std::copy_n(nativeSunTo,3,sunTo);else if(gCurrentLevel==LEVEL_FORTUNA){sunTo[0]=.54f;sunTo[1]=.65f;sunTo[2]=-.54f;}
        if(gCurrentLevel==LEVEL_KATINA && CVarGetInteger("gRtxKatinaSky",1) && !nativeSunValid)std::copy_n(KatinaSunDirection,3,sunTo);
        float sunYaw=std::atan2(sunTo[2],sunTo[0]),sunElevation=std::asin(std::clamp(sunTo[1],-1.0f,1.0f));
        std::vector<RgPrimitiveVertex> vertices;
        constexpr int order[6]={0,1,2,0,2,3};constexpr float uv[4][2]={{-1,-1},{1,-1},{1,1},{-1,1}};
        for(int face=0;face<6;face++)for(int c:order){
            float u=uv[c][0],v=uv[c][1];const float direction[6][3]={{1,-v,-u},{-1,-v,u},{u,1,v},{u,-1,-v},{u,-v,1},{-u,-v,-1}};
            RgPrimitiveVertex p={};p.color=uint32_t(approach*255)<<24;
            for(int a=0;a<3;a++){p.position[a]=inverse[a][3]+direction[face][a]*500;p.color|=uint32_t(std::clamp((direction[face][a]+1)*127.5f,0.0f,255.0f))<<(a*8);}
            if(AndrossNebulaActive())p.color=(p.color&0x00ffffffu) | uint32_t(gasFade*255)<<24;
            if(PlanetCloudsActive())p.color=0xff000000u|uint32_t(((gBgColor>>11)&31)*8)|uint32_t(((gBgColor>>6)&31)*8)<<8|uint32_t(((gBgColor>>1)&31)*8)<<16;
            if(gCurrentLevel==LEVEL_ZONESS)p.color=0xff1f4545u; // Dark olive-yellow upper sky, separate from the blue fog.
            if(gCurrentLevel==LEVEL_TITANIA)p.color=0xff304e70u; // Dusty brown upper sky; native fog owns the horizon.
            if(gCurrentLevel==LEVEL_VENOM_1)p.color=0xff111b27u; // Near-black brown storm ceiling.
            if(gCurrentLevel==LEVEL_MACBETH)p.color=0xff8b827bu; // Industrial gray sky; retain native fog horizon.
            if(gCurrentLevel==LEVEL_KATINA)p.color=0xff8f8b87u; // Muted gray-blue above the warm cloud bank.
            p.texCoord[0]=gCurrentLevel==LEVEL_VENOM_1?gPathProgress*.00025f:sunYaw;p.texCoord[1]=sunElevation;
            vertices.push_back(p);
        }
        RgMeshInfo mesh={};mesh.uniqueObjectID=0x947000;mesh.pMeshName="corneria-sky-clouds";for(int a=0;a<3;a++)mesh.transform.matrix[a][a]=1;
        RgMeshPrimitiveInfo primitive={};primitive.flags=RG_MESH_PRIMITIVE_SKY;primitive.pVertices=vertices.data();primitive.vertexCount=uint32_t(vertices.size());primitive.color=AndrossFractalActive()?0x02a11c20u:AndrossNebulaActive()?(gDrawBackdrop==5?0x02a11c21u:0x02a11c14u):SectorZNebulaActive()?0x02a11c1bu:SectorXNebulaActive()?0x02a11c0fu:SectorYNebulaActive()?0x02a11c0eu:gCurrentLevel==LEVEL_KATINA?(CVarGetInteger("gRtxKatinaSky",1)?0x02a11c23u:0x02a11c22u):gCurrentLevel==LEVEL_VENOM_1?0x02a11c1fu:gCurrentLevel==LEVEL_MACBETH?0x02a11c25u:gCurrentLevel==LEVEL_TITANIA?0x02a11c1eu:gCurrentLevel==LEVEL_ZONESS?0x02a11c1du:0x02a11c0cu;
        Check(upload(instance,&mesh,&primitive),"Upload Corneria intro clouds");skyCount+=12;
    }
    bool WarpZoneSkyActive() const {
        return gGameState==GSTATE_PLAY && gPlayer && (gCurrentLevel==LEVEL_METEO || gCurrentLevel==LEVEL_SECTOR_X) && gLevelPhase==1 && !WarpSkyActive();
    }
    bool WarpSkyActive() const {
        if(gGameState!=GSTATE_PLAY || !gPlayer)return false;
        // Case 4 reaches full white; case 5 begins the reveal into the warp zone.
        return gPlayer[0].state==PLAYERSTATE_ENTER_WARP_ZONE && gPlayer[0].csState<5;
    }
    void UploadWarpSky() {
        if(!cameraValid)return;
        std::vector<RgPrimitiveVertex> backdrop;
        constexpr int order[6]={0,1,2,0,2,3};constexpr float uv[4][2]={{-1,-1},{1,-1},{1,1},{-1,1}};
        for(int face=0;face<6;face++)for(int corner:order) {
            float u=uv[corner][0],v=uv[corner][1];const float d[6][3]={{1,-v,-u},{-1,-v,u},{u,1,v},{u,-1,-v},{u,-v,1},{-u,-v,-1}};
            RgPrimitiveVertex p={};for(int a=0;a<3;a++)p.position[a]=d[face][a]*900;
            p.color=0xff000000u;ToWorld(p);backdrop.push_back(p);
        }
        RgMeshInfo black={};black.uniqueObjectID=0x940001;black.pMeshName="meteo-black-space";for(int a=0;a<3;a++)black.transform.matrix[a][a]=1;
        RgMeshPrimitiveInfo background={};background.flags=RG_MESH_PRIMITIVE_SKY;background.pVertices=backdrop.data();background.vertexCount=uint32_t(backdrop.size());background.color=0xff000000u;
        Check(upload(instance,&black,&background),"Upload black Meteo sky background");
        RECT rect={};GetClientRect(window,&rect);float aspect=float(std::max<LONG>(1,rect.right-rect.left))/std::max<LONG>(1,rect.bottom-rect.top),height=std::tan(fovY*.5f)*500;
        RgPrimitiveVertex q[4]={};for(int c=0;c<4;c++){float x=c==0 || c==3?-1:1,y=c<2?-1:1;q[c].position[0]=x*height*aspect;q[c].position[1]=y*height;q[c].position[2]=-500;q[c].texCoord[0]=(x+1)*.5f;q[c].texCoord[1]=(y+1)*.5f;q[c].color=0xffffffff;ToWorld(q[c]);}
        std::vector<RgPrimitiveVertex> v;for(int c:{0,1,2,0,2,3})v.push_back(q[c]);
        RgMeshInfo mesh={};mesh.uniqueObjectID=0x946000;mesh.pMeshName="warp-speed-background";for(int a=0;a<3;a++)mesh.transform.matrix[a][a]=1;
        RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_SKY;p.pVertices=v.data();p.vertexCount=uint32_t(v.size());p.color=WarpZoneSkyActive()?0x02a11c0au:0x02a11c09u;p.emissive=0;
        if(WarpZoneSkyActive()) {
            const std::string texture="starship/warp-ashima-noise";
            if(!textures.contains(texture)) {
                constexpr int size=256;std::vector<uint8_t> pixels(size*size*4);
                for(int y=0;y<size;y++)for(int x=0;x<size;x++){uint8_t value=uint8_t(Ashima::texture(float(x)/size,float(y)/size)*255);size_t at=(y*size+x)*4;pixels[at]=pixels[at+1]=pixels[at+2]=value;pixels[at+3]=255;}
                RgOriginalTextureInfo t={};t.pTextureName=texture.c_str();t.pPixels=pixels.data();t.size={size,size};t.filter=RG_SAMPLER_FILTER_LINEAR;t.addressModeU=t.addressModeV=RG_SAMPLER_ADDRESS_MODE_REPEAT;Check(provideTexture(instance,&t),"Generate shared warp cluster noise");
            }
            textures[texture]=frames;p.pTextureName=texture.c_str();
        }
        Check(upload(instance,&mesh,&p),"Upload Warp Speed 2 background");skyCount+=2;
    }
    void UploadAndrossWhiteFade() {
        if(gGameState!=GSTATE_PLAY || gCurrentLevel!=LEVEL_VENOM_ANDROSS)return;
        bool exploding=false;for(const auto& boss:gBosses)if(boss.obj.status==OBJ_ACTIVE && boss.obj.id==OBJ_BOSS_AND_BRAIN && boss.state==21){exploding=true;break;}
        if(!exploding)return;
        float alpha=0;
        if(gCsFrameCount<150){float t=std::clamp((gCsFrameCount-60)/90.0f,0.0f,1.0f);alpha=t*t*(3-2*t);}
        else if(gCsFrameCount<600)alpha=1;
        else {float t=std::clamp((gCsFrameCount-600)/45.0f,0.0f,1.0f);alpha=1-t*t*(3-2*t);}
        if(alpha<=0)return;
        RgPrimitiveVertex v[6]={};constexpr float xy[6][2]={{-1,1},{-1,-1},{1,-1},{-1,1},{1,-1},{1,1}};
        for(int i=0;i<6;i++){v[i].position[0]=xy[i][0];v[i].position[1]=xy[i][1];v[i].color=0xffffffff;}
        RgMeshPrimitiveInfo p={};p.pVertices=v;p.vertexCount=6;p.color=0x00ffffffu | uint32_t(alpha*255)<<24;
        float transform[16]={};for(int a=0;a<4;a++)transform[a*5]=1;transform[5]=-1;
        Check(nonWorld(instance,&p,transform,nullptr),"Andross explosion white transition");
    }
    float androssBlastPosition[3]={};bool androssBlastPositionValid=false;
    double shogunExplosionStart=-1;bool shogunExplosionLatched=false;float shogunExplosionPosition[3]={};
    double corneriaBossBlastStart=-1,corneriaBossBlastSeen=-1;int corneriaBossBlastSource=-1;float corneriaBossBlastPosition[3]={},corneriaBossBlastExtent=14;
    struct BossBlast { double start=-1,seen=-1;float position[3]={},extent=14; };
    std::map<uint32_t,BossBlast> macbethBlasts;
    void UploadBossShaderBall(const float center[3],float age,float extent,uint64_t identity){
        float progress=std::clamp((age-.6f)/3.4f,0.0f,1.0f);progress=progress*progress*(3-2*progress);
        const float radius=.08f+3.8f*(1-std::exp(-age*3.2f))+.35f*progress;
        const float bound=radius+.32f*3+.8f;
        const float worldRadius=bound*extent*.105f;
        std::vector<RgPrimitiveVertex> vertices;constexpr int rings=16,slices=24;
        auto point=[&](int ring,int slice){float theta=float(ring)*3.14159265f/rings,phi=float(slice)*6.2831853f/slices;RgPrimitiveVertex v={};v.position[0]=std::sin(theta)*std::cos(phi);v.position[1]=std::cos(theta);v.position[2]=std::sin(theta)*std::sin(phi);v.color=0xffffffu | uint32_t(std::clamp(age/7,0.0f,1.0f)*255)<<24;return v;};
        for(int y=0;y<rings;y++)for(int x=0;x<slices;x++){auto a=point(y,x),b=point(y+1,x),c=point(y,x+1),d=point(y+1,x+1);for(auto v:{a,c,b,c,d,b})vertices.push_back(v);}
        RgMeshInfo mesh={};mesh.uniqueObjectID=identity;mesh.pMeshName="boss-world-shader-fireball";for(int a=0;a<3;a++){mesh.transform.matrix[a][a]=worldRadius;mesh.transform.matrix[a][3]=center[a];}
        RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;p.pVertices=vertices.data();p.vertexCount=uint32_t(vertices.size());p.color=0x02a11c12u;p.emissive=0;Check(upload(instance,&mesh,&p),"Draw world-space boss fireball");
        RgSphericalLightUploadInfo lamp={};lamp.uniqueID=identity+1;lamp.color=0xff155affu;lamp.intensity=250000*std::exp(-age*.8f);lamp.radius=2;for(int a=0;a<3;a++)lamp.position.data[a]=center[a];Check(pointLight(instance,&lamp),"boss explosion light");
    }
    void UploadCorneriaBossExplosion(){
        if(gGameState==GSTATE_PLAY && gCurrentLevel==LEVEL_MACBETH && cameraValid){
            const double now=Time();
            for(auto it=macbethBlasts.begin();it!=macbethBlasts.end();){
                float age=float(now-it->second.start);
                if(age>7){it=macbethBlasts.erase(it);continue;}
                UploadBossShaderBall(it->second.position,age,it->second.extent,0x960000+it->first*2);++it;
            }
        }else macbethBlasts.clear();
        if(gGameState!=GSTATE_PLAY || gCurrentLevel!=LEVEL_CORNERIA){corneriaBossBlastStart=-1;corneriaBossBlastSource=-1;return;}
        float age=float(Time()-corneriaBossBlastStart);if(!cameraValid || corneriaBossBlastStart<0 || age>7)return;
        UploadBossShaderBall(corneriaBossBlastPosition,age,corneriaBossBlastExtent,0x94b000);
    }
    double solarShockStart=-1;bool solarShockLatched=false;float solarShockCenter[3]={};
    void UploadSolarShockwave(){
        if(gGameState!=GSTATE_PLAY || gCurrentLevel!=LEVEL_SOLAR){solarShockStart=-1;solarShockLatched=false;return;}
        if(!cameraValid || !CVarGetInteger("gRtxSolarShockwave",1))return;
        const auto& boss=gBosses[0];
        if(boss.obj.status==OBJ_ACTIVE && boss.obj.id==OBJ_BOSS_SO_VULKAIN){
            if(boss.health>0){solarShockLatched=false;solarShockStart=-1;}
            if(!solarShockLatched && boss.health<=0 && gCsFrameCount>=226 && gCsFrameCount<250){
                solarShockLatched=true;solarShockStart=Time();
                solarShockCenter[0]=boss.obj.pos.x*.01f;solarShockCenter[1]=(boss.obj.pos.y+230)*.01f;solarShockCenter[2]=(boss.obj.pos.z-300+gPathProgress)*.01f;
            }
        }
        if(solarShockStart<0)return;float age=float(Time()-solarShockStart);if(age<0 || age>5)return;
        const std::string texture="starship/solar-pressure-front";
        if(!textures.contains(texture)){const uint8_t white[4]={255,255,255,255};RgOriginalTextureInfo t={};t.pTextureName=texture.c_str();t.pPixels=white;t.size={1,1};t.filter=RG_SAMPLER_FILTER_LINEAR;Check(provideTexture(instance,&t),"Solar pressure-wave material");}
        textures[texture]=frames;
        for(int layer=0;layer<2;layer++){
            float t=age-(layer?.18f:0);if(t<=0)continue;
            float radius=t*.48f*80*(layer?.78f:1),fade=std::exp(-t*(layer?1.3f:.85f))*(layer?.35f:1);
            if(radius<.25f || fade<.008f)continue;
            float width=(.065f+t*.48f*.025f)*80*(layer?1.6f:1);
            auto vertex=[&](int latitude,int longitude){
                float theta=3.14159265f*latitude/16,phi=6.2831853f*longitude/32;
                float st=std::sin(theta),ct=std::cos(theta),sp=std::sin(phi),cp=std::cos(phi);
                float n[3]={st*cp,ct,st*sp},along[3]={ct*cp,-st,ct*sp},around[3]={-sp,0,cp};
                float phase=theta*14+phi*8-t*25,rolling=std::sin(phase)*.008f*fade;
                RgPrimitiveVertex v={};float norm=0;
                for(int a=0;a<3;a++){v.position[a]=n[a]*radius*(1+rolling);v.normal[a]=n[a]+(along[a]*std::cos(phase)+around[a]*std::sin(phase*.5f))*.09f*fade;norm+=v.normal[a]*v.normal[a];}
                for(float& a:v.normal)a/=std::sqrt(norm);v.texCoord[0]=float(longitude)/32;v.texCoord[1]=float(latitude)/16;v.color=0xffffffff;return v;
            };
            std::vector<RgPrimitiveVertex> vertices;vertices.reserve(16*32*6);
            for(int y=0;y<16;y++)for(int x=0;x<32;x++){
                auto a=vertex(y,x),b=vertex(y+1,x),c=vertex(y+1,x+1),d=vertex(y,x+1);
                if(y>0){vertices.push_back(a);vertices.push_back(d);vertices.push_back(c);}
                if(y<15){vertices.push_back(a);vertices.push_back(c);vertices.push_back(b);}
            }
            RgMeshInfo mesh={};mesh.uniqueObjectID=0x955000+layer;mesh.pMeshName=layer?"solar-secondary-pressure-wave":"solar-primary-pressure-wave";
            for(int a=0;a<3;a++){mesh.transform.matrix[a][a]=1;mesh.transform.matrix[a][3]=solarShockCenter[a];}
            RgEditorInfo editor={};editor.pbrInfoExists=true;editor.pbrInfo.roughnessDefault=.015f;editor.pbrInfo.metallicDefault=0;editor.materialExtensionExists=true;
            auto& m=editor.materialExtension;m.normalScale=m.normalScaleX=m.normalScaleY=1;m.glassIOR=1+.075f*fade*(layer?.45f:1);m.glassThinMediaWidth=std::clamp(width*.25f,.02f,2.0f);m.glassTint=0xffffffff;m.glassDensity=0;
            m.fresnelPower=6;m.fresnelIntensity=(layer?.22f:.65f)*fade;m.fresnelColor=layer?0xff267affu:0xffffc7a6u;
            RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_GLASS|RG_MESH_PRIMITIVE_THIN_MEDIA|RG_MESH_PRIMITIVE_FRESNEL|RG_MESH_PRIMITIVE_IGNORE_REFRACT_AFTER|RG_MESH_PRIMITIVE_DONT_GENERATE_NORMALS;
            p.pVertices=vertices.data();p.vertexCount=uint32_t(vertices.size());p.pTextureName=texture.c_str();p.pEditorInfo=&editor;p.color=0xffffffff;
            Check(upload(instance,&mesh,&p),"Expanding world-space refractive pressure front");
        }
        if(age<.4f){RgSphericalLightUploadInfo lamp={};lamp.uniqueID=0x955100;lamp.color=0xffa6e0ffu;lamp.intensity=160000*std::exp(-age*24);lamp.radius=.5f;for(int a=0;a<3;a++)lamp.position.data[a]=solarShockCenter[a];Check(pointLight(instance,&lamp),"Shockwave ignition flash");}
    }
    void UploadShogunExplosion(){
        if(gGameState!=GSTATE_PLAY || gCurrentLevel!=LEVEL_SECTOR_Y){shogunExplosionStart=-1;shogunExplosionLatched=false;return;}
        const auto& boss=gBosses[0];
        if(boss.obj.status==OBJ_ACTIVE && boss.obj.id==OBJ_BOSS_SY_SHOGUN){
            if(boss.health>0){shogunExplosionLatched=false;shogunExplosionStart=-1;}
            if(boss.health<=0 && boss.swork[36]>0 && !shogunExplosionLatched){
                shogunExplosionLatched=true;shogunExplosionStart=Time();
                shogunExplosionPosition[0]=boss.obj.pos.x*.01f;shogunExplosionPosition[1]=boss.obj.pos.y*.01f;shogunExplosionPosition[2]=(boss.obj.pos.z+gPathProgress)*.01f;
            }
        }
        float age=float(Time()-shogunExplosionStart);if(!cameraValid || shogunExplosionStart<0 || age>5)return;
        float size=7+age*2.;RgPrimitiveVertex corners[4]={};constexpr float uv[4][2]={{0,0},{1,0},{1,1},{0,1}};
        for(int c=0;c<4;c++){for(int a=0;a<3;a++)corners[c].position[a]=shogunExplosionPosition[a]+inverse[a][0]*(uv[c][0]-.5f)*size*2+inverse[a][1]*(uv[c][1]-.5f)*size*2;corners[c].texCoord[0]=uv[c][0];corners[c].texCoord[1]=uv[c][1];corners[c].color=0xffffffff;}
        std::vector<RgPrimitiveVertex> vertices;for(int c:{0,1,2,0,2,3})vertices.push_back(corners[c]);
        RgMeshInfo mesh={};mesh.uniqueObjectID=0x949000;mesh.pMeshName="shogun-supernova";for(int a=0;a<3;a++)mesh.transform.matrix[a][a]=1;
        RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;p.pVertices=vertices.data();p.vertexCount=6;p.color=0x02a11c10u;p.emissive=age/5.;Check(upload(instance,&mesh,&p),"Draw Shogun explosion");
        RgSphericalLightUploadInfo flash={};flash.uniqueID=0x949001;flash.color=0xffffc96bu;flash.intensity=180000*std::exp(-age*1.6f);flash.radius=1;for(int a=0;a<3;a++)flash.position.data[a]=shogunExplosionPosition[a];Check(pointLight(instance,&flash),"Shogun explosion light");
    }
    bool AndrossFinalBlastActive() const {
        if(gGameState!=GSTATE_PLAY || gCurrentLevel!=LEVEL_VENOM_ANDROSS)return false;
        for(const auto& boss:gBosses)if(boss.obj.status==OBJ_ACTIVE && boss.obj.id==OBJ_BOSS_AND_BRAIN && boss.state==21)return true;
        return false;
    }
    void UploadAndrossSupernova() {
        if(!cameraValid || gGameState!=GSTATE_PLAY)return;
        float age=-1,center[3]={};
        if(gCurrentLevel!=LEVEL_VENOM_ANDROSS)androssBlastPositionValid=false;
        if(gCurrentLevel==LEVEL_VENOM_ANDROSS)for(const auto& boss:gBosses)if(boss.obj.status==OBJ_ACTIVE && boss.obj.id==OBJ_BOSS_AND_BRAIN) {
            if(boss.state==20){androssBlastPosition[0]=boss.obj.pos.x*.01f;androssBlastPosition[1]=boss.obj.pos.y*.01f;androssBlastPosition[2]=(boss.obj.pos.z+gPathProgress)*.01f;androssBlastPositionValid=true;}
            else if(boss.state==21 && androssBlastPositionValid){age=gCsFrameCount/30.0f;for(int a=0;a<3;a++)center[a]=androssBlastPosition[a];}
            else androssBlastPositionValid=false;
        }
        if(std::getenv("STARSHIP_SUPERNOVA_TEST")){age=std::fmod(float(Time()),8.0f);for(int a=0;a<3;a++)center[a]=inverse[a][3]-inverse[a][2]*30;}
        if(age<0 || age>5)return;
        float size=8+age*2;RgPrimitiveVertex q[4]={};
        for(int c=0;c<4;c++){float x=c==0 || c==3?-1:1,y=c<2?-1:1;for(int a=0;a<3;a++)q[c].position[a]=center[a]+inverse[a][0]*x*size+inverse[a][1]*y*size;q[c].texCoord[0]=(x+1)*.5f;q[c].texCoord[1]=(y+1)*.5f;q[c].color=0xffffffff;}
        std::vector<RgPrimitiveVertex> v;for(int c:{0,1,2,0,2,3})v.push_back(q[c]);
        RgMeshInfo mesh={};mesh.uniqueObjectID=0x945000;mesh.pMeshName="andross-shogun-blast";for(int a=0;a<3;a++)mesh.transform.matrix[a][a]=1;
        RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;p.pVertices=v.data();p.vertexCount=uint32_t(v.size());p.color=0x02a11c10u;p.emissive=age/5.0f;
        Check(upload(instance,&mesh,&p),"Draw Andross Shogun blast");
        RgSphericalLightUploadInfo lightInfo={};lightInfo.uniqueID=0x945001;lightInfo.color=0xffffc96bu;lightInfo.intensity=500000*std::exp(-age*1.2f);lightInfo.radius=1;
        for(int a=0;a<3;a++)lightInfo.position.data[a]=center[a];Check(pointLight(instance,&lightInfo),"Andross supernova flash");
    }
    void UploadMapGalaxy() {
        RgPrimitiveVertex v[6]={};constexpr float xy[6][2]={{-1,1},{-1,-1},{1,-1},{-1,1},{1,-1},{1,1}};
        for(int i=0;i<6;i++){v[i].position[0]=xy[i][0];v[i].position[1]=xy[i][1];v[i].texCoord[0]=(xy[i][0]+1)*.5f;v[i].texCoord[1]=(1-xy[i][1])*.5f;v[i].color=0xffffffff;}
        RECT r={};GetClientRect(window,&r);float aspect=float(std::max<LONG>(1,r.right-r.left))/std::max<LONG>(1,r.bottom-r.top),scale=std::tan(fovY*.5f);
        for(int i=0;i<6;i++) {
            float ray[3]={xy[i][0]*aspect*scale,xy[i][1]*scale,-1},world[3]={},length=0;
            for(int a=0;a<3;a++){for(int k=0;k<3;k++)world[a]+=inverse[a][k]*ray[k];length+=world[a]*world[a];}length=std::sqrt(length);
            uint8_t c[3];for(int a=0;a<3;a++)c[a]=uint8_t(std::clamp(world[a]/std::max(.001f,length)*.5f+.5f,0.0f,1.0f)*255);
            v[i].color=uint32_t(c[0])|uint32_t(c[1])<<8|uint32_t(c[2])<<16|0xff000000u;
        }
        RgMeshPrimitiveInfo p={};p.pVertices=v;p.vertexCount=6;p.color=0x02a11c07u;p.emissive=float(Time());
        float transform[16]={};for(int i=0;i<4;i++)transform[i*5]=1;transform[5]=-1;
        Check(nonWorld(instance,&p,transform,nullptr),"Draw camera-oriented galaxy map background");
    }
    // Isolate authored light texels; hull plating stays in the original lit batch.
    void CaptureSectorYLamps(const float positions[3][3],const float uv[3][2],const Fast::GeometryMaterial& material){
        if(gGameState!=GSTATE_PLAY || material.screen || material.sky || material.emission || !material.texture.resourceName)return;
        const std::string_view resource=material.texture.resourceName;
        const bool eye=resource=="ast_sector_y/D_SY_60130A0" || resource=="ast_sector_y/D_SY_6015960";
        const bool headlight=resource=="ast_sector_y/D_SY_600F2C0" || resource=="ast_sector_y/D_SY_6006BE0";
        if(!eye && !headlight)return;
        auto mask=material;mask.emission=2;mask.emissionEvent=26000;mask.colorLerp=false;mask.textureAlpha=true;
        const auto texture=Texture(material.texture,&mask);
        auto& glow=batches["sector-y-authored-lamps:"+texture];glow.texture=texture;
        glow.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;glow.emission=3;glow.selfLit=true;glow.hotEngine=true;
        RgPrimitiveVertex anchor={};
        for(int i=0;i<3;i++){
            RgPrimitiveVertex v={};
            for(int a=0;a<3;a++){v.position[a]=positions[i][a]*.009995f;anchor.position[a]+=positions[i][a]*.01f/3;}
            const unsigned fade=255-material.fogFactors[i];v.color=fade*0x010101u | fade<<24;
            v.texCoord[0]=uv[i][0]/((material.texture.wrapS&G_TX_MIRROR)?2.f:1.f);
            v.texCoord[1]=uv[i][1]/((material.texture.wrapT&G_TX_MIRROR)?2.f:1.f);
            glow.vertices.push_back(v);
        }
        if(!headlight || sectorYHeadlights.size()>=24)return;
        for(const auto& existing:sectorYHeadlights){float d=0;for(int a=0;a<3;a++)d+=std::pow(existing.position[a]-anchor.position[a],2);if(d<4)return;}
        PointLight source={};source.position=anchor;source.kind=2;source.color=0xffa6edffu;
        pointLights.emplace(0x20000u+27000u+uint32_t(sectorYHeadlights.size()),source);sectorYHeadlights.push_back(anchor);
    }
    void UploadSectorYThrusterVolumes(){
        if(!cameraValid || gGameState!=GSTATE_PLAY || gCurrentLevel!=LEVEL_SECTOR_Y)return;
        constexpr float corners[8][3]={{-1,0,-1},{1,0,-1},{1,1,-1},{-1,1,-1},{-1,0,1},{1,0,1},{1,1,1},{-1,1,1}};
        constexpr int order[36]={0,3,2,0,2,1,4,5,6,4,6,7,0,4,7,0,7,3,1,2,6,1,6,5,3,7,6,3,6,2,0,1,5,0,5,4};
        for(const auto& [id,source]:pointLights){
            const unsigned slot=id&0xffffu;
            if(source.kind!=2 || slot<9201 || slot>9205 || (slot-9201)%2)continue;
            const auto& boss=gBosses[(slot-9201)/2];
            if(boss.obj.status==OBJ_FREE || boss.fwork[34]<=0)continue;
            auto anchor=source.position;ToWorld(anchor);
            const float center[3]={boss.obj.pos.x*.01f,boss.obj.pos.y*.01f,(boss.obj.pos.z+gPathProgress)*.01f};
            float axis[3];float n=0;for(int a=0;a<3;a++){axis[a]=anchor.position[a]-center[a];n+=axis[a]*axis[a];}
            if(n<.0001f)continue;for(float& v:axis)v/=std::sqrt(n);
            float side[3]={axis[2],0,-axis[0]};n=std::sqrt(side[0]*side[0]+side[2]*side[2]);
            if(n<.001f){side[0]=1;side[2]=0;n=1;}for(float& v:side)v/=n;
            const float up[3]={side[1]*axis[2]-side[2]*axis[1],side[2]*axis[0]-side[0]*axis[2],side[0]*axis[1]-side[1]*axis[0]};
            const float strength=std::clamp(boss.fwork[34]/3.f,.25f,1.f);
            const float radius=.4f+strength*.55f,length=2.f+strength*3.f;
            RgPrimitiveVertex vertices[36]={};for(int i=0;i<36;i++){std::copy_n(corners[order[i]],3,vertices[i].position);vertices[i].color=0xff102c10u;}
            RgMeshInfo mesh={};mesh.uniqueObjectID=0x958000+slot;mesh.pMeshName="sector-y-gentle-thruster-volume";
            for(int a=0;a<3;a++){mesh.transform.matrix[a][0]=side[a]*radius;mesh.transform.matrix[a][1]=axis[a]*length;mesh.transform.matrix[a][2]=up[a]*radius;mesh.transform.matrix[a][3]=anchor.position[a];}
            RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;p.pVertices=vertices;p.vertexCount=36;p.color=0x02a11c1cu;p.emissive=.025f;
            Check(upload(instance,&mesh,&p),"Sector Y faint moving boss exhaust");
        }
    }
    void UploadSectorYRobotThrusters(){
        if(!cameraValid || gGameState!=GSTATE_PLAY || gCurrentLevel!=LEVEL_SECTOR_Y)return;
        constexpr float corners[8][3]={{-1,0,-1},{1,0,-1},{1,1,-1},{-1,1,-1},{-1,0,1},{1,0,1},{1,1,1},{-1,1,1}};
        constexpr int order[36]={0,3,2,0,2,1,4,5,6,4,6,7,0,4,7,0,7,3,1,2,6,1,6,5,3,7,6,3,6,2,0,1,5,0,5,4};
        int visible=0;
        for(const auto& actor:gActors){
            if(actor.obj.status!=OBJ_ACTIVE || actor.health<=0 ||
               !(actor.obj.id==OBJ_ACTOR_SY_ROBOT || (actor.obj.id==OBJ_ACTOR_EVENT &&
                 actor.eventType>=EVID_SY_ROBOT_1 && actor.eventType<=EVID_SY_ROBOT_3)))continue;
            float axis[3]={-actor.vel.x,-actor.vel.y,-actor.vel.z};
            float speed=std::sqrt(axis[0]*axis[0]+axis[1]*axis[1]+axis[2]*axis[2]);if(speed<2.f)continue;
            for(float& v:axis)v/=speed;
            float origin[3]={actor.obj.pos.x*.01f,actor.obj.pos.y*.01f,(actor.obj.pos.z+gPathProgress)*.01f};
            float distance=0;for(int a=0;a<3;a++)distance+=std::pow(origin[a]-inverse[a][3],2);if(distance>60*60 || visible>=12)continue;visible++;
            const float scale=std::clamp(std::abs(actor.scale),.2f,2.f);
            for(int a=0;a<3;a++)origin[a]+=axis[a]*scale*.5f;
            float side[3]={axis[2],0,-axis[0]};float n=std::sqrt(side[0]*side[0]+side[2]*side[2]);
            if(n<.001f){side[0]=1;side[2]=0;n=1;}for(float& v:side)v/=n;
            const float up[3]={side[1]*axis[2]-side[2]*axis[1],side[2]*axis[0]-side[0]*axis[2],side[0]*axis[1]-side[1]*axis[0]};
            RgPrimitiveVertex vertices[36]={};for(int i=0;i<36;i++){std::copy_n(corners[order[i]],3,vertices[i].position);vertices[i].color=0xff0a200au;}
            RgMeshInfo mesh={};mesh.uniqueObjectID=0x959000+actor.index;mesh.pMeshName="sector-y-moving-robot-thruster-volume";
            const float radius=.5f*scale,length=scale*(2+std::clamp(speed/20.f,0.f,2.f));
            for(int a=0;a<3;a++){mesh.transform.matrix[a][0]=side[a]*radius;mesh.transform.matrix[a][1]=axis[a]*length;mesh.transform.matrix[a][2]=up[a]*radius;mesh.transform.matrix[a][3]=origin[a];}
            RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;p.pVertices=vertices;p.vertexCount=36;p.color=0x02a11c1cu;p.emissive=.02f;
            Check(upload(instance,&mesh,&p),"Sector Y faint robot propulsion trail");
        }
    }
    void UploadBoostPlumes() {
        if(!cameraValid || gGameState!=GSTATE_PLAY || !gPlayer)return;
        const std::string texture="starship/arwing-boost-flame-mach-atlas";
        if(textures.contains(texture))textures[texture]=frames;
        constexpr int tw=64,th=128,count=16;
        std::vector<RgPrimitiveVertex> vertices;
        for(const auto& [id,source]:pointLights) {
            const unsigned slot=id&0xffffu;
            if(source.kind!=2 || slot<1 || slot>4)continue;
            const auto& player=gPlayer[slot-1];
            if(player.form!=FORM_ARWING || !player.sfx.boost || player.sfx.brake || player.boostSpeed<=0 || player.state!=PLAYERSTATE_ACTIVE)continue;
            auto anchor=source.position;ToWorld(anchor);
            // Match Display_PlayerFeatures' Y/X/Z ship transform, including pitch sign and bank.
            const float yaw=(player.yRot_114+player.rot.y+player.damageShake+180)*.0174532925f;
            const float pitch=-(player.xRot_120+player.rot.x+player.aerobaticPitch+player.damageShake)*.0174532925f;
            const float bank=-(player.bankAngle+player.rockAngle+player.damageShake)*.0174532925f;
            auto rotate=[&](float x,float y,float z,float* out) {
                float bx=std::cos(bank)*x-std::sin(bank)*y,by=std::sin(bank)*x+std::cos(bank)*y;
                float py=std::cos(pitch)*by-std::sin(pitch)*z,pz=std::sin(pitch)*by+std::cos(pitch)*z;
                out[0]=std::cos(yaw)*bx+std::sin(yaw)*pz;out[1]=py;out[2]=-std::sin(yaw)*bx+std::cos(yaw)*pz;
            };
            float back[3],right[3],up[3];rotate(0,0,-1,back);rotate(1,0,0,right);rotate(0,1,0,up);
            const float strength=std::clamp(player.boostSpeed/30,0.0f,1.0f),time=gGameFrameCount/30.0f;
            if(!textures.contains(texture)) {
                std::vector<uint8_t> pixels(tw*count*th*4);
                for(int f=0;f<count;f++)for(int y=0;y<th;y++)for(int x=0;x<tw;x++) {
                    auto color=BoostFlame::color((x+.5f)/tw,(y+.5f)/th,f/30.0f);float alpha=0;size_t at=(size_t(y)*tw*count+f*tw+x)*4;
                    for(int c=0;c<3;c++){float value=std::max(0.0f,color[c]);value=value/(1+value);pixels[at+c]=uint8_t(value*255);alpha=std::max(alpha,value);}
                    pixels[at+3]=uint8_t(alpha*255);
                }
                RgOriginalTextureInfo t={};t.pTextureName=texture.c_str();t.pPixels=pixels.data();t.size={tw*count,th};t.filter=RG_SAMPLER_FILTER_LINEAR;t.addressModeU=t.addressModeV=RG_SAMPLER_ADDRESS_MODE_CLAMP;
                Check(provideTexture(instance,&t),"Upload boost fire and Mach diamonds");
            }
            textures[texture]=frames;
            const int frame=gGameFrameCount%count;
            for(int plane=0;plane<3;plane++) {
                float angle=plane*1.04719755f;RgPrimitiveVertex quad[4]={};
                for(int c=0;c<4;c++) {
                    bool tail=c>=2,positive=c==1 || c==2;float distance=tail?2+strength*3:0;
                    for(int a=0;a<3;a++)quad[c].position[a]=anchor.position[a]+back[a]*distance+(right[a]*std::cos(angle)+up[a]*std::sin(angle))*(positive?.65f:-.65f);
                    quad[c].texCoord[0]=(frame+(positive?1-.5f/tw:.5f/tw))/count;quad[c].texCoord[1]=tail?0:.75f;
                    uint32_t fade=uint32_t(170*strength);quad[c].color=fade*0x010101u | fade<<24;
                }
                for(int c:{0,1,2,0,2,3})vertices.push_back(quad[c]);
            }
        }
        if(vertices.empty())return;
        RgMeshInfo mesh={};mesh.uniqueObjectID=0x943000;mesh.pMeshName="arwing-boost-plumes";for(int a=0;a<3;a++)mesh.transform.matrix[a][a]=1;
        RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;p.pVertices=vertices.data();p.vertexCount=uint32_t(vertices.size());p.color=0xffffffff;p.emissive=.65f;p.pTextureName=texture.c_str();
        Check(upload(instance,&mesh,&p),"Upload Arwing boost plumes");
    }
    void UploadBossLightning() {
        if(!cameraValid || gGameState!=GSTATE_PLAY)return;
        const bool area=gCurrentLevel==LEVEL_AREA_6,meteo=gCurrentLevel==LEVEL_METEO;
        if(!area && !meteo)return;
        const auto& boss=gBosses[0];
        if(boss.obj.status!=OBJ_ACTIVE || boss.health<=0)return;
        float origin[3]={boss.obj.pos.x*.01f,boss.obj.pos.y*.01f,(boss.obj.pos.z+gPathProgress+(area?250:1300))*.01f};
        float power=0;
        if(meteo && boss.obj.id==OBJ_BOSS_ME_CRUSHER && (boss.state==5 || boss.state==6 || boss.state==7))power=std::clamp(boss.fwork[11]/70,0.0f,1.0f);
        if(area && boss.obj.id==OBJ_BOSS_A6_GORGON && boss.state==5) {
            for(const auto& e:gEffects)if(e.obj.status==OBJ_ACTIVE && e.obj.id==OBJ_EFFECT_395 && e.state==8){power=1;break;}
        }
        if(power<=.01f)return;
        RgPrimitiveVertex terminals[5]={};bool found[5]={};
        if(meteo || area) {
            const unsigned first=meteo?9110:9120,last=meteo?9114:9122;
            for(const auto& [slot,position]:bossAttachments){if(slot>=first && slot<=last){terminals[slot-first]=position;ToWorld(terminals[slot-first]);found[slot-first]=true;}}
            if(meteo){if(!found[4])return;for(int a=0;a<3;a++)origin[a]=terminals[4].position[a];}
        }
        RgSphericalLightUploadInfo pulse={};pulse.uniqueID=0x942001;pulse.color=meteo?0xffa0ff90u:0xffffb080u;
        pulse.intensity=120000*power*(.8f+.2f*std::sin(gGameFrameCount*1.7f));pulse.radius=.7f;
        for(int a=0;a<3;a++)pulse.position.data[a]=origin[a];Check(pointLight(instance,&pulse),"Boss electrical illumination");
        // Animated per-pixel bolt atlas: angular discharges and forks, not bent glowing tubes.
        const std::string texture="starship/humus-electro-blue-arcs-v2";
        constexpr int tw=256,th=128,count=32;
        if(!textures.contains(texture)) {
            std::vector<uint8_t> pixels(tw*count*th*4);
            for(int frame=0;frame<count;frame++)for(int y=0;y<th;y++)for(int x=0;x<tw;x++) {
                const auto color=Electro::color((x+.5f)/tw,(y+.5f)/th,frame*.25f);
                size_t at=(size_t(y)*tw*count+frame*tw+x)*4;float alpha=0;
                for(int c=0;c<3;c++){float v=std::clamp(color[c]/(1+color[c]),0.0f,1.0f);pixels[at+c]=uint8_t(v*255);alpha=std::max(alpha,v);}
                // The supplied shader writes opaque alpha. Derive transparent glow from radiance.
                pixels[at+3]=uint8_t(alpha*255);
            }
            RgOriginalTextureInfo t={};t.pTextureName=texture.c_str();t.pPixels=pixels.data();t.size={tw*count,th};
            t.filter=RG_SAMPLER_FILTER_LINEAR;t.addressModeU=t.addressModeV=RG_SAMPLER_ADDRESS_MODE_CLAMP;
            Check(provideTexture(instance,&t),"Upload Humus Electro shader frames");
        }
        textures[texture]=frames;
        std::vector<RgPrimitiveVertex> vertices;
        for(int bolt=0;bolt<(meteo?4:3);bolt++) {
            if(!found[bolt])continue;
            for(int strand=0;strand<3;strand++) {
            float start[3];for(int a=0;a<3;a++)start[a]=terminals[bolt].position[a];
            float axis[3],side[3];for(int a=0;a<3;a++)axis[a]=origin[a]-start[a];
            side[0]=axis[1]*inverse[2][2]-axis[2]*inverse[1][2];side[1]=axis[2]*inverse[0][2]-axis[0]*inverse[2][2];side[2]=axis[0]*inverse[1][2]-axis[1]*inverse[0][2];
            float length=std::sqrt(side[0]*side[0]+side[1]*side[1]+side[2]*side[2]);
            for(int a=0;a<3;a++)side[a]=length>.001f?side[a]/length:inverse[a][0];
            const int frame=(gGameFrameCount*4/3+bolt*3+strand*11)%count; // Forty shapes/sec target, sampled at the native simulation rate.
            RgPrimitiveVertex q[4]={};
            for(int corner=0;corner<4;corner++) {
                bool end=corner>=2,positive=corner==1 || corner==2;
                for(int a=0;a<3;a++)q[corner].position[a]=(end?origin[a]:start[a])+side[a]*(positive?1.8f:-1.8f);
                q[corner].texCoord[0]=(frame+(end?1-.5f/tw:.5f/tw))/count;q[corner].texCoord[1]=positive?1:0;
                float flicker=power*(strand==0?1.0f:.65f)*(.85f+.15f*std::sin(gGameFrameCount*2.1f+bolt));
                q[corner].color=uint32_t(255*flicker)*0x010101u | uint32_t(255*flicker)<<24;
            }
            for(int c:{0,1,2,0,2,3})vertices.push_back(q[c]);
            }
        }
        RgMeshInfo mesh={};mesh.uniqueObjectID=0x942000;mesh.pMeshName="boss-charge-lightning";for(int a=0;a<3;a++)mesh.transform.matrix[a][a]=1;
        RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;p.pVertices=vertices.data();p.vertexCount=uint32_t(vertices.size());p.color=0xffffffff;p.emissive=1.2f;p.pTextureName=texture.c_str();
        Check(upload(instance,&mesh,&p),"Upload boss charge lightning");
    }
    int atmosphereLevel=-1;
    std::vector<RgPrimitiveVertex> atmosphereVertices;
    void UploadAtmosphereSky() {
        if(!cameraValid)return;
        if(atmosphereLevel!=gCurrentLevel) {
            atmosphereLevel=gCurrentLevel;atmosphereVertices.clear();
            // Cached single-scattering sky study inspired by Niwl Games' Freeman sky.
            // Rayleigh + dual-lobe Mie + ozone; CPU integration avoids per-frame ray marching.
            const bool sunset=gCurrentLevel==LEVEL_MACBETH;
            const double sun[3]={sunset?-.5:-.35,sunset?.12:.5,sunset?-.8579:-.79215};
            constexpr double radius=6360000,outer=6460000;
            const double beta[3]={4.68e-6,10.93e-6,18.84e-6},ozone[3]={.650e-6,1.881e-6,.085e-6};
            auto sample=[&](const float d[3]) {
                RgPrimitiveVertex v={};for(int a=0;a<3;a++)v.position[a]=d[a]*700;
                double rgb[3]={};
                if(d[1]<-.02f) {rgb[0]=sunset?.12:.08;rgb[1]=sunset?.055:.09;rgb[2]=sunset?.025:.08;}
                else {
                    const double observer=radius+150,dy=std::max(.001,double(d[1]));
                    const double dist=-observer*dy+std::sqrt(observer*observer*dy*dy+outer*outer-observer*observer);
                    const double step=dist/16;double depthR=0,depthM=0,depthO=0;
                    double mu=0;for(int a=0;a<3;a++)mu+=d[a]*sun[a];
                    auto hg=[&](double g){return .07957747*(1-g*g)/std::pow(1+g*g-2*g*mu,1.5);};
                    const double phaseR=.0596831*(1+mu*mu),phaseM=.85*hg(.85)+.15*hg(-.15);
                    for(int i=0;i<16;i++) {
                        const double t=(i+.5)*step;double point[3]={d[0]*t,observer+dy*t,d[2]*t};
                        const double altitude=std::sqrt(point[0]*point[0]+point[1]*point[1]+point[2]*point[2])-radius;
                        const double r=std::exp(-altitude/8000),m=std::exp(-altitude/(sunset?1800:1200));
                        const double o=std::max(0.0,1-std::abs(altitude-25000)/15000);
                        depthR+=r*step*.5;depthM+=m*step*.5;depthO+=o*step*.5;
                        double dot=0,len2=0;for(int a=0;a<3;a++){dot+=point[a]*sun[a];len2+=point[a]*point[a];}
                        const double sunDist=-dot+std::sqrt(std::max(0.0,dot*dot+outer*outer-len2));
                        double sr=0,sm=0,so=0;
                        for(int j=0;j<6;j++) {
                            double h2=0;for(int a=0;a<3;a++){double q=point[a]+sun[a]*(j+.5)*sunDist/6;h2+=q*q;}
                            double h=std::max(0.0,std::sqrt(h2)-radius);
                            sr+=std::exp(-h/8000)*sunDist/6;sm+=std::exp(-h/(sunset?1800:1200))*sunDist/6;
                            so+=std::max(0.0,1-std::abs(h-25000)/15000)*sunDist/6;
                        }
                        const double mie=sunset?8e-6:5e-6;
                        for(int a=0;a<3;a++)rgb[a]+=62.832*std::exp(-beta[a]*(depthR+sr)-mie/.9*(depthM+sm)-ozone[a]*(depthO+so))*(beta[a]*r*phaseR+mie*m*phaseM)*step;
                        depthR+=r*step*.5;depthM+=m*step*.5;depthO+=o*step*.5;
                    }
                }
                uint8_t c[3];for(int a=0;a<3;a++)c[a]=uint8_t(255*std::clamp(rgb[a]/(1+rgb[a]),0.0,1.0));
                v.color=uint32_t(c[0])|uint32_t(c[1])<<8|uint32_t(c[2])<<16|0xff000000u;return v;
            };
            constexpr int n=24;for(int face=0;face<6;face++) {
                auto vertex=[&](int x,int y){float u=x*2.0f/n-1,v=y*2.0f/n-1;
                    float d[6][3]={{1,-v,-u},{-1,-v,u},{u,1,v},{u,-1,-v},{u,-v,1},{-u,-v,-1}};
                    float length=std::sqrt(1+u*u+v*v);for(int a=0;a<3;a++)d[face][a]/=length;return sample(d[face]);};
                for(int y=0;y<n;y++)for(int x=0;x<n;x++)for(auto offset:{std::pair{0,0},{1,0},{1,1},{0,0},{1,1},{0,1}})atmosphereVertices.push_back(vertex(x+offset.first,y+offset.second));
            }
        }
        auto vertices=atmosphereVertices;
        for(auto& v:vertices){
            // Join the atmosphere to the current authored surface fog, including scene changes.
            const float h=std::clamp(std::abs(v.position[1])/90.0f,0.0f,1.0f),blend=1-h*h*(3-2*h);
            const float fogRgb[3]={float(gFogRed),float(gFogGreen),float(gFogBlue)};
            uint32_t color=0xff000000u;for(int a=0;a<3;a++)color|=uint32_t(((v.color>>(a*8))&255)*(1-blend)+fogRgb[a]*blend)<<(a*8);v.color=color;
            for(int a=0;a<3;a++)v.position[a]+=inverse[a][3];
        }
        RgMeshInfo mesh={};mesh.uniqueObjectID=0x941000;mesh.pMeshName="planet-atmosphere-study";for(int a=0;a<3;a++)mesh.transform.matrix[a][a]=1;
        RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_SKY;p.pVertices=vertices.data();p.vertexCount=uint32_t(vertices.size());p.color=0xffffffff;
        Check(upload(instance,&mesh,&p),"Upload cached atmosphere sky");skyCount+=uint32_t(vertices.size()/3);
    }
    void UploadMeteoStars() {
        if(!cameraValid)return;
        // Same deterministic distribution and gentle radial approach as the approved canvas study.
        // Camera-centered sky geometry stays behind level geometry and never creates lights.
        // The raster sky target requires explicit opaque background coverage.
        // Stars alone leave its clear color exposed and contaminate environment lighting.
        std::vector<RgPrimitiveVertex> backdrop;
        constexpr int order[6]={0,1,2,0,2,3};constexpr float uv[4][2]={{-1,-1},{1,-1},{1,1},{-1,1}};
        for(int face=0;face<6;face++)for(int corner:order) {
            float u=uv[corner][0],v=uv[corner][1];const float d[6][3]={{1,-v,-u},{-1,-v,u},{u,1,v},{u,-1,-v},{u,-v,1},{-u,-v,-1}};
            RgPrimitiveVertex p={};for(int a=0;a<3;a++)p.position[a]=d[face][a]*900;
            p.color=0xff000000u;ToWorld(p);backdrop.push_back(p);
        }
        RgMeshInfo black={};black.uniqueObjectID=0x940001;black.pMeshName="meteo-black-space";for(int a=0;a<3;a++)black.transform.matrix[a][a]=1;
        RgMeshPrimitiveInfo background={};background.flags=RG_MESH_PRIMITIVE_SKY;background.pVertices=backdrop.data();background.vertexCount=uint32_t(backdrop.size());background.color=0xff000000u;
        Check(upload(instance,&black,&background),"Upload black Meteo sky background");
        uint32_t seed=1729;
        auto random=[&](){seed=seed*1664525u+1013904223u;return double(seed)/4294967296.0;};
        const int starCount=gGameState==GSTATE_PLAY && gCurrentLevel==LEVEL_METEO?4800:2400;
        std::vector<RgPrimitiveVertex> stars;stars.reserve(starCount*12);
        const double time=gGameFrameCount/30.0;
        RECT rect={};GetClientRect(window,&rect);
        const float actualAspect=float(std::max<LONG>(1,rect.right-rect.left))/std::max<LONG>(1,rect.bottom-rect.top);
        const float halfHeight=std::tan(fovY*.5f)*500;
        for(int i=0;i<starCount;i++) {
            float x=float(random()*2-1)*1.6f,y=float(random()*2-1)*1.6f;
            const double initial=.4+random()*2.6;
            const float size=.35f+float(std::pow(random(),5))*1.1f,brightness=.25f+float(random())*.7f;
            const float tint=float(random()),phase=float(random())*6.28f;
            const double speed=(gGameState==GSTATE_MAP || gCurrentLevel==LEVEL_SECTOR_Z)?0:.018*.65*(i%3==0?.25:i%3==1?.5:1);
            const float depth=float(.4+std::fmod(initial-.4-speed*time+2.6*(1+std::ceil(speed*time/2.6)),2.6));
            x=x/depth;y=y/depth;
            // Distribute around all six world directions, independent of camera orientation.
            const float direction[6][3]={{1,-y,-x},{-1,-y,x},{x,1,y},{x,-1,-y},{x,-y,1},{-x,-y,-1}};
            float length=0;for(int a=0;a<3;a++)length+=direction[i%6][a]*direction[i%6][a];length=std::sqrt(length);
            float position[3];for(int a=0;a<3;a++)position[a]=inverse[a][3]+direction[i%6][a]/length*500;
            const float radius=std::min(1.65f,size*(.7f+.5f/depth));
            const float sx=radius*2/std::max<LONG>(1,rect.right-rect.left)*actualAspect*halfHeight;
            const float sy=radius*2/std::max<LONG>(1,rect.bottom-rect.top)*halfHeight;
            const float alpha=.75f*brightness*(.94f+.06f*std::sin(float(time)*.5f+phase));
            uint8_t r=uint8_t((tint<.15f?170:tint>.94f?255:227)*alpha);
            uint8_t g=uint8_t((tint<.15f?199:tint>.94f?219:235)*alpha);
            uint8_t b=uint8_t((tint<.15f?255:tint>.94f?178:255)*alpha);
            // Four-triangle soft point: bright center, transparent-free black edges in the sky pass.
            RgPrimitiveVertex center={};for(int a=0;a<3;a++)center.position[a]=position[a];
            center.color=uint32_t(r)|uint32_t(g)<<8|uint32_t(b)<<16|0xff000000u;
            RgPrimitiveVertex edge[4]={};
            for(int j=0;j<4;j++){float dx=j==0?-sx:j==2?sx:0,dy=j==1?-sy:j==3?sy:0;for(int a=0;a<3;a++)edge[j].position[a]=position[a]+inverse[a][0]*dx+inverse[a][1]*dy;edge[j].color=0xff000000u;}
            for(int j=0;j<4;j++){stars.push_back(center);stars.push_back(edge[j]);stars.push_back(edge[(j+1)%4]);}
        }
        RgMeshInfo mesh={};mesh.uniqueObjectID=0x940000;mesh.pMeshName="meteo-distant-stars";for(int a=0;a<3;a++)mesh.transform.matrix[a][a]=1;
        RgMeshPrimitiveInfo primitive={};primitive.flags=RG_MESH_PRIMITIVE_SKY;primitive.pVertices=stars.data();primitive.vertexCount=uint32_t(stars.size());primitive.color=0x02a11c19u;
        Check(upload(instance,&mesh,&primitive),"Upload distant Meteo stars");skyCount+=uint32_t(stars.size()/3);
    }
    void UploadSkyFill() {
        if(gGameState==GSTATE_PLAY && ((gCurrentLevel==LEVEL_SOLAR && gPlayer && (gPlayer[0].state==PLAYERSTATE_LEVEL_INTRO || gPlayer[0].state==PLAYERSTATE_LEVEL_COMPLETE)) ||
            (gCurrentLevel==LEVEL_VENOM_ANDROSS && (gDrawBackdrop==3 || gDrawBackdrop==4)))){
            // These native panels already provide the backdrop, including their alpha.
            // Fill uncovered directions without repeating the texture on six more faces.
            constexpr int order[6]={0,1,2,0,2,3};constexpr float corners[4][2]={{-1,-1},{1,-1},{1,1},{-1,1}};
            std::vector<RgPrimitiveVertex> cube;
            for(int face=0;face<6;face++)for(int c:order){float u=corners[c][0],v=corners[c][1];const float d[6][3]={{1,-v,-u},{-1,-v,u},{u,1,v},{u,-1,-v},{u,-v,1},{-u,-v,-1}};
                RgPrimitiveVertex p={};for(int a=0;a<3;a++)p.position[a]=d[face][a]*500;p.color=0xff000000u;ToWorld(p);cube.push_back(p);}
            RgMeshInfo mesh={};mesh.uniqueObjectID=0x954000;mesh.pMeshName="native-panel-black-surround";for(int a=0;a<3;a++)mesh.transform.matrix[a][a]=1;
            RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_SKY;p.pVertices=cube.data();p.vertexCount=uint32_t(cube.size());p.color=0xff000000u;
            Check(upload(instance,&mesh,&p),"Single native backdrop coverage");skyCount+=12;return;
        }
        // Native backdrops are camera-facing panels. Fill the other cube faces
        // first so reflected rays outside those panels still see the same asset.
        for(const auto& [key,batch]:batches) {
            if(!(batch.flags & RG_MESH_PRIMITIVE_SKY) || batch.sun || batch.texture.empty())continue;
            std::vector<RgPrimitiveVertex> cube;
            constexpr int corners[6]={0,1,2,0,2,3};
            constexpr float points[4][2]={{-1,-1},{1,-1},{1,1},{-1,1}};
            for(int face=0;face<6;++face)for(int corner:corners) {
                const float u=points[corner][0],v=points[corner][1];
                RgPrimitiveVertex vertex={};
                const float directions[6][3]={{1,-v,-u},{-1,-v,u},{u,1,v},{u,-1,-v},{u,-v,1},{-u,-v,-1}};
                for(int axis=0;axis<3;++axis)vertex.position[axis]=directions[face][axis]*500;
                vertex.texCoord[0]=(u+1)*.5f;
                vertex.texCoord[1]=std::clamp(1-directions[face][1],0.0f,1.0f);
                vertex.color=0xffffffff;ToWorld(vertex);cube.push_back(vertex);
            }
            RgMeshInfo mesh={};mesh.uniqueObjectID=2;mesh.pMeshName="native-backdrop-surround";
            for(int axis=0;axis<3;++axis)mesh.transform.matrix[axis][axis]=1;
            RgMeshPrimitiveInfo primitive={};primitive.flags=RG_MESH_PRIMITIVE_SKY;
            primitive.pVertices=cube.data();primitive.vertexCount=uint32_t(cube.size());
            primitive.pTextureName=batch.texture.c_str();primitive.color=0xffffffff;
            Check(upload(instance,&mesh,&primitive),"Fill reflection sky");return;
        }
    }
    void UploadWaterBed(const Batch& batch,uint32_t index) {
        // A shallow visual backing retains the original water's blue base.
        // It exists only in the preview; no collision or gameplay data changes.
        auto backing=batch.vertices;
        if(gCurrentLevel==LEVEL_CORNERIA || gCurrentLevel==LEVEL_ZONESS) {
            // Uniform vertical offset preserves shared edges of the tessellated surface.
            for(auto& v:backing)v.position[1]-=1.0f;
        } else for(size_t offset=0;offset+2<backing.size();offset+=3) {
            float a[3],b[3],normal[3];
            for(int axis=0;axis<3;++axis){a[axis]=backing[offset+1].position[axis]-backing[offset].position[axis];b[axis]=backing[offset+2].position[axis]-backing[offset].position[axis];}
            normal[0]=a[1]*b[2]-a[2]*b[1];normal[1]=a[2]*b[0]-a[0]*b[2];normal[2]=a[0]*b[1]-a[1]*b[0];
            float length=std::sqrt(normal[0]*normal[0]+normal[1]*normal[1]+normal[2]*normal[2]);
            if(length<.00001f)continue;
            float towardCamera=0;for(int axis=0;axis<3;++axis)towardCamera+=normal[axis]*((cameraValid?inverse[axis][3]:0)-backing[offset].position[axis]);
            for(size_t point=offset;point<offset+3;++point)for(int axis=0;axis<3;++axis)
                backing[point].position[axis]-=normal[axis]/length*(towardCamera>=0?.75f:-.75f);
            if(towardCamera<0)std::swap(backing[offset+1],backing[offset+2]);
        }
        RgMeshInfo mesh={};mesh.uniqueObjectID=3;mesh.pMeshName="water-color-backing";
        for(int axis=0;axis<3;++axis)mesh.transform.matrix[axis][axis]=1;
        RgMeshPrimitiveInfo primitive={};primitive.primitiveIndexInMesh=index;primitive.flags=RG_MESH_PRIMITIVE_FORCE_EXACT_NORMALS;
        primitive.pVertices=backing.data();primitive.vertexCount=uint32_t(backing.size());
        primitive.pTextureName=batch.texture.c_str();primitive.color=0xffffffff;primitive.emissive=0;
        Check(upload(instance,&mesh,&primitive),"Retain water base color");
    }
    struct SolarDrop {float p[3],v[3],age=0,life=1,size=.06f;};
    std::vector<SolarDrop> solarDrops;int solarParticleFrame=-1;
    void UploadSolarParticles() {
        if(!SolarLavaActive() || !cameraValid) {
            solarDrops.clear();solarParticleFrame=-1;return;
        }
        const int frame=gGameFrameCount;
        if(solarParticleFrame<0 || frame<solarParticleFrame){solarDrops.clear();solarParticleFrame=frame;}
        const float dt=std::clamp((frame-solarParticleFrame)/30.0f,0.0f,.1f);
        if(dt>0) {
            for(auto& p:solarDrops){p.age+=dt;p.v[1]-=9*dt;for(int a=0;a<3;a++)p.p[a]+=p.v[a]*dt;}
            std::erase_if(solarDrops,[](const SolarDrop& p){return p.age>=p.life;});
        }
        unsigned emitters=0;
        for(int i=0;i<ARRAY_COUNT(gEffects) && emitters<12;i++) {
            const auto& e=gEffects[i];if(e.obj.status!=OBJ_ACTIVE || e.obj.id!=OBJ_EFFECT_392 || e.state==3)continue;
            float source[3]={e.obj.pos.x*.01f,e.obj.pos.y*.01f,(e.obj.pos.z+gPathProgress)*.01f};
            float distance=0;for(int a=0;a<3;a++)distance+=(source[a]-inverse[a][3])*(source[a]-inverse[a][3]);
            if(distance>120*120)continue;
            if(dt>0 && frame%3==i%3)for(int j=0;j<2 && solarDrops.size()<256;j++) {
                const float seed=float(i*17+frame*13+j*37);const float angle=seed*2.399963f;
                SolarDrop p={};for(int a=0;a<3;a++)p.p[a]=source[a];
                p.v[0]=std::sin(angle)*(2+j*2);p.v[2]=std::cos(angle)*(2+j*2);
                p.v[1]=4+3*(.5f+.5f*std::sin(seed));p.life=.65f+.45f*(.5f+.5f*std::cos(seed));
                p.size=j?.035f:.09f;solarDrops.push_back(p);
            }
            if(emitters<4 && pointLights.size()<60) {
                // Derive the light envelope from the native eruption animation, not a separate clock.
                const float opacity=std::clamp(e.unk_44/255.0f,0.0f,1.0f);
                float envelope=opacity;
                if(e.state==0) {
                    const float phase=std::clamp(e.unk_60.x/190.0f,0.0f,1.0f);
                    envelope*=std::pow(std::max(0.0f,std::sin(phase*3.14159265f)),.7f);
                } else if(e.state==1) {
                    const float phase=std::clamp((e.unk_4C+1)/6.0f,0.0f,1.0f);
                    envelope*=std::max(0.0f,std::sin(phase*3.14159265f));
                } else if(e.state==2)envelope*=std::clamp(e.timer_50/15.0f,0.0f,1.0f);
                RgSphericalLightUploadInfo lamp={};lamp.uniqueID=0x930000+i;
                lamp.color=0xff0000ffu | uint32_t(65+100*envelope)<<8 | uint32_t(8+30*envelope)<<16;
                lamp.intensity=12000*envelope*std::clamp(1-std::sqrt(distance)/120,0.0f,1.0f);lamp.radius=.3f;
                for(int a=0;a<3;a++)lamp.position.data[a]=source[a];
                Check(pointLight(instance,&lamp),"Solar eruption glow");
            }
            ++emitters;
        }
        const std::string name="starship/solar-soft-droplet";
        if(!textures.contains(name)) {
            constexpr int size=32;std::vector<uint8_t> pixels(size*size*4);
            for(int y=0;y<size;y++)for(int x=0;x<size;x++) {
                float u=(x+.5f)/size*2-1,v=(y+.5f)/size*2-1;
                float mask=std::pow(std::max(0.0f,1-u*u-v*v),2.0f);int at=(y*size+x)*4;
                pixels[at]=uint8_t(255*mask);pixels[at+1]=uint8_t(200*mask);pixels[at+2]=uint8_t(65*mask);pixels[at+3]=uint8_t(255*mask);
            }
            RgOriginalTextureInfo t={};t.pTextureName=name.c_str();t.pPixels=pixels.data();t.size={size,size};t.filter=RG_SAMPLER_FILTER_LINEAR;
            t.addressModeU=t.addressModeV=RG_SAMPLER_ADDRESS_MODE_CLAMP;Check(provideTexture(instance,&t),"Solar droplet texture");
        }
        textures[name]=frames;
        std::vector<RgPrimitiveVertex> vertices;
        for(const auto& p:solarDrops) {
            const float life=1-p.age/p.life;float distance=0;for(int a=0;a<3;a++)distance+=(p.p[a]-inverse[a][3])*(p.p[a]-inverse[a][3]);
            const float fade=life*std::clamp((120-std::sqrt(distance))/35,0.0f,1.0f);
            RgPrimitiveVertex q[4]={};for(int c=0;c<4;c++) {
                float dx=(c==0 || c==3?-1:1)*p.size,dy=(c<2?-1:1)*p.size*(1+std::abs(p.v[1])*.12f);
                for(int a=0;a<3;a++)q[c].position[a]=p.p[a]+inverse[a][0]*dx+inverse[a][1]*dy;
                q[c].texCoord[0]=c==0 || c==3?0:1;q[c].texCoord[1]=c<2?0:1;
                q[c].color=uint32_t(255*fade) | uint32_t((65+190*life)*fade)<<8 | uint32_t(30*life*fade)<<16 | uint32_t(220*fade)<<24;
            }
            for(int c:{0,1,2,0,2,3})vertices.push_back(q[c]);
        }
        if(!vertices.empty()) {
            RgMeshInfo mesh={};mesh.uniqueObjectID=0x930100;mesh.pMeshName="solar-eruption-particles";for(int a=0;a<3;a++)mesh.transform.matrix[a][a]=1;
            RgMeshPrimitiveInfo p={};p.flags=RG_MESH_PRIMITIVE_TRANSLUCENT;p.pVertices=vertices.data();p.vertexCount=uint32_t(vertices.size());
            p.pTextureName=name.c_str();p.color=0xffffffff;p.emissive=.6f;Check(upload(instance,&mesh,&p),"Solar molten droplets and sparks");
        }
    }
    bool SolarLavaActive() const {return gGameState==GSTATE_PLAY && gCurrentLevel==LEVEL_SOLAR;}
    std::string SolarLavaTexture(){
        const std::string name="starship/solar-live-material";
        if(!textures.contains(name)){const uint8_t white[4]={255,255,255,255};RgOriginalTextureInfo t={};t.pTextureName=name.c_str();t.pPixels=white;t.size={1,1};t.filter=RG_SAMPLER_FILTER_LINEAR;Check(provideTexture(instance,&t),"Register accepted Solar lava");}
        textures[name]=frames;return name;
    }
    std::string Texture(const Fast::GeometryTexture& texture, const Fast::GeometryMaterial* material=nullptr) {
        if(!texture.revision || !texture.pixels || !texture.width || !texture.height)return {};
        if(gCurrentLevel==LEVEL_ZONESS && material && material->ground && !material->sky){
            const std::string name="starship/zoness-toxic-water-base";
            if(!textures.contains(name)){const uint8_t green[4]={20,34,8,255};RgOriginalTextureInfo t={};t.pTextureName=name.c_str();t.pPixels=green;t.size={1,1};t.filter=RG_SAMPLER_FILTER_LINEAR;Check(provideTexture(instance,&t),"Provide toxic seawater base");}
            textures[name]=frames;return name;
        }
        if(gCurrentLevel==LEVEL_CORNERIA && material && texture.resourceName && std::string_view(texture.resourceName)=="ast_corneria/D_CO_6028A60") {
            const std::string name="starship/seascape-water-base";
            if(!textures.contains(name)){const uint8_t blue[4]={17,39,72,255};RgOriginalTextureInfo t={};t.pTextureName=name.c_str();t.pPixels=blue;t.size={1,1};t.filter=RG_SAMPLER_FILTER_LINEAR;Check(provideTexture(instance,&t),"Provide clean seawater base");}
            textures[name]=frames;return name;
        }
        std::string name="starship/"+std::to_string(texture.contentHash)+"/"+std::to_string(texture.width)+"x"+std::to_string(texture.height)+"/"+
            std::to_string(texture.wrapS)+"/"+std::to_string(texture.wrapT)+"/"+std::to_string(texture.linear);
        if(material && material->colorLerp) {
            name+="/lerp";
            for(int axis=0;axis<3;++axis)name+="/"+std::to_string(material->colorPrim[axis])+"/"+std::to_string(material->colorEnv[axis]);
        }
        const bool sectorYLampMask=material && material->emissionEvent==26000;
        if(sectorYLampMask)name+="/sector-y-authored-lamp-mask";
        if(material && material->emission)name+="/soft-emission";
        if(material && !material->textureAlpha)name+="/ignore-alpha";
        // A separate material identity keeps the optional rock profile away from other
        // levels, ships and UI, while retaining the source content hash and sampler.
        if(gCurrentLevel==LEVEL_METEO && CVarGetInteger("gRtxMeteorRelief",1) && material &&
           !material->screen && !material->sprite && !material->emission && texture.resourceName &&
           std::string_view(texture.resourceName).ends_with("ast_meteo/D_ME_6019880"))
            name+="/meteo-relief";
        const uint32_t visualAge=material?material->emissionEvent & 0xffffu:0;
        const bool dissolving=material && material->emission==1 &&
            ((WarpZoneSkyActive() && visualAge>=12000 && visualAge<12015) ||
             ((gCurrentLevel==LEVEL_CORNERIA || gCurrentLevel==LEVEL_SECTOR_Y || gCurrentLevel==LEVEL_ZONESS || (gCurrentLevel==LEVEL_SECTOR_X && gLevelPhase==0)) && visualAge>=12100 && visualAge<12130));
        if(dissolving)name+="/materialize-"+std::to_string(visualAge%100);
        if(!textures.contains(name)) {
            const bool mirrorU=texture.wrapS & G_TX_MIRROR,mirrorV=texture.wrapT & G_TX_MIRROR;
            uint32_t width=texture.width*(mirrorU?2:1),height=texture.height*(mirrorV?2:1);
            std::vector<uint8_t> mirrored;
            const uint8_t* pixels=texture.pixels;
            std::vector<uint8_t> colored;
            if(material && material->colorLerp) {
                colored.assign(pixels,pixels+size_t(texture.width)*texture.height*4);
                for(size_t at=0;at<colored.size();at+=4)for(int axis=0;axis<3;++axis) {
                    const int value=material->colorEnv[axis]+(int(material->colorPrim[axis])-material->colorEnv[axis])*colored[at+axis]/255;
                    colored[at+axis]=uint8_t(std::clamp(value,0,255));
                }
                pixels=colored.data();
            }
            if(material && !material->textureAlpha) {
                if(colored.empty())colored.assign(pixels,pixels+size_t(texture.width)*texture.height*4);
                for(size_t at=3;at<colored.size();at+=4)colored[at]=255;
                pixels=colored.data();
            }
            if(sectorYLampMask){
                if(colored.empty())colored.assign(pixels,pixels+size_t(texture.width)*texture.height*4);
                const bool cyan=texture.resourceName && std::string_view(texture.resourceName)=="ast_sector_y/D_SY_60130A0";
                for(size_t at=0;at<colored.size();at+=4){
                    const float r=colored[at],g=colored[at+1],b=colored[at+2];
                    const bool lit=cyan?(g>r*1.5f && b>r*1.5f && g>55 && b>55):(r>70 && g>65 && std::min(r,g)>b*1.35f);
                    if(!lit)for(int c=0;c<4;c++)colored[at+c]=0;
                }
                pixels=colored.data();
            }
            if(material && material->emission) {
                // This runtime's bloom attachment writes RGB without sampling alpha.
                // Transparent colored texels must emit zero, including lerped sprite borders.
                if(colored.empty())colored.assign(pixels,pixels+size_t(texture.width)*texture.height*4);
                for(size_t at=0;at<colored.size();at+=4)for(int axis=0;axis<3;++axis)
                    colored[at+axis]=uint32_t(colored[at+axis])*colored[at+3]/255;
                pixels=colored.data();
            }
            if(mirrorU || mirrorV) {
                mirrored.resize(size_t(width)*height*4);
                for(uint32_t y=0;y<height;++y)for(uint32_t x=0;x<width;++x) {
                    const uint32_t sourceX=x<texture.width?x:width-x-1;
                    const uint32_t sourceY=y<texture.height?y:height-y-1;
                    memcpy(mirrored.data()+(size_t(y)*width+x)*4,
                           pixels+(size_t(sourceY)*texture.width+sourceX)*4,4);
                }
                pixels=mirrored.data();
            }
            std::vector<uint8_t> dissolvePixels;
            if(dissolving){
                const uint32_t targetWidth=std::max(width,128u),targetHeight=std::max(height,128u);
                dissolvePixels.resize(size_t(targetWidth)*targetHeight*4);
                const float coverage=MaterializationCoverage(visualAge);
                for(uint32_t y=0;y<targetHeight;y++)for(uint32_t x=0;x<targetWidth;x++){
                    size_t at=(size_t(y)*targetWidth+x)*4;
                    memcpy(dissolvePixels.data()+at,pixels+(size_t(y*height/targetHeight)*width+x*width/targetWidth)*4,4);
                    uint32_t h=x*1597334677u+y*3812015801u;h^=h>>16;h*=2246822519u;h^=h>>13;
                    if(float(h>>8)/16777216.0f>coverage)dissolvePixels[at+3]=0;
                }
                width=targetWidth;height=targetHeight;pixels=dissolvePixels.data();
            }
            RgOriginalTextureInfo info={};info.pTextureName=name.c_str();info.pPixels=pixels;info.size={width,height};
            info.filter=texture.linear?RG_SAMPLER_FILTER_LINEAR:RG_SAMPLER_FILTER_NEAREST;
            info.addressModeU=(texture.wrapS & G_TX_CLAMP)?RG_SAMPLER_ADDRESS_MODE_CLAMP:RG_SAMPLER_ADDRESS_MODE_REPEAT;
            info.addressModeV=(texture.wrapT & G_TX_CLAMP)?RG_SAMPLER_ADDRESS_MODE_CLAMP:RG_SAMPLER_ADDRESS_MODE_REPEAT;
            Check(provideTexture(instance,&info),"Upload original texture");
        }
        textures[name]=frames;return name;
    }
    void SyncMainWindow(){
        if(!window || !IsWindow(mainWindow))throw std::runtime_error("Main game window is unavailable");
        RECT client={};GetClientRect(mainWindow,&client);
        const auto& viewport=interpreter->mGameWindowViewport;
        const int x=std::clamp<int>(viewport.x,0,std::max<LONG>(0,client.right-1));
        const int y=std::clamp<int>(viewport.y,0,std::max<LONG>(0,client.bottom-1));
        const int width=std::clamp<int>(viewport.width,1,std::max<LONG>(1,client.right-x));
        const int height=std::clamp<int>(viewport.height,1,std::max<LONG>(1,client.bottom-y));
        RECT previous={};GetWindowRect(window,&previous);POINT origin={previous.left,previous.top};ScreenToClient(mainWindow,&origin);
        if(origin.x!=x || origin.y!=y || previous.right-previous.left!=width || previous.bottom-previous.top!=height)
            SetWindowPos(window,HWND_TOP,x,y,width,height,SWP_NOACTIVATE);
        // Native settings/menu windows stay usable above the game viewport.
        bool settings=false;
        if(ImGui::GetCurrentContext()){
            auto& context=*ImGui::GetCurrentContext();settings=context.OpenPopupStack.Size>0;
            const auto* mainViewport=ImGui::GetMainViewport();
            for(const auto* guiWindow:context.Windows){
                if(!guiWindow->Active || guiWindow->Hidden || guiWindow->Collapsed || guiWindow->Viewport!=mainViewport ||
                   (guiWindow->Flags&(ImGuiWindowFlags_ChildWindow|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_DockNodeHost)))continue;
                const std::string_view name=guiWindow->Name;
                if(name!="Main Game" && name!="Main - Deck" && name!="Debug##Default" && !name.starts_with("##"))settings=true;
            }
        }
        const bool visible=!settings && !IsIconic(mainWindow) && client.right>0 && client.bottom>0;
        if(bool(IsWindowVisible(window))!=visible)ShowWindow(window,visible?SW_SHOWNOACTIVATE:SW_HIDE);
    }
    void Fail(const char* reason) {
        status=std::string("RTX preview unavailable: ")+reason+". Original renderer remains active.";
        SPDLOG_ERROR("[RTX] {}",status);CVarSetInteger("gRtxFullWindow",0);CVarSetInteger("gRtxPreview",0);Close();
    }
    void Open() {
        module=LoadLibraryExW((std::filesystem::current_path()/"rtx-runtime"/"RayTracedGL1.dll").c_str(),nullptr,
                             LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if(!module)throw std::runtime_error("RayTracedGL1 runtime is missing or incompatible");
        auto create=Load<decltype(&rgCreateInstance)>(module,"rgCreateInstance");
        destroy=Load<decltype(&rgDestroyInstance)>(module,"rgDestroyInstance");
        start=Load<decltype(&rgStartFrame)>(module,"rgStartFrame");
        upload=Load<decltype(&rgUploadMeshPrimitive)>(module,"rgUploadMeshPrimitive");
        nonWorld=Load<decltype(&rgUploadNonWorldPrimitive)>(module,"rgUploadNonWorldPrimitive");
        light=Load<decltype(&rgUploadDirectionalLight)>(module,"rgUploadDirectionalLight");
        pointLight=Load<decltype(&rgUploadSphericalLight)>(module,"rgUploadSphericalLight");
        spotLight=Load<decltype(&rgUploadSpotLight)>(module,"rgUploadSpotLight");
        draw=Load<decltype(&rgDrawFrame)>(module,"rgDrawFrame");
        provideTexture=Load<decltype(&rgProvideOriginalTexture)>(module,"rgProvideOriginalTexture");
        deleteTexture=Load<decltype(&rgMarkOriginalTextureAsDeleted)>(module,"rgMarkOriginalTextureAsDeleted");
        HINSTANCE app=GetModuleHandleW(nullptr);
        WNDCLASSW wc={};wc.lpfnWndProc=WindowProc;wc.hInstance=app;wc.lpszClassName=L"StarshipRtxPreview";
        RegisterClassW(&wc);
        fullWindow=CVarGetInteger("gRtxFullWindow",0)!=0;
        if(fullWindow){
            if(!ImGui::GetCurrentContext())throw std::runtime_error("The main game UI is not initialized");
            mainWindow=static_cast<HWND>(ImGui::GetMainViewport()->PlatformHandleRaw);
            DWORD owner=0;if(mainWindow)GetWindowThreadProcessId(mainWindow,&owner);
            if(!IsWindow(mainWindow) || owner!=GetCurrentProcessId())throw std::runtime_error("Cannot attach RTX to the main game window");
            window=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TRANSPARENT,wc.lpszClassName,L"Starship RTX main viewport",WS_CHILD|WS_CLIPSIBLINGS,
                                  0,0,960,600,mainWindow,nullptr,app,nullptr);
            if(window){EnableWindow(window,FALSE);SyncMainWindow();}
        }else{
            window=CreateWindowW(wc.lpszClassName,L"Starship RTX geometry preview",WS_OVERLAPPEDWINDOW,
                                 0,0,960,600,nullptr,nullptr,app,nullptr);
            if(window)ShowWindow(window,SW_SHOWNOACTIVATE);
        }
        if(!window)throw std::runtime_error("Cannot create renderer window");
        RgWin32SurfaceCreateInfo surface={app,window};RgInstanceCreateInfo info={};
        info.pAppName="Starship RTX preview";info.pAppGUID="36805eb7-211f-4077-a59b-68cefb31468b";
        info.pWin32SurfaceInfo=&surface;info.pOverrideFolderPath="rtx-runtime/rt";
        info.pfnPrint=Print;info.allowedMessages=RG_MESSAGE_SEVERITY_WARNING|RG_MESSAGE_SEVERITY_ERROR;
        info.lightmapTexCoordLayerIndex=1;info.primaryRaysMaxAlbedoLayers=2;info.indirectIlluminationMaxAlbedoLayers=1;
        info.rasterizedMaxVertexCount=1<<18;info.rasterizedMaxIndexCount=1<<19;info.rasterizedSkyCubemapSize=128;
        info.worldUp={{0,1,0}};info.worldForward={{0,0,-1}};info.worldScale=1;
        Check(create(&info,&instance),"Initialize hardware ray tracing");
    }
};
Preview preview;
}
void Install(Fast::Interpreter* interpreter) {preview.interpreter=interpreter;interpreter->SetGeometryObserver(&preview);}
void Shutdown() {if(preview.interpreter)preview.interpreter->SetGeometryObserver(nullptr);preview.interpreter=nullptr;preview.Close();}
const char* Status() {return preview.status.c_str();}
extern "C" void RtxPreview_LaserHit(float x,float y,float z,int tier){preview.LaserImpact(x,y,z,tier);}
}
#else
namespace RtxPreview {
void Install(Fast::Interpreter*) {}
void Shutdown() {}
const char* Status() {return "Original renderer";}
}
#endif
