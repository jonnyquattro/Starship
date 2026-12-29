> Historical implementation notes from successive previews. For current defaults and setup, see [RTX/co-op building](docs/RTX-COOP-BUILDING.md) and [release notes](docs/RTX-COOP-RELEASE-NOTES.md).

# Optional RTX sprites, materials, HUD and water preview



RTX is OFF by default. Enable Graphics > RTX geometry preview to open the separate Vulkan window. Close it or untick the checkbox to return to original graphics. Volumetric sunlight is optional and OFF by default. Resolution and reflection-depth controls remain available. The working co-op source tree is separate and unchanged.



This iteration captures the native HUD, radio and reticle into the RTX view. Player vehicles and selected all-range/team ships use approximate metallic materials (metallic 0.65, roughness 0.32). Native lighting computed from vertex normals is excluded from the captured material tint so RTX does not light an already-lit color a second time. Painted vertex colors are retained. Smooth normals and complete multi-texture/combine fidelity still need work.



Corneria water uses animated ray-traced reflection/refraction normals. Ripple normal strength is 1.0, area scale 3 and speed 0.65, with two moving samples in the runtime water shader. These are surface ripples, not displaced wave geometry. The existing generated seamless WaterNormal_n.ktx2 is included. The water surface also retains an offset backing for its native color.



The shared effect pass now captures perspective particles even when native depth buffering is disabled. Common enemy laser/plasma effects and explosion effects 383-386 are tagged as light sources alongside player shots and engine exhaust. At most 64 submitted sources are retained per frame; unseen sources that the game does not draw cannot be captured. Smoke is not automatically treated as a luminous light source.



Laser/effect light intensity is 18,000 lumens. Charge-star lights have independent player identities and derive their hue from the native primitive/environment color ramp. Intensity textures no longer darken that ramp-derived light color. Exhaust light intensity is 1,000 lumens, halved from the previous 2,000. Visible exhaust RGB remains halved independently. Engine and common glow sprites reconstruct the native primitive/environment color interpolation in a derived texture, preserving its alpha. Emissive RGB is masked by texture alpha so transparent colored borders cannot bloom as squares. Fading also reduces emitted color. Bloom intensity is 0.12, threshold 4, emission multiplier 1 and lens dirt is disabled. Material emission is 0.7 for laser/effect sources and 0.3 for engine sources, with indirect material-emission boost disabled; spherical lights supply scene lighting independently.



The underlying overexposure regression was a tag namespace collision: laser-source tags used 0x52540000, which also matched camera/sky/ground/pass-control tags. Laser sources now use 0x52560000, engine identities use 0x52550000, and control tags remain in 0x525458xx. Compile-time assertions guard those ranges. Ordinary level geometry is no longer accidentally marked as a laser emitter.



Exhaust, smoke, explosion sprites and charge stars now use depth-tested world geometry, including native no-depth sprite draws. Opaque models occlude them. HUD, reticles, title/menu and map draws remain in the screen overlay. Exhaust can be partly hidden by its own source ship under strict depth; the native cloud-surface depth tolerance is not reproduced. Sprite triangles remain in their native locations rather than being shifted in front of blocking geometry. Primitive/environment color reconstruction also applies to HUD charge reticles, retaining their red/yellow native colors.





Submitted triangles outside the original camera frustum and back-facing triangles are retained for RTX, while the original raster renderer keeps its own rejection decisions. This improves reflection coverage and edge holes in submitted meshes. Whole objects that the game never submits still cannot appear; object lifetimes, enemy spawning, collision and network messages were not changed. This is not persistent scene capture.



Flat ground is explicitly tagged so native no-depth ground modes are retained. Native fake player/object/fog-shadow geometry is excluded only from RTX; native raster draws are unchanged. The visual far plane remains 16,000 game units rather than 12,800, with approximate depth fog or optional traced volumetric sunlight. HUD/menus remain available in the original window as well.



