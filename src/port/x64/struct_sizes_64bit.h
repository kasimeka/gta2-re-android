#pragma once
// Upstream structs that hold pointers, directly or through a member, so the 32-bit size their
// GTA2_ASSERT_SIZEOF_ALWAYS states grows on 64-bit. None is read from or written to a file whole or passed across an
// ABI. Function.hpp asserts only that each one grew, so an entry whose struct stops growing fails the build.
// Each comment names the member that holds a pointer.

class AmbulanceService;
class AmbulanceTask;
class ArrowTrace;
class AttachedSprite;
struct AudioEntity;
class BonusRule;
class BonusTracker;
class Camera;
class Car;
class Car_Door;
class CarAI;
class CarChaseTask;
class CarChaseTaskTable;
class CarInfoTable;
class CarManager;
class CarPhysics;
class CarThreadTrigger;
class CarThreadTriggers;
class Char;
class CollisionEvent;
class CollisionSoundQueue;
class CollisionTarget;
class Crane;
class CranePool;
class Crusher;
class CrusherPool;
class DigitTexture;
class Door;
class DoorData;
class DoorPool;
class EmergencyCrew;
class EmergencyCrewPool;
class ExplodingScore;
class Explosion;
class ExplosionPool;
class Firefighter;
class FirefighterPool;
class Game;
class Garage;
class Generator;
class GeneratorPool;
struct GridCell;
class GridSpriteLink;
class Hud;
class Hud_Arrow;
class Hud_ArrowGangInfo;
class Hud_ArrowTargets;
class Hud_Brief;
class Hud_BriefEntry;
class Hud_MapZone;
class Hud_Pager;
class Hud_TextEntry;
class Hud_TextList;
class KanjiFont;
struct KanjiGlyph;
class Light;
class LightPool;
class MissionCleanupEntry;
class MissionCleanupList;
class NetUi;
struct Network_Buffer;
struct Network_ConnectionList;
struct Network_IpAddress;
struct Network_SessionList;
class Object;
class Object_3C_Pool;
class Object_8_Pool;
class ObjectDefinitions;
class ParticleManager;
class PathFinder;
class Ped;
class Ped_List;
class PedListNode;
class PlayerScoreTracker;
class Police;
class PoliceCrew;
class PolicePursuitTarget;
class PoliceRoadblock;
class PublicTransport;
class RemapTextureSet;
class RouteSearchNode;
class ScriptGosubStack;
class ScriptManager;
class ScriptStackFrame;
class ScriptStackFramePool;
class ScriptThread;
struct Sound_Params;
struct SoundEntry;
class SoundObject;
struct SoundPosEntry;
class SpriteGrid;
class SpriteList;
class SpriteMask;
class SpriteMaskCache;
class SpritePool;
class SpriteRenderer;
class SpriteShape;
class SpriteTree;
class SpriteTreeNode;
class SpriteTreeNodePool;
class SpriteTreeStack;
class TagGame;
class TaxiList;
struct TaxiListNode;
struct TextKeyEntry;
class TextTable;
struct TextureCache;
class TileAnim;
class TrafficLight;
class TrafficLights;
struct TrafficSpawner;
class Train;
class TrainStation;
class Weapon;
class WeaponManager;

