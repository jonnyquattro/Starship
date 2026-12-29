#pragma once

// Stable shared menu/wire identities and cosmetic render resources. Append new choices.
// X(id, label, displayList, skeleton, animation, scale, yawDegrees, renderProfile)
#define COOP_SHIP_LIST(X) \
    X(DEFAULT, "Mission default", NULL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(ARWING, "Arwing", NULL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(BILL, "Bill's fighter", aBillShipDL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(KATT, "Katt's ship", aKattShipDL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(WOLFEN, "Wolfen", aStarWolfStandardShipDL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(WOLFEN_II, "Wolfen II", aStarWolfUpgradedShipDL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(GREAT_FOX, "Great Fox", aGreatFoxIntactDL, NULL, NULL, 0.060f, 0.0f, NORMAL) \
    X(GREAT_FOX_DAMAGED, "Great Fox (damaged)", aGreatFoxDamagedDL, NULL, NULL, 0.060f, 0.0f, NORMAL) \
    X(CORNERIAN, "Katina Cornerian fighter", aKaCornerianFighterDL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(KATINA_ENEMY, "Katina enemy fighter", aKaEnemyDL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(CORNERIA_FIGHTER, "Corneria fighter", aCoCornerianFighterDL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(VENOM_1, "Venom fighter 1", aVenomFighter1DL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(VENOM_2, "Venom fighter 2", aVenomFighter2DL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(VENOM_3, "Venom fighter 3", aVenomFighter3DL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(GRANGA_1, "Granga fighter 1", aGrangaFighter1DL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(GRANGA_2, "Granga fighter 2", aGrangaFighter2DL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(BORZOI, "Borzoi fighter", aSxBorzoiFighterDL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(AREA6_CRUISER, "Area 6 cruiser", aA6ZeramClassCruiserDL, NULL, NULL, 0.040f, 0.0f, NORMAL) \
    X(SECTORY_1, "Sector Y ship 1", aSyShip1DL, NULL, NULL, 0.060f, 0.0f, NORMAL) \
    X(SECTORY_2, "Sector Y ship 2", aSyShip2DL, NULL, NULL, 0.060f, 0.0f, NORMAL) \
    X(SECTORY_3, "Sector Y ship 3", aSyShip3DL, NULL, NULL, 0.060f, 0.0f, NORMAL) \
    X(SECTORY_4, "Sector Y ship 4", aSyShip4DL, NULL, NULL, 0.060f, 0.0f, NORMAL) \
    X(ATTACKER1, "Attacker 1", aAttacker1DL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(ATTACKER2, "Attacker 2", aAttacker2DL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(ATTACKER3, "Attacker 3", aAttacker3DL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(COMMANDER, "Commander", aCommanderDL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(GAMMA, "Gamma fighter", aGammaOnDL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(SPIDER, "Spider fighter", aSpiderDL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(VENOM_TANK, "Venom tank", aVenomTankDL, NULL, NULL, 0.650f, 0.0f, NORMAL) \
    X(SPY_EYE, "Spy Eye drone", aSpyEyeDL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(SX_CANINE, "Sector X Canine", aSxCanineDL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(SX_SPY_EYE, "Sector X Spy Eye", aSxSpyEyeDL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(SY_ROBOT, "Sector Y robot 4", aSyRobot4DL, NULL, NULL, 0.800f, 0.0f, NORMAL) \
    X(SARUZIN, "Sector Y Saruzin", aSySaruzinDL, NULL, NULL, 0.025f, 0.0f, NORMAL) \
    X(NINJIN, "Area 6 Ninjin missile", aA6NinjinMissileDL, NULL, NULL, 0.350f, 0.0f, NORMAL) \
    X(CRUSHER, "Meteo Crusher", aMeCrusherDL, NULL, NULL, 0.120f, 0.0f, NORMAL) \
    X(FLIPBOT1, "Meteo Flip Bot 1", aMeFlipBot1DL, NULL, NULL, 0.800f, 0.0f, NORMAL) \
    X(FLIPBOT2, "Meteo Flip Bot 2", aMeFlipBot2DL, NULL, NULL, 0.800f, 0.0f, NORMAL) \
    X(CANNON1, "Meteo laser cannon 1", aMeLaserCannon1DL, NULL, NULL, 0.600f, 0.0f, NORMAL) \
    X(CANNON2, "Meteo laser cannon 2", aMeLaserCannon2DL, NULL, NULL, 0.600f, 0.0f, NORMAL) \
    X(PATROL_BOAT, "Zoness patrol boat", aZoPatrolBoatDL, NULL, NULL, 0.500f, 0.0f, NORMAL) \
    X(TRIPOD, "Tripod", NULL, aTripodSkel, aTripodAnim, 0.600f, 0.0f, NORMAL) \
    X(FIREBIRD, "Firebird", NULL, aFirebirdSkel, aFirebirdAnim, 0.800f, 0.0f, NORMAL) \
    X(KILLER_BEE, "Killer Bee", NULL, aKillerBeeSkel, aKillerBeeAnim, 0.800f, 0.0f, NORMAL) \
    X(MOTHERSHIP, "Katina mothership (mini)", NULL, D_KA_6010744, D_KA_60105D8, 0.020f, 0.0f, MOTHERSHIP) \
    X(GRANGA, "Boss: Granga", NULL, aCoGrangaSkel, aCoGrangaStationaryAnim, 0.045f, 180.0f, NORMAL) \
    X(CARRIER, "Boss: Attack Carrier", NULL, aCoCarrierSkel, aCoCarrierAnim, 0.040f, 180.0f, NORMAL) \
    X(METEO_SHIELD, "Boss: Meteo Crusher shield", D_ME_60240B0, NULL, NULL, 0.080f, 180.0f, NORMAL) \
    X(SPYBORG, "Boss: Spyborg", NULL, aSxSpyborgSkel, D_SX_60206DC, 0.080f, 180.0f, NORMAL) \
    X(SHOGUN, "Boss: Shogun", NULL, D_SY_602D140, D_SY_602738C, 0.060f, 180.0f, SHOGUN) \
    X(SHOGUN_ESCORT, "Boss: Shogun escort (blue)", NULL, D_SY_602D140, D_SY_60265B4, 0.050f, 180.0f, SHOGUN_ESCORT) \
    X(VULKAIN, "Boss: Vulkain", NULL, D_SO_600E470, D_SO_600E2C4, 0.050f, 180.0f, NORMAL) \
    X(GORAS, "Boss: Goras", NULL, D_TI_A001A70, D_TI2_70084CC, 0.045f, 180.0f, NORMAL) \
    X(MECHBETH, "Boss: Mechbeth", NULL, D_MA_600D1E4, D_MA_601EA28, 0.090f, 180.0f, NORMAL) \
    X(SARUMARINE, "Boss: Sarumarine", NULL, aZoSarumarineSkel, D_ZO_601996C, 0.040f, 180.0f, SARUMARINE) \
    X(BACOON, "Boss: Bacoon", NULL, D_AQ_602BD60, D_AQ_602B9D4, 0.070f, 180.0f, NORMAL) \
    X(GORGON, "Boss: Gorgon", NULL, D_A6_6018BA0, D_A6_6018994, 0.045f, 180.0f, GORGON) \
    X(BOLSE_CORE, "Boss: Bolse core", NULL, aBoBaseCoreSkel, aBoBaseCoreAnim, 0.045f, 0.0f, NORMAL) \
    X(ANDROSS, "Boss: Andross", NULL, D_ANDROSS_C01CC3C, D_ANDROSS_C00208C, 0.600f, 180.0f, ANDROSS) \
    X(ANDROSS_MECHANICAL, "Boss: Andross (mechanical)", NULL, D_ANDROSS_C01CC3C, D_ANDROSS_C00208C, 0.600f, 180.0f, ANDROSS_MECHANICAL) \
    X(ANDROSS_BRAIN, "Boss: Andross brain", NULL, D_VE2_600C0A4, D_VE2_600C038, 0.060f, 180.0f, NORMAL) \
    X(GOLEMECH, "Boss: Golemech", NULL, D_VE1_901C0F4, D_VE1_9018BD0, 0.040f, 180.0f, NORMAL) \
    X(PEPPER_BODY, "General Pepper (body)", NULL, D_END_70187B4, D_END_7018708, 0.140f, 180.0f, PEPPER) \
    X(FOX_BODY, "Fox (body)", NULL, aFoxSkel, aFoxAnim, 0.180f, 180.0f, NORMAL) \
    X(FALCO_BODY, "Falco (body)", NULL, aFalcoSkel, aFalcoAnim, 0.180f, 180.0f, NORMAL) \
    X(SLIPPY_BODY, "Slippy (body)", NULL, aSlippySkel, aSlippyAnim, 0.180f, 180.0f, NORMAL) \
    X(PEPPY_BODY, "Peppy (body)", NULL, aPeppySkel, aPeppyAnim, 0.180f, 180.0f, NORMAL) \
    X(LANDMASTER, "Landmaster", aLandmasterModelDL, NULL, NULL, 1.000f, 0.0f, LANDMASTER) \
    X(BLUE_MARINE, "Blue Marine", D_blue_marine_3000C70, NULL, NULL, 1.000f, 180.0f, BLUE_MARINE) \
    X(SKIBOT, "Corneria Skibot", NULL, aCoSkibotSkel, aCoSkibotAnim, 0.500f, 0.0f, NORMAL) \
    X(GARUDA, "Corneria Garuda", NULL, aCoGarudaSkel, aCoGaruda1Anim, 0.400f, 0.0f, NORMAL) \
    X(HOP_BOT, "Meteo Hop Bot", NULL, aMeHopBotSkel, aMeHopBotAnim, 0.700f, 0.0f, NORMAL) \
    X(SZ_MISSILE, "Sector Z missile", NULL, aSzMissileSkel, aSzMissileAnim, 0.200f, 0.0f, NORMAL) \
    X(BO_CANNON, "Bolse laser cannon", NULL, aBoLaserCannonSkel, aBoLaserCannonAnim, 0.400f, 0.0f, NORMAL) \
    X(BO_REACTOR, "Bolse shield reactor", NULL, aBoShieldReactorSkel, aBoShieldReactorAnim, 0.200f, 0.0f, NORMAL) \
    X(DESERT_ROVER, "Titania Desert Rover", NULL, aTi1DesertRoverSkel, aTi1DesertRoverAnim, 0.600f, 0.0f, NORMAL) \
    X(TI_BOMBER, "Titania bomber", NULL, aTiBomberSkel, aTiBomberAnim, 0.500f, 0.0f, NORMAL) \
    X(RASCO, "Titania Rasco", NULL, aTiRascoSkel, aTiRascoAnim, 0.700f, 0.0f, NORMAL) \
    X(DESERT_CRAWLER, "Titania Desert Crawler", NULL, aTi1DesertCrawlerSkel, D_TI1_700733C, 0.500f, 0.0f, NORMAL) \
    X(AQ_SQUID, "Aquas Squid", NULL, aAqSquidSkel, aAqSquidAnim, 0.600f, 0.0f, NORMAL) \
    X(AQ_ANGLER, "Aquas Anglerfish", NULL, aAqAnglerFishSkel, aAqAnglerFishAnim, 0.500f, 0.0f, NORMAL) \
    X(AQ_SCULPIN, "Aquas Sculpin", NULL, aAqSculpinSkel, aAqSculpinAnim, 0.500f, 0.0f, NORMAL) \
    X(AQ_SPINDLY, "Aquas Spindly Fish", NULL, aAqSpindlyFishSkel, aAqSpindlyFishAnim, 0.600f, 0.0f, NORMAL) \
    X(AQ_JELLYFISH, "Aquas Jellyfish", NULL, aAqJellyfishSkel, aAqJellyfishAnim, 0.600f, 0.0f, NORMAL) \
    X(AQ_OYSTER, "Aquas Oyster", NULL, aAqOysterSkel, aAqOysterAnim, 0.500f, 0.0f, NORMAL) \
    X(AQ_GAROA, "Aquas Garoa", NULL, aAqGaroaSkel, D_AQ_6024F80, 0.300f, 0.0f, NORMAL) \
    X(AQ_FISH_GROUP1, "Aquas fish school 1", NULL, aAqFishGroupSkel1, aAqFishGroupAnim, 0.800f, 0.0f, NORMAL) \
    X(AQ_FISH_GROUP2, "Aquas fish school 2", NULL, aAqFishGroupSkel2, aAqFishGroupAnim, 0.800f, 0.0f, NORMAL) \
    X(ZO_BIRD, "Zoness bird", NULL, aZoBirdSkel, aZoBirdAnim, 0.700f, 0.0f, NORMAL) \
    X(ZO_FISH, "Zoness fish", NULL, D_ZO_601AB14, D_ZO_601AA48, 0.500f, 0.0f, NORMAL) \
    X(ZO_TROIKA, "Zoness Troika", NULL, D_ZO_6019738, D_ZO_60195EC, 0.500f, 0.0f, NORMAL) \
    X(ZO_SHRIMP, "Zoness shrimp", NULL, D_ZO_6021B88, D_ZO_6021ABC, 0.500f, 0.0f, NORMAL) \
    X(ZO_OBNEMA, "Zoness Obnema", NULL, D_ZO_601B184, D_ZO_601AFB8, 0.300f, 0.0f, NORMAL) \
    X(DODORA, "Zoness Dodora", aZoDodoraHeadDL, NULL, NULL, 0.150f, 0.0f, DODORA) \
    X(DELPHOR, "Titania Delphor", aTiDelphorDL, NULL, NULL, 0.600f, 0.0f, NORMAL) \
    X(FEKUDA, "Titania Fekuda", aTi1FekudaDL, NULL, NULL, 0.400f, 0.0f, NORMAL) \
    X(LOCOMOTIVE, "Macbeth locomotive", NULL, D_MA_601042C, D_MA_6010220, 0.150f, 0.0f, NORMAL) \
    X(TRAIN_CAR, "Macbeth train car", NULL, D_MA_601EBBC, D_MA_601EAB0, 0.120f, 0.0f, NORMAL) \
    X(MA_TURRET, "Macbeth laser turret", aMaLaserTurretDL, NULL, NULL, 0.700f, 0.0f, NORMAL) \
    X(SOLAR_GORE, "Solar Gore", NULL, aSoGoreSkel, aSoGoreAnim, 0.800f, 0.0f, NORMAL) \
    X(SX_MINE, "Sector X space mine", aSxSpaceMineDL, NULL, NULL, 0.700f, 0.0f, NORMAL) \
    X(AQ_COLUMN, "Aquas stone column", NULL, aAqStoneColumnSkel, aAqStoneColumnAnim, 0.100f, 0.0f, NORMAL) \
    X(AQ_CORAL, "Aquas coral", NULL, aAqCoralSkel, aAqCoralAnim, 0.350f, 0.0f, NORMAL) \
    X(AQ_SEAWEED, "Aquas seaweed", NULL, aAqSeaweedSkel, aAqSeaweedAnim, 0.300f, 0.0f, NORMAL) \
    X(BACOON_COMPONENT, "Bacoon shell component", NULL, D_AQ_602C014, D_AQ_602BF88, 0.200f, 0.0f, NORMAL) \
    X(GORAS_ARM, "Goras arm", NULL, D_TI_A000568, D_TI_A00047C, 0.100f, 0.0f, NORMAL) \
    X(GORAS_HEAD, "Goras head", NULL, D_TI_A000EDC, D_TI_A000D50, 0.100f, 0.0f, NORMAL) \
    X(BO_SKEL1, "Bolse turret assembly", NULL, D_BO_60086B4, D_BO_6008668, 0.300f, 0.0f, NORMAL) \
    X(BO_SKEL2, "Bolse turret assembly 2", NULL, D_BO_6008760, D_BO_60086F4, 0.300f, 0.0f, NORMAL) \
    X(CO_DOORS, "Corneria hangar doors", NULL, aCoDoorsSkel, aCoDoorsAnim, 0.150f, 0.0f, NORMAL) \
    X(CRUISER_GUN, "Cruiser gun", NULL, aCruiserGunSkel, aCruiserGunAnim, 0.250f, 0.0f, NORMAL) \
    X(FO_RADAR, "Fortuna radar", NULL, aFoRadarSkel, aFoRadarAnim, 0.200f, 0.0f, NORMAL) \
    X(MA_BLOCK, "Macbeth train stop block", NULL, D_MA_600C65C, D_MA_600C4D0, 0.150f, 0.0f, NORMAL) \
    X(MA_BARRIER, "Macbeth articulated barrier", NULL, D_MA_6015500, D_MA_6015494, 0.150f, 0.0f, NORMAL) \
    X(MA_ASSEMBLY1, "Macbeth train assembly 1", NULL, D_MA_6025DAC, D_MA_6025CA0, 0.150f, 0.0f, NORMAL) \
    X(MA_ASSEMBLY2, "Macbeth train assembly 2", NULL, D_MA_602742C, D_MA_6027320, 0.150f, 0.0f, NORMAL) \
    X(MA_ASSEMBLY3, "Macbeth train assembly 3", NULL, D_MA_6027AF0, D_MA_6027A04, 0.150f, 0.0f, NORMAL) \
    X(MA_ASSEMBLY4, "Macbeth train assembly 4", NULL, D_MA_602EBB8, D_MA_602EA0C, 0.150f, 0.0f, NORMAL) \
    X(MA_SIGNAL1, "Macbeth signal 1", NULL, D_MA_602F264, D_MA_602F098, 0.300f, 0.0f, NORMAL) \
    X(MA_SIGNAL2, "Macbeth signal 2", NULL, D_MA_602F36C, D_MA_602F2E0, 0.300f, 0.0f, NORMAL) \
    X(MA_SWITCH, "Macbeth railroad switch", NULL, D_MA_602FFA0, D_MA_602FEB4, 0.100f, 0.0f, NORMAL) \
    X(SX_ASSEMBLY, "Spyborg component", NULL, D_SX_601390C, D_SX_6013820, 0.200f, 0.0f, NORMAL) \
    X(MONKEY_STATUE, "Venom monkey statue", NULL, aVe1MonkeyStatueSkel, aVe1MonkeyStatueAnim, 0.200f, 0.0f, NORMAL) \
    X(VE2_TEAM, "Venom team Arwing", NULL, D_VE2_600C2AC, D_VE2_600C200, 1.000f, 0.0f, NORMAL) \
    X(ANDROSS_GATE, "Andross gate", NULL, aVe2AndrossGateSkel, aVe2AndrossGateAnim, 0.050f, 0.0f, NORMAL) \
    X(VE2_BASE, "Venom base", NULL, aVe2BaseSkel, aVe2BaseAnim, 0.040f, 0.0f, NORMAL) \
    X(ONFOOT_FALCO, "Falco (on-foot model)", NULL, aVsOnFootFalcoSkel, D_versus_301C3A8, 0.180f, 180.0f, NORMAL) \
    X(ONFOOT_FOX, "Fox (on-foot model)", NULL, aVsOnFootFoxSkel, D_versus_301CFEC, 0.180f, 180.0f, NORMAL) \
    X(ONFOOT_PEPPY, "Peppy (on-foot model)", NULL, aVsOnFootPeppySkel, D_versus_301D888, 0.180f, 180.0f, NORMAL) \
    X(ONFOOT_SLIPPY, "Slippy (on-foot model)", NULL, aVsOnFootSlippySkel, D_versus_301E19C, 0.180f, 180.0f, NORMAL) \
    X(ZO_CONTAINER, "Zoness container", NULL, D_ZO_601863C, D_ZO_6018550, 0.300f, 0.0f, NORMAL) \
    X(SARUMARINE_PERISCOPE, "Sarumarine periscope", NULL, aZoSarumarinePeriscopeSkel, aZoSarumarinePeriscopeAnim, 0.150f, 0.0f, NORMAL) \
    X(ZO_BARRIER, "Zoness articulated barrier", NULL, aZoBarrierSkel, D_ZO_601FBC4, 0.100f, 0.0f, NORMAL) \
    X(MORA1, "Meteo Mora 1", aEnmySpMeMora1DL, NULL, NULL, 0.800f, 0.0f, NORMAL) \
    X(MORA2, "Meteo Mora 2", aEnmySpMeMora2DL, NULL, NULL, 0.800f, 0.0f, NORMAL) \
    X(MORA3, "Meteo Mora 3", aEnmySpMeMora3DL, NULL, NULL, 0.800f, 0.0f, NORMAL) \
    X(GAMMA_OFF, "Gamma (inactive)", aGammaOffDL, NULL, NULL, 1.000f, 0.0f, NORMAL) \
    X(INVADER_III, "Sector Z Invader III", aSzInvaderIIIDL, NULL, NULL, 0.800f, 0.0f, NORMAL) \
    X(SZ_JUNK1, "Sector Z wreckage 1", aSzSpaceJunk1DL, NULL, NULL, 0.100f, 0.0f, NORMAL) \
    X(SZ_JUNK2, "Sector Z wreckage 2", aSzSpaceJunk2DL, NULL, NULL, 0.100f, 0.0f, NORMAL) \
    X(SZ_JUNK3, "Sector Z wreckage 3", aSzSpaceJunk3DL, NULL, NULL, 0.100f, 0.0f, NORMAL) \
    X(SZ_JUNK4, "Sector Z wreckage 4", aSzSpaceJunk4DL, NULL, NULL, 0.100f, 0.0f, NORMAL) \
    X(SY_MISSILE, "Sector Y missile", aSyShipMissileDL, NULL, NULL, 0.250f, 0.0f, NORMAL) \
    X(SY_TURRET, "Sector Y laser turret", aSyLaserTurretDL, NULL, NULL, 0.400f, 0.0f, NORMAL) \
    X(SY_WRECK3, "Sector Y ship 3 wreck", aSyShip3DestroyedDL, NULL, NULL, 0.060f, 0.0f, NORMAL) \
    X(SY_WRECK4, "Sector Y ship 4 wreck", aSyShip4DestroyedDL, NULL, NULL, 0.060f, 0.0f, NORMAL) \
    X(UMBRA, "Area 6 Umbra station", aA6UmbraStationDL, NULL, NULL, 0.030f, 0.0f, NORMAL) \
    X(HARLOCK, "Area 6 Harlock frigate", aA6HarlockFrigateDL, NULL, NULL, 0.050f, 0.0f, NORMAL) \
    X(A6_ROCKET, "Area 6 rocket", aA6RocketDL, NULL, NULL, 0.400f, 0.0f, NORMAL) \
    X(A6_MINE, "Area 6 space mine", aA6SpaceMineDL, NULL, NULL, 0.600f, 0.0f, NORMAL) \
    X(VE1_WATCHPOST, "Venom watchpost", aVe1WatchPostDL, NULL, NULL, 0.300f, 0.0f, NORMAL) \
    X(VE1_GENERATOR, "Venom generator", aVe1GeneratorDL, NULL, NULL, 0.200f, 0.0f, NORMAL) \
    X(ANDROSS_EMITTER, "Andross laser emitter", aAndLaserEmitterDL, NULL, NULL, 0.400f, 0.0f, NORMAL) \
    X(BRAIN_WASTE, "Andross brain waste", aAndBrainWasteDL, NULL, NULL, 0.500f, 0.0f, NORMAL) \
    X(METEO_BALL, "Meteo ball", aMeMeteoBallDL, NULL, NULL, 0.500f, 0.0f, NORMAL) \
    X(ROCK_GULL1, "Meteo Rock Gull 1", aMeRockGull1DL, NULL, NULL, 0.400f, 0.0f, NORMAL) \
    X(ROCK_GULL2, "Meteo Rock Gull 2", aMeRockGull2DL, NULL, NULL, 0.400f, 0.0f, NORMAL) \
    X(ROCK_GULL3, "Meteo Rock Gull 3", aMeRockGull3DL, NULL, NULL, 0.400f, 0.0f, NORMAL) \
    X(METEOR1, "Meteo meteor 1", aMeMeteor1DL, NULL, NULL, 0.080f, 0.0f, NORMAL) \
    X(METEOR2, "Meteo meteor 2", aMeMeteor2DL, NULL, NULL, 0.080f, 0.0f, NORMAL) \
    X(METEOR3, "Meteo meteor 3", aMeMeteor3DL, NULL, NULL, 0.080f, 0.0f, NORMAL) \
    X(METEOR4, "Meteo meteor 4", aMeMeteor4DL, NULL, NULL, 0.080f, 0.0f, NORMAL) \
    X(METEOR5, "Meteo meteor 5", aMeMeteor5DL, NULL, NULL, 0.080f, 0.0f, NORMAL) \
    X(METEOR6, "Meteo meteor 6", aMeMeteor6DL, NULL, NULL, 0.080f, 0.0f, NORMAL) \
    X(METEOR7, "Meteo meteor 7", aMeMeteor7DL, NULL, NULL, 0.080f, 0.0f, NORMAL)