Validation uses native Corneria intro/flight on RTX 3080, with temporary automatic firing and explicit native explosion-effect spawning to inspect sprites, masking, lights, HUD/reticle, rippled water and materials. Previous focused tests exercised grass ground capture. All automatic startup, invulnerability, firing and spawning hooks are removed before packaging. Production startup with RTX disabled is checked separately. These visual-only changes were not validated through a multiplayer session or a complete campaign; other level materials and culling remain unverified.



Build with STARSHIP_RTX_PREVIEW=ON; OFF retains the original renderer without this feature. STARSHIP_USE_EXISTING_VCPKG can reuse the existing dependency installation. Keep rtx-runtime beside Starship.exe and launch Start-Starship.cmd.



Reference C:/Users/Quattro/Desktop/hardlifert-main was read only. RayTracedGL1 headers, DLL, compiled shaders and blue-noise data came from its RayTracedGL1-hl1 directory. Its MIT license is third_party/rtgl1/LICENSE and is included in the runtime package.



RTX cinematic explosions (default on within the optional preview) add an animated procedural 8x8 fire atlas, expanding lobes and sparks. Native explosion events also produce a brief orange spherical light. Native smoke and all gameplay damage remain unchanged. Disabling the checkbox removes added fire and sparks, while retaining native sprites and explosion lighting. Added fire uses four lobes plus sparks, reduced size and opacity to supplement native explosions. At most 16 short-lived bursts are retained; combined spherical light uploads are capped at 64. Actual native explosion spawns and cinematic uploads were confirmed in the Corneria test; campaign-wide appearance is unverified.



Animated atlas technique reference: https://github.com/memo1918/GodotExplosionVFX and https://godotshaders.com/shader/3d-explosion-vfx/ (MIT, original author Duarte David). No Godot source, textures or assets are included: this preview generates its own fire atlas and uses its existing renderer API. This is an approximation, without the reference's depth-softening and smoke normal-map shader.



Hybrid lighting update: an overhead directional sun supplies 6,000 lux for every previewed level. Explosion lights start at 250,000 lumens times effect size and fade quadratically over 0.9 seconds; their 0.15-metre source radius avoids spreading the energy across a large dim emitter. Their flux must be higher than the earlier 6,000-lumen flash to remain visible against daylight. The earlier generic depth fog has been superseded by native per-surface fog (described below). It cannot render geometry the game never submits.



Validation of this update: Corneria charge reticle is red/yellow; native explosion sprites with cinematic particles disabled still cast orange light on water and ship; with particles enabled both layers are present. Depth-tested exhaust and laser glow were inspected in local screenshots. Occlusion by every enemy/ship model, all charge tiers and every level have not been exhaustively tested. No networking/gameplay behavior was changed.


Native sprite/UI compatibility update: decoded native RGBA pixels are shared by a content hash, dimensions and sampler settings instead of using each upload revision as a fresh renderer texture. The prior map prologue test exhausted the 4,096-texture runtime limit because repeated glyph uploads had distinct identities; it produced blank squares. The same test and planet-selection map now retain portraits, text, sun and planet/sector sprites without texture-limit warnings. Unused renderer textures expire after 30 frames. No source sprite files were replaced or converted to new assets.

Native combiner RGB is applied once through vertex color, rather than multiplying it again by the batch's average color. This corrects artificially dark material colors. World sprite primitive opacity is increased by 25%, capped at 255, retaining texture alpha at transparent edges. Menu/map draws retain native shading and order, use a black starfield background, and bypass world fog. Lock-on indicators are captured in the same unlit overlay as the charge reticle. Ground batches have their own identity and their flat triangles are oriented upwards for lighting.

Current lighting: EV100 stays fixed at 7.0. The sun supplies 4,200 lux (30% below the previous build), and sky illumination multiplier is 350 instead of 550. These apply during gameplay and cutscenes. Native backdrop texture colors retain the original linear-UNORM interpretation instead of an extra sRGB decode, and visible sky exposure is matched to native fog independently of the illumination strength. Other levels remain unverified.