namespace Gta2Port
{
template <typename T>
inline constexpr bool kHoldsPointers = false;

template <>
inline constexpr bool kHoldsPointers<AmbulanceService> = true; // field_4_patient_queue
template <>
inline constexpr bool kHoldsPointers<AmbulanceTask> = true; // field_4_paramedics_crew
template <>
inline constexpr bool kHoldsPointers<ArrowTrace> = true; // field_0_ped
template <>
inline constexpr bool kHoldsPointers<AttachedSprite> = true; // field_0_pSprite
template <>
inline constexpr bool kHoldsPointers<AudioEntity> = true; // field_4_pObj
template <>
inline constexpr bool kHoldsPointers<BonusRule> = true; // field_0_pZone
template <>
inline constexpr bool kHoldsPointers<BonusTracker> = true; // field_0_bonuses
template <>
inline constexpr bool kHoldsPointers<Camera> = true; // field_34_target_ped
template <>
inline constexpr bool kHoldsPointers<Car> = true; // field_0_attachments
template <>
inline constexpr bool kHoldsPointers<Car_Door> = true; // field_8_pObj
template <>
inline constexpr bool kHoldsPointers<CarAI> = true; // field_0_car
template <>
inline constexpr bool kHoldsPointers<CarChaseTask> = true; // field_4_pDriver
template <>
inline constexpr bool kHoldsPointers<CarChaseTaskTable> = true; // field_0_entries
template <>
inline constexpr bool kHoldsPointers<CarInfoTable> = true; // field_0_ptr_array
template <>
inline constexpr bool kHoldsPointers<CarManager> = true; // field_4_spare_driver
template <>
inline constexpr bool kHoldsPointers<CarPhysics> = true; // mpNext
template <>
inline constexpr bool kHoldsPointers<CarThreadTrigger> = true; // field_4_O2C
template <>
inline constexpr bool kHoldsPointers<CarThreadTriggers> = true; // field_0_triggers
template <>
inline constexpr bool kHoldsPointers<Char> = true; // field_18_collided_entity
template <>
inline constexpr bool kHoldsPointers<CollisionEvent> = true; // field_10_car
template <>
inline constexpr bool kHoldsPointers<CollisionSoundQueue> = true; // field_0_pSoundObj
template <>
inline constexpr bool kHoldsPointers<CollisionTarget> = true; // field_20_pHitSprite
template <>
inline constexpr bool kHoldsPointers<Crane> = true; // field_28_strct4
template <>
inline constexpr bool kHoldsPointers<CranePool> = true; // field_0_cranes
template <>
inline constexpr bool kHoldsPointers<Crusher> = true; // field_0_piston_top
template <>
inline constexpr bool kHoldsPointers<CrusherPool> = true; // field_0_crushers
template <>
inline constexpr bool kHoldsPointers<DigitTexture> = true; // field_0_pPixelData
template <>
inline constexpr bool kHoldsPointers<Door> = true; // field_0_primary_door_data
template <>
inline constexpr bool kHoldsPointers<DoorData> = true; // mpNext
template <>
inline constexpr bool kHoldsPointers<DoorPool> = true; // field_0_doors
template <>
inline constexpr bool kHoldsPointers<EmergencyCrew> = true; // field_0_car
template <>
inline constexpr bool kHoldsPointers<EmergencyCrewPool> = true; // field_0_slots
template <>
inline constexpr bool kHoldsPointers<ExplodingScore> = true; // mpNext
template <>
inline constexpr bool kHoldsPointers<Explosion> = true; // field_14_pObj2C
template <>
inline constexpr bool kHoldsPointers<ExplosionPool> = true; // field_0_explosions
template <>
inline constexpr bool kHoldsPointers<Firefighter> = true; // field_C_target_car
template <>
inline constexpr bool kHoldsPointers<FirefighterPool> = true; // field_0_firefighters
template <>
inline constexpr bool kHoldsPointers<Game> = true; // field_4_players
template <>
inline constexpr bool kHoldsPointers<Garage> = true; // field_0_parking_car
template <>
inline constexpr bool kHoldsPointers<Generator> = true; // field_24_obj
template <>
inline constexpr bool kHoldsPointers<GeneratorPool> = true; // field_0_pool
template <>
inline constexpr bool kHoldsPointers<GridCell> = true; // field_4_pSpriteLinks
template <>
inline constexpr bool kHoldsPointers<GridSpriteLink> = true; // field_0_pSprite
template <>
inline constexpr bool kHoldsPointers<Hud> = true; // field_4C_zone_name
template <>
inline constexpr bool kHoldsPointers<Hud_Arrow> = true; // field_18_targets
template <>
inline constexpr bool kHoldsPointers<Hud_ArrowGangInfo> = true; // field_30_gang
template <>
inline constexpr bool kHoldsPointers<Hud_ArrowTargets> = true; // field_10_gang_info
template <>
inline constexpr bool kHoldsPointers<Hud_Brief> = true; // field_518_briefs
template <>
inline constexpr bool kHoldsPointers<Hud_BriefEntry> = true; // field_C_pNext
template <>
inline constexpr bool kHoldsPointers<Hud_MapZone> = true; // field_88_nav_zone
template <>
inline constexpr bool kHoldsPointers<Hud_Pager> = true; // field_4_ptr_counter
template <>
inline constexpr bool kHoldsPointers<Hud_TextEntry> = true; // field_C0_pNext
template <>
inline constexpr bool kHoldsPointers<Hud_TextList> = true; // field_0_29_ary
template <>
inline constexpr bool kHoldsPointers<KanjiFont> = true; // field_0_small_glyphs
template <>
inline constexpr bool kHoldsPointers<KanjiGlyph> = true; // field_4_pTexture
template <>
inline constexpr bool kHoldsPointers<Light> = true; // mpNext
template <>
inline constexpr bool kHoldsPointers<LightPool> = true; // base LightBase
template <>
inline constexpr bool kHoldsPointers<MissionCleanupEntry> = true; // its entity pointer union
template <>
inline constexpr bool kHoldsPointers<MissionCleanupList> = true; // field_0_entries
template <>
inline constexpr bool kHoldsPointers<NetUi> = true; // vtable
template <>
inline constexpr bool kHoldsPointers<Network_Buffer> = true; // field_0_data
template <>
inline constexpr bool kHoldsPointers<Network_ConnectionList> = true; // field_0_enumed_connections
template <>
inline constexpr bool kHoldsPointers<Network_IpAddress> = true; // field_0_allocated_str
template <>
inline constexpr bool kHoldsPointers<Network_SessionList> = true; // field_C4_sessions
template <>
inline constexpr bool kHoldsPointers<Object> = true; // mpNext
template <>
inline constexpr bool kHoldsPointers<Object_3C_Pool> = true; // base PoolBasic<Object_3C, 385>
template <>
inline constexpr bool kHoldsPointers<Object_8_Pool> = true; // base PoolBasic<Object_8, 1101>
template <>
inline constexpr bool kHoldsPointers<ObjectDefinitions> = true; // field_87F4_definition_by_idx
template <>
inline constexpr bool kHoldsPointers<ParticleManager> = true; // field_0_fire_hit_obj
template <>
inline constexpr bool kHoldsPointers<PathFinder> = true; // field_8_pNode
template <>
inline constexpr bool kHoldsPointers<Ped> = true; // field_13C_pTrainStation
template <>
inline constexpr bool kHoldsPointers<Ped_List> = true; // field_0_pFirstPed
template <>
inline constexpr bool kHoldsPointers<PedListNode> = true; // field_0_char_ped
template <>
inline constexpr bool kHoldsPointers<PlayerScoreTracker> = true; // field_1A8_bonuses
template <>
inline constexpr bool kHoldsPointers<Police> = true; // field_4_cop_crew
template <>
inline constexpr bool kHoldsPointers<PoliceCrew> = true; // field_10_subObj
template <>
inline constexpr bool kHoldsPointers<PolicePursuitTarget> = true; // field_0_criminal_ped
template <>
inline constexpr bool kHoldsPointers<PoliceRoadblock> = true; // field_10_car_1
template <>
inline constexpr bool kHoldsPointers<PublicTransport> = true; // field_0_stations
template <>
inline constexpr bool kHoldsPointers<RemapTextureSet> = true; // field_0_pTextures
template <>
inline constexpr bool kHoldsPointers<RouteSearchNode> = true; // field_8_pParent
template <>
inline constexpr bool kHoldsPointers<ScriptGosubStack> = true; // field_0_current
template <>
inline constexpr bool kHoldsPointers<ScriptManager> = true; // field_328_passed_flag
template <>
inline constexpr bool kHoldsPointers<ScriptStackFrame> = true; // mpNext
template <>
inline constexpr bool kHoldsPointers<ScriptStackFramePool> = true; // field_0_pool
template <>
inline constexpr bool kHoldsPointers<ScriptThread> = true; // mpNext
template <>
inline constexpr bool kHoldsPointers<Sound_Params> = true; // field_0_pObj
template <>
inline constexpr bool kHoldsPointers<SoundEntry> = true; // field_8_sound_obj
template <>
inline constexpr bool kHoldsPointers<SoundObject> = true; // field_C_pAny
template <>
inline constexpr bool kHoldsPointers<SoundPosEntry> = true; // field_4_car
template <>
inline constexpr bool kHoldsPointers<SpriteGrid> = true; // field_0_rows
template <>
inline constexpr bool kHoldsPointers<SpriteList> = true; // field_0_p18
template <>
inline constexpr bool kHoldsPointers<SpriteMask> = true; // field_0_pixels
template <>
inline constexpr bool kHoldsPointers<SpriteMaskCache> = true; // field_0_masks
template <>
inline constexpr bool kHoldsPointers<SpritePool> = true; // field_0_pool
template <>
inline constexpr bool kHoldsPointers<SpriteRenderer> = true; // field_0_layers
template <>
inline constexpr bool kHoldsPointers<SpriteShape> = true; // mpNext
template <>
inline constexpr bool kHoldsPointers<SpriteTree> = true; // field_0_pRoot
template <>
inline constexpr bool kHoldsPointers<SpriteTreeNode> = true; // field_0_pSprite
template <>
inline constexpr bool kHoldsPointers<SpriteTreeNodePool> = true; // field_0_entries
template <>
inline constexpr bool kHoldsPointers<SpriteTreeStack> = true; // field_0_stack
template <>
inline constexpr bool kHoldsPointers<TagGame> = true; // field_0_fugitive
template <>
inline constexpr bool kHoldsPointers<TaxiList> = true; // field_0_pFirst
template <>
inline constexpr bool kHoldsPointers<TaxiListNode> = true; // field_0_pCar
template <>
inline constexpr bool kHoldsPointers<TextKeyEntry> = true; // field_0_pwstr
template <>
inline constexpr bool kHoldsPointers<TextTable> = true; // field_0_tKey
template <>
inline constexpr bool kHoldsPointers<TextureCache> = true; // field_0_tile_textures
template <>
inline constexpr bool kHoldsPointers<TileAnim> = true; // field_C_ptr
template <>
inline constexpr bool kHoldsPointers<TrafficLight> = true; // field_0_north_headlight_obj
template <>
inline constexpr bool kHoldsPointers<TrafficLights> = true; // field_0_traffic_lights
template <>
inline constexpr bool kHoldsPointers<TrafficSpawner> = true; // field_0_cam
template <>
inline constexpr bool kHoldsPointers<Train> = true; // field_C_carriages
template <>
inline constexpr bool kHoldsPointers<TrainStation> = true; // field_4_entry_point
template <>
inline constexpr bool kHoldsPointers<Weapon> = true; // field_14_car
template <>
inline constexpr bool kHoldsPointers<WeaponManager> = true; // field_0_hit_sprites
} // namespace Gta2Port