UI depth/opacity correction: title, menus and map screens use the completed native DirectX 11 color framebuffer in the preview, rather than flattening every 3D model face into a depthless overlay. The original renderer retains responsibility for model depth, culling, native lighting, all sprite combiners and original draw order. A reusable RGBA8 readback handles padded row strides, BGRA sources, resizing and MSAA resolve. Three rotating preview textures avoid unbounded upload identities. This compatibility path adds a GPU/CPU copy only on native UI screens; it does not run during level gameplay. Other original renderer backends currently fall back to captured UI geometry and are unverified.

Captured original/preview Star Fox 64 title screens confirmed the prior Arwing wrongly overlapped the characters and hidden faces were visible. Corrected title and main-menu captures retain solid original models and the Arwing behind the team. Files are in build/RTX-Title-Comparison. World-model alpha capture now evaluates the native one/two-cycle alpha expressions instead of multiplying every referenced input; texture alpha ignored by the original combiner is also ignored by the preview. A local Corneria intro/flight test inspected the resulting ship and exhaust. Complete multi-texture/nonlinear alpha fidelity and other levels remain unverified. All temporary title/flight launch drivers are removed before packaging.

Native fog correction: the fixed 45-metre smoothstep ramp and its Graphics slider have been removed. The interpreter passes each triangle's original RSP vertex fog factors separately from opacity, with its original fog color and enable state. A depth-tested raster compatibility pass blends fog over captured opaque terrain, buildings, ships and fog-enabled backdrop geometry; non-fogged geometry stays clear. Cutout texture alpha is respected. A 0.5% camera-space depth bias accommodates differences between raster samples and jittered ray depths. Translucent particles/glass still use their existing presentation path; complete fog parity for those materials is not claimed. Optional volumetric sunlight remains separate and disabled by default. Corneria's captured far range was about 156 metres, which explains why the previous 45-metre ramp obscured the wrong scenery. The terrain/scene still must be submitted by the game.

The local modified shader is src/port/graphics/shaders/CmScatterAccum.comp. It was compiled with Vulkan SDK 1.3.296.0 glslc --target-env=vulkan1.2, using read-only includes from hardlifert-main/RayTracedGL1-hl1/Source/Shaders and Source/Generated. Only the local runtime shader binary was replaced; the reference directory was not modified. Its original MIT copyright/permission notice is retained in the shader and the runtime MIT license remains packaged. spirv-val passed, and the compiled shader ran in the local RTX 3080 test.

Additional orb draws in effects 346, 357, 394, 395, 398 and 399 are tagged only at their luminous orb display lists. Their native colors supply emission and point lights. Shadow/boulder orb draws are excluded. The final screen-fill rectangle is captured as an overlay, preserving white/black cutscene fades over the scene and HUD.

Actual Arwing canopy/cockpit glass display lists use thin reflective/refractive glass with IOR 1.52, roughness 0.05 and metallic 0. All other ship geometry retains its original material category. An actual cockpit-glass batch was confirmed in the local test; all custom ship glass materials remain unverified.

Detonated player bombs now have their own emission/light namespace. Their expanding native explosion model is preserved and emits light at the actual blast position; the test recorded an active bomb light and illumination on ship/water. The normal bomb flight model is unchanged. Native per-vertex alpha is preserved, including fades on individual triangle corners, instead of using one alpha value for the whole triangle. Additive emission also follows vertex opacity. Native shading on luminous effects is preserved as part of their authored color gradient. Higher bomb tiers and all enemy-orb variants were not exhaustively tested.

A temporary half-white screen fill was inspected locally to confirm the fade overlay affects scene and HUD. Test bomb launches/detonations, invulnerability and forced white overlay are removed from the production build. These are presentation changes; original gameplay damage, timing, models and networking are unchanged.

Native-fog validation: local Corneria water and city/checkpoint screenshots were compared against the native DX11 window. The missing fog-factor transport was corrected, and raster/ray depth striping was removed. The red diagnostic tint, automatic level launch and invulnerability were removed before packaging. Bomb/glass behavior and networking were not changed. Campaign-wide fog, all translucent surfaces and all graphics backends have not been exhaustively verified.
