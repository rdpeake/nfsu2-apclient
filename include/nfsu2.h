/* nfsu2.h - Need for Speed: Underground 2, retail SPEED2.EXE, reverse engineered.
 * GENERATED - do not edit; corrections as issues, see CONTRIBUTING.md. MIT licence.
 *
 * One binary: SHA-256 f9dd86c054878ce6276beb07c1fd61874f7a1e4bf1f241b084c65b73e24168a7,
 * imagebase 0x00400000, no ASLR - every address is a VA, live or in a dump.
 * Check yours first: python3 verify.py SPEED2.EXE
 *
 * Each entry: one tag, one line.
 *   [used]      read, written, called or hooked by working mod code
 *   [observed]  seen in a running game or a memory capture of one
 *   [static]    read from the code only
 * Freestanding C: no #include. In-game pointers are nfsu2_ptr (a u32), so a
 * struct has the same layout on any host. selftest.c checks every offset.
 *
 *   PART 1  BARRIERS
 *   PART 2  CAREER
 *   PART 3  THE WORLD
 *   PART 4  TRACKS AND STREAMING
 *   PART 5  FRONTEND AND GAMEFLOW
 *   PART 6  REACHING THE DATA
 *   PART 7  AUDIO AND MUSIC
 *   PART 8  ONLINE AND LAN
 *   PART 9  CAR PERFORMANCE AND THE DYNO
 */
#ifndef NFSU2_H
#define NFSU2_H
typedef unsigned char  nfsu2_u8;
typedef unsigned short nfsu2_u16;
typedef unsigned int   nfsu2_u32;
typedef signed   int   nfsu2_s32;
typedef signed   char  nfsu2_s8;
typedef signed   short nfsu2_s16;
typedef nfsu2_u32 nfsu2_ptr;
#define NFSU2_ASSERT(tag, cond) \
    typedef char nfsu2_assert_##tag[(cond) ? 1 : -1]
NFSU2_ASSERT(u8,  sizeof(nfsu2_u8)  == 1);
NFSU2_ASSERT(u16, sizeof(nfsu2_u16) == 2);
NFSU2_ASSERT(u32, sizeof(nfsu2_u32) == 4);
NFSU2_ASSERT(s32, sizeof(nfsu2_s32) == 4);
NFSU2_ASSERT(ptr, sizeof(nfsu2_ptr) == 4);
NFSU2_ASSERT(flt, sizeof(float)     == 4);

/* =====================================================================
 * PART 1 - BARRIERS
 * ===================================================================== */

/* [static] routing barrier: a 2-D segment the AI/GPS graph prune tests (0x3414D) */
typedef struct nfsu2_barrier {
    float     ax, ay, bx, by;       /* +0x00 x of segment end A (ay, bx, by follow) */
    nfsu2_u8  solid;                /* +0x10 1 = the barrier blocks; the graph prune tests it */
    nfsu2_u8  ngroups;              /* +0x11 number of owning groups, a loop bound */
    nfsu2_u8  everSolid;            /* +0x12 set alongside solid */
    nfsu2_u8  pad13;                /* +0x13 alignment padding, always 0 */
    nfsu2_u32 group[4];             /* +0x14 cshash of each owning group */
} nfsu2_barrier;
NFSU2_ASSERT(barrier, sizeof(nfsu2_barrier) == 0x24);

/* [static] visual barrier descriptor, bin 0x34107; 6431 rows, zero-copy */
typedef struct nfsu2_barrier_desc {
    nfsu2_u16 sectionIdx;           /* +0x00 scenery section index */
    nfsu2_u16 instanceIdx;          /* +0x02 instance index within the section */
    nfsu2_u16 flags;                /* +0x04 descriptor flags, see NFSU2_DESCF_* */
    nfsu2_u16 nGroups;              /* +0x06 count of groups that list this id */
} nfsu2_barrier_desc;
NFSU2_ASSERT(barrier_desc, sizeof(nfsu2_barrier_desc) == 8);
#define NFSU2_DESCF_HIDDEN           0x0010u      /* [static] SET = removed. Clear to draw */
#define NFSU2_DESCF_MIRRORABLE       0x0200u      /* [static] every real wall panel has this */

/* [static] scenery instance: AABB, mesh info index, copied descriptor flags */
typedef struct nfsu2_scenery_instance {
    float     aabbMin[3];           /* +0x00 bounding box minimum corner */
    float     aabbMax[3];           /* +0x0C bounding box maximum corner */
    nfsu2_u16 sceneryInfoIdx;       /* +0x18 index into the scenery info table */
    nfsu2_u16 flags;                /* +0x1A copy of the descriptor's flags */
    nfsu2_u32 precullBlock;         /* +0x1C reference to the precull bitset */
    float     pos[3];               /* +0x20 world position */
    nfsu2_s16 basis[9];             /* +0x2C quantised rotation basis, scale 1/8192 */
    nfsu2_u16 pad3E;                /* +0x3E tail alignment padding, always 0 */
} nfsu2_scenery_instance;
NFSU2_ASSERT(scenery_instance, sizeof(nfsu2_scenery_instance) == 0x40);

/* [static] scenery mesh info, bin 0x34102: name and three LOD solids */
typedef struct nfsu2_scenery_info {
    char      name[0x20];           /* +0x00 mesh name, e.g. "XO_TrackBarrierB_B_1a_00" */
    nfsu2_u32 lodHash[3];           /* +0x20 hashes of the three LOD solids */
    nfsu2_u16 unk2C[2];             /* +0x2C two small u16 values, usually equal */
    nfsu2_u32 lodSolid[3];          /* +0x30 resolved LOD solids, found by hash */
    float     lodRadius;            /* +0x3C LOD radius */
    nfsu2_u32 unk40;                /* +0x40 hash-like value, varies per row */
} nfsu2_scenery_info;
NFSU2_ASSERT(scenery_info, sizeof(nfsu2_scenery_info) == 0x44);

/* [static] collision object, bin 0x34134: a vertical wall panel A->B */
typedef struct nfsu2_coll_object {
    nfsu2_u8  registryIndex;        /* +0x00 group gate index; 0 = unconditional */
    nfsu2_u8  cornerSel;            /* +0x01 four 2-bit selectors for the AABB extremes */
    nfsu2_u8  surface;              /* +0x02 surface material id */
    nfsu2_u8  flags;                /* +0x03 collision flags, see NFSU2_COLLF_* */
    nfsu2_s16 zBase;                /* +0x04 base z in whole world units */
    nfsu2_s16 instanceIdx;          /* +0x06 runtime cache, 0xFFFF on disk */
    nfsu2_s16 x[4];                 /* +0x08 corner x, world = raw / 8 */
    nfsu2_s16 y[4];                 /* +0x10 corner y, world = raw / 8 */
    nfsu2_s16 zFrac[4];             /* +0x18 corner z offsets, z = zBase + zFrac / 256 */
} nfsu2_coll_object;
NFSU2_ASSERT(coll_object, sizeof(nfsu2_coll_object) == 0x20);
#define NFSU2_COLLF_QUAD             0x10u        /* [static] 4 corners, else 3: 0x5D7FC3 */
#define NFSU2_COLLF_INFHEIGHT        0x04u        /* [static] corner z overwritten +-2048: 0x5D7FCF */
#define NFSU2_COLLF_BUCKET_A         0x02u        /* [static] gather partition class: 0x5E1050 */
#define NFSU2_COLLF_BUCKET_B         0x08u        /* [static] gather partition class: 0x5E105F */
#define NFSU2_COLLF_GATHERED         0x20u        /* [static] runtime-only flag, set per gather pass; 0 on disk */

/* [static] collision registry record, bin 0x3412F; index 0 is NONE */
typedef struct nfsu2_registry_rec {
    nfsu2_u32 hash;                 /* +0x00 cshash of the group name */
    nfsu2_u32 memberCount;          /* +0x04 number of members in the group */
    nfsu2_s8  arm;                  /* +0x08 signed armed flag, a plain bool */
    char      name[23];             /* +0x09 group name */
} nfsu2_registry_rec;
NFSU2_ASSERT(registry_rec, sizeof(nfsu2_registry_rec) == 0x20);

/* [static] per-tile collision section; pointers into the streamed buffer */
typedef struct nfsu2_coll_section {
    nfsu2_u32 listNext, listPrev;   /* +0x00 next link in the section list */
    nfsu2_ptr objects;              /* +0x08 pointer to the collision objects body */
    nfsu2_u32 objectCount;          /* +0x0C count of collision objects */
    nfsu2_ptr chunk34135;           /* +0x10 pointer to bin 0x34135, absent in all containers */
    nfsu2_u32 count34135;           /* +0x14 entry count for chunk34135 */
    nfsu2_ptr entryList;            /* +0x18 broadphase entries */
    nfsu2_u32 entryCount;           /* +0x1C count of broadphase entries */
    nfsu2_ptr cellTable;            /* +0x20 grid cell table, gridW*gridH entries */
    nfsu2_u32 cellCount;            /* +0x24 count of cell table entries */
    nfsu2_u32 unk28, unk2C;         /* +0x28 unknown, not written by the parser */
    nfsu2_u16 tileId;               /* +0x30 tile id from the section header */
    nfsu2_u8  parsed;               /* +0x32 parsed flag, written back into the buffer */
    nfsu2_u8  hdrByte3;             /* +0x33 byte copied from the section header, meaning unknown */
    nfsu2_u16 gridW, gridH;         /* +0x34 grid width in cells */
    float     gridOriginX;          /* +0x38 grid origin x; cells are 32.0 units */
    float     gridOriginY;          /* +0x3C grid origin y */
    float     tileMin[3];           /* +0x40 tile bounding box minimum, including z */
    nfsu2_u32 unk4C;                /* +0x4C unknown, not written by the parser */
    float     tileMax[3];           /* +0x50 tile bounding box maximum, including z */
    nfsu2_u32 unk5C;                /* +0x5C unknown, not written by the parser */
    nfsu2_u32 instanceListHead;     /* +0x60 head of instances built from this section */
    nfsu2_u32 instanceListTail;     /* +0x64 tail of the instance list (head's prev link) */
    nfsu2_u32 boundCarListHead;     /* +0x68 head of the list of cars bound to it */
} nfsu2_coll_section;
NFSU2_ASSERT(coll_section, sizeof(nfsu2_coll_section) == 0x6C);

/* [static] live collision instance, pool of 1024; built lazily per object */
typedef struct nfsu2_coll_instance {
    nfsu2_u32 listNext, listPrev;   /* +0x00 next link in the instance list */
    nfsu2_u8  refcount;             /* +0x08 reference count */
    nfsu2_u8  vertexCount;          /* +0x09 number of vertices, 3 or 4 */
    nfsu2_u8  flags;                /* +0x0A copy of the object's flags */
    nfsu2_u8  surface;              /* +0x0B copy of the object's surface */
    nfsu2_ptr object;               /* +0x0C back-pointer to the source object */
    nfsu2_u32 extra;                /* +0x10 extra allocation, 0 normally */
    float     aabb[4];              /* +0x14 bounding box */
    nfsu2_u32 unk24[3];             /* +0x24 unknown, never written by the fill routine */
    float     corner[4][4];         /* +0x30 four world corners, stride 0x10 */
    float     planeNormal[3];       /* +0x70 plane normal */
    float     planeD;               /* +0x7C plane distance: dot(normal, corner 0) */
} nfsu2_coll_instance;
NFSU2_ASSERT(coll_instance, sizeof(nfsu2_coll_instance) == 0x80);

/* [static] named barrier group, bin 0x34108: descriptor ids it hides/shows */
typedef struct nfsu2_group_rec {
    nfsu2_ptr next;                 /* +0x00 next record in the circular list */
    nfsu2_ptr prev;                 /* +0x04 previous record in the circular list */
    char      name[32];             /* +0x08 group name */
    nfsu2_u32 hash;                 /* +0x28 cshash of the name */
    nfsu2_u32 applied;              /* +0x2C 1 while the group is applied, 0 once removed */
    nfsu2_u32 count;                /* +0x30 count of entries in ids[] */
    nfsu2_u16 ids[1];               /* +0x34 descriptor ids, count entries */
} nfsu2_group_rec;
NFSU2_ASSERT(group_rec_hdr, sizeof(nfsu2_group_rec) == 0x38);

/* [static] road-graph link, bin 0x34122; link[0] is a prune sort key */
typedef struct nfsu2_graph_link {
    float     sortKey;              /* +0x00 float sort key used by the prune, not data */
    nfsu2_u16 pointIdxA;            /* +0x04 point index on route A */
    nfsu2_u16 pointIdxB;            /* +0x06 point index on route B */
    nfsu2_u16 routeA;               /* +0x08 route A id, 101..1219 */
    nfsu2_u16 nodeIndex;            /* +0x0A index of the node, i.e. route B's id */
    nfsu2_u32 typeFlags;            /* +0x0C types: working 0..7, file 8..15; bit 18 direction, bit 23 flip */
    nfsu2_s32 unk10;                /* +0x10 -1 on 3260 links, 0 on 29 */
    nfsu2_u32 unk14;                /* +0x14 0 on every shipped link */
    nfsu2_u16 forkRoad[2];          /* +0x18 the two roads of a fork an AI racer chooses between */
    nfsu2_u16 forkPoint[2];         /* +0x1C point index on forkRoad[i], or 0xFFFF */
} nfsu2_graph_link;
NFSU2_ASSERT(graph_link, sizeof(nfsu2_graph_link) == 0x20);
#define NFSU2_PATHS_DATA             0x0088F298u  /* [static] struct base, size 0x4A0 */
#define NFSU2_BARRIER_COUNT          0x0088F730u  /* [used] == PathsData+0x498 */
#define NFSU2_BARRIER_BASE           0x0088F734u  /* [used] == PathsData+0x49C */
#define NFSU2_TRACK_LENGTH           0x0088F2B0u  /* [used] float T, per track */
#define NFSU2_FN_BARRIER_TEST        0x005D2E60u  /* [static] reads barrier.solid */
#define NFSU2_FN_SEGMENT_TEST        0x005D4D50u  /* [static] barrier logic: segment test against a barrier */
#define NFSU2_FN_BARRIER_CLEAR       0x005D4FE0u  /* [observed] barrier logic: clears a barrier's solid state */
#define NFSU2_FN_BARRIER_APPLY       0x005D5010u  /* [observed] (PathsData, name, flag) */
#define NFSU2_DESC_BASE              0x00883DF0u  /* [used] zero-copy into the chunk */
#define NFSU2_DESC_COUNT             0x00883DF4u  /* [used] number of scenery descriptors (6431) */
#define NFSU2_SCENERY_SECTIONS       0x00883EC0u  /* [used] by desc->sectionIdx */
#define NFSU2_FN_DESC_ACCESSOR       0x005D6430u  /* [static] returns the scenery descriptor for an index */
#define NFSU2_FN_VISUAL_APPLY        0x005710A0u  /* [static] clear bit 0x10 per member */
#define NFSU2_FN_VISUAL_REMOVE       0x005710E0u  /* [static] visual layer: removes a group member's visual */
#define NFSU2_FN_DESC_NOTIFY         0x005DB0E0u  /* [static] push flags into the instance */
#define NFSU2_COLL_MANAGER           0x0088F768u  /* [used] collision manager object base */
#define NFSU2_COLL_SECTIONS          0x0088F770u  /* [used] manager+0x08, [0x208] */
#define NFSU2_REGISTRY_COUNT         0x0088FF90u  /* [used] == manager+0x828, 126 */
#define NFSU2_REGISTRY_BASE          0x0088FF94u  /* [used] == manager+0x82C */
#define NFSU2_FN_COLL_PARSE          0x005D8140u  /* [observed] parses collision data when a section loads */
#define NFSU2_FN_COLL_UNPARSE        0x005D8250u  /* [static] frees collision data when a section unloads */
#define NFSU2_FN_BROADPHASE          0x005E0D30u  /* [static] collision broadphase candidate search */
#define NFSU2_FN_GATHER              0x005E5890u  /* [static] gathers nearby collision objects for a query */
#define NFSU2_FN_REGISTER            0x005D80F0u  /* [observed] retains a record POINTER */
#define NFSU2_FN_INSTANCE_BUILD      0x005D7F10u  /* [static] builds a collision instance from a record */
#define NFSU2_FN_CORNERS             0x005D2CC0u  /* [static] computes collision box corner points */
#define NFSU2_FN_NARROWPHASE         0x005D3920u  /* [static] collision narrowphase test */
#define NFSU2_FN_ARM_INIT            0x005D8350u  /* [static] arm = (i == 0) for all 126 */
#define NFSU2_GATE_BROADPHASE        0x005E1027u  /* [static] obj[0]==0 -> accept */
#define NFSU2_GATE_GROUNDRAY         0x005E75C9u  /* [static] byte-identical */
#define NFSU2_GATHER_CAP             160          /* [static] silent; ctx+0x3C[160] */
#define NFSU2_GROUP_LIST_HEAD        0x0088F760u  /* [used] the list's own terminator */
#define NFSU2_GROUP_LIST_TAIL        0x0088F764u  /* [used] tail pointer of the barrier group list */
#define NFSU2_NAME_GATE_TABLE        0x00800E00u  /* [used] stride 8, 3 entries */
#define NFSU2_FN_GROUP_LOOKUP        0x005DB340u  /* [static] finds a barrier group by name */
#define NFSU2_FN_GROUP_APPLY         0x00571160u  /* [observed] both registry arm + visuals */
#define NFSU2_GRAPH_MANAGER          0x0088A320u  /* [used] AI/GPS graph object base */
#define NFSU2_GRAPH_NODES            0x0088A334u  /* [used] graph node pointer array, 2048 slots; only ever read */
#define NFSU2_LINK_BASE              0x00883DB0u  /* [used] AI/GPS graph link array base pointer */
#define NFSU2_LINK_COUNT_WORKING     0x00883DB4u  /* [used] post-prune, 3245 typical */
#define NFSU2_LINK_COUNT_PRISTINE    0x00883DB8u  /* [used] 3289, loaders only */
#define NFSU2_FN_GRAPH_BUILD         0x005E9E80u  /* [static] EXACTLY ONE CALLER */
#define NFSU2_FN_GRAPH_RESET         0x005D98C0u  /* [static] working = pristine */
#define NFSU2_FN_LINK_SORT           0x005E2BD0u  /* [static] void __cdecl(void) */
#define NFSU2_LINK_SORT_CAP          3992         /* [static] unbounded stack write above */
#define NFSU2_FN_GRAPH_ROAD_WALK     0x005E1CA0u  /* [static] closure walk from a link along the road; returns 1 when a solid barrier is met first */
#define NFSU2_FN_GRAPH_CARRY_BACK    0x005E15F0u  /* [static] kills links whose only continuation is dead; recursion cap 100 */
#define NFSU2_GRAPH_LOOKAHEAD        0x007A464Cu  /* [static] f32 200.0: how far the closure walk looks */
#define NFSU2_LINK_TYPE_DEAD         7            /* [static] link class nibble value of a closed link */
#define NFSU2_FN_GROUND_PROBE        0x005E72E0u  /* [static] ground height: float thiscall(CollQuery*, pos[3], *surf, n[3], *found); pos z is a ceiling */
#define NFSU2_FN_CAR_SIT_ON_GROUND   0x005F49F0u  /* [static] 4 wheel probes: z, pitch, roll */
#define NFSU2_FN_CAR_SEAT            0x005F5010u  /* [static] sit + push the matrix */
#define NFSU2_FN_CAR_PLACE_FULL      0x005F52C0u  /* [static] thiscall(Car*, pos[3], float speed, u16 heading) */
#define NFSU2_FN_CAR_PLACE           0x005FBD60u  /* [static] thiscall(Car*, pos[3], float speed, int heading16, char timerFlag) */
#define NFSU2_FN_CAR_PLACE_ON_ROAD   0x005FBED0u  /* [static] on a road-graph point */
#define NFSU2_FN_CAR_RESEAT_ON_TILE  0x005F6CD0u  /* [static] re-seats the car when the collision tile under it appears or goes */
#define NFSU2_FN_CAR_FORCED_RESET    0x006009A0u  /* [static] type-4 marker under the car, else road point, else the 4-position ring */
#define NFSU2_FN_ZONE_HANDLER        0x005FBE00u  /* [static] (car, marker): type 3 relocates to the marker, any other type asks for a reset */
#define NFSU2_RELOCATE_SPEED         0x008021CCu  /* [static] f32 8.0: the type-3 relocate speed and the forced-reset speed cap */
#define NFSU2_FN_START_GRID_LOAD     0x005EB5D0u  /* [static] cdecl(n, grid[]): reads the n starting-position records and probes their ground */
#define NFSU2_FN_RACERS_PLACE        0x006065B0u  /* [static] places each racer on its start-grid slot */
#define NFSU2_FN_NIS_LINE_ANCHOR     0x0042FC60u  /* [static] Nis_GetLineAnchor: start/finish line record, heading + 0x4000 */
#define NFSU2_FN_NIS_KEY_ANCHOR      0x00431930u  /* [static] TrackPos record by hash: the override key, else the NIS enter/exit hash; heading - 0x4000 */
#define NFSU2_FN_NIS_SCENE_ANCHOR    0x00437270u  /* [static] selects the category-4 scene and hands its anchor x,y to 0x005D5FD0 */
#define NFSU2_FN_INTRO_NIS_ARM       0x004305D0u  /* [static] arms the opening scene: [0x00827EE8] = 1 */
#define NFSU2_FN_NIS_SELECT_SCENE    0x00436840u  /* [static] picks a scene by category 0..4; case 4 can return the intro hash */
#define NFSU2_INTRO_NIS_HASH         0x00865598u  /* [static] cshash("CareerNis1") 0x346D604C, stored at static init */
#define NFSU2_FN_ICE_KEY_SPACE       0x00448F50u  /* [static] camera key to world: space 1 = world, 3 = scene matrix, 0/2 = car-relative */
#define NFSU2_FN_NIS_SCENE_START     0x0043B000u  /* [static] scene start: descriptor +0x18 picks the anchor, matrices to inst +0x60/+0xA0/+0xE0 */
#define NFSU2_FN_NIS_SCENE_MATRICES  0x00431990u  /* [static] builds the three scene matrices from the anchor arguments */
#define NFSU2_BIN_ICE_PACK_CLASS1    0x8003B200u  /* [static] ICE camera container, class 1 */
#define NFSU2_BIN_ICE_PACK_CLASS0    0x8003B201u  /* [static] ICE camera container, class 0 (the in-game mode packs) */
#define NFSU2_BIN_ICE_PACK_CLASS2    0x8003B202u  /* [static] ICE camera container, class 2 (InGameCommon) */
#define NFSU2_BIN_ICE_GROUP          0x0003B210u  /* [static] one camera group: u32 scene hash, u32 track count, tracks */
#define NFSU2_FN_ICE_LOAD_GROUPS     0x0044A6C0u  /* [static] loads one ICE container: registers each group, links its tracks */
#define NFSU2_FN_ICE_REGISTER_GROUP  0x0044A620u  /* [static] registers a scene hash in a class (256 / 3000 / 100 slots) */
#define NFSU2_FN_ICE_KEY_VECTOR      0x00447A30u  /* [static] a key's vector i (eye A, eye B, look A, look B) as x, y, z */
#define NFSU2_ICE_NEGATE_Y           0x00828649u  /* [static] u8: non-zero negates the y of every camera key vector */
#define NFSU2_ICE_SPACE_CAR          0            /* [static] camera key space: the car matrix */
#define NFSU2_ICE_SPACE_WORLD        1            /* [static] camera key space: world */
#define NFSU2_ICE_SPACE_CAR_POS      2            /* [static] camera key space: the car position, no rotation */
#define NFSU2_ICE_SPACE_SCENE        3            /* [static] camera key space: the NIS scene anchor matrix */

/* [static] ICE camera track head (0x20), then keyCount x nfsu2_ice_key */
typedef struct nfsu2_ice_track_hdr {
    nfsu2_u32 next, prev;           /* +0x00 runtime links; stale on disk */
    nfsu2_u32 group;                /* +0x08 runtime: the registered group */
    float     unk0C;                /* +0x0C 1.0 in the mode packs, 2.0 / 3.0 in InGameCommon */
    nfsu2_s8  keyCount;             /* +0x10 key count, read as s8 */
    nfsu2_u8  pad11;                /* +0x11 0 */
    char      name[0x0E];           /* +0x12 "Track <n>" */
} nfsu2_ice_track_hdr;
NFSU2_ASSERT(ice_track_hdr, sizeof(nfsu2_ice_track_hdr) == 0x20);

/* [static] ICE camera key (0x88) */
typedef struct nfsu2_ice_key {
    nfsu2_u8  flags;                /* +0x00 0x12 / 0x13 shipped */
    nfsu2_u8  unk01[3];             /* +0x01 */
    nfsu2_u8  eyeSpace;             /* +0x04 NFSU2_ICE_SPACE_* of the eye */
    nfsu2_u8  lookSpace;            /* +0x05 NFSU2_ICE_SPACE_* of the look-at point */
    nfsu2_u8  unk06[2];             /* +0x06 */
    nfsu2_u32 unk08;                /* +0x08 */
    float     time;                 /* +0x0C key time */
    float     unk10[2];             /* +0x10 */
    float     vec[4][3];            /* +0x18 x, y, z of eye A, eye B, look A, look B */
    float     fov[2];               /* +0x48 field of view A, B */
    nfsu2_u8  unk50[0x38];          /* +0x50 */
} nfsu2_ice_key;
NFSU2_ASSERT(ice_key, sizeof(nfsu2_ice_key) == 0x88);
#define NFSU2_FN_ADD_RANDOM_ENCOUNTER_CARS 0x0053F000u /* [static] adds the roaming rival racers: cdecl(count), takes no position */
#define NFSU2_FN_RIVAL_ROAM_STATE    0x0042EDF0u  /* [static] roaming-rival state machine; state 3 runs the placer */
#define NFSU2_FN_RIVAL_PLACER        0x0042A5E0u  /* [static] parks one rival per pass ahead of the player; no barrier, region or stage test */
#define NFSU2_FN_ROAD_POINT_AHEAD    0x00415130u  /* [static] road point a distance ahead along links; dead (type 7) links not followed */
#define NFSU2_RIVAL_PLACE_PERIOD     0x00783D38u  /* [static] f32 5.0 s */
#define NFSU2_RIVAL_PLACE_DIST       0x00783D08u  /* [static] f32[3] 250.0, 50.0, 500.0 */
#define NFSU2_FN_AI_PATH_EXTEND      0x0041EC20u  /* [static] offers each link to the goal object's vtable +0x44 */
#define NFSU2_FN_EMITTER_LOAD        0x00491C70u  /* [static] chunk loader for emitter records 0x35020 and definitions 0x35021 */
#define NFSU2_FN_EMITTER_UNLOAD      0x00491D50u  /* [static] the unload twin of the emitter chunk loader */
#define NFSU2_FN_EMITTER_DEF_BY_HASH 0x0048BC00u  /* [static] links an emitter record to its definition by hash */
#define NFSU2_EMITTER_DEF_LIST       0x00830D08u  /* [static] emitter definition list head */
#define NFSU2_FN_WORLD_ANIM_MESSAGE  0x00438CA0u  /* [static] world-anim message delivery; door control goes to instances keyed by marker hash */
#define NFSU2_FN_ADD_TRAFFIC_CARS    0x004FE9F0u  /* [static] adds race traffic: count = s8 [track+0xEC+level*2+dir], capped at 16 */
#define NFSU2_RACE_CATCHUP           0x0089E7F8u  /* [static] catch-up switch, RaceParameters+0x58; 1 in career */
#define NFSU2_FN_BARRIER_REBUILD     0x00578060u  /* [observed] logic + visual, and ARMS the registry record */
#define NFSU2_SITE_REBUILD_TRACK     0x0057A689u  /* [static] caller 1: track load */
#define NFSU2_SITE_REBUILD_CAREER    0x005782C0u  /* [static] caller 2: stage transition */
#define NFSU2_SITE_SOLID_READ_RACE   0x0057A6E2u  /* [static] 2nd solid reader, RACE only */
#define NFSU2_SITE_GRAPH_BUILD       0x0057A72Bu  /* [static] the only call to 0x5E9E80 */
#define NFSU2_FN_BARRIERS_TO_GRAPH   0x005D9710u  /* [static] the ONLY reader */
#define NFSU2_FN_NODEFLAG_RESET      0x005D9650u  /* [static] (this, enable) */
#define NFSU2_FN_CLEAR_LINKFLAG      0x005D95F0u  /* [static] clears node flag bit 8 (has-link) */
#define NFSU2_FN_MARK_LINKED_NODES   0x005DE5C0u  /* [static] sets node flag bit 8 on nodes that have links */
#define NFSU2_FN_DISABLE_ORPHANS     0x005DE8D0u  /* [static] clears enable bit 6 on nodes left without links */
#define NFSU2_FN_PRUNE_INCREMENTAL   0x005D8860u  /* [static] incremental link prune; stamps the pruned links */
#define NFSU2_FN_PRUNE_RADIUS        0x005E27D0u  /* [static] pass 1, distance */
#define NFSU2_FN_PROP_A              0x005E23D0u  /* [static] bool(), converge */
#define NFSU2_FN_PROP_B              0x005E1E80u  /* [static] bool(), converge */
#define NFSU2_FN_PROP_C              0x005E2130u  /* [static] bool(), converge */
#define NFSU2_FN_PROP_FINISH         0x005E2750u  /* [static] once, after A/B/C */
#define NFSU2_N_GRAPH_NODE_SLOTS     2048         /* [observed] extent; 1403 live */
#define NFSU2_N_PROP_NODE_SLOTS      0x5DC        /* [static] 1500: the barrier propagation loop ONLY */
#define NFSU2_O_NODE_FLAGS           0x70         /* [static] graph node flags word offset */
#define NFSU2_NODEF_ENABLED          0x040u       /* [static] node flag: node is enabled */
#define NFSU2_NODEF_HASLINK          0x100u       /* [static] node flag: node has a link */
#define NFSU2_NODEF_BARRIERED        0x1000u      /* [static] node flag: node is cut off by a solid barrier */
#define NFSU2_NODEFLAG_KEEPMASK      0xFFFFF53Fu  /* [static] what 0x5D9650 preserves */
#define NFSU2_PROP_GATE              0x0088F2BEu  /* [used] picks which loop */
#define NFSU2_CALLSITE_BARRIER_PASS  0x005E9F7Bu  /* [static] 5-byte E8, the snapshot detour point */

/* =====================================================================
 * PART 2 - CAREER
 * ===================================================================== */

/* [static] what makes a race appear: a trigger kind and the trigger's hash */
typedef struct nfsu2_race_trigger {
    nfsu2_u8  triggerKind;          /* +0x00 what triggerHash names; 4 = a shop hash */
    nfsu2_u8  pad01[3];             /* alignment padding, always 0 */
    nfsu2_u32 triggerHash;          /* +0x04 the trigger's hash */
} nfsu2_race_trigger;
NFSU2_ASSERT(race_trigger, sizeof(nfsu2_race_trigger) == 8);

/* [used] career event record, bin 0x34A11; 224 rows of 0x88 */
typedef struct nfsu2_career_race {
    nfsu2_u16 nameStrOffs;          /* +0x00 career string pool offset of the race name */
    nfsu2_u16 preRaceMovieStrOffs;  /* +0x02 pool offset of the pre-race movie; 0 = none */
    nfsu2_u16 postRaceMovieStrOffs; /* +0x04 pool offset of the post-race movie, often 0 */
    nfsu2_u16 eventStrOffs;         /* +0x06 pool offset of an "EV_nn" string */
    nfsu2_u32 hash;                 /* +0x08 the race id; other tables join on it */
    nfsu2_u8  unlockCondType;       /* +0x0C kind of unlock condition, 0..4 */
    nfsu2_u8  isSuvRace;            /* +0x0D 1 = SUV race */
    nfsu2_u8  unk0E;                /* +0x0E 0 on every shipped record, no reader found */
    nfsu2_u8  raceType;             /* +0x0F 0 circuit, 1 sprint, 2 streetX, 3 URL, 4 drag, 5 drift */
    nfsu2_u32 unlockCondValue;      /* +0x10 unlock condition value, meaning set by type */
    nfsu2_u32 unk14;                /* +0x14 100 on 222 rows, 0 on the DDay pair */
    nfsu2_u8  routes[0x10];         /* +0x18 course: four entries starting with a route id */
    nfsu2_u32 markerHash;           /* +0x28 hash of the race-start marker it sits on */
    nfsu2_u32 unk2C;                /* +0x2C 0 on 223 of 224 records */
    nfsu2_s32 bankToWinFromRace;    /* +0x30 prize money; -1 = no money */
    nfsu2_u8  raceRewardType;       /* +0x34 reward type; 1 = pay the sponsor's race bank instead */
    nfsu2_u8  numTriggers;          /* +0x35 entries used in triggers[] */
    nfsu2_s8  trafficLevel;         /* +0x36 traffic level, copied to a race global */
    nfsu2_s8  stageIndex;           /* +0x37 the career stage that offers this race */
    nfsu2_race_trigger triggers[8]; /* +0x38 trigger list, live only when numTriggers > 0 */
    nfsu2_u8  oppSlot4Tail[4];      /* +0x78 tail bytes of opponent slot 4 (skill levels) */
    nfsu2_s8  numOpponents;         /* +0x7C count of opponent slots, read signed */
    nfsu2_s8  dragAiScaleIdx;       /* +0x7D drag AI scale index, copied to a race global */
    nfsu2_u8  numRoutes;            /* +0x7E entries used in routes[] */
    nfsu2_u8  isHidden;             /* +0x7F 1 = hidden race, no map icon */
    nfsu2_u8  unk80[8];             /* +0x80 0 on 223 of 224 records, no reader found */
} nfsu2_career_race;
NFSU2_ASSERT(career_race, sizeof(nfsu2_career_race) == 0x88);

/* [used] career shop record, bin 0x34A12; 24 rows of 0xA0 */
typedef struct nfsu2_career_shop {
    char      name[0x20];           /* +0x00 shop name */
    char      movieName[0x18];      /* +0x20 movie played on first visit; empty = none */
    nfsu2_u32 hash;                 /* +0x38 cihash of the name */
    nfsu2_u32 markerHash;           /* +0x3C hash of the shop's map marker */
    char      platformBinName[0x10]; /* +0x40 FRONTEND/PLATFORMS/<this> interior bin name */
    nfsu2_u8  shopType;             /* +0x50 shop type enum, one value per shop row */
    nfsu2_u8  isHiddenShop;         /* +0x51 1 = hidden until its log entry shows it */
    nfsu2_u8  unk52[0x22];          /* +0x52 0 on all 24 rows, unread */
    nfsu2_u32 condValue;            /* +0x74 map visibility condition value: race hash or number */
    nfsu2_u8  unk78[0x24];          /* +0x78 0 on 15 of 24 rows, unread */
    nfsu2_u8  condType;             /* +0x9C map visibility condition type */
    nfsu2_s8  stageIndex;           /* +0x9D first stage at which the shop shows */
    nfsu2_u8  pad9E[2];             /* tail alignment padding, always 0 */
} nfsu2_career_shop;
NFSU2_ASSERT(career_shop, sizeof(nfsu2_career_shop) == 0xA0);

/* [used] showcase record, bin 0x34A16: 30 photo/DVD rows of 0x40 */
typedef struct nfsu2_showcase_record {
    char      name[0x20];           /* +0x00 inline record name, not a pool offset */
    nfsu2_u32 hash;                 /* +0x20 id the progression log keys on */
    nfsu2_u8  outletId;             /* +0x24 outlet 1..4 passed to the done handler */
    nfsu2_s8  stageIndex;           /* +0x25 stage the showcase belongs to */
    nfsu2_s16 cashReward;           /* +0x26 flat cash part of the reward */
    nfsu2_u32 bitKeyHash;           /* +0x28 distinct per row, looked up in a bitmask table */
    nfsu2_u32 markerHash;           /* +0x2C joins to the marker's hash at +0x30 */
    nfsu2_u32 unk30;                /* +0x30 0 on all 30 rows, no reader found */
    nfsu2_u8  kind;                 /* +0x34 3 = magazine photo, 4 = DVD */
    nfsu2_u8  required;             /* +0x35 1 = must be finished for its stage to complete */
    nfsu2_u8  pad36[2];             /* alignment padding, always 0 */
    nfsu2_u32 condHash;             /* +0x38 hash that kind is matched against */
    float     visualRatingMin;      /* +0x3C visual rating needed to offer the row */
} nfsu2_showcase_record;
NFSU2_ASSERT(showcase_record, sizeof(nfsu2_showcase_record) == 0x40);

/* [used] showcase offer, bin 0x34A1B: when each showcase is offered */
typedef struct nfsu2_showcase_offer {
    nfsu2_u16 nameStrOffs;          /* +0x00 career string pool offset of the offer name */
    nfsu2_u16 markerNameStrOffs;    /* +0x02 pool offset of the marker name */
    nfsu2_s16 stageIndex;           /* +0x04 stage the offer belongs to */
    nfsu2_u8  condKind;             /* +0x06 which counter gates the offer, 0..3 */
    nfsu2_s8  threshold;            /* +0x07 counter value the gate compares against */
    nfsu2_u32 markerHash;           /* +0x08 hash of the marker (the spot) */
    nfsu2_u32 grantsHash;           /* +0x0C showcase hash or shop hash it leads to */
    nfsu2_s32 expirySeconds;        /* +0x10 offer countdown in seconds, 45..200 */
    nfsu2_u8  rewardKind;           /* +0x14 1 visual part, 2 performance parts, 4 showcase */
    nfsu2_u8  rewardPartIds[3];     /* +0x15 up to three part ids, 0xFF = empty */
} nfsu2_showcase_offer;
NFSU2_ASSERT(showcase_offer, sizeof(nfsu2_showcase_offer) == 0x18);

/* [used] sponsor record, bin 0x34A19; 0x10 bytes */
typedef struct nfsu2_career_sponsor {
    nfsu2_u16 nameStrOffs;          /* +0x00 pool offset of the SPONSOR_%s language key */
    nfsu2_u16 bankPerSponsorRace;   /* +0x02 money paid per sponsor race */
    nfsu2_u8  offersRaceType[4];    /* +0x04 race types this sponsor offers */
    nfsu2_u32 hash;                 /* +0x08 sponsor hash */
    nfsu2_u16 signingBonus;         /* +0x0C cash added on signing */
    nfsu2_u16 requiredAvgReputation; /* +0x0E average reputation needed from the previous stage */
} nfsu2_career_sponsor;
NFSU2_ASSERT(career_sponsor, sizeof(nfsu2_career_sponsor) == 0x10);

/* [observed] car unlock row: the race that unlocks a car, per region */
typedef struct nfsu2_car_unlock {
    nfsu2_u32 carNameHash;          /* +0x00 cshash of the car type key */
    nfsu2_u32 raceIfRegionUS;       /* +0x04 hash of the race that unlocks it in the US */
    nfsu2_u32 raceIfRegionNotUS;    /* +0x08 hash of the race that unlocks it elsewhere */
} nfsu2_car_unlock;
NFSU2_ASSERT(car_unlock, sizeof(nfsu2_car_unlock) == 0x0C);

/* [observed] money pickup config: amount, availability condition and id */
typedef struct nfsu2_money_marker_cfg {
    nfsu2_u16 amount;               /* +0x00 money the marker pays */
    nfsu2_u8  availabilityCondition; /* +0x02 1 = value is a stage, 2 = a hash to collect */
    nfsu2_u8  moneyMarkerId;        /* +0x03 unique id indexing the save's collected set */
    nfsu2_u32 conditionValue;       /* +0x04 value interpreted by availabilityCondition */
    nfsu2_u32 hash;                 /* +0x08 joins to Marker.hash */
} nfsu2_money_marker_cfg;
NFSU2_ASSERT(money_marker_cfg, sizeof(nfsu2_money_marker_cfg) == 0x0C);

/* [used] career stage record, 0x104 bytes; 8 inline in the career */
typedef struct nfsu2_career_stage {
    nfsu2_u32 regularWins[0x23];    /* +0x00 hashes of distinct regular races won here (35) */
    nfsu2_u32 sponsorWins[4];       /* +0x8C hashes of sponsor races won here (4) */
    nfsu2_u32 urlWins[10];          /* +0x9C hashes of URL races won here (10) */
    nfsu2_u32 showcases[6];         /* +0xC4 showcase hashes finished here (6 slots) */
    nfsu2_s32 outrunsWon;           /* +0xDC count of outruns won, not raced */
    float     totalReputation;      /* +0xE0 total reputation earned */
    nfsu2_s32 racesFinished;        /* +0xE4 races finished; average rep = total / this */
    nfsu2_ptr signedSponsor;        /* +0xE8 pointer to the sponsor signed this stage */
    nfsu2_u32 unkEC;                /* +0xEC unused, zero in every dump */
    nfsu2_u32 unkF0;                /* +0xF0 unused, zero in every dump */
    nfsu2_u32 unkF4;                /* +0xF4 unused, zero in every dump */
    nfsu2_u32 unkF8;                /* +0xF8 unused, zero in every dump */
    nfsu2_u8  stageFinished;        /* +0xFC 1 = the stage is finished */
    nfsu2_u8  padFD[3];             /* alignment padding, always 0 */
    nfsu2_ptr settings;             /* +0x100 pointer to this stage's stage settings record */
} nfsu2_career_stage;
NFSU2_ASSERT(career_stage, sizeof(nfsu2_career_stage) == 0x104);

/* [used] progression log entry, {hash, finished}; 384 slots */
typedef struct nfsu2_log_entry {
    nfsu2_u32 hash;                 /* +0x00 hash of the race, shop or showcase */
    nfsu2_u8  shopVisible;          /* +0x04 1 reveals a hidden shop on the map */
    nfsu2_u8  unk05;                /* +0x05 */
    nfsu2_u8  finished;             /* +0x06 state: 1 finished, 4 lost, 5 shop entered */
    nfsu2_u8  unk07;                /* +0x07 */
} nfsu2_log_entry;
NFSU2_ASSERT(log_entry, sizeof(nfsu2_log_entry) == 8);
#define NFSU2_CAREER_RACES           0x008383E0u  /* [used] pointer to the career race table */
#define NFSU2_CAREER_RACE_COUNT      0x008383E4u  /* [used] numCareerRaces, 224 */
#define NFSU2_CAREER_RACE_STRIDE     0x88         /* [used] career race record size, 0x88 bytes */
#define NFSU2_CAREER_SHOPS           0x008383F0u  /* [used] pointer to the career shop table */
#define NFSU2_CAREER_SHOP_COUNT      0x008383F4u  /* [used] numCareerShops, 24 */
#define NFSU2_CAREER_SHOP_STRIDE     0xA0         /* [static] career shop record size, 0xA0 bytes */
#define NFSU2_BINSEC_CAREER_RACES    0x00034A11u  /* [static] bin section id of the career race table */
#define NFSU2_BINSEC_CAREER_SHOPS    0x00034A12u  /* [static] bin section id of the career shop table */
#define NFSU2_BINSEC_PART_BRANDS     0x00034A14u  /* [static] bin section id of the part brand table (0x44 rows) */
#define NFSU2_BINSEC_PART_DATA       0x00034A15u  /* [static] bin section id of the part group table (0x17C rows) */
#define NFSU2_BINSEC_SHOWCASE_OFFERS 0x00034A1Bu  /* [static] bin section id of the showcase offer table (0x18) */
#define NFSU2_BINSEC_UPGRADE_UNLOCK  0x00034A1Cu  /* [static] bin section id of the upgrade unlock table (0x28) */
#define NFSU2_BINSEC_STRING_POOL     0x00034A1Du  /* [static] bin section id of the career string pool */
#define NFSU2_BINSEC_CAR_UNLOCKS     0x00034A1Fu  /* [static] bin section id of the car unlock entries (0x0C) */
#define NFSU2_BINSEC_SHOWCASE_RECORDS 0x00034A16u /* [observed] bin section id of the showcase record table (0x40 rows) */
#define NFSU2_BINSEC_STAGE_SETTINGS  0x00034A18u  /* [observed] bin section id of the stage settings table (0x50 rows) */
#define NFSU2_BINSEC_SPONSORS        0x00034A19u  /* [observed] bin section id of the sponsor table (0x10 rows) */
#define NFSU2_BINSEC_CAREER_CONTAINER 0x80034A10u /* [observed] container of 0x34A11..0x34A1F; only the first copy is bound */
#define NFSU2_CAREER_TABLES_BOUND    0x008641F4u  /* [static] once-flag: set when the career tables are bound, never cleared */
#define NFSU2_STAGE_SETTINGS_COUNT   0x00838418u  /* [static] stage settings row count, size / 0x50 */
#define NFSU2_STAGE_SETTINGS_TABLE   0x0083841Cu  /* [static] stage settings rows, a pointer into bin 0x34A18 */
#define NFSU2_FN_STORE_STAGE_SETTINGS 0x00512A70u /* [static] binds 0x34A18; rewrites sponsors[5] hash -> pointer in place */
#define NFSU2_FN_FIND_SPONSOR_BY_HASH 0x00512990u /* [static] sponsor name hash -> sponsor row */
#define NFSU2_SHOWCASE_RECORD_COUNT  0x00838408u  /* [used] number of showcase records (stride 0x40) */
#define NFSU2_SHOWCASE_RECORDS       0x0083840Cu  /* [used] bin34A16, stride 0x40 */
#define NFSU2_SPONSOR_COUNT          0x00838410u  /* [used] numCareerSponsors */
#define NFSU2_SPONSORS               0x00838414u  /* [used] careerSponsors */
#define NFSU2_STRING_POOL            0x00838428u  /* [used] careerStringPool */
#define NFSU2_UPGRADE_UNLOCKS        0x0083845Cu  /* [used] 86 rows, stride 0x28 */
#define NFSU2_UPGRADE_UNLOCK_COUNT   0x00838460u  /* [used] number of upgrade unlock rows (86) */
#define NFSU2_UPGRADE_STRIDE         0x28         /* [used] upgrade unlock row size, 0x28 bytes */
#define NFSU2_O_UPGRADE_SLOT1        0x04         /* [static] row offset of the level 1 slot (12 bytes each) */
#define NFSU2_O_UPGRADE_SLOT2        0x10         /* [static] row offset of the level 2 slot */
#define NFSU2_O_UPGRADE_SLOT3        0x1C         /* [static] row offset of the level 3 slot */
#define NFSU2_O_UPGSLOT_VISUALPTS    0x00         /* [static] s16 rating points */
#define NFSU2_O_UPGSLOT_PRICE        0x02         /* [static] s16, -1 = none */
#define NFSU2_O_UPGSLOT_TAG          0x04         /* [static] (level<<8)|type */
#define NFSU2_O_UPGSLOT_VALUE        0x08         /* [static] slot field: u32 condition value */
#define NFSU2_FN_UPGRADE_AVAILABLE   0x00515360u  /* [used] eax=id, edi=level, -> bool in al. NOT cdecl */
#define NFSU2_FN_PART_AVAILABLE      0x0052A090u  /* [used] perf list filter, 1 call site */
#define NFSU2_FN_UPGRADE_AVAIL_UI    0x0052A1A0u  /* [static] cosmetic grey flag, 6 call sites */
#define NFSU2_FN_GAME_MODE_MASK      0x0050F0D0u  /* [static] returns the game-mode mask passed to the part availability tests */
#define NFSU2_FN_BUILD_PERF_LIST     0x00562790u  /* [static] the runtime list builder, 129 instrs */
#define NFSU2_FN_UPGRADE_SLOT        0x00501750u  /* [static] (row,level)->slot */
#define NFSU2_FN_UPGRADE_VISUALPTS   0x00501860u  /* [static] (id,level) -> s16 visual rating points, not price */
#define NFSU2_FN_GET_PART_COST       0x00514280u  /* [static] Career::GetPartCost 21 callers; THE price path. Reads slot +0x02 */
#define NFSU2_FN_RACE_PRE_MOVIE      0x004FFDD0u  /* [observed] CareerRace +0x02 movie string, "" = none */
#define NFSU2_FN_FIND_SHOP_BY_HASH   0x004FFE20u  /* [static] FindCareerShopByHash; table [0x8383F0], count [0x8383F4], stride 0xA0 */
#define NFSU2_FN_COUNT_SPONSOR_WINS  0x005005A0u  /* [static] CareerStage:: CountNumField8CSet; counts sponsorWins */
#define NFSU2_FN_COUNT_URL_WINS      0x00500520u  /* [static] CountNumField9CSet: counts urlWins */
#define NFSU2_FN_COUNT_REGULAR_WINS  0x005004D0u  /* [static] CountNumField0Set: counts regularWins */
#define NFSU2_O_STAGESET_HIDDEN_CAP  0x41         /* [observed] stage setting: max hidden races offered; -1 = uncapped */
#define NFSU2_FN_COUNT_HIDDEN_OFFERED 0x00500880u /* [static] the counter pass D compares against the cap */
#define NFSU2_PART_DATA              0x008383F8u  /* [used] bin34A15, 30 groups */
#define NFSU2_PART_DATA_COUNT        0x008383FCu  /* [used] number of part groups in the part data table (30) */
#define NFSU2_PART_DATA_STRIDE       0x17C        /* [static] part group record size, 0x17C bytes */
#define NFSU2_PART_DATA_SUB          0x5C         /* [static] part sub-record size, 0x5C bytes */
#define NFSU2_PART_DATA_SUBS         4            /* [used] max sub-records per part group (4) */
#define NFSU2_FN_FIND_BIN34A15_BY_PART 0x005000A0u /* [static] purchase index -> part group */
#define NFSU2_FN_PERF_CAT_TO_UPGRADE 0x005021C0u  /* [used] cat 0..9 -> 1..10 */

/* [used] performance part record (bin34A15_C), 0x5C bytes */
typedef struct nfsu2_part_record {
    nfsu2_u32 catalogueIndex;       /* +0x00 the purchase id 0..67 */
    nfsu2_u32 nameHash;             /* +0x04 language hash of the name */
    nfsu2_u32 price;                /* +0x08 shop price */
    nfsu2_u32 brandCount;           /* +0x0C non-zero: brand picker */
    nfsu2_u32 brands[8];            /* +0x10 brand name hashes, -1 pad */
    float     contributes[4];       /* +0x30 per axis, -1.0 = none */
    nfsu2_s32 conflicts[5];         /* +0x40 parts this one uninstalls, -1 terminated */
    nfsu2_s32 prereqs[2];           /* +0x54 parts that must be installed first, -1 terminated */
} nfsu2_part_record;
NFSU2_ASSERT(part_record, sizeof(nfsu2_part_record) == 0x5C);

/* [used] performance part group (bin34A15): one category and level */
typedef struct nfsu2_part_group {
    nfsu2_u32 category;             /* +0x00 0..9 */
    nfsu2_u32 level;                /* +0x04 1..3 */
    nfsu2_u32 memberCount;          /* +0x08 1..4 of members[] used */
    nfsu2_part_record members[4];   /* +0x0C the part records, memberCount used */
} nfsu2_part_group;
NFSU2_ASSERT(part_group, sizeof(nfsu2_part_group) == 0x17C);
#define NFSU2_SLOT_TO_UPGRADE        0x00837D30u  /* [used] car slot id -> upgrade gate id; u32[170] in BSS */
#define NFSU2_FN_INIT_SLOT_UPGRADE   0x00501920u  /* [used] fills the above */
#define NFSU2_FN_GET_UPGRADE_ID_FOR_PART 0x00501D70u /* [static] (slot, part) -> upgrade id */
#define NFSU2_PART_BRANDS            0x00838400u  /* [used] bin34A14, 35 rows */
#define NFSU2_PART_BRAND_COUNT       0x00838404u  /* [used] 35, stride 0x44 */
#define NFSU2_FN_FIND_PART_BRAND     0x004FFF40u  /* [static] part brand row by hash (+0x40), or 0 */

/* [static] part brand, bin 0x34A14 (0x44) */
typedef struct nfsu2_part_brand {
    char      name[0x40];           /* +0x00 NUL-terminated name; the rest of the field is stale */
    nfsu2_u32 hash;                 /* +0x40 cshash(name) */
} nfsu2_part_brand;
NFSU2_ASSERT(part_brand, sizeof(nfsu2_part_brand) == 0x44);
#define NFSU2_FN_PERF_SHOP_BRAND_ICON 0x0053B960u /* [static] perf shop brand icon; a missing texture gets NFSU2_TEX_DECAL_FALLBACK */
#define NFSU2_FN_SPONSOR_SELECT      0x00495D30u  /* [static] sponsor select screen; icon = cshash("DECAL_ICON_<name>") */
#define NFSU2_TEX_DECAL_FALLBACK     0x74CE8C0Bu  /* [static] texture used when a DECAL_ICON_ texture is missing */
#define NFSU2_SHOWCASE_OFFERS        0x00838424u  /* [used] showcase offer table: 28 rows, stride 0x18 */
#define NFSU2_SHOWCASE_OFFER_COUNT   0x00838420u  /* [used] number of showcase offers (28) */
#define NFSU2_CAR_UNLOCKS            0x00838438u  /* [used] carUnlockEntries */
#define NFSU2_CAR_UNLOCK_COUNT       0x0083843Cu  /* [used] numCarUnlockEntries */
#define NFSU2_SHOW_ALL_HIDDEN_SHOPS  0x00838441u  /* [observed] tested AFTER the stage-0 clause, so it does NOT override it */
#define NFSU2_UNLOCK_ALL_THINGS      0x00838464u  /* [used] ignores unlock+region */
#define NFSU2_FN_BUY_PART            0x00521B00u  /* [used] price+cash+install */
#define NFSU2_FN_SET_PERF_PART_OWNED 0x00503E10u  /* [used] sets the owned bit and files the part token; not an install */
#define NFSU2_FN_GET_CAREER_CAR      0x00503680u  /* [static] finds a career car by its car slot hash */
#define NFSU2_PART_PRICE_TABLE       0x00837B90u  /* [used] bin34A15_C; +0x08 price */
#define NFSU2_CAR_RATING_STRUCT      0x008638C0u  /* [used] working structure for the current car's star rating */
#define NFSU2_CAR_RATING             0x008638E0u  /* [used] COMMITTED (also F8) */
#define NFSU2_CAR_RATING_PREVIEW     0x008638E4u  /* [used] on-screen (also FC) */
#define NFSU2_O_CARECAR_VISUAL       0x24         /* [used] installed visual part per slot; u32[170] */
#define NFSU2_N_CAR_SLOT_IDS_ARR     170          /* [used] number of car slot ids (170) */
#define NFSU2_O_CARECAR_CARNAME      0x20         /* [used] u32 carNameHash */
#define NFSU2_O_CARECAR_TUNEDCAR18   0x18         /* [used] nested TunedCar18 */
#define NFSU2_O_CARECAR_DYNO         0x360        /* [static] TunedCar360[5], 0x29 */
#define NFSU2_O_CARECAR_ISLOCKED     0x7F4        /* [used] career car u8: 1 = car is locked */
#define NFSU2_O_CARECAR_HASBOUGHT    0x7F5        /* [used] career car u8: 1 = the slot holds a car */
#define NFSU2_N_CAREER_CAR_SLOTS     5            /* [used] career car slots, always 5 */
#define NFSU2_FN_CARPARTS_LOCATE     0x00503B10u  /* [observed] (slot,part,*bit) -> u32*, ecx = CC434* */
#define NFSU2_FN_CARPARTS_ISOWNED    0x00503DB0u  /* [observed] (cat,car)->bool */
#define NFSU2_FN_CARPARTS_INIT       0x00503E70u  /* [static] zeroes every sub-array of the parts block */
#define NFSU2_CATEGORY_MIN           7            /* [observed] 0x00503B5F bound */
#define NFSU2_CATEGORY_MAX           162          /* [observed] highest valid part category id (162) */
#define NFSU2_O_CARPARTS_COSMETIC_OWNED 0x000     /* [static] field_0 / u32[87], 348 bytes: cosmetic ownership */
#define NFSU2_N_CARPARTS_COSMETIC_OWNED 87        /* [used] cosmetic owned array length, 87 dwords */
#define NFSU2_O_CARPARTS_OWNED       0x15C        /* [observed] owned-parts bitmask, 16 bytes */
#define NFSU2_N_CARPARTS_OWNED_BITS  128          /* [used] owned-parts mask size in bits (128) */
#define NFSU2_O_CARPARTS_UNK16C      0x16C        /* [static] u32[64], 256 bytes */
#define NFSU2_O_CARPARTS_PURCHASES   0x2AC        /* [observed] per-part purchase counts; u32[68] */
#define NFSU2_O_CARPARTS_SPENT       0x3BC        /* [static] moneySpentOnCar */
#define NFSU2_N_PART_PRICE_ENTRIES   68           /* [used] bin34A15_C, 0..67 */
#define NFSU2_O_CARECAR_INSTALLED    0x31C        /* [used] u8[68], and it is EXACTLY 68: index 68 is the first TunedCar360 */
#define NFSU2_N_CARECAR_INSTALLED    68           /* [used] length of the installed-parts byte array (68) */
#define NFSU2_FN_OUTRUN_OFFER_MATCH  0x00533A90u  /* [static] CareerC00 method matching an outrun offer */
#define NFSU2_FN_SEND_UNLOCK_SMS     0x005338C0u  /* [static] sends an unlock SMS; announce only, 2 call sites */
#define NFSU2_FN_OFFER_ACCEPT        0x00533BE0u  /* [static] starts the timer */
#define NFSU2_FN_OFFER_BUILD_REWARD  0x00533D20u  /* [static] the real +0x15..17 consumer; 2 call sites */
#define NFSU2_FN_OFFER_TICK          0x005016A0u  /* [static] per-frame countdown of an active offer's timer */
#define NFSU2_FN_UNIQUE_PART_CONFIRM 0x00561720u  /* [static] where the visual branch GRANTS */
#define NFSU2_FN_MONEY_AFTER_PART    0x005289F0u  /* [static] Career::HandleMoney- AfterPartBought -> the cosmetic owned bit */
#define NFSU2_FN_COSMETIC_INSTALL    0x00503D50u  /* [static] the cosmetic write */
#define NFSU2_O_OFFER_TIMER          0x10         /* [observed] s32 seconds, 45-200 */
#define NFSU2_O_OFFER_REWARD_IDS     0x15         /* [observed] u8[3], 0xFF empty */
#define NFSU2_FN_PART_INSTALL_BY_REC 0x005A6320u  /* [static] the conflict-aware install; 8 call sites */
#define NFSU2_FN_PART_INSTALL_BY_ID  0x00599680u  /* [static] (parts,idx,on,force) */
#define NFSU2_FN_PART_IS_INSTALLED   0x00599610u  /* [observed] tests installed[idx] != 0; 20 call sites */
#define NFSU2_FN_PART_GROUP_COMPLETE 0x00599630u  /* [static] every sub-record of a (category, level) is on */
#define NFSU2_FN_PART_LEGAL          0x005996B0u  /* [static] false if two parts that conflict are both on */
#define NFSU2_FN_PART_CATEGORY_LEVEL 0x005A6580u  /* [static] sums contributes[] over levels 1..3 */
#define NFSU2_O_PART_CONTRIBUTES     0x30         /* [observed] f32[4] in 34A15_C */
#define NFSU2_O_PART_NAMEHASH        0x04         /* [observed] u32 language hash */
#define NFSU2_O_PART_PRICE           0x08         /* [observed] part record: u32 price */
#define NFSU2_O_PART_CONFLICTS       0x40         /* [observed] s32[5], -1 term */
#define NFSU2_N_PART_CONFLICTS       5            /* [used] max conflicting part ids per part (5) */
#define NFSU2_O_PART_PREREQS         0x54         /* [observed] part prerequisite ids s32[2]; install refused if missing */
#define NFSU2_FN_PERF_ROW_ACTION     0x0055A230u  /* [used] vtable +0x04, ret 8 */
#define NFSU2_FN_PKG_ROW_ACTION      0x00559F80u  /* [used] the package mirror, ret 0x14 */
#define NFSU2_FN_PERF_ROW_GREY       0x00530610u  /* [used] performance row greying callback (vtable +0x28) */
#define NFSU2_FN_IS_OWNED            0x00530350u  /* [observed] [esp+4] = rec; the owned bit at CareerCar + 0x590. 8 call sites, ret 4 */
#define NFSU2_FN_PKG_ALL_INSTALLED   0x00521B90u  /* [static] true if every package member is installed */
#define NFSU2_FN_PKG_ALL_OWNED       0x0053B5E0u  /* [static] true if every package member is owned */
#define NFSU2_FN_SELECTED_PART_REC   0x0050F270u  /* [observed] the row's record */
#define NFSU2_FN_INSTALL_ONE         0x005213D0u  /* [used] installs one part record; car NULL = the player's car */
#define NFSU2_FN_INSTALL_GROUP       0x00521340u  /* [used] the group mirror */
#define NFSU2_HASH_PART_INSTALLED    0xDA15D7E5u  /* [static] CUSTOMIZE_CONFIRM_PART_- ALREADY_INSTALLED */
#define NFSU2_HASH_PKG_INSTALLED     0xB84A37FAu  /* [static] string hash of the "package already installed" prompt */
#define NFSU2_MSG_PERF_BUY           0x09F00F07u  /* [static] the purchase confirm */
#define NFSU2_MSG_PERF_INSTALL       0x51123592u  /* [static] the install confirm */
#define NFSU2_FN_BUY_PACKAGE         0x0054FE50u  /* [used] thiscall(self,group): the package CHARGE; 2 sites */
#define NFSU2_FN_PERF_ROW_PAINT      0x0053B870u  /* [used] performance row paint callback (thiscall, row) */
#define NFSU2_FN_PKG_MEMBER_PAINT    0x0053B7B0u  /* [used] package member row paint callback (thiscall, row) */
#define NFSU2_FN_BUYSCREEN_MSG       0x00569EE0u  /* [used] BuyPerformanceParts- FNGObject::MessageHandler, ret 0x10 */
#define NFSU2_FN_PKGSCREEN_MSG       0x00561D10u  /* [used] ChoosePerformance- PackageFNGObject::Message- Handler, ret 0x10 */
#define NFSU2_FN_PKGSCREEN_UPDATE    0x005620D0u  /* [used] the highlight updater: price, savings, cash labels */
#define NFSU2_FN_PKGSCREEN_REFRESH   0x00562530u  /* [used] thiscall(screen), the list refresh; 6 callers */
#define NFSU2_FN_PKG_REPAINT         0x0053B6F0u  /* [used] thiscall(entry): the scroller at +0x4C, then +0x7B = 1 */
#define NFSU2_FN_PKG_TAIL            0x00538C00u  /* [used] thiscall(pkg or 0); 20 callers */
#define NFSU2_VT_PART_ROW_ACTION     0x0079B624u  /* [used] slot +0x04 -> NFSU2_FN_PERF_ROW_ACTION */
#define NFSU2_VT_PART_ROW_PAINT      0x0079B62Cu  /* [used] slot +0x0C -> NFSU2_FN_PERF_ROW_PAINT */
#define NFSU2_VT_PART_ROW_GREY       0x0079B648u  /* [used] slot +0x28 -> NFSU2_FN_PERF_ROW_GREY */
#define NFSU2_VT_PKG_ROW_ACTION      0x0079B610u  /* [used] slot +0x04 -> NFSU2_FN_PKG_ROW_ACTION */
#define NFSU2_VT_PKG_MEMBER_PAINT    0x0079B5C4u  /* [used] slot +0x0C -> NFSU2_FN_PKG_MEMBER_PAINT */
#define NFSU2_VT_BUYSCREEN_MSG       0x0079D8C4u  /* [used] slot +0x08 -> NFSU2_FN_BUYSCREEN_MSG */
#define NFSU2_VT_PKGSCREEN_MSG       0x0079D2D8u  /* [used] slot +0x08 -> NFSU2_FN_PKGSCREEN_MSG */
#define NFSU2_VT_PKGSCREEN_UPDATE    0x0079D2E0u  /* [used] slot +0x10 -> NFSU2_FN_PKGSCREEN_UPDATE */
#define NFSU2_FN_DIM_PKG             0x0053B690u  /* [used] UI_ChoosePerformance- Package.fng -> 0 */
#define NFSU2_FN_UNDIM_PKG           0x0053B6C0u  /* [used] undims the package screen; sets FNG bytes to 0xFF */
#define NFSU2_FN_DIM_BUY             0x0053B710u  /* [used] UI_BuyPerformance- Parts.fng -> 0 */
#define NFSU2_FN_UNDIM_BUY           0x0053B740u  /* [used] undims the buy screen; sets FNG bytes to 0xFF */
#define NFSU2_PKG_FNG_NAME           0x007FA1C8u  /* [used] char* -> "UI_Choose- PerformancePackage.fng" */
#define NFSU2_BUY_FNG_NAME           0x007FA1CCu  /* [observed] char* -> "UI_Buy- PerformanceParts.fng" */
#define NFSU2_PERF_ROW_LOCKED        0x0083855Bu  /* [used] u8; the row action sets it (0x0055A240) and ignores accept while set */
#define NFSU2_PKG_ROW_LOCKED         0x0083855Du  /* [used] u8 bBrowsingIndividualParts: parts screen open over the package screen */
#define NFSU2_CAR_CUSTOMIZE_MODE     0x0083898Cu  /* [used] currentCarCustomizeMode; 0 shop, 1 garage */
#define NFSU2_STR_PURCHASED          0x0079B5F8u  /* [used] "Purchased", the grey row's FNG colour */
#define NFSU2_STR_DIM                0x0078FEB8u  /* [used] string "Dim" */
#define NFSU2_STR_DIM2               0x0079D2ECu  /* [used] string "Dim2" */
#define NFSU2_STR_UNDIM              0x00790CECu  /* [used] string "UnDim" */
#define NFSU2_STR_UNDIM2             0x0079D7D8u  /* [used] string "UnDim2" */
#define NFSU2_STR_UNHIGHLIGHT        0x0078F21Cu  /* [used] string "UnHighlight" */
#define NFSU2_STR_MONEY_FMT          0x0078F744u  /* [used] "%$d": '$' is the grouping flag: 1500 -> "1,500" */
#define NFSU2_STR_EMPTY              0x00783FE5u  /* [used] emptyString, "" */
#define NFSU2_HASH_FNG_ROOT          0x47FF4E7Cu  /* [used] the element hash the screens animate; 299 sites */
#define NFSU2_HASH_CASH_LABEL        0xEB3A688Au  /* [used] the shop cash label */
#define NFSU2_HASH_PKG_PRICE         0x0380B632u  /* [used] package price label */
#define NFSU2_HASH_PKG_SAVINGS       0xBE8693E1u  /* [used] package savings label; only NFSU2_FN_PKGSCREEN_- UPDATE uses it */
#define NFSU2_LABEL_NOT_ENOUGH_MONEY 0xD1AC60BEu  /* [used] cshash CUSTOMIZE_NOT_ENOUGH_MONEY */
#define NFSU2_LABEL_DISCOUNT_NA      0xA4C02484u  /* [used] cshash DISCOUNT_NOT_APPLICABLE */
#define NFSU2_HASH_SHOP_CC_MEGALOW   0x7FC8D0D0u  /* [used] cshash CC_MEGALOW; its shop+0x38 is the 20% package discount */
#define NFSU2_MSG_UI_ACCEPT          0x0C407210u  /* [used] the accept message */
#define NFSU2_MSG_UI_CANCEL          0xB4623F67u  /* [used] the cancel message */

/* [used] shop part row or package member row (stat widget + record) */
typedef struct nfsu2_perf_part_option {
    nfsu2_ptr vtable;               /* +0x00 0x0079B620 a part row */
    nfsu2_ptr next;                 /* +0x04 the menu's option list */
    nfsu2_ptr prev;                 /* +0x08 */
    nfsu2_u32 unk0C[4];             /* +0x0C */
    float     x;                    /* +0x1C -270.0 */
    float     y;                    /* +0x20 -10.0 */
    nfsu2_ptr backingElement;       /* +0x24 OPTION_BACKING_<k>, or 0 */
    nfsu2_u32 unk28;                /* +0x28 */
    nfsu2_ptr nameLabel;            /* +0x2C OPTION_NAME_<k> */
    nfsu2_ptr dataLabel;            /* +0x30 OPTION_DATA_<k>, price */
    nfsu2_u32 unk34[6];             /* +0x34 */
    nfsu2_ptr record;               /* +0x4C nfsu2_part_record* */
} nfsu2_perf_part_option;
NFSU2_ASSERT(perf_part_option, sizeof(nfsu2_perf_part_option) == 0x50);

/* [used] package screen option; parts and stock options end at +0x4C */
typedef struct nfsu2_perf_package_option {
    nfsu2_ptr vtable;               /* +0x00 0x0079B60C a package */
    nfsu2_ptr next;                 /* +0x04 */
    nfsu2_ptr prev;                 /* +0x08 */
    nfsu2_u32 iconHash;             /* +0x0C PERFORMANCE_ICON_PACKAGE_n */
    nfsu2_u32 unk10[4];             /* +0x10 */
    nfsu2_u8  unk20;                /* +0x20 */
    nfsu2_u8  unk21;                /* +0x21 */
    nfsu2_u8  locked;               /* +0x22 level not available: no price shown */
    nfsu2_u8  unk23;                /* +0x23 */
    nfsu2_u32 unk24[2];             /* +0x24 */
    nfsu2_u32 nameHash;             /* +0x2C PERFORMANCE_PACKAGE_n */
    nfsu2_u32 unk30;                /* +0x30 */
    float     unk34[4];             /* +0x34 1.0 */
    nfsu2_u8  unk44;                /* +0x44 */
    nfsu2_u8  unk45;                /* +0x45 */
    nfsu2_u16 unk46;                /* +0x46 */
    nfsu2_u32 kind;                 /* +0x48 NFSU2_PERF_OPTION_* */
    nfsu2_ptr group;                /* +0x4C nfsu2_part_group*, only on NFSU2_PERF_OPTION_PACKAGE */
} nfsu2_perf_package_option;
NFSU2_ASSERT(perf_package_option, sizeof(nfsu2_perf_package_option) == 0x50);
#define NFSU2_PERF_OPTION_PARTS      0            /* [static] opens the parts screen */
#define NFSU2_PERF_OPTION_PACKAGE    1            /* [used] a package, has group */
#define NFSU2_PERF_OPTION_STOCK      2            /* [static] return to stock */
#define NFSU2_O_FNGOBJECT_NAME       0x04         /* [used] char*, a screen controller's .fng name, the FE setters' handle */
#define NFSU2_O_BUYPARTS_SELECTED    0x54         /* [used] BuyPerformanceParts: the cursor's option */
#define NFSU2_O_BUYPARTS_EMPTY       0x1E5        /* [used] u8 on BuyPerformanceParts: no part listed, one placeholder row */
#define NFSU2_O_PKGSCREEN_SCROLLER   0x4C         /* [used] ChoosePerformancePackage: the option scroller, NFSU2_FN_ROWS_RECOLOR this */
#define NFSU2_O_PKGSCREEN_SELECTED   0x58         /* [used] ChoosePerformancePackage: the highlighted option */
#define NFSU2_O_PKGSCREEN_ACCEPT_HELD 0x163       /* [used] u8; with NFSU2_PKG_ROW_LOCKED set, the package action ignores accept */
#define NFSU2_FN_VEH_REFRESH         0x005B4FC0u  /* [used] public refresh entry point of the menu car instance */
#define NFSU2_MENUCAR_FRONTEND       0x008392C0u  /* [used] the frontend one */
#define NFSU2_O_MENUCAR_10           0x10         /* [used] > MenuCarInstance_10 */
#define NFSU2_O_MENUCAR_PARTS        0x2F0        /* [used] == +0x10 + 0x2E0 */
#define NFSU2_O_MENUCAR10_SPEC       0x30         /* [static] rm_tuned_spec, 0x2B0 */
#define NFSU2_FN_DLG_BUTTONLESS      0x005582A0u  /* [used] printf, auto-sized */
#define NFSU2_FN_DLG_LANG_1BTN       0x00558430u  /* [used] (parent,fng,hash,..) */
#define NFSU2_FN_DLG_LANG_2BTN       0x00558790u  /* [static] 9 fixed args; the text hash is arg 9 */
#define NFSU2_FN_DLG_DISMISS         0x00540A60u  /* [used] dismisses a dialog, including buttonless printf ones */
#define NFSU2_FN_DLG_PICK_TEMPLATE   0x00526C40u  /* [observed] NULL -> auto-size */
#define NFSU2_DLG_SUPPRESS_FLAG      0x008383B4u  /* [used] u8 flag that suppresses dialogs */
#define NFSU2_DLG_CURRENT            0x00838974u  /* [used] u32, 0 = none up */
#define NFSU2_FN_DLG_TEXT_1BTN       0x00558390u  /* [used] ShowStandardFormatted- ErrorDialog (parent, fng, fmt, argp) */
#define NFSU2_FN_DLG_TEXT_2BTN       0x00558680u  /* [used] two-button escapable formatted text dialog */
#define NFSU2_STR_DLG_SMALL          0x0078FA24u  /* [used] "GenericDialog_- SMALL.fng" */
#define NFSU2_LABEL_YES              0x0000F770u  /* [used] cshash "YES", a 2-button dialog's label */
#define NFSU2_LABEL_NO               0x0000061Cu  /* [used] string hash of the "NO" button label */
#define NFSU2_O_CARECAR_COSMETIC     0x434        /* [used] career car cosmetic ownership block; u32[87] bits */
#define NFSU2_O_CARECAR_OWNED        0x590        /* [used] owned-parts bitmask, one bit per part index */
#define NFSU2_O_CARECAR_PURCHASES    0x6E0        /* [used] per-part purchase counts; u32[0x44] */
#define NFSU2_O_CARECAR_SPENT        0x7F0        /* [used] running total of money spent on the car */
#define NFSU2_CARECAR_STRIDE         0x7F8        /* [used] career car record size, 0x7F8 bytes */
#define NFSU2_O_CARCOLL_CARS         0x5954       /* [used] car collection: array of career cars */
#define NFSU2_O_CARCOLL_COUNT        0x812C       /* [used] car collection: number of cars */
#define NFSU2_CAR_COLLECTION         0x0083AD90u  /* [used] car collection object (the this pointer) */
#define NFSU2_FN_CARLOT_MSG          0x004ED9E0u  /* [static] the car lot, one FNG */
#define NFSU2_FN_BUY_CAR             0x00496050u  /* [static] BuyCar(slotHash,stock), tail-jmps to the next */
#define NFSU2_FN_CAR_INTO_SLOT_TRADE 0x00534950u  /* [static] +CareerCar434::Init */
#define NFSU2_FN_CAR_INTO_SLOT_NEW   0x005348E0u  /* [static] fresh slot, no Init */
#define NFSU2_FN_BUY_CAR_INTO_SLOT   0x00541540u  /* [static] Career::541540(slot, stockCarHash); the other +0x873D writer */
#define NFSU2_FN_INIT_FROM_STOCK     0x00516B90u  /* [static] TunedCar method initialising from stock values */
#define NFSU2_O_CARECAR_SLOTHASH     0x08         /* [used] cshash(CAREER_SLOT_%d) */
#define NFSU2_O_CARECAR_FLAGS        0x14         /* [static] INVENTORY_CAR_FLAGS */
#define NFSU2_CARECAR_ISLOCKED_0     0x00840ED8u  /* [used] careerCars[0]+0x7F4; slot i is + i*0x7F8 */
#define NFSU2_CARECAR_COUNT_ABS      0x00842EBCu  /* [used] = collection+0x812C */
#define NFSU2_FN_UNLOCK_NEXT_CAR_SLOT 0x005284D0u /* [static] clears ONE isLocked */
#define NFSU2_FN_SIGN_SPONSOR        0x00532CF0u  /* [static] signs a sponsor; sole caller of the slot unlock path */
#define NFSU2_FN_CLEAR_CAREER_CARS   0x00516480u  /* [static] the slot initialiser */
#define NFSU2_FN_CARECAR_SAVE        0x00516620u  /* [static] persists both bytes */
#define NFSU2_FN_COUNT_FREE_SLOTS    0x00495F70u  /* [static] >+0x78 unlocked, ->+0x74 unlocked AND empty */
#define NFSU2_FN_FIRST_FREE_SLOT     0x00495FD0u  /* [static] first !locked !bought */
#define NFSU2_FN_GET_CAR_COLLECTION  0x00495240u  /* [static] returns profileData+0x3C0+player*0xAB4C, the car collection */
#define NFSU2_CAR_COLLECTION_P2      0x008458DCu  /* [used] player 1; the literal appears at 0x005348A7 */
#define NFSU2_O_CARCOLL_STOCK        0x0000       /* [static] StockCar[48] str 0x1C */
#define NFSU2_O_CARCOLL_NUM_STOCK    0x0540       /* [static] count of stock cars in the collection */
#define NFSU2_O_CARCOLL_TUNED        0x0544       /* [static] TunedCar[20] str 0x434 */
#define NFSU2_O_CARCOLL_ONLINE       0x8130       /* [static] OnlineCar[6] str 0x438 */
#define NFSU2_O_CARCOLL_SPONSOR      0x9A84       /* [static] SponsorCar[12] str 0x1C */
#define NFSU2_O_CARCOLL_PTRS         0x9BD8       /* [static] InventoryCar*[91] lookup (48+20+5+12+6); loop bound 0x5B */
#define NFSU2_FN_FIND_CAR_WITH_FLAG  0x005162D0u  /* [static] the iterator, 23 users */
#define NFSU2_FN_IS_CAREER_SLOT      0x00516340u  /* [static] tests whether a car record is a career car slot */
#define NFSU2_FN_LOAD_STOCK_CARS     0x00516500u  /* [static] fills stockCars[48]; bound 0x189E0 = 46*0x890 */
#define NFSU2_FN_COUNT_AVAIL_CARS    0x00534850u  /* [static] reads hasCarBought only */
#define NFSU2_FN_CARSELECT_BROWSE    0x004E22E0u  /* [static] reads hasCarBought only */
#define NFSU2_FN_CARLOT_OWN_BROWSE   0x004E0160u  /* [static] the ONLY consumer of isLocked outside the two counters and the save */
#define NFSU2_FN_AVAIL_STOCK_CARS    0x00513C50u  /* [static] THE CAR-LOT HOOK, one caller, emits carIndex */
#define NFSU2_FN_CARLOT_BROWSE       0x004DF9C0u  /* [static] its only caller */
#define NFSU2_FN_IS_IN_AVAIL_LIST    0x004AFF40u  /* [static] membership test */
#define NFSU2_FN_IS_CAR_UNLOCKED     0x00534180u  /* [static] the SELECT path; tests NFSU2_SHOW_ALL_CARS first */
#define NFSU2_FN_CAR_UNLOCKED_COLL   0x00529F70u  /* [static] its body, 3 callers */
#define NFSU2_FN_CAR_REGION_OK       0x005022C0u  /* [static] 2-entry blacklist */
#define NFSU2_FN_FIND_CAR_TYPE_BY_NAMEHASH 0x00610130u /* [static] finds CarType by name hash (+0xD0); NULL if absent */
#define NFSU2_FN_GEOMETRY_EXISTS     0x00610180u  /* [static] Car::DoesItsGeometryFileExist; car-lot filter */
#define NFSU2_FN_GET_GAME_REGION     0x00570A30u  /* [static] returns the game region; picks the unlock column */
#define NFSU2_FN_LOAD_BIN_34A10      0x00512C00u  /* [static] binds the career tables of the first 0x80034A10 container */
#define NFSU2_CARTYPE_ARRAY_PTR      0x008A1CCCu  /* [used] > CarTypeInfo[46] */
#define NFSU2_CAR_STRIDE             0x890        /* [observed] == CARTYPE_STRIDE */
#define NFSU2_N_CAR_TYPES            46           /* [observed] 46 car type records (0x189E0 / 0x890) */
#define NFSU2_N_PLAYER_CARS          31           /* [observed] 31 customizable player cars (carType 0) */
#define NFSU2_O_CARTYPE_GEOM_BIN     0x40         /* [static] car type geometry path buffer, char[0x20] */
#define NFSU2_O_CARTYPE_FLAGS_DA     0xDA         /* [observed] bit 1 = player car */
#define NFSU2_O_CARTYPE_CARINDEX     0x840        /* [static] car type's carIndex (0..45) */
#define NFSU2_O_CARTYPE_KIND         0x844        /* [static] 0 = customizable, 2 = traffic */
#define NFSU2_TRAFFIC_CARS_BUYABLE   0x00838470u  /* [observed] u8; lets carType 2 into stockCars[] */
#define NFSU2_O_CAREER_ACTIVE_SLOT   0x8740       /* [used] activeCarSlotHash */
#define NFSU2_FN_SET_ACTIVE_CAR_SLOT 0x00500BD0u  /* [static] Career::SetActiveCar BySlotHash: +0x873D = 1, +0x8740 = hash */
#define NFSU2_FN_GET_ACTIVE_CAR      0x00513C30u  /* [static] Career::GetCarFor- ActiveCareerCarSlot */
#define NFSU2_LABEL_CAR_LOT_MUST_BUY 0x272EBEBAu  /* [observed] the refusal string */
#define NFSU2_FN_APPLY_VISUAL        0x00503880u  /* [used] visual only, no dyno */
#define NFSU2_WORLD_CAR_INSTANCES    0x00890160u  /* [used] in-world car instance array base; 22 x 0x940 */
#define NFSU2_N_WORLD_CAR_INSTANCES  22           /* [used] number of in-world car instances (22) */
#define NFSU2_WORLD_CARINST_STRIDE   0x940        /* [used] byte stride of an in-world car instance */
#define NFSU2_O_WORLD_CARINST_MCI    0x10         /* [used] the MenuCarInstance */
#define NFSU2_SIZEOF_MENUCARINSTANCE 0x8F0        /* [used] size of a MenuCarInstance (embedded at +0x10 of each) */
#define NFSU2_O_MCI_CARINDEX         0x00         /* [used] car index of the MenuCarInstance; -1 means none */
#define NFSU2_O_MCI_PARTS            0x590        /* [used] void*[170] field_590 */
#define NFSU2_O_TUNED18_CARNAME      0x08         /* [observed] == CareerCar+0x20 */
#define NFSU2_O_TUNED18_FITTED       0x0C         /* [observed] == CareerCar+0x24 */
#define NFSU2_O_TUNED18_TUNING       0x2B4        /* [observed] 0x94 copied out */
#define NFSU2_TUNED18_READ_END       0x348        /* [observed] last byte read + 1 */
#define NFSU2_O_MCI_TUNING           0x2F0        /* [observed] the copy lands here */
#define NFSU2_TUNING_BLOCK_LEN       0x94         /* [observed] 37 dwords, rep movsd */
#define NFSU2_O_RACEPARAMS_CARINST   0x70         /* [used] race parameter block: pointer to the 22 car instances */
#define NFSU2_FN_WORLD_CARINST_CTOR  0x005F0D00u  /* [static] 0 callers, static */
#define NFSU2_CAR_TYPE_STRIDE        0x890        /* [observed] byte stride of a car type record (0x890) */
#define NFSU2_O_CARTYPE_NAMEHASH     0xD0         /* [observed] the compared hash */
#define NFSU2_FN_STOCKCAR_APPLY      0x00503A80u  /* [static] never looks up a car */
#define NFSU2_FN_SPONSORCAR_APPLY    0x005039D0u  /* [static] never looks up a car */
#define NFSU2_APPLY_VISUAL_CONT      0x00503885u  /* [static] after the 5 bytes */
#define NFSU2_FN_APPLY_TUNING18      0x00516AC0u  /* [static] visual + one preset */
#define NFSU2_FN_APPLY_TUNING        0x00516CA0u  /* [static] TunedCar::ApplyTuningToInstance; vtable slot +0x0C */
#define NFSU2_FN_MENUCAR_REFRESH     0x00639CE0u  /* [static] MenuCarInstance refresh; 18 callers */
#define NFSU2_FN_COPY_TUNING_FROM    0x00503950u  /* [observed] the COMMIT direction */
#define NFSU2_FN_CALC_VISUAL_REP     0x005234C0u  /* [static] derived, never stored */
#define NFSU2_VISUAL_REP_BANDS       0x007FA238u  /* [static] {rating,points}[11] */
#define NFSU2_VISUAL_REP_CAP         0x007FA288u  /* [static] maximum star rating (10) */
#define NFSU2_VISUAL_REP_FORCE       0x007FA290u  /* [static] f32; off only while == NFSU2_F32_MINUS_ONE. NOTHING writes it */
#define NFSU2_F32_MINUS_ONE          0x007842A0u  /* [static] the shared -1.0f literal, 130 refs. READ ONLY; the FORCE sentinel */
#define NFSU2_VISUAL_REP_MAXPTS      0x007FA28Cu  /* [static] 5000; >= this returns the cap without banding */
#define NFSU2_VTABLE_TUNEDCAR        0x0079B12Cu  /* [static] career/tuned/online */
#define NFSU2_O_VTABLE_APPLYTUNING   0x0C         /* [static] slot in the above */
#define NFSU2_UI_DATA                0x008384C4u  /* [used] pointer to the UI data block */
#define NFSU2_GAME_REGION            0x00864F24u  /* [used] _gameRegion; picks which car-unlock column */
#define NFSU2_PROFILE_DATA           0x0083A9D0u  /* [used] global profile data structure */
#define NFSU2_O_PROFILE_PLAYERS      0x10         /* [static] start of the per-player records in profile data */
#define NFSU2_PROFILE_PLAYER_SIZE    0xAB4C       /* [static] byte size of one player record in profile data */
#define NFSU2_O_PROFILE_MENUSTATE    0x156A8      /* [static] menu state field within profile data */
#define NFSU2_CAREER                 0x0085AD40u  /* [used] struct Career, one instance, size 0x8A0C */
#define NFSU2_O_CAREER_ENGAGE        0x0600       /* [static] Marker*[128] collected */
#define NFSU2_O_CAREER_MONEY         0x0800       /* [static] Marker*[256] collected */
#define NFSU2_O_CAREER_CASH          0x7134       /* [static] the career bank (player cash) in the Career struct */
#define NFSU2_O_CAREER_OFFERS        0x7148       /* [used] the offered block */
#define NFSU2_O_OFFERS_LIST          0x0080       /* [static] CareerRace*[64] */
#define NFSU2_O_CAREER_STAGES        0x72D8       /* [used] CareerStage[8] */
#define NFSU2_O_CAREER_CURSTAGE      0x7AF8       /* [static] int currentStage */
#define NFSU2_O_CAREER_LOGCOUNT      0x7AFC       /* [used] number of used progression log entries */
#define NFSU2_O_CAREER_LOG           0x7B00       /* [used] Career7B00[384] */
#define NFSU2_N_OFFERED              64           /* [used] capacity of the offered-races list (64) */
#define NFSU2_FN_IS_RACE_UNLOCK_COND_MET 0x00513510u /* [observed] unlock-condition test used by the URL-race offer pass */
#define NFSU2_N_CAREER_STAGES        8            /* [used] number of career stages (8) */
#define NFSU2_N_LOG_MAX              384          /* [used] capacity of the progression log (384 entries) */
#define NFSU2_PLAYER_CASH            0x00861E74u  /* [used] career + 0x7134 */
#define NFSU2_ENGAGE_MARKERS         0x0085B340u  /* [used] career + 0x0600 */
#define NFSU2_MONEY_MARKERS          0x0085B540u  /* [used] career + 0x0800 */
#define NFSU2_OFFERED                0x00861F08u  /* [used] career + 0x71C8: THE list */
#define NFSU2_STAGE_SETTINGS         0x00862118u  /* [used] stage[n].settings, step 0x104: a POINTER each */
#define NFSU2_CURRENT_STAGE          0x00862838u  /* [used] career + 0x7AF8. Also selects BARRIERS_CAREER%d */
#define NFSU2_LOG_COUNT              0x0086283Cu  /* [used] career + 0x7AFC */
#define NFSU2_LOG                    0x00862840u  /* [used] career + 0x7B00 */
#define NFSU2_MONEY_ID_COLLECTED     0x008634A8u  /* [used] u8[256] collected flags, indexed by money marker id */

/* [used] per-stage settings, bin 0x34A18: the stage's goal race */
typedef struct nfsu2_stage_settings {
    nfsu2_s8  stageIndex;           /* +0x00 index of the stage this record belongs to */
    nfsu2_u8  numSponsors;          /* +0x01 number of sponsors, at most 5 */
    nfsu2_s16 outrunStakes;         /* +0x02 money won or lost in an outrun */
    nfsu2_s16 showcaseRewardMult;   /* +0x04 */
    nfsu2_u16 unk06;                /* +0x06 0x0088 on all 6 shipped rows; no reader found */
    nfsu2_u32 sponsors[5];          /* +0x08 the stage's sponsors, as pointers or hashes */
    nfsu2_s16 sponsorReqRegularWins[5]; /* +0x1C regular wins each sponsor slot requires */
    nfsu2_u8  unk26[2];             /* +0x26 0 on 5 rows, "AR" on stage 1; looks like residue */
    nfsu2_u32 goalRace;             /* +0x28 hash of the goal race; 0 selects the other rule */
    nfsu2_u8  regularRacePool;      /* +0x2C count of regular non-SUV races in the stage */
    nfsu2_u8  unk2D;                /* +0x2D 3 on all 6 shipped rows; no reader found */
    nfsu2_u8  urlRaceCount;         /* +0x2E count of reward-type-2 races in the stage */
    nfsu2_u8  requiredDvdCount;     /* +0x2F count of required DVD records for the stage */
    nfsu2_s8  circuitQuota;         /* +0x30 offer quota for group 0 circuit; -1 unbounded */
    nfsu2_s8  dragQuota;            /* +0x31 offer quota for group 1 drag; -1 unbounded */
    nfsu2_s8  streetXQuota;         /* +0x32 offer quota for group 4 street X; -1 unbounded */
    nfsu2_s8  driftQuota;           /* +0x33 offer quota for group 2 drift; -1 unbounded */
    nfsu2_s8  sprintQuota;          /* +0x34 offer quota for group 3 sprint; -1 unbounded */
    nfsu2_s8  unk35;                /* +0x35 3,1,2,3,4,9 by stage; no reader found */
    nfsu2_s8  unk36;                /* +0x36 3,1,3,6,6,6 by stage; no reader found */
    nfsu2_s8  suvQuota;             /* +0x37 offer quota for group 5 SUV, only with an SUV */
    nfsu2_s8  unk38[8];             /* +0x38 8 bytes shipped as data; no reader found */
    nfsu2_s8  outrunWinCap;         /* +0x40 outruns offered only while outruns won < this */
    nfsu2_s8  hiddenRaceCap;        /* +0x41 cap on hidden races */
    nfsu2_s16 opponentPerfRampLen;  /* +0x42 progress denominator of the opponent perf ramp */
    float     opponentPerfFloor;    /* +0x44 opponent perf ramp value at progress 0 */
    float     opponentPerfCeil;     /* +0x48 ramp value at progress >= the denominator */
    float     unk4C;                /* +0x4C 10.0 on every shipped row; no reader found */
} nfsu2_stage_settings;
NFSU2_ASSERT(stage_settings, sizeof(nfsu2_stage_settings) == 0x50);
#define NFSU2_O_SETTINGS_GOALRACE    0x28         /* [used] the field above */
#define NFSU2_O_SETTINGS_NUMSPONSORS 0x01         /* [static] stage settings: max sponsors for the stage */
#define NFSU2_O_DD_GATE1             0x873F       /* [used] stage 0: nonzero */
#define NFSU2_O_DD_GATE2             0x873E       /* [used] DDay gate byte; must be zero in stage 0 offer rebuild */
#define NFSU2_O_DD_RACEPTR           0x8738       /* [used] stage 0: != DDAY_B */
#define NFSU2_O_DD_PENDING           0x0C08       /* [used] any stage: zero. A POINTER to the active DD step, not a flag */
#define NFSU2_HASH_DDAY_EVENT_A      0xDD60E402u  /* [used] hash of DDAY_EVENT_A, the first DDay intro race */
#define NFSU2_HASH_DDAY_EVENT_B      0xDD60E403u  /* [used] hash of DDAY_EVENT_B, the stage 0 goal race */
#define NFSU2_HASH_CC_CAR_LOT_1      0xEC17E618u  /* [static] career shop index 10 */
#define NFSU2_HASH_CRIB_1            0x55446B8Fu  /* [static] career shop index 18 */
#define NFSU2_SHOPTYPE_CRIB          0            /* [used] shop type 0: the crib (tested by OnShopEnter) */
#define NFSU2_SHOPTYPE_GRAPHICS      1            /* [used] shop type 1: graphics shop */
#define NFSU2_SHOPTYPE_BODYSHOP      2            /* [used] shop type 2: body shop */
#define NFSU2_SHOPTYPE_PERF_SHOP     3            /* [used] shop type 3: performance shop */
#define NFSU2_SHOPTYPE_CAR_LOT       4            /* [used] shop type 4: car lot */
#define NFSU2_SHOPTYPE_CAR_SPECIALTY 5            /* [used] shop type 5: specialty car shop */
#define NFSU2_SHOPTYPE_UNIQUES       6            /* [used] THE_UNIQUES_SHOP alone */
#define NFSU2_FN_SHOPTYPE_DISPATCH   0x00528560u  /* [static] Career::528560 */
#define NFSU2_FN_GET_SHOP_SCREEN     0x0050E2E0u  /* [static] (CareerShop*)->name */
#define NFSU2_FN_GET_MODE_SCREEN     0x0050E320u  /* [static] ()->name, from the mode; mode 6 -> "" */
#define NFSU2_FN_SHOP_SET_MODE       0x00520420u  /* [observed] (type, shop) */
#define NFSU2_PENDING_SCREEN_NAME    0x008384C8u  /* [static] pointer to the name of the next screen to load */
#define NFSU2_CUSTOMIZE_CATEGORY     0x00838990u  /* [static] current shop category, 0..6; not the customize mode */
#define NFSU2_UNIQUES_SHOP_CACHE     0x00838458u  /* [static] CareerShop*, lazy */
#define NFSU2_CUSTOMIZE_SCREENS      0x007FA1B0u  /* [static] const char*[19] */
#define NFSU2_N_CUSTOMIZE_SCREENS    19           /* [static] number of customize screen name pointers (19) */
#define NFSU2_SITE_SHOP_CRASH        0x0052049Fu  /* [observed] mov edx,[eax], eax=0 */
#define NFSU2_PENDING_SHOP_CAR       0x008389ACu  /* [static] the unchecked store */
#define NFSU2_FN_ON_SHOP_ENTER       0x0054CAF0u  /* [static] (Career*,CareerShop*) __thiscall, ONE caller */
#define NFSU2_FN_SHOP_ENTER_ENTRY    0x00499470u  /* [observed] calls OnShopEnter then loads the shop front end */
#define NFSU2_FN_IS_TRIGGERED_BY_SHOP 0x004FFDE0u /* [static] CareerRace::4FFDE0; triggerKind 4 vs a shop hash. ONE caller */
#define NFSU2_FN_ON_RACE_FINISHED    0x00541420u  /* [static] Career::DoPostRaceThings; marks race finished, advances stage */
#define NFSU2_FN_SET_PENDING_RACE    0x005410E0u  /* [static] Career::5410E0; +0x8738 = race, log f6 = 2 */
#define NFSU2_FN_REVEAL_SHOP         0x00512FF0u  /* [static] appends the shop log entry and sets shopVisible */
#define NFSU2_FN_HAS_SHOP_BEEN_ENTERED 0x00500460u /* [static] Career::500460; log[hash].finished == 5 */
#define NFSU2_FN_STAGE_ADD_RACE      0x00513390u  /* [static] CareerStage add race; dispatches on raceRewardType 3/1/2 */
#define NFSU2_FN_INIT_ON_PROFILE_LOAD 0x00532830u /* [static] Career::InitOnProfileLoad; clears the gates on load */
#define NFSU2_FN_DDAY_RESUME_NODE    0x0054AF80u  /* [observed] queues the DDay intro race and loads the world */
#define NFSU2_STAGE0_GOAL_RACE       NFSU2_HASH_DDAY_EVENT_B /* [static] stage 0 goal race hash (DDAY_EVENT_B) */
#define NFSU2_STAGE0_SETTINGS_OBJ    0x00862018u  /* [used] career + 0x72D8 = &stage[0]; the `this` for IncrementStageIfFinished */
#define NFSU2_STAGE_ANNOUNCE_LATCH   0x00863661u  /* [used] set by IncrementCurrentStage */
#define NFSU2_O_CAREER_POS_VALID     0x8744       /* [static] u8: 1 = the saved car position +0x8750 is set */
#define NFSU2_O_CAREER_CARPOS        0x8750       /* [static] vec3 carPosition */
#define NFSU2_O_CAREER_CARANGLE      0x8760       /* [static] saved car heading (u16) used to respawn from a shop */
#define NFSU2_CAREER_POS_VALID       0x00863484u  /* [used] career + 0x8744 */
#define NFSU2_CAREER_CARPOS          0x00863490u  /* [used] career + 0x8750 */
#define NFSU2_CAREER_CARANGLE        0x008634A0u  /* [used] career + 0x8760 */
#define NFSU2_FN_WORLD_LOAD_SPAWN    0x005404A0u  /* [observed] 8 callers; the only runtime reader of the three fields above */
#define NFSU2_FN_WORLD_LOAD_SPAWN_B  0x00540780u  /* [observed] 1 caller; the clone */
#define NFSU2_FN_RETURN_TO_WORLD     0x00552C80u  /* [static] shop exit; tears the shop UI down, 6 callers */
#define NFSU2_FN_ON_RACE_ACCEPTED    0x00541160u  /* [static] Career::541160; same stamp, flag left at 0 */
#define NFSU2_LIVE_CAR_SINGLETON     0x008900ACu  /* [static] >[+0x04] is the live car; +0x60/64/68 position, +0x40C heading */
#define NFSU2_FN_CSHASH              0x0043DB50u  /* [static] string hash function used for career names */
#define NFSU2_FN_FIND_RACE_BY_HASH   0x004FFC90u  /* [static] looks up a CareerRace by its name hash */
#define NFSU2_FN_FIND_RACE_FOR_MARKER 0x00527780u /* [static] the ENGAGE gate: returns a race only if it is in offered[] */
#define NFSU2_FN_REBUILD_OFFERED     0x00527D30u  /* [static] Career::527D30: rebuilds offered[] from the shipped rules; ⚠ overwrites any entry written there */
#define NFSU2_FN_CAREER_REFRESH      0x00533310u  /* [used] Career::533310; what race end calls; rebuild + the icon drop */
#define NFSU2_FN_DROP_ICON_CACHE     0x004F92A0u  /* [used] the other half of a refresh; the map/world icon list is CACHED */
#define NFSU2_ICON_LIST_OBJECT       0x008364D4u  /* [used] map/world icon list object (cached) */
#define NFSU2_FN_LOG_FIND            0x00500B80u  /* [observed] Career::500B80; "is this hash finished": ==1 */
#define NFSU2_FN_LOG_FIND_OR_ADD     0x00512F10u  /* [static] Career::512F10 */
#define NFSU2_FN_LOG_FIND_ENTRY      0x005003B0u  /* [static] finds a progression log entry by hash; 0 if absent */
#define NFSU2_FN_STAGE_INCREMENT     0x00532C60u  /* [static] the only path that advances the career stage */
#define NFSU2_FN_SET_CURRENT_STAGE   0x00528320u  /* [static] the only writer */
#define NFSU2_FN_STAGE_REQ_DONE      0x00513490u  /* [static] the 0x34A16 rule */
#define NFSU2_FN_STAGE_ALL_RACES     0x005130A0u  /* [static] the no-goal rule */
#define NFSU2_FN_SHOULD_SHOW_SHOP    0x00513110u  /* [static] the three clauses */
#define NFSU2_FN_MARKER_PROXIMITY_TICK 0x005EB040u /* [static] C::5EB040; per frame over [0x008900B4][n] */
#define NFSU2_FN_MARKER_ENTER        0x005EAFB0u  /* [static] C::5EAFB0(&result) */
#define NFSU2_FN_MARKER_LEAVE        0x005EAF30u  /* [static] C::5EAF30(marker) */
#define NFSU2_O_C_LASTMARKER         0x9AC        /* [static] enter/leave is edge triggered on this cache */
#define NFSU2_FN_FIRST_MARKER_OF_TYPE_AT 0x005D9C70u /* [static] finds first marker of the masked types at a position */
#define NFSU2_FN_MARKER_AT_POS_TYPE  0x005D9BF0u  /* [observed] linear scan of one marker type at a position */
#define NFSU2_FN_POS_IN_AABB2D       0x0043D410u  /* [static] 2-D point-in-box test (X/Y only, no Z) */
#define NFSU2_FN_POS_IN_POLYGON      0x0043D890u  /* [static] 2-D crossing-number point-in-convex-polygon test */
#define NFSU2_FN_QUERY_MARKER        0x00527800u  /* [static] Career::QueryMarker; one choke point for marker queries */
#define NFSU2_FN_FIND_SHOP_FOR_MARKER 0x004FFE60u /* [static] (marker->hash) walks the 24 shops on +0x3C */
#define NFSU2_FN_MARKER_OBJECTIVE_GATE 0x00532A50u /* [static] with an objective set, only its shop hash passes */
#define NFSU2_FN_MARKER_PUBLISH      0x00532B10u  /* [static] Career::532B10; writes the STAGING fields */
#define NFSU2_FN_SHOP_PROX_COMMIT    0x00514FD0u  /* [static] CareerC00::514FD0; staging -> ACTIVE */
#define NFSU2_FN_SHOP_DIALOG_ACCEPT  0x00499640u  /* [observed] the shop dialog accept arm: reads the active shop and calls shop enter; one caller */
#define NFSU2_O_CAREER_PROX_STAGE    0x8700       /* [static] marker, +0x871C race, +0x8720, +0x8724 shop, +0x8728 */
#define NFSU2_O_CAREER_PROX_ACTIVE   0x8704       /* [static] marker, +0x8708 race, +0x870C shop, +0x8710, +0x8714 */
#define NFSU2_SHOP_PROX_MARKER       0x00863444u  /* [used] == Career+0x8704 */
#define NFSU2_SHOP_PROX_SHOP         0x0086344Cu  /* [used] == Career+0x870C */
#define NFSU2_PROX_STAGE_RACE        0x0086345Cu  /* [used] Career+0x871C: staged CareerRace* of the proximity state */
#define NFSU2_PROX_ACTIVE_RACE       0x00863448u  /* [used] Career+0x8708: committed CareerRace* an accept starts */
#define NFSU2_FN_SHOP_EXTRA_COND     0x00512870u  /* [static] third clause of the should-show-shop test */
#define NFSU2_FN_COUNT_SPONSORS      0x005009E0u  /* [static] per stage, not global */
#define NFSU2_FN_RACE_ICON_GATE      0x00532C20u  /* [static] Career::532C20 */
#define NFSU2_FN_RECALC_ENGAGE       0x00528980u  /* [static] recalculates engage marker state */
#define NFSU2_FN_ENGAGE_UNCOLLECTED  0x00514E10u  /* [static] SmsMessageList */
#define NFSU2_FN_ON_OUTRUN_FINISH    0x00541320u  /* [static] handler run when an outrun race finishes */
#define NFSU2_FN_FIND_CAR_UNLOCK     0x00500250u  /* [static] (carNameHash)->entry */
#define NFSU2_FN_CAR_UNLOCK_RACE     0x005023B0u  /* [static] returns the CareerRace* that unlocks a car */
#define NFSU2_FN_ADD_REPUTATION      0x00513430u  /* [static] CareerStage::Increase RacesFinishedAndAddRep */
#define NFSU2_FN_REPUTATION_AMOUNT   0x00512B50u  /* [static] computes per-race reputation from the winning margin */
#define NFSU2_STR_DDAY_EVENT_B       0x0079AFE0u  /* [static] "DDAY_EVENT_B" */
#define NFSU2_STR_DDAY_EVENT_A       0x0079AFF0u  /* [static] "DDAY_EVENT_A" */
#define NFSU2_SMS_COUNT              0x00838450u  /* [static] number of SMS records in the message table */
#define NFSU2_SMS_BASE               0x00838454u  /* [static] base pointer of the SMS record table */
#define NFSU2_SMS_STRIDE             0x14         /* [static] byte size of one SMS record (0x14) */
#define NFSU2_O_SMS_TYPE             0x02         /* [static] u8; 0x0F = engage */
#define NFSU2_O_SMS_HASH             0x08         /* [static] joins to Marker.hash */
#define NFSU2_FN_SMS_SEND            0x005295F0u  /* [static] SmsMessageList:: SendMessage(this, SmsData*) */
#define NFSU2_FN_SMS_RECEIVED        0x00514CB0u  /* [static] IsMessageAlreadyReceived */
#define NFSU2_FN_GET_SMS_BY_HASH     0x00501310u  /* [static] the save-load inverse */
#define NFSU2_FN_STORE_SMS_DATAS     0x005012F0u  /* [static] sets base and count */
#define NFSU2_O_SMSLIST_COUNT        0x1400       /* [static] u32 count of messages in the inbox */
#define NFSU2_O_SMSLIST_UNREAD       0x1404       /* [static] u32 count of unread messages */
#define NFSU2_O_SMSLIST_NEWMAIL      0x140C       /* [static] u8 new-mail flag */
#define NFSU2_SMSLIST_MAX            0x100        /* [static] inbox capacity (256 messages) */
#define NFSU2_SMS_MSG_STRIDE         0x14         /* [static] inbox entry; +0x00 is the SmsData* */
#define NFSU2_STRING_POOL_SIZE       0x0083842Cu  /* [static] size in bytes of the career string pool (10492) */
#define NFSU2_SMS_LIST_OBJECT        0x00860A60u  /* [used] the `this` the game passes at 0x005289BE */
#define NFSU2_FN_SMS_SEND_FMT        0x00529670u  /* [static] SmsMessageList:: SendMessageFormatted */
#define NFSU2_FN_SMS_GET_SUBJECT     0x005149C0u  /* [static] SmsMessage::GetSubject */
#define NFSU2_FN_SMS_GET_BODY        0x00514B00u  /* [static] SmsMessage::GetBody */
#define NFSU2_O_SMSMSG_DATA          0x00         /* [static] SmsData*; the ONE field the save resolves by name */
#define NFSU2_O_SMSMSG_READ          0x04         /* [static] u8; set by 0x005014C0 */
#define NFSU2_O_SMSMSG_DELETED       0x06         /* [static] u8 deleted flag of an inbox slot */
#define NFSU2_O_SMSMSG_MOVED         0x07         /* [static] u8; set at 0x00514DA5 */
#define NFSU2_O_SMSMSG_BODY_LBL      0x08         /* [static] u32 label hash; GetBody's format string */
#define NFSU2_O_SMSMSG_ARG_LBL       0x0C         /* [static] u32 label hash; the %s BOTH readers substitute */
#define NFSU2_O_SMSMSG_SUBJ_LBL      0x10         /* [static] u32 label hash; GetSubject's format string */
#define NFSU2_LABEL_STRING_ERROR     0xC01A6F63u  /* [used] DEFAULT_STRING_ERROR, the fallback both readers use */
#define NFSU2_FN_SMS_WRITE_SAVE      0x005014F0u  /* [static] SmsMessageList:: WriteToSaveData */
#define NFSU2_FN_SMS_READ_SAVE       0x00514E80u  /* [static] SmsMessageList:: ReadFromSaveData */
#define NFSU2_SMS_SAVE_REC           0x14         /* [static] bytes per slot of the save block */
#define NFSU2_SMS_SAVE_BYTES         0x1409       /* [static] save block size for the inbox: 256*0x14 + 9 */
#define NFSU2_BIN_MONEY_MARKERS      0x00034A1Eu  /* [static] the money-pickup table; 59 records of 0x0C */

/* =====================================================================
 * PART 3 - THE WORLD
 * ===================================================================== */
#define NFSU2_O_PATHS_SEGMENT_COUNT  0x000        /* [static] int, 0x34149 size / 0xDC (reader 0x005D9A90) */
#define NFSU2_O_PATHS_SEGMENTS       0x004        /* [static] nfsu2_path_segment*, into the loaded body */
#define NFSU2_O_PATHS_POINT_COUNT    0x008        /* [static] int, 0x34148 size / 0x18 */
#define NFSU2_O_PATHS_POINTS         0x00C        /* [static] nfsu2_course_point* */
#define NFSU2_O_PATHS_ROUTEDEFS      0x010        /* [static] nfsu2_route_def* */
#define NFSU2_O_PATHS_ROUTE_DEF_COUNT 0x014       /* [static] int, 0x3414C size / 0x110 */
#define NFSU2_O_PATHS_NUMMARKERS     0x434        /* [static] int count of markers in the marker table */
#define NFSU2_O_PATHS_MARKERSSIZE    0x438        /* [static] the bin 0x3414A size */
#define NFSU2_O_PATHS_ALLMARKERS     0x43C        /* [static] Marker*, type-sorted */
#define NFSU2_O_PATHS_BYTYPE         0x440        /* [static] Marker*[22]: first marker of each type; [t+1] ends type t */
#define NFSU2_O_PATHS_BARRIERCOUNT   0x498        /* [static] == NFSU2_BARRIER_COUNT */
#define NFSU2_O_PATHS_BARRIERBASE    0x49C        /* [static] == NFSU2_BARRIER_BASE */
#define NFSU2_PATHS_ROUTE_ID         0x0088F2C0u  /* [static] PathsData + 0x28: the route definition id, the %d of BARRIERS_%d */
#define NFSU2_N_MARKER_TYPES         22           /* [static] number of marker types (22) */

/* [used] world marker record; variable size, stride at +0x42 */
typedef struct nfsu2_marker {
    nfsu2_u32 type;                 /* +0x00 marker type (MARKER_TYPE enum) */
    float     anchorX;              /* +0x04 the marker's own position (X) */
    float     anchorY;              /* +0x08 the marker's own position (Y) */
    float     facingX;              /* +0x0C facing unit vector (X) */
    float     facingY;              /* +0x10 facing unit vector (Y) */
    float     z;                    /* +0x14 ground height at the anchor */
    nfsu2_u32 unk18;                /* +0x18 0, 1 or 2, keyed by marker type */
    nfsu2_u32 unk1C;                /* +0x1C 0 on all 671 markers; no reader traced */
    float     boundMin[2];          /* +0x20 min corner of the vertices' bounding box */
    float     boundMax[2];          /* +0x28 max corner of the vertices' bounding box */
    nfsu2_u32 hash;                 /* +0x30 case-insensitive hash of a name, by marker type */
    nfsu2_s32 gpsDestX;             /* +0x34 GPS destination X, a whole-unit world coordinate */
    nfsu2_s32 gpsDestY;             /* +0x38 GPS destination Y, a whole-unit world coordinate */
    nfsu2_s32 gpsDestZ;             /* +0x3C GPS destination Z, a whole-unit world coordinate */
    nfsu2_s16 numVertices;          /* +0x40 vertex count of the trigger polygon, 4..14 */
    nfsu2_s16 markerStructSize;     /* +0x42 byte stride to the next marker */
    float     vertex[2][2];         /* +0x44 x,y pairs of the convex trigger polygon */
} nfsu2_marker;
NFSU2_ASSERT(marker, sizeof(nfsu2_marker) == 0x54);
#define NFSU2_MARKER_BODYSHOP_AREA   4            /* [static] type 4: shop forecourt viewpoint marker, not a trigger */
#define NFSU2_MARKER_RACE_START      13           /* [static] marker type 13: race start */
#define NFSU2_MARKER_SHOP            14           /* [static] marker type 14: shop trigger */
#define NFSU2_MARKER_SHOWCASE        15           /* [static] marker type 15: showcase */
#define NFSU2_MARKER_TRAFFIC         16           /* [static] marker type 16: traffic */
#define NFSU2_MARKER_NEIGHBOURHOOD   17           /* [static] marker type 17: neighbourhood */
#define NFSU2_MARKER_ENGAGE_TIP_SMS  18           /* [static] marker type 18: engage tip SMS */
#define NFSU2_MARKER_MONEY_PICKUP    19           /* [static] marker type 19: money pickup */
#define NFSU2_MARKER_GARAGE          20           /* [static] marker type 20: garage */
#define NFSU2_MARKER_MASK_ENGAGE     0xE000u      /* [static] types 13|14|15 */
#define NFSU2_WORLD                  0x00890080u  /* [used] pointer to the World object */
#define NFSU2_O_WORLD_NCARS          0x10         /* [static] total number of cars in the world */
#define NFSU2_O_WORLD_NPLAYERCARS    0x14         /* [static] number of player cars in the world */
#define NFSU2_O_WORLD_NRACINGCARS    0x18         /* [static] number of racing cars in the world */
#define NFSU2_O_WORLD_CARS           0x1C         /* [static] array of Car pointers in the world */
#define NFSU2_CAR_SIZE               0x9E0        /* [static] size of the world Car record (0x9E0) */
#define NFSU2_FN_WORLD_SET_TIMESCALE 0x005EA280u  /* [static] World::SetTimeScale(scale, seconds, onExpire, arg), thiscall */
#define NFSU2_FN_WORLD_SCALED_DT     0x005EA360u  /* [static] per-frame consumer */
#define NFSU2_FN_WORLD_SIM_BLOCKED   0x005EA320u  /* [static] pause predicate */
#define NFSU2_FN_WORLD_RESET_CLOCK   0x005FFE70u  /* [static] restore 1.0f, clear */
#define NFSU2_O_WORLD_HOLDTIMER      0xFC         /* [static] float: FREEZE */
#define NFSU2_O_WORLD_PAUSECOUNT     0x100        /* [static] u32 world pause count */
#define NFSU2_O_WORLD_PACEACCUM      0x104        /* [static] float, playback */
#define NFSU2_O_WORLD_TIMESCALE      0x108        /* [static] float, 1.0f = idle */
#define NFSU2_O_WORLD_TIMESCALE_REM  0x10C        /* [static] float, REAL seconds */
#define NFSU2_O_WORLD_TIMER_CB       0x110        /* [static] void(*)(void*) */
#define NFSU2_O_WORLD_TIMER_CBARG    0x114        /* [static] argument passed to the timescale expiry callback */
#define NFSU2_TIMESCALE_SLOW         0x007A5500u  /* [static] stock slow-motion scale, float 0.333 */
#define NFSU2_TIMESCALE_FAST         0x007A5508u  /* [static] stock fast scale, float 2.0 */
#define NFSU2_TIMESCALE_DUR_8S       0x007A54F8u  /* [static] stock timescale duration, float 8.0 seconds */
#define NFSU2_TIMESCALE_DUR_2S       0x007A54FCu  /* [static] stock timescale duration preset: 2.0 seconds (float) */
#define NFSU2_TIMESCALE_DUR_4S       0x007A5504u  /* [static] stock timescale duration preset: 4.0 seconds (float) */
#define NFSU2_FN_PHYS_CREATE_POOLS   0x00598F10u  /* [static] 1 caller 0x0057A650 */
#define NFSU2_PHYS_POOL_N            0x0089E814u  /* [static] instance count */
#define NFSU2_PHYS_POOL_RIGIDBODY    0x0086B2E0u  /* [static] rigid body pool pointer; N+0x20 instances */
#define NFSU2_PHYS_POOL_STEERING     0x0086B2E4u  /* [static] steering pool pointer; N instances */
#define NFSU2_PHYS_POOL_WHEEL        0x0086B2E8u  /* [static] wheel pool pointer; N*4 instances (per wheel) */
#define NFSU2_PHYS_POOL_ENGINE       0x0086B2ECu  /* [static] engine pool pointer; N instances */
#define NFSU2_PHYS_POOL_DRIVETRAIN   0x0086B2F0u  /* [static] drivetrain pool pointer; N instances */
#define NFSU2_PHYS_POOL_AERO         0x0086B2F4u  /* [static] aerodynamics pool pointer; N instances */
#define NFSU2_PHYS_POOL_SUSPENSION   0x0086B2F8u  /* [static] suspension pool pointer; N*4 instances (per wheel) */
#define NFSU2_PHYS_POOL_MELLOVATOR   0x0086B2FCu  /* [static] Mellovator pool pointer; N instances */
#define NFSU2_PHYS_POOL_MELLOWMOVER  0x0086B300u  /* [static] MellowMover pool pointer; N instances */
#define NFSU2_PHYS_POOL_NULLMOVER    0x0086B304u  /* [static] NullMover pool pointer; N instances */
#define NFSU2_PHYS_SIZE_RIGIDBODY    0x210        /* [static] size in bytes of one rigid body pool object */
#define NFSU2_PHYS_SIZE_STEERING     0x0A0        /* [static] size in bytes of one steering pool object */
#define NFSU2_PHYS_SIZE_WHEEL        0x1A0        /* [static] size in bytes of one wheel pool object */
#define NFSU2_PHYS_SIZE_ENGINE       0x0B0        /* [static] size in bytes of one engine pool object */
#define NFSU2_PHYS_SIZE_DRIVETRAIN   0x0F4        /* [static] size in bytes of one drivetrain pool object */
#define NFSU2_PHYS_SIZE_AERO         0x040        /* [static] size in bytes of one aerodynamics pool object */
#define NFSU2_PHYS_SIZE_SUSPENSION   0x0C0        /* [static] size in bytes of one suspension pool object */
#define NFSU2_PHYS_SIZE_MELLOVATOR   0x250        /* [static] size in bytes of one Mellovator pool object */
#define NFSU2_PHYS_SIZE_MELLOWMOVER  0x060        /* [static] size in bytes of one MellowMover pool object */
#define NFSU2_PHYS_SIZE_NULLMOVER    0x00C        /* [static] size in bytes of one NullMover pool object */
#define NFSU2_MENUCARINSTANCE_SIZE   0x8F0        /* [static] the frontend one */
#define NFSU2_O_CAR_DRIVER           0x2C         /* [static] pointer to the car's CarDriver */
#define NFSU2_O_CAR_CONTROLLER       0x30         /* [static] CarDriver+0x08 */
#define NFSU2_O_CAR_DRIVERNO         0x0A         /* [static] driver number field of a car node */
#define NFSU2_O_CAR_DRIVERTYPE       0x24         /* [static] 1 = the player */
#define NFSU2_O_CAR_MOVEMENT         0x28         /* [static] movement field of a car node */
#define NFSU2_O_CAR_MOVER            0x34         /* [static] Mover*, NOT always a PhysicsMover */
#define NFSU2_O_CAR_COLLCTX          0x5C4        /* [static] per-car collision query context (not per chunk) */
#define NFSU2_O_CTX_SECTION          0x008        /* [static] collision context field: the section */
#define NFSU2_O_CTX_NACTIVE          0x2F0        /* [static] count of active registry record pointers in the context */
#define NFSU2_O_CTX_ACTIVE           0x2F4        /* [static] INLINE array of registry RECORD pointers */
#define NFSU2_O_MOVER_BODY           0x20         /* [static] pointer to the mover's RigidBody */
#define NFSU2_O_BODY_TYPENAME        0x0C         /* [static] 8-char type name; a rigid body reads "Rigid" */
#define NFSU2_O_BODY_POS             0x20         /* [static] float[3]. WRITE THIS and zero the velocity to teleport (`warp`) */
#define NFSU2_O_TRAFFICMOVER_POS     0x0C         /* [static] two floats inline */
#define NFSU2_PLAYER_POS             0x0088F234u  /* [used] the player position global; agrees with the car walk */
#define NFSU2_FN_GET_PART_AT_SLOT    0x006102F0u  /* [static] returns the fitted part at a slot: (this, slot) */
#define NFSU2_O_RIDE_PARTS           0x590        /* [static] fitted-part array: 170 u32 refs, one per car slot */
#define NFSU2_N_CAR_SLOT_IDS         170          /* [static] number of car slot ids: 170 */
#define NFSU2_CAR_SLOT_ID_NAMES      0x00802DE8u  /* [used] table of the 170 car slot id names */
#define NFSU2_O_CARTYPE_KEY          0x00         /* [static] car type key string, e.g. "PEUGOT", "CIVIC" */
#define NFSU2_O_CARTYPE_GEOM_LZC     0x60         /* [static] geometry path string CARS\<key>\GEOMETRY.LZC */
#define NFSU2_CAR_PART_TABLE         0x008A1CC0u  /* [used] car part records base; 12167 x 14 bytes (bin 0x34604) */
#define NFSU2_CAR_PART_POOL          0x008A1CB0u  /* [used] part name string pool pointer (bin 0x34606) */
#define NFSU2_CAR_PART_POOL_SIZE     0x008A1CB4u  /* [used] its byte length */
#define NFSU2_CAR_PART_OWNERS        0x008A1CB8u  /* [used] part owner hash array pointer (bin 0x3460B) */
#define NFSU2_CAR_PART_N_OWNERS      0x008A1CBCu  /* [used] number of part owners: 75 */
#define NFSU2_CAR_PART_NAMES         0x008A1CC4u  /* [used] part name record array pointer (bin 0x3460A) */
#define NFSU2_CAR_PART_DB            0x008A2B68u  /* [used] the list head the loader links into, 0x636FB4 */
#define NFSU2_FN_CARPART_LOAD        0x00636BE0u  /* [used] loads the CarPartDB container (0x80034602) */
#define NFSU2_FN_CARPART_UNLOAD      0x0061B460u  /* [static] unloads the CarPartDB container */
#define NFSU2_FN_CARPART_FIND        0x0061BA80u  /* [used] (db, carNameHash, type, hash, ?, prev) */
#define NFSU2_N_CAR_PARTS            12167        /* [observed] bin 0x34604 rows */
#define NFSU2_CAR_PART_STRIDE        14           /* [observed] 0x636F91 add edx,0xe */
#define NFSU2_N_CAR_PART_OWNERS      75           /* [observed] bin 0x3460B / 4 */
#define NFSU2_N_CAR_PART_NAMEREC     1580         /* [observed] bin 0x3460A / 0x24 */
#define NFSU2_N_CAR_PART_ATTRS       4636         /* [observed] bin 0x34605 / 8 */
#define NFSU2_CAR_PART_ATTR_PAINT    0xEBB03E66u  /* [observed] part attribute key marking the paint type */
#define NFSU2_CAR_PART_ATTR_CARBON   0x721AFF7Cu  /* [observed] part attribute key marking the carbon flag */
#define NFSU2_O_CARPART_HASH         0x00         /* [observed] part name hash (u32) */
#define NFSU2_O_CARPART_TYPE         0x04         /* [observed] part type byte (0..68, not a car slot id) */
#define NFSU2_O_CARPART_PACKED       0x05         /* [observed] u8 variant|filter<<5 */
#define NFSU2_O_CARPART_OWNER        0x07         /* [observed] u8 -> owners[] */
#define NFSU2_O_CARPART_ATTR         0x08         /* [observed] u16 attribute cursor into the attribute table */
#define NFSU2_O_CARPART_NAMEREC      0x0C         /* [observed] u16 -> names[] */
#define NFSU2_MARKERPROC_ARRAY       0x008900B4u  /* [used] marker-processing objects, one per local player (2) */
#define NFSU2_MARKERPROC_COUNT       0x008900BCu  /* [static] number of marker-processing objects */
#define NFSU2_O_MARKERPROC_LAST      0x9AC        /* [used] last marker stood in; clear to re-evaluate it */
#define NFSU2_O_MARKERPROC_HUD       0x9A4        /* [used] pointer to the HUD manager */
#define NFSU2_O_MARKERPROC_MESSAGE   0x9B8        /* [used] u32 lang hash to show */
#define NFSU2_O_HUD_REGION_MSG       0x74         /* [used] pointer to the region-message widget */
#define NFSU2_O_REGION_MSG_LATCH     0x24         /* [used] u32 last hash shown */
#define NFSU2_O_REGION_MSG_DRAW_MASK 0x10         /* [used] u64, ANDed with +0x18; no shared bit, no draw */
#define NFSU2_O_REGION_MSG_DRAW_FLAGS 0x18        /* [used] u64, see NFSU2_O_REGION_MSG_DRAW_MASK */
#define NFSU2_FN_REGION_MSG_UPDATE   0x004A9E70u  /* [static] thiscall(widget, C), ret 4; 1 caller */
#define NFSU2_FN_NBH_NAME_FOR_HASH   0x005D3DE0u  /* [static] GetNeighbourhoodName ForHash -> {char*, hash} */
#define NFSU2_FN_TELEPORT_PLAYER     0x00600EE2u  /* [static] caller not traced */
#define NFSU2_GF_PENDING             0x00865484u  /* [used] pending gameflow handler pointer; write it last to fire */
#define NFSU2_GF_ARG                 0x00865488u  /* [used] argument slot passed to the pending gameflow handler */
#define NFSU2_GF_NAME                0x0086548Cu  /* [static] a debug string slot */
#define NFSU2_GF_POST_DRAIN_HOOK     0x00865490u  /* [static] free, never written */
#define NFSU2_GF_BLOCK               0x00865480u  /* [static] containing block */
#define NFSU2_O_GF_PENDING           0x04         /* [static] pending handler pointer; drained twice per frame */
#define NFSU2_O_GF_ARG               0x08         /* [static] handler argument; pushed every call, never written */
#define NFSU2_O_GF_NAME              0x0C         /* [static] debug name string slot of the pending step */
#define NFSU2_O_GF_POST_DRAIN_HOOK   0x10         /* [static] unused per-frame hook; read in GameLoop, never written */
#define NFSU2_O_GF_LOADER_VALID      0x18         /* [static] u8 loader-valid flag */
#define NFSU2_O_GF_LOADER_NAME       0x1C         /* [static] char*, the active loader's name; valid only while +0x18 is set */
#define NFSU2_O_GF_STATE             0x24         /* [static] = GAMEFLOW_STATE */
#define NFSU2_FN_GF_SET_PENDING      0x00577A80u  /* [static] (block,fn,name) */
#define NFSU2_FN_GF_ARM_UNLOAD_FE    0x00578320u  /* [static] arms the unload-frontend step (0x00581A20) */
#define NFSU2_FN_GF_ARM_UNLOAD_TRK   0x005819C0u  /* [static] arms the unload-track step (0x005817D0) */
#define NFSU2_FN_GF_ARM_LOAD_REGION  0x00581020u  /* [static] arms the LoadingRegion step (0x00580EE0) */
#define NFSU2_FN_GF_ARM_SWITCH_TRK   0x005819F0u  /* [static] arms the switch-track step (0x00581820) */
#define NFSU2_GFSTEP_LOAD_FE_P1      0x0057FF10u  /* [static] LoadingFrontEnd */
#define NFSU2_GFSTEP_WAIT_FE         0x00578350u  /* [static] step "Delay wait for Frontend"; its wait is dead */
#define NFSU2_GFSTEP_ENTER_FE        0x00580090u  /* [static] EndGameFlowLoadingFE */
#define NFSU2_GFSTEP_SERVICE_NIS     0x00577F00u  /* [static] self-reinstalling */
#define NFSU2_GFSTEP_LOAD_REGION     0x00580EE0u  /* [static] gameflow step LoadingRegion; thunk to 0x0057F210 */
#define NFSU2_GFSTEP_BEGIN_RACING    0x005782F0u  /* [static] only writer of GAMEFLOW_STATE 6 */
#define NFSU2_GFSTEP_UNLOAD_TRACK    0x005817D0u  /* [static] gameflow step: unload the track */
#define NFSU2_GFSTEP_SWITCH_TRACK    0x00581820u  /* [static] gameflow step: switch the track */
#define NFSU2_GFSTEP_UNLOAD_FE       0x00581A20u  /* [static] UnloadingFrontEnd */
#define NFSU2_FN_GF_ENTER_REGION     0x0057F210u  /* [static] writes state 4 (LOADING_REGION) and builds the RaceCoordinator */
#define NFSU2_FN_REGION_LOADER       0x0057DC60u  /* [static] RegionLoader::LoadHandler, names itself in the gameflow block */
#define NFSU2_FN_TRACK_LOADER        0x0057F2D0u  /* [static] TrackLoader::LoadHandler; sets state 5, holds the free-roam test */
#define NFSU2_FN_GF_ENTER_TRACK      0x00581580u  /* [static] writes gameflow state 5 (LOADING_TRACK) */
#define NFSU2_FN_GF_UNLOAD_TRACK     0x005815C0u  /* [static] the only writer of state 7 (UNLOADING_TRACK) */
#define NFSU2_FN_GF_UNLOAD_REGION    0x00580EF0u  /* [static] the only writer of state 8 (UNLOADING_REGION) */
#define NFSU2_SITE_SWITCH_UNLOAD     0x005818EEu  /* [static] SwitchTrack's unconditional call into state 7, before the name test */
#define NFSU2_SITE_SWITCH_NAMECMP    0x0058194Au  /* [static] SwitchTrack's name compare: same name -> 5, different -> 8 -> 4 */
#define NFSU2_SITE_FREEROAM_TEST     0x0057F3F8u  /* [static] free roam test: trackId % 1000 == 0 (mov ecx,1000; idiv) */
#define NFSU2_FN_ARM_ONESHOT         0x00571070u  /* [static] cdecl(fn, arg): arms the one-shot callback slot, last writer wins */
#define NFSU2_ONESHOT_FN             0x00864F58u  /* [static] one-shot callback: void __cdecl fn(arg), cleared before it runs */
#define NFSU2_ONESHOT_ARG            0x00864F5Cu  /* [static] one-shot callback argument */
#define NFSU2_FN_SERVICE_ONESHOT     0x0057EF60u  /* [static] per-frame resource service; fires the one-shot slot first */
#define NFSU2_WORLD_FREEZE           0x00890084u  /* [static] nonzero holds the world sim each frame; untested */
#define NFSU2_WORLD_STEP             0x00890088u  /* [static] nonzero runs one sim frame despite FREEZE, then cleared; untested */
#define NFSU2_RACECOORD              0x008900D8u  /* [static] RaceCoordinator*; first dword is its state 0..8 */
#define NFSU2_RC_NODE_POOL           0x008900DCu  /* [static] SlotPool* of 8 x 0x10 RaceCoordinator message nodes, fixed size */
#define NFSU2_FN_RC_CTOR             0x00601070u  /* [static] RaceCoordinator constructor, 1 caller (gameflow state 4) */
#define NFSU2_FN_RC_ON_TRACK_LOADED  0x0060A680u  /* [static] RaceCoordinator method run in TrackLoader phase 6; builds session */
#define NFSU2_FN_RC_POST_SYNC        0x00601020u  /* [static] thiscall(msg, arg): queue and drain now unless already draining */
#define NFSU2_FN_RC_POST_DEFERRED    0x005F41E0u  /* [static] thiscall(msg, arg): queue for GameLoop's next drain */
#define NFSU2_FN_RC_DRAIN            0x00600FA0u  /* [static] drains the RaceCoordinator message queue */
#define NFSU2_RC_POOL_NODES          8            /* [static] message nodes in the pool; a ninth undrained post crashes */
#define NFSU2_GPS_MANAGER            0x00838590u  /* [used] GPS manager object */
#define NFSU2_O_GPS_RACEHASH         0x00         /* [static] the pending race the destination was set for */
#define NFSU2_O_GPS_DEST             0x10         /* [static] float[3] destination */
#define NFSU2_O_GPS_MARKERPOS        0x20         /* [static] float[2]: a COPY of the marker's anchor, from marker+0x04/+0x08 */
#define NFSU2_O_GPS_ARRIVED          0x28         /* [static] u8, set by GetState */
#define NFSU2_O_GPS_ACTIVE           0x29         /* [static] u8 isGPS_activated */
#define NFSU2_FN_GPS_PROJECT         0x005010C0u  /* [static] (+0x20/+0x24 -> HUD) */
#define NFSU2_FN_GPS_CLEAR           0x005010E0u  /* [static] the five zero writes */
#define NFSU2_FN_GPS_GETSTATE        0x00501100u  /* [static] GPS get-state; 46 callers */
#define NFSU2_FN_GPS_ISDEST          0x00529410u  /* [static] fild + eps 0.001 */
#define NFSU2_FN_GPS_SETDEST         0x00529480u  /* [static] GPS set-destination; copies a marker road point */
#define NFSU2_FN_GPS_SET_FOR_RACE    0x00532D80u  /* [static] Career::532D80(hash); the ONLY caller of the two above; 4 call sites */
#define NFSU2_FN_FIND_ENGAGE_MARKER  0x004FFC50u  /* [static] FindMarkerTypeD_E_F- WithHash: via 0x5D9C70 with mask 0xE000 */
#define NFSU2_FN_SHOP_MARKER_WALK    0x005001E0u  /* [static] per-shop marker validation; skips shop type 6 */

/* =====================================================================
 * PART 4 - TRACKS AND STREAMING
 * ===================================================================== */
#define NFSU2_RACE_PARAMETERS        0x0089E7A0u  /* [used] race parameters; first dword is the track id */
#define NFSU2_TRACK_INFO             0x00883DACu  /* [used] track info record; +0x8A s16 is the track id */
#define NFSU2_RACE_TYPE              0x0089E7B0u  /* [used] current race type; 0 = free roam */
#define NFSU2_FREEROAM_TRACK_ID      4000         /* [static] engine test: id % 1000 == 0 */
#define NFSU2_O_TRACKINFO_NAME       0x40         /* [static] track name: 7 chars plus NUL */
#define NFSU2_SITE_TRACKNAME_L4RG    0x0057A5F6u  /* [static] code site comparing the track name to "L4RG" */

/* [static] bin-section load/unload handler: {magic, load, unload} */
typedef struct nfsu2_binsection_handler {
    nfsu2_u32 magic;                /* +0x00 */
    nfsu2_ptr loadfunc;             /* +0x04 load callback, int __cdecl (BinSection*) */
    nfsu2_ptr unloadfunc;           /* +0x08 unload callback */
} nfsu2_binsection_handler;
NFSU2_ASSERT(binsection_handler, sizeof(nfsu2_binsection_handler) == 0x0C);

/* [static] bin-section handler map entry; swapping load/unload reloads */
typedef struct nfsu2_binsection_map_entry {
    nfsu2_ptr nextEntry;            /* +0x00 */
    nfsu2_binsection_handler value; /* +0x04 the handler: magic, load and unload functions */
} nfsu2_binsection_map_entry;
NFSU2_ASSERT(binsection_map_entry, sizeof(nfsu2_binsection_map_entry) == 0x10);
#define NFSU2_COLL_HANDLER_ENTRY     0x0088A2ACu  /* [static] binSectionHandlerMagic MapEntry80034130 */
#define NFSU2_O_BSH_MAGIC            0x04         /* [static] handler map entry: section magic */
#define NFSU2_O_BSH_LOAD             0x08         /* [static] handler map entry: load function pointer */
#define NFSU2_O_BSH_UNLOAD           0x0C         /* [static] handler map entry: unload function pointer */
#define NFSU2_MAGIC_COLLISION        0x80034130u  /* [static] the container, not a chunk */
#define NFSU2_MAGIC_STREAM_GEOM      0x80134000u  /* [static] STREAML4RA.BUN geometry */
#define NFSU2_FN_REGISTER_HANDLER    0x0043C0B0u  /* [static] registers a bin section handler in the map */
#define NFSU2_FN_FIND_HANDLER        0x0043C100u  /* [static] FindBinSectionHandler */
#define NFSU2_FN_LOAD_BINSECTION     0x00570D70u  /* [static] LoadBinSection */
#define NFSU2_FN_UNLOAD_BINSECTION   0x00577B10u  /* [static] UnloadBinSection */
#define NFSU2_FN_WALK_CHUNKS         0x00577AB0u  /* [static] unnamed_577AB0 */
#define NFSU2_FN_LOAD_COLL_SECTION   0x005E81C0u  /* [used] LoadBinSection80034130 _3412F */
#define NFSU2_FN_UNLOAD_COLL_SECTION 0x005E8660u  /* [static] unload function of the collision bin section */
#define NFSU2_FN_LOAD_BARRIER_GROUPS 0x005DB2E0u  /* [used] LoadBinSection34108 */
#define NFSU2_FN_STREAM_COMMIT       0x005DAA40u  /* [static] commits a completed async read */
#define NFSU2_FN_STREAM_RELEASE      0x005DF0B0u  /* [static] the unload mirror */
#define NFSU2_FN_COLL_POST_LOAD      0x005E6980u  /* [static] re-attaches waiting query contexts; no stage-dependent fixup */
#define NFSU2_O_CAREER_E1_GATE       0x873F       /* [static] 0 blanks offered[] */
#define NFSU2_O_IS_CAREER_STARTED    0x873C       /* [static] 0 locks the intro NIS; set when the DDay movie ends */
#define NFSU2_FN_PROFILE_CLEAR       0x005346F0u  /* [static] ProfileData::Clear */
#define NFSU2_RESUME_FLAG            0x00836324u  /* [static] read only by the crib MessageHandler */
#define NFSU2_FN_ICON_VISIBLE        0x00533110u  /* [static] the shared gate */
#define NFSU2_FN_MAP_ENTRY_LIST      0x00500EE0u  /* [static] Career::500EE0 */
#define NFSU2_FN_MINIMAP_BUILD       0x004EC950u  /* [static] builds minimap icons; gates on races only */
#define NFSU2_O_CAREER_HAS_CAR       0x873D       /* [static] 1 once a car is owned */
#define NFSU2_O_SHOP_TYPE            0x50         /* [static] 4 == a car lot */
#define NFSU2_FN_RACE_CATEGORY       0x005002E0u  /* [static] CareerRace::Category */
#define NFSU2_FN_SHOP_CATEGORY       0x00500340u  /* [static] maps shop type to a map-icon category */
#define NFSU2_FN_MAPENTRY_CATEGORY   0x00500DE0u  /* [static] MapEntry::Category */
#define NFSU2_FN_CATEGORY_TO_SPRITE  0x004965F0u  /* [static] cat -> table index */
#define NFSU2_FN_ADD_OFFERED         0x005007A0u  /* [static] Career7148:: AddOffered; the counter bump is its only extra */
#define NFSU2_ICON_SPRITE_NAMES      0x007F4348u  /* [static] table of 15 map-icon sprite name strings */
#define NFSU2_O_CAREER_ICON_COUNTS   0x72C8       /* [static] u8[16], write-only */
#define NFSU2_TEX_MINIMAP_CROSS      0xB90F50BBu  /* [static] cshash( "MINIMAP_ICON_CROSS") */
#define NFSU2_TEX_MINIMAP_TICK       0x62BC0DFCu  /* [static] cshash( "MINIMAP_ICON_TICK") */
#define NFSU2_FN_MINIMAP_ICON_ADD    0x004EC8C0u  /* [static] create pass; NO +0x34 test */
#define NFSU2_FN_ICON_RECORD_UPD     0x004AC460u  /* [static] icon record update pass; applies the sponsor mark */
#define NFSU2_FN_WORLDMAP_ICON_UPD   0x00496A40u  /* [static] the DATA_D_%d overlay site */
#define NFSU2_ARENA_SIZE_KB          0x0079DC54u  /* [used] u32[3], {60000,43000,36000} */
#define NFSU2_CARS_BUDGET_KB_2       0x007FA9C8u  /* [used] the second copy */
#define NFSU2_CARS_BUDGET_KB         0x007FA9D4u  /* [used] u32[3], {11000,9000,16000} */
#define NFSU2_O_STREAMER_BUF         0x69C        /* [static] pointer to the streamer arena */
#define NFSU2_O_STREAMER_BUFSZ       0x6A0        /* [static] size of the streamer arena */
#define NFSU2_CAR_NAME_TABLE         0x0086B0C8u  /* [used] car-name table base; 46 entries of {id, name ptr} */
#define NFSU2_CAR_NAME_TABLE_END     0x0086B23Cu  /* [static] end of the car-name table */
#define NFSU2_STR_PLAYER_BARRIERS    0x007A0780u  /* [static] "PLAYER_BARRIERS_%d" */
#define NFSU2_STR_BARRIERS           0x007A0794u  /* [static] barrier group-name format string "BARRIERS_%d" */
#define NFSU2_TRACK_STREAMER         0x0088EB00u  /* [used] track streamer object */
#define NFSU2_O_STREAMER_RECORDS     0x000        /* [static] the record ARRAY: the object's first word */
#define NFSU2_O_STREAMER_COUNT       0x004        /* [static] streamer record count; 393 for L4RA */
#define NFSU2_O_STREAMER_NAME        0x070        /* [static] the bundle path, as a string: e.g. "TRACKS\STREAML4RA.BUN" */
#define NFSU2_O_STREAMER_RESIDENT    0x024        /* [static] counter: tiles resident */
#define NFSU2_O_STREAMER_INFLIGHT    0x028        /* [static] counter: tiles being read */
#define NFSU2_O_STREAMER_WANTED      0x298        /* [static] counter: tiles asked for */
#define NFSU2_STREAM_REC_STRIDE      0x50         /* [static] byte stride of a streamer record */
#define NFSU2_O_STREAMREC_TILE       0x08         /* [static] tile id; top byte is class (0x01 = world tile) */
#define NFSU2_O_STREAMREC_STATE      0x0C         /* [static] 4 when resident */
#define NFSU2_O_STREAMREC_BUFFER     0x44         /* [static] pointer to the record's streamed buffer */
#define NFSU2_O_STREAMREC_SIZE       0x4C         /* [static] size of the record's streamed buffer */
#define NFSU2_FN_DEBUG_BREAK         0x0043BD50u  /* [static] int3; ret: called for an unknown chunk magic */
#define NFSU2_SITE_UNKNOWN_CHUNK_LOAD 0x00577AD3u /* [static] bundle load: no handler claims the chunk -> debug break */
#define NFSU2_SITE_UNKNOWN_CHUNK_UNLOAD 0x00577BFAu /* [static] bundle unload: no handler claims the chunk -> debug break */
#define NFSU2_BINSECTION_BUCKETS     0x00828050u  /* [static] 64 chained buckets */
#define NFSU2_BINSECTION_LOAD_TABLE  0x007FA858u  /* [static] static fallback table of 36 bin section loaders */
#define NFSU2_BINSECTION_UNLOAD_TABLE 0x007FA8E8u /* [static] the parallel table */
#define NFSU2_FN_JDLZ_DECOMPRESS     0x00573700u  /* [static] decompresses JDLZ-compressed .lzc containers */
#define NFSU2_MAGIC_JDLZ             0x5A4C444Au  /* [static] "JDLZ", little-endian */
#define NFSU2_O_JDLZ_VERSION         0x04         /* [observed] u8 version, must be 2 */
#define NFSU2_O_JDLZ_USIZE           0x08         /* [observed] u32 expanded size */
#define NFSU2_O_JDLZ_CSIZE           0x0C         /* [observed] u32 compressed size, the whole file including the header */
#define NFSU2_O_JDLZ_STREAM          0x12         /* [observed] token stream start, after two flag bytes */
#define NFSU2_MAGIC_RAWW             0x57574152u  /* [static] "RAWW" codec tag, version byte 1 */
#define NFSU2_MAGIC_HUFF             0x46465548u  /* [static] "HUFF" codec tag, version byte 1 */
#define NFSU2_MAGIC_COMP             0x504D4F43u  /* [static] "COMP" codec tag, version byte 1 */
#define NFSU2_FN_IS_COMPRESSED       0x00574630u  /* [static] is the buffer a codec tag with its version byte */
#define NFSU2_FN_DECOMPRESS          0x00574670u  /* [static] (src, dst) -> size; dispatches on the codec tag */
#define NFSU2_FN_RESSLOT_FINISH      0x00577DE0u  /* [static] finished read: decompress if tagged, then load the chunks */
#define NFSU2_FN_LOAD_CHUNK_BUFFER   0x00577C70u  /* [static] (&buf, &size, ...): walks a loaded bundle buffer */
#define NFSU2_FN_CREATE_RESSLOT      0x0057CEF0u  /* [static] creates a file read slot (name, a, flags, b, c) */
#define NFSU2_O_RESSLOT_FLAGS        0x10         /* [static] read slot flags, the ctor's third argument */
#define NFSU2_O_RESSLOT_NAME         0x1C         /* [static] read slot file name, char[] */
#define NFSU2_RESSLOT_DECOMPRESS     0x08         /* [static] slot flag: decompress a codec-tagged buffer */
#define NFSU2_MAGIC_TPK_A            0xB3300000u  /* [static] texture pack (TPK) section magic, variant A */
#define NFSU2_MAGIC_TPK_B            0xB3310000u  /* [static] texture pack (TPK) section magic, variant B */
#define NFSU2_MAGIC_TPK_C            0xB3320000u  /* [static] texture pack (TPK) section magic, variant C */
#define NFSU2_MAGIC_TPK_INFO         0x33310004u  /* [static] the texture-info section */
#define NFSU2_TPK_INFO_STRIDE        124          /* [static] from the divide in 0x00494380 */
#define NFSU2_TEXTURE_LOADER         0x0083579Cu  /* [used] the object itself */
#define NFSU2_TEXTURE_PACK_POOL      0x0082DB0Cu  /* [static] pool of texture pack items, one per pack */
#define NFSU2_FN_TPK_PARSE           0x00494380u  /* [static] parses a texture pack; info stride 124 */
#define NFSU2_FN_TPK_FIXUP           0x00494A50u  /* [static] offsets -> pointers */
#define NFSU2_O_TPKINFO_NAME         0x0C         /* [static] texture name string, 24 chars */
#define NFSU2_O_TPKINFO_DATAOFF      0x30         /* [static] data file offset; fixed up into pointer at +0x70 */
#define NFSU2_O_TPKINFO_SIZE         0x38         /* [static] texture-info: data size field; becomes +0x74 after fixup */
#define NFSU2_O_TPKINFO_LOG2W        0x48         /* [static] width = 1 << this */
#define NFSU2_O_TPKINFO_LOG2H        0x49         /* [static] height = 1 << this */
#define NFSU2_GEOMETRY_LOADER        0x0082DBC8u  /* [used] the object itself */
#define NFSU2_FN_GEOMETRY_LOAD       0x0048D910u  /* [static] links the body in */
#define NFSU2_GEOMETRY_LIST_HEAD     0x00830D1Cu  /* [used] self-terminating, like the group list */
#define NFSU2_GEOMETRY_LIST_TAIL     0x00830D20u  /* [used] tail of the global geometry chunk list */
#define NFSU2_TILE_GRID_WIDTH        0x00800DFCu  /* [used] tile grid width in tiles; runtime value, read it live */
#define NFSU2_FN_TILE_ID_TO_SLOT     0x005D3C10u  /* [static] maps a tile id to its tile manager slot */
#define NFSU2_O_COLLSEC_TILEID       0x30         /* [static] u16, in the section */
#define NFSU2_CHUNK_NESTED           0x80000000u  /* [static] id bit: body is a chain */
#define NFSU2_CHUNK_FILL             0x11         /* [static] the alignment fill byte */

/* [static] bundle chunk header {id, size}; NFSU2_CHUNK_NESTED = container */
typedef struct nfsu2_chunk_hdr {
    nfsu2_u32 id;                   /* +0x00 section id */
    nfsu2_u32 size;                 /* +0x04 body bytes after this header */
} nfsu2_chunk_hdr;
NFSU2_ASSERT(chunk_hdr, sizeof(nfsu2_chunk_hdr) == 0x08);
#define NFSU2_BIN_STREAM_ROWS        0x00034110u  /* [static] L4R?.BUN stream rows, nfsu2_stream_row */
#define NFSU2_BIN_ZONES              0x80034150u  /* [static] container 0x34151..0x34155 */
#define NFSU2_BIN_TILE_LIST          0x00034151u  /* [static] one nfsu2_tile_list_hdr */
#define NFSU2_BIN_ZONE_POLYS         0x00034152u  /* [static] variable, 0x24 + 8n */
#define NFSU2_BIN_ZONE_LISTS         0x00034153u  /* [static] nfsu2_zone_list */
#define NFSU2_BIN_TRACK_SECTIONS     0x00034154u  /* [static] nfsu2_track_sections */
#define NFSU2_BIN_ZONE_GROUPS        0x00034155u  /* [static] nfsu2_zone_group */
#define NFSU2_STREAM_ROW_ALIGN       0x800        /* [static] row file offsets */
#define NFSU2_BIN_BARRIER_DESCS      0x00034107u  /* [static] L4R?.BUN barrier descriptors, nfsu2_barrier_desc */
#define NFSU2_BIN_BARRIER_GROUPS     0x00034108u  /* [static] L4R?.BUN barrier groups, align4(0x34 + 2n) each */
#define NFSU2_BIN_BARRIER_REGISTRY   0x0003412Fu  /* [static] L4R?.BUN barrier registry, nfsu2_registry_rec */
#define NFSU2_BIN_PROP_DEFS          0x00034026u  /* [static] L4R?.BUN prop definitions, ALIGNED16, nfsu2_prop_def */
#define NFSU2_BIN_SHAPES             0x80034020u  /* [static] L4R?.BUN container of 0x39200..0x39202 shape triples */
#define NFSU2_FN_LOAD_PROP_DEFS      0x005B0E30u  /* [static] loader of 0x34026 / 0x34027 */
#define NFSU2_FN_LOAD_SHAPES         0x005A1750u  /* [static] loader of the 0x80034020 shape container */
#define NFSU2_PROP_CLASS_NAMES       0x007FC808u  /* [static] char *[19]: the prop class names, CHAIR .. GARBAGE_BAG */
#define NFSU2_ZONE_LIST_MAX          72           /* [static] nfsu2_zone_list.section[] */
#define NFSU2_TILE_LIST_SLOTS        400          /* [static] u16 numbers, zero-padded */
#define NFSU2_BIN_SHAPE_HEAD         0x00039200u  /* [static] nfsu2_shape_head */
#define NFSU2_BIN_SHAPE_VERTS        0x00039201u  /* [static] nfsu2_shape_vert */
#define NFSU2_BIN_SHAPE_INDICES      0x00039202u  /* [static] u16 neighbour lists */
#define NFSU2_SHAPE_LIST             0x0086B598u  /* [static] every loaded head */
#define NFSU2_SHAPE_TYPE_HULL        1            /* [static] nfsu2_shape_head.type */
#define NFSU2_FN_UNLOAD_SHAPES       0x005A1860u  /* [static] unlinks */
#define NFSU2_FN_FREE_SHAPE          0x005A1920u  /* [static] frees a heap-made hull */
#define NFSU2_FN_FIND_SHAPE          0x005A18C0u  /* [static] (key, const float *offset) -> the first head with that key */
#define NFSU2_FN_SHAPE_VERTEX        0x005A1970u  /* [static] (i, out) minus the offset */
#define NFSU2_FN_SHAPE_BOUNDS        0x005A19F0u  /* [static] box over every vertex */
#define NFSU2_FN_SHAPE_SUPPORT       0x005AFBA0u  /* [static] GJK support, type 1 */
#define NFSU2_FN_GJK_DISTANCE        0x005B3390u  /* [static] switches on +0x10 */
#define NFSU2_FN_BODY_BOUNDS         0x005AE520u  /* [static] a body's bounds and radius from the vertices */
#define NFSU2_FN_PROP_BODY_CTOR      0x005B1540u  /* [static] Smokeable ctor: FindShape(def +0x80, body +0x1F0) */
#define NFSU2_FN_CAR_BODY_CTOR       0x005AEC20u  /* [static] car collision body: its _CV shape, else a box */
#define NFSU2_FN_CAR_KIT_SHAPE       0x0061C320u  /* [static] car shape key: the body kit "CV" attribute, else type + "_CV" */
#define NFSU2_FN_CAR_TYPE_SHAPE      0x00610310u  /* [static] car shape key: cshash(type + "_CV") */

/* [static] collision shape head 0x39200: a convex hull, found by key */
typedef struct nfsu2_shape_head {
    nfsu2_u32 next, prev;           /* +0x00 runtime links */
    nfsu2_u8  stale08[8];           /* +0x08 stale on disk */
    nfsu2_u32 type;                 /* +0x10 NFSU2_SHAPE_TYPE_HULL (written at load) */
    nfsu2_u32 nVerts;               /* +0x14 rewritten at load from the 0x39201 size / 0x30 */
    nfsu2_u32 key;                  /* +0x18 cshash(name), not recomputed */
    char      name[0x20];           /* +0x1C NUL-filled; read by nothing */
    nfsu2_u16 nIndices;             /* +0x3C rewritten at load from the 0x39202 size >> 1 */
    nfsu2_u8  hasOffset;            /* +0x3E runtime: 0 at load, 1 once NFSU2_FN_FIND_SHAPE is given an offset */
    nfsu2_u8  pad3F;                /* +0x3F stale on disk */
    float     offset[3];            /* +0x40 runtime: the owner's centre of mass, subtracted from every vertex */
    nfsu2_u32 pad4C;                /* +0x4C 0 */
    nfsu2_ptr indices;              /* +0x50 runtime: the 0x39202 u16s */
    nfsu2_ptr verts;                /* +0x54 runtime: the 0x39201 records */
} nfsu2_shape_head;
NFSU2_ASSERT(shape_head, sizeof(nfsu2_shape_head) == 0x58);

/* [static] collision shape vertex 0x39201, with its hull neighbour list */
typedef struct nfsu2_shape_vert {
    nfsu2_u32 next, prev;           /* +0x00 runtime queue of the support search */
    nfsu2_u16 nNeighbours;          /* +0x08 0 = not a hull vertex */
    nfsu2_u16 firstNeighbour;       /* +0x0A into the u16 list */
    nfsu2_u16 self;                 /* +0x0C own index on the hull, else 0 */
    nfsu2_u16 stamp;                /* +0x0E runtime visit stamp */
    float     pos[3];               /* +0x10 model space (cars: x forward, z up) */
    float     w;                    /* +0x1C 0 */
    float     dotCache;             /* +0x20 runtime: dot(pos, direction) */
    nfsu2_u8  stale24[12];          /* +0x24 stale on disk */
} nfsu2_shape_vert;
NFSU2_ASSERT(shape_vert, sizeof(nfsu2_shape_vert) == 0x30);

/* [observed] L4R?.BUN 0x34110 row: one section's chunk chain in STREAML4R?.BUN */
typedef struct nfsu2_stream_row {
    char      name[8];              /* +0x00 "" */
    nfsu2_u32 number;               /* +0x08 section number */
    nfsu2_u32 unk0C;                /* +0x0C 0 on disk */
    nfsu2_u32 present;              /* +0x10 1 */
    nfsu2_u32 fileOffset;           /* +0x14 into STREAML4R?.BUN, 0x800- aligned */
    nfsu2_u32 size;                 /* +0x18 bytes of the chain */
    nfsu2_u32 sizeNoTex;            /* +0x1C size minus the bodies of the row's 0xB3320000 chunks */
    nfsu2_u32 key;                  /* +0x20 class base + number */
    float     cx, cy;               /* +0x24 centre */
    float     radius;               /* +0x2C 0 on the X / Y / Z rows */
    nfsu2_u32 unk30;                /* +0x30 */
    nfsu2_u32 runtime34[7];         /* +0x34 runtime */
} nfsu2_stream_row;
NFSU2_ASSERT(stream_row, sizeof(nfsu2_stream_row) == 0x50);

/* [static] L4R?.BUN 0x34151 head: grid width, tile count; u16 numbers follow */
typedef struct nfsu2_tile_list_hdr {
    nfsu2_u32 gridWidth;            /* +0x00 20 */
    nfsu2_u32 count;                /* +0x04 259 in L4RA */
} nfsu2_tile_list_hdr;
NFSU2_ASSERT(tile_list_hdr, sizeof(nfsu2_tile_list_hdr) == 0x08);

/* [static] L4R?.BUN 0x34152 zone polygon head; nPts {x, y} follow */
typedef struct nfsu2_zone_poly_hdr {
    nfsu2_u32 next, prev;           /* +0x00 runtime */
    nfsu2_s16 number;               /* +0x08 zone number */
    nfsu2_s16 nPts;                 /* +0x0A vertex count */
    float     box[4];               /* +0x0C min x, min y, max x, max y */
    float     cx, cy;               /* +0x1C centre */
} nfsu2_zone_poly_hdr;
NFSU2_ASSERT(zone_poly_hdr, sizeof(nfsu2_zone_poly_hdr) == 0x24);

/* [static] L4R?.BUN 0x34153: the sections drawn in one zone */
typedef struct nfsu2_zone_list {
    nfsu2_u32 next, prev;           /* +0x00 runtime */
    nfsu2_s16 number;               /* +0x08 zone number (the 0x34152 polygon) */
    nfsu2_u16 unk0A;                /* +0x0A */
    nfsu2_ptr polygon;              /* +0x0C runtime: the matching polygon */
    nfsu2_s32 count;                /* +0x10 entries used */
    nfsu2_s16 section[NFSU2_ZONE_LIST_MAX]; /* +0x14 section numbers */
} nfsu2_zone_list;
NFSU2_ASSERT(zone_list, sizeof(nfsu2_zone_list) == 0xA4);
#define NFSU2_FN_WANTED_SECTIONS     0x005E5110u  /* [static] the always-wanted sections: X0/Y0/Z0, the track list, extras */
#define NFSU2_FN_SET_WANTED_SECTIONS 0x005DACB0u  /* [static] (list, n, slot): sets one slot's wanted sections */
#define NFSU2_TRACK_SECTION_LISTS    0x00883E98u  /* [static] list head of the 0x34154 records */
#define NFSU2_ZONE_GROUP_LISTS       0x00883E90u  /* [static] list head of the 0x34155 records */
#define NFSU2_ZONE_LISTS             0x00883E80u  /* [static] list head of the 0x34153 records */

/* [static] L4R?.BUN 0x34154: extra sections loaded for one track */
typedef struct nfsu2_track_sections {
    nfsu2_u32 next, prev;           /* +0x00 runtime */
    nfsu2_s32 trackId;              /* +0x08 */
    nfsu2_s32 count;                /* +0x0C entries used */
    nfsu2_s16 section[8];           /* +0x10 section numbers */
} nfsu2_track_sections;
NFSU2_ASSERT(track_sections, sizeof(nfsu2_track_sections) == 0x20);

/* [static] L4R?.BUN 0x34155: named zone group, loaded together */
typedef struct nfsu2_zone_group {
    nfsu2_u32 next, prev;           /* +0x00 runtime */
    char      name[0x10];           /* +0x08 "CC1" */
    nfsu2_s16 nZones;               /* +0x18 */
    nfsu2_s16 zone[16];             /* +0x1A zone numbers */
    nfsu2_s16 nExtra;               /* +0x3A */
    nfsu2_s16 extra[8];             /* +0x3C section numbers */
} nfsu2_zone_group;
NFSU2_ASSERT(zone_group, sizeof(nfsu2_zone_group) == 0x4C);
#define NFSU2_BIN_POSMAPS            0x8003B600u  /* [static] position-parameter maps: 13 x 0x8003B601 */
#define NFSU2_BIN_POSMAP             0x8003B601u  /* [static] one position-parameter map */
#define NFSU2_BIN_POSMAP_HEAD        0x0003B602u  /* [static] map head, nfsu2_posmap_head */
#define NFSU2_BIN_POSMAP_TYPES       0x0003B603u  /* [static] u32 field types, NFSU2_POSMAP_FIELD_* */
#define NFSU2_BIN_POSMAP_OFFSETS     0x0003B604u  /* [static] s32 field byte offsets, < 0 skipped */
#define NFSU2_BIN_POSMAP_RECORDS     0x0003B605u  /* [static] the palette: recordCount x stride bytes */
#define NFSU2_BIN_POSMAP_TREE8       0x0003B607u  /* [static] quadtree, u8 nodes (nodeCount <= 256) */
#define NFSU2_BIN_POSMAP_TREE16      0x0003B608u  /* [static] quadtree, u16 nodes (nodeCount > 256) */
#define NFSU2_POSMAP_TREE8_MAX       256          /* [static] u8 tree iff nodeCount <= this */
#define NFSU2_POSMAP_CELL            40           /* [static] map grid unit; boxes are squares of 40 * 2^n */
#define NFSU2_POSMAP_FIELD_FLOAT     0            /* [static] field type: float, lerped */
#define NFSU2_POSMAP_FIELD_INT       1            /* [static] field type: int, lerped then truncated */
#define NFSU2_FN_LOAD_POSMAPS        0x0060B810u  /* [static] loads 0x8003B600 and binds the parameter objects by hash */
#define NFSU2_FN_UNLOAD_POSMAPS      0x0060BAC0u  /* [static] unloads 0x8003B600 */
#define NFSU2_FN_POSMAP_PARSE        0x005FA3B0u  /* [static] parses one 0x8003B601; drops a child whose size mismatches */
#define NFSU2_FN_POSMAP_SAMPLE       0x005FA4E0u  /* [static] (x, y) -> the record of the leaf containing it */
#define NFSU2_FN_POSMAP_WALK8        0x005F0930u  /* [static] quadtree walk, u8 nodes */
#define NFSU2_FN_POSMAP_WALK16       0x005F0A30u  /* [static] quadtree walk, u16 nodes */
#define NFSU2_FN_POSPARAM_CTOR       0x0060B780u  /* [static] parameter object constructor (name), 0x1C bytes */
#define NFSU2_FN_POSPARAM_SMOOTH_CTOR 0x0060B7E0u /* [static] smoothed parameter object constructor, 0x30 bytes */
#define NFSU2_FN_POSPARAM_UPDATE     0x005FA540u  /* [static] base update (x, y): points at the sampled record */
#define NFSU2_FN_POSPARAM_SMOOTH_UPDATE 0x005FA660u /* [static] smoothed update (x, y, blendDist) */
#define NFSU2_FN_POSPARAM_BLEND      0x005FA570u  /* [static] buf = t*new + (1-t)*buf per field */
#define NFSU2_FN_POSPARAM_SMOOTH_BIND 0x005F0C10u /* [static] smoothed bind: allocates the blend buffer */
#define NFSU2_FN_POSPARAM_FLOAT      0x005F0B40u  /* [static] GetFloat(i): field i of the record, or 0 */
#define NFSU2_FN_POSPARAM_INT        0x005F0B80u  /* [static] GetInt(i): field i of the record, or 0 */
#define NFSU2_FN_VIEW_SAMPLE_POS     0x005F0C50u  /* [static] (view) -> the camera x, y the visual maps sample at */
#define NFSU2_VT_POSPARAM            0x007A6398u  /* [static] vtable, parameter object (no blending) */
#define NFSU2_VT_POSPARAM_SMOOTH     0x007A653Cu  /* [static] vtable, smoothed parameter object */
#define NFSU2_POSMAP_GROUPS          0x0089E844u  /* [static] list head of the loaded maps (nfsu2_posmap_group) */
#define NFSU2_POSPARAM_LIST          0x0089E838u  /* [static] list head of the registered parameter objects */
#define NFSU2_POSPARAM_AMBIENCE      0x0082C710u  /* [static] Ambience parameter: ambience id 0..20 */
#define NFSU2_POSPARAM_VOLUMES       0x0082BEA0u  /* [static] Volumes parameter: 0..-12, only L4RB */
#define NFSU2_POSPARAM_REVERB        0x0082C5E8u  /* [static] Reverb parameter: preset, unused, level */
#define NFSU2_POSPARAM_RAIN          0x008A1F28u  /* [static] Rain parameter: intensity, duty */
#define NFSU2_POSPARAM_WIND          0x008A3180u  /* [static] Wind parameter: f1 = direction in degrees */
#define NFSU2_POSPARAM_HORIZON_FOG   0x0088A2C0u  /* [static] Horizon Fog Visibility parameter (smoothed pair) */
#define NFSU2_POSPARAM_SUNRISE_TINT  0x0088EA08u  /* [static] Sunrise Screen Tint parameter, 7 floats (smoothed pair) */
#define NFSU2_POSPARAM_NIGHT_TINT    0x0088F210u  /* [static] Night Screen Tint parameter, 7 floats (smoothed pair) */
#define NFSU2_POSPARAM_NORMAL_FOG    0x008A1E90u  /* [static] Normal Fog parameter, 8 floats (smoothed pair) */
#define NFSU2_POSPARAM_NIGHT_FOG     0x008A31F0u  /* [static] Night Normal Fog parameter, 8 floats (smoothed pair) */
#define NFSU2_POSPARAM_RAIN_FOG      0x008A1E30u  /* [static] Night Raining Fog parameter, 8 floats (smoothed pair) */
#define NFSU2_POSPARAM_FOG_BLEND     0x008A3250u  /* [static] Fog Blend Distance parameter (pair, 0x1C apart) */
#define NFSU2_FN_AUDIO_POSMAPS       0x0046B330u  /* [static] reads Ambience and Volumes into the audio listener */
#define NFSU2_FN_REVERB_POSMAP       0x0047C6D0u  /* [static] reads Reverb: preset, else 9 in game, 0 in the frontend */
#define NFSU2_FN_RAIN_POSMAP         0x0061E380u  /* [static] reads Rain: f0 when f1 passes a cosine duty test, else 0 */
#define NFSU2_FN_WIND_POSMAP         0x006136B0u  /* [static] reads Wind: f1 degrees -> the wind vector */
#define NFSU2_FN_HORIZON_FOG_POSMAP  0x005DB900u  /* [static] reads Horizon Fog Visibility into every type-6 glare source */
#define NFSU2_FN_TINT_POSMAPS        0x005D77F0u  /* [static] reads the tints, blended by the day/night weight */
#define NFSU2_FN_DAY_NIGHT_WEIGHT    0x0060FA80u  /* [static] day/night weight w */
#define NFSU2_FN_FOG_POSMAPS         0x00614300u  /* [static] reads the fog maps into NFSU2_FOG_BLOCK */
#define NFSU2_FOG_BLOCK              0x0089E850u  /* [static] fog parameters: start, density, colour */
#define NFSU2_FOG_OVERRIDE           0x008A1D70u  /* [static] non-zero: constant fog replaces the maps */
#define NFSU2_HASH_POSMAP_AMBIENCE   0x3B055833u  /* [static] map hash "Ambience" */
#define NFSU2_HASH_POSMAP_REVERB     0x79B2E325u  /* [static] map hash "Reverb" */
#define NFSU2_HASH_POSMAP_UNNAMED    0x7A52D316u  /* [static] map hash, name unknown; empty in every world */
#define NFSU2_HASH_POSMAP_VOLUMES    0xFA9F8DAAu  /* [static] map hash "Volumes" */
#define NFSU2_HASH_POSMAP_SUNRISE_TINT 0x2D6C6D87u /* [static] map hash "Sunrise Screen Tint" */
#define NFSU2_HASH_POSMAP_NIGHT_TINT 0xEFB65DB8u  /* [static] map hash "Night Screen Tint" */
#define NFSU2_HASH_POSMAP_RAIN       0x001C8929u  /* [static] map hash "Rain" */
#define NFSU2_HASH_POSMAP_WIND       0x001F69B1u  /* [static] map hash "Wind" */
#define NFSU2_HASH_POSMAP_NORMAL_FOG 0x1DA6ACA4u  /* [static] map hash "Normal Fog" */
#define NFSU2_HASH_POSMAP_NIGHT_FOG  0xAFF712DEu  /* [static] map hash "Night Normal Fog" */
#define NFSU2_HASH_POSMAP_RAIN_FOG   0xD105AF5Du  /* [static] map hash "Night Raining Fog" */
#define NFSU2_HASH_POSMAP_FOG_BLEND  0x54F62E8Bu  /* [static] map hash "Fog Blend Distance" */
#define NFSU2_HASH_POSMAP_HORIZON_FOG 0x990538ACu /* [static] map hash "Horizon Fog Visibility" */

/* [static] position map head, chunk 0x3B602 (0x24) */
typedef struct nfsu2_posmap_head {
    nfsu2_u32 hash;                 /* +0x00 cshash of the map name */
    float     minX, minY;           /* +0x04 box min x, y (a square on the 40 grid) */
    float     maxX, maxY;           /* +0x0C box max x, y */
    nfsu2_u32 nodeCount;            /* +0x14 quadtree nodes, 0 = no tree */
    nfsu2_u32 recordCount;          /* +0x18 palette records */
    nfsu2_u32 stride;               /* +0x1C bytes per record, 4 * fieldCount */
    nfsu2_u32 fieldCount;           /* +0x20 fields per record */
} nfsu2_posmap_head;
NFSU2_ASSERT(posmap_head, sizeof(nfsu2_posmap_head) == 0x24);

/* [static] quadtree node, u8: child[0] == 0 is a leaf of record child[1] */
typedef struct nfsu2_posmap_node8 {
    nfsu2_u8  child[4];             /* +0x00 children by quadrant 2*(x>=mid)+(y>=mid), or leaf */
} nfsu2_posmap_node8;
NFSU2_ASSERT(posmap_node8, sizeof(nfsu2_posmap_node8) == 4);

/* [static] quadtree node, u16: child[0] == 0 is a leaf of record child[1] */
typedef struct nfsu2_posmap_node16 {
    nfsu2_u16 child[4];             /* +0x00 children by quadrant 2*(x>=mid)+(y>=mid), or leaf */
} nfsu2_posmap_node16;
NFSU2_ASSERT(posmap_node16, sizeof(nfsu2_posmap_node16) == 8);

/* [static] runtime record of one loaded map (0x28) */
typedef struct nfsu2_posmap_group {
    nfsu2_u32 next, prev;           /* +0x00 runtime links */
    nfsu2_ptr head;                 /* +0x08 nfsu2_posmap_head */
    nfsu2_ptr types;                /* +0x0C 0x3B603 */
    nfsu2_ptr offsets;              /* +0x10 0x3B604 */
    nfsu2_ptr records;              /* +0x14 0x3B605 */
    nfsu2_ptr tree8;                /* +0x18 0x3B607, else 0 */
    nfsu2_ptr tree16;               /* +0x1C 0x3B608, else 0 */
    nfsu2_u32 bound[2];             /* +0x20 list of the bound parameter objects */
} nfsu2_posmap_group;
NFSU2_ASSERT(posmap_group, sizeof(nfsu2_posmap_group) == 0x28);
#define NFSU2_BIN_SCENERY_SECTION    0x80034100u  /* [static] scenery section container */
#define NFSU2_BIN_SCENERY_HDR        0x00034101u  /* [static] ALIGNED16, nfsu2_scenery_section_hdr */
#define NFSU2_BIN_SCENERY_INFO       0x00034102u  /* [static] nfsu2_scenery_info */
#define NFSU2_BIN_SCENERY_INST       0x00034103u  /* [static] ALIGNED16 instances */
#define NFSU2_BIN_SCENERY_TREE       0x00034104u  /* [static] nfsu2_scenery_node */
#define NFSU2_BIN_SCENERY_LINKS      0x00034105u  /* [static] nfsu2_scenery_link */
#define NFSU2_BIN_PRECULL            0x00034106u  /* [static] nfsu2_precull_block */

/* [static] scenery section header 0x34101 (ALIGNED16); counts set at load */
typedef struct nfsu2_scenery_section_hdr {
    nfsu2_u32 unk00[3];             /* +0x00 0 on disk */
    nfsu2_u32 number;               /* +0x0C section number */
    nfsu2_u32 unk10[2];             /* +0x10 0 on disk */
    nfsu2_ptr models;               /* +0x18 runtime: 0x34102 body, count +0x1C */
    nfsu2_u32 nModels;              /* +0x1C runtime */
    nfsu2_ptr instances;            /* +0x20 runtime: 0x34103, count +0x24 */
    nfsu2_u32 nInstances;           /* +0x24 runtime */
    nfsu2_ptr tree;                 /* +0x28 runtime: 0x34104, count +0x2C */
    nfsu2_u32 nTree;                /* +0x2C runtime */
    nfsu2_ptr precull;              /* +0x30 runtime: 0x34106, count +0x34 */
    nfsu2_u32 nPrecull;             /* +0x34 runtime */
    nfsu2_u32 unk38;                /* +0x38 0 on disk */
} nfsu2_scenery_section_hdr;
NFSU2_ASSERT(scenery_section_hdr, sizeof(nfsu2_scenery_section_hdr) == 0x3C);

/* [static] scenery box-tree node 0x34104, five children */
typedef struct nfsu2_scenery_node {
    float     box[6];               /* +0x00 min xyz, max xyz */
    nfsu2_s16 count;                /* +0x18 children used */
    nfsu2_s16 child[5];             /* +0x1A negative: a node */
} nfsu2_scenery_node;
NFSU2_ASSERT(scenery_node, sizeof(nfsu2_scenery_node) == 0x24);

/* [static] 0x34105: barrier descriptor -> scenery instance */
typedef struct nfsu2_scenery_link {
    nfsu2_u16 desc;                 /* +0x00 barrier descriptor index */
    nfsu2_u16 instance;             /* +0x02 instance index in this section */
} nfsu2_scenery_link;
NFSU2_ASSERT(scenery_link, sizeof(nfsu2_scenery_link) == 0x04);

/* [static] 0x34106 precull bitset, 1024 bits */
typedef struct nfsu2_precull_block {
    nfsu2_u32 bits[32];             /* +0x00 1024 bits */
} nfsu2_precull_block;
NFSU2_ASSERT(precull_block, sizeof(nfsu2_precull_block) == 0x80);
#define NFSU2_BIN_COLL_HDR           0x00034131u  /* [static] ALIGNED16, nfsu2_coll_tile_hdr */
#define NFSU2_BIN_COLL_OBJECTS       0x00034134u  /* [static] nfsu2_coll_object */
#define NFSU2_BIN_COLL_ENTRIES       0x00034136u  /* [static] nfsu2_coll_entry */
#define NFSU2_BIN_COLL_CELLS         0x00034137u  /* [static] nfsu2_coll_cell */
#define NFSU2_COLL_CELL_SIZE         32           /* [static] world units */

/* [static] collision tile file header 0x34131 (ALIGNED16) */
typedef struct nfsu2_coll_tile_hdr {
    nfsu2_u16 number;               /* +0x00 == the stream row number */
    nfsu2_u8  unk02;                /* +0x02 runtime */
    nfsu2_u8  unk03;                /* +0x03 */
    nfsu2_u16 gridW, gridH;         /* +0x04 cells */
    float     originX, originY;     /* +0x08 cell (0,0) corner */
    float     min[3];               /* +0x10 box */
    nfsu2_u32 pad1C;                /* +0x1C */
    float     max[3];               /* +0x20 */
    nfsu2_u32 pad2C;                /* +0x2C */
} nfsu2_coll_tile_hdr;
NFSU2_ASSERT(coll_tile_hdr, sizeof(nfsu2_coll_tile_hdr) == 0x30);

/* [static] collision cell entry 0x34136 {object, sub-cell mask} */
typedef struct nfsu2_coll_entry {
    nfsu2_u16 object;               /* +0x00 index into 0x34134 */
    nfsu2_u16 mask;                 /* +0x02 bit (suby << 2) | subx: sub-cells */
} nfsu2_coll_entry;
NFSU2_ASSERT(coll_entry, sizeof(nfsu2_coll_entry) == 0x04);

/* [static] collision grid cell 0x34137 {first, count} */
typedef struct nfsu2_coll_cell {
    nfsu2_u16 first;                /* +0x00 into 0x34136 */
    nfsu2_u16 count;                /* +0x02 */
} nfsu2_coll_cell;
NFSU2_ASSERT(coll_cell, sizeof(nfsu2_coll_cell) == 0x04);
#define NFSU2_BIN_SOLID_LIST_HDR     0x00134002u  /* [static] nfsu2_solid_list_hdr, one per list */
#define NFSU2_BIN_SOLID_LIST_HASHES  0x00134003u  /* [static] nfsu2_hash_ref */
#define NFSU2_BIN_SOLID_HDR          0x00134011u  /* [static] ALIGNED16, nfsu2_solid_hdr, then the name */
#define NFSU2_BIN_SOLID_TEXTURES     0x00134012u  /* [static] nfsu2_hash_ref */
#define NFSU2_BIN_SOLID_LIGHTMATS    0x00134013u  /* [static] nfsu2_hash_ref */
#define NFSU2_BIN_SOLID_MARKERS      0x0013401Au  /* [static] ALIGNED16, nfsu2_solid_marker */
#define NFSU2_BIN_SOLID_FILE_INDEX   0x00134004u  /* [static] nfsu2_solid_entry, CARS */
#define NFSU2_BIN_SEAM_HEAD          0x00134017u  /* [static] nfsu2_seam_head, CARS */
#define NFSU2_BIN_SEAM_NORMALS       0x00134018u  /* [static] nfsu2_seam_normal, CARS */
#define NFSU2_BIN_SEAM_VERTICES      0x00134019u  /* [static] nfsu2_seam_vertex, CARS */
#define NFSU2_BIN_MESH               0x80134100u  /* [static] solid mesh container */
#define NFSU2_BIN_MESH_INFO          0x00134900u  /* [static] ALIGNED16, nfsu2_mesh_info */
#define NFSU2_BIN_MESH_VERTICES      0x00134B01u  /* [static] 0x80-aligned */
#define NFSU2_BIN_MESH_GROUPS        0x00134B02u  /* [static] ALIGNED16, nfsu2_shading_group */
#define NFSU2_BIN_MESH_INDICES       0x00134B03u  /* [static] ALIGNED16, u16 x 3n */
#define NFSU2_MESH_F_VERTEX36        0x4180u      /* [static] mesh flags & this: 36-byte vertices, else 24 */

/* [static] {hash, 0} pair: solid, texture and light-material lists */
typedef struct nfsu2_hash_ref {
    nfsu2_u32 hash;                 /* +0x00 */
    nfsu2_u32 zero;                 /* +0x04 0 on disk */
} nfsu2_hash_ref;
NFSU2_ASSERT(hash_ref, sizeof(nfsu2_hash_ref) == 0x08);

/* [static] solid list header 0x134002: version, count, source path */
typedef struct nfsu2_solid_list_hdr {
    nfsu2_u32 unk00[2];             /* +0x00 0 on disk */
    nfsu2_u32 version;              /* +0x08 0x1D */
    nfsu2_u32 nSolids;              /* +0x0C */
    char      path[0x38];           /* +0x10 "Location4\\RegionA\\Pipeline\\..." */
    char      section[0x20];        /* +0x48 "" */
    nfsu2_u32 unk68;                /* +0x68 */
    nfsu2_u32 unk6C;                /* +0x6C */
    nfsu2_u32 unk70;                /* +0x70 0x80 */
    nfsu2_u32 unk74[7];             /* +0x74 */
} nfsu2_solid_list_hdr;
NFSU2_ASSERT(solid_list_hdr, sizeof(nfsu2_solid_list_hdr) == 0x90);

/* [static] solid header 0x134011 (ALIGNED16); name follows to chunk end */
typedef struct nfsu2_solid_hdr {
    nfsu2_u32 unk00[3];             /* +0x00 0 on disk */
    nfsu2_u8  version;              /* +0x0C 0x16 */
    nfsu2_u8  loaded;               /* +0x0D runtime: 1 */
    nfsu2_u16 flags;                /* +0x0E 0x100 / 0x200 set at load */
    nfsu2_u32 hash;                 /* +0x10 what scenery lodHash[] names */
    nfsu2_u32 nTriangles;           /* +0x14 use nfsu2_mesh_info.nTriangles */
    nfsu2_u8  unk18;                /* +0x18 */
    nfsu2_u8  nTextures;            /* +0x19 0x134012 entries */
    nfsu2_u8  nLightMats;           /* +0x1A 0x134013 entries */
    nfsu2_u8  nMarkers;             /* +0x1B runtime: from the 0x13401A size */
    nfsu2_u32 unk1C;                /* +0x1C */
    float     min[3];               /* +0x20 model-space box */
    nfsu2_u32 pad2C;                /* +0x2C */
    float     max[3];               /* +0x30 */
    nfsu2_u32 pad3C;                /* +0x3C */
    float     matrix[16];           /* +0x40 identity or a placement */
    nfsu2_u32 runtime80[5];         /* +0x80 runtime pointers / list links */
    float     unk94, unk98;         /* +0x94 */
    nfsu2_u32 unk9C;                /* +0x9C */
    nfsu2_u32 zeroA0;               /* +0xA0 0 on disk */
} nfsu2_solid_hdr;
NFSU2_ASSERT(solid_hdr, sizeof(nfsu2_solid_hdr) == 0xA4);

/* [static] solid position marker 0x13401A (ALIGNED16) */
typedef struct nfsu2_solid_marker {
    nfsu2_u32 hash;                 /* +0x00 */
    nfsu2_u32 unk04[3];             /* +0x04 */
    float     matrix[16];           /* +0x10 */
} nfsu2_solid_marker;
NFSU2_ASSERT(solid_marker, sizeof(nfsu2_solid_marker) == 0x50);

/* [static] 0x134017 head: the seam tables of a car part */
typedef struct nfsu2_seam_head {
    nfsu2_ptr normals;              /* +0x00 runtime: the 0x134018 body */
    nfsu2_ptr vertices;             /* +0x04 runtime: the 0x134019 body */
    nfsu2_u16 nNormals;             /* +0x08 runtime: 0x134018 size >> 3 */
    nfsu2_u16 nVertices;            /* +0x0A runtime: 0x134019 size / 12 */
} nfsu2_seam_head;
NFSU2_ASSERT(seam_head, sizeof(nfsu2_seam_head) == 0x0C);

/* [static] 0x134018 record: a seam normal, by key */
typedef struct nfsu2_seam_normal {
    nfsu2_u32 key;                  /* +0x00 sorted */
    nfsu2_u8  group;                /* +0x04 bit index into a vertex's mask */
    nfsu2_s8  n[3];                 /* +0x05 unit normal x 127 (x 1/127 read) */
} nfsu2_seam_normal;
NFSU2_ASSERT(seam_normal, sizeof(nfsu2_seam_normal) == 0x08);

/* [static] 0x134019 record: a vertex given the summed seam normals */
typedef struct nfsu2_seam_vertex {
    nfsu2_u32 key;                  /* +0x00 sorted */
    nfsu2_u32 mask;                 /* +0x04 the groups whose normals are summed */
    nfsu2_u32 vertex;               /* +0x08 into the solid's vertices */
} nfsu2_seam_vertex;
NFSU2_ASSERT(seam_vertex, sizeof(nfsu2_seam_vertex) == 0x0C);

/* [static] mesh info 0x134900 (ALIGNED16): flags, groups, counts */
typedef struct nfsu2_mesh_info {
    nfsu2_u32 unk00[2];             /* +0x00 0 on disk */
    nfsu2_u32 version;              /* +0x08 0x10 */
    nfsu2_u32 flags;                /* +0x0C & NFSU2_MESH_F_VERTEX36: layout */
    nfsu2_u32 nGroups;              /* +0x10 0x134B02 records */
    nfsu2_ptr groups;               /* +0x14 runtime */
    nfsu2_ptr indices;              /* +0x18 runtime */
    nfsu2_u32 indexBytes;           /* +0x1C runtime */
    nfsu2_ptr indexBuffer;          /* +0x20 runtime: the D3D index buffer */
    nfsu2_u32 nTriangles;           /* +0x24 */
    nfsu2_ptr vertices;             /* +0x28 runtime */
    nfsu2_ptr vertexBuffer;         /* +0x2C runtime: the D3D vertex buffer */
    nfsu2_u32 vertexBytes;          /* +0x30 runtime */
    nfsu2_u32 nVertices;            /* +0x34 */
    nfsu2_u32 unk38;                /* +0x38 */
} nfsu2_mesh_info;
NFSU2_ASSERT(mesh_info, sizeof(nfsu2_mesh_info) == 0x3C);

/* [static] mesh shading group 0x134B02: one draw call */
typedef struct nfsu2_shading_group {
    float     min[3];               /* +0x00 box */
    nfsu2_u32 nIndices;             /* +0x0C */
    float     max[3];               /* +0x10 */
    nfsu2_u8  texture;              /* +0x1C index into 0x134012 */
    nfsu2_u8  unk1D[3];             /* +0x1D */
    nfsu2_u8  lightMat;             /* +0x20 index into 0x134013, 0xFF none */
    nfsu2_u8  unk21[0x13];          /* +0x21 */
    nfsu2_u32 first;                /* +0x34 first index */
    nfsu2_u32 flags;                /* +0x38 0, 0x40, 0x4180 */
} nfsu2_shading_group;
NFSU2_ASSERT(shading_group, sizeof(nfsu2_shading_group) == 0x3C);

/* [static] 24-byte vertex: position, colour, uv */
typedef struct nfsu2_vertex24 {
    float     x, y, z;              /* +0x00 */
    nfsu2_u32 colour;               /* +0x0C */
    float     u, v;                 /* +0x10 */
} nfsu2_vertex24;
NFSU2_ASSERT(vertex24, sizeof(nfsu2_vertex24) == 24);

/* [static] 36-byte vertex: position, normal, colour, uv */
typedef struct nfsu2_vertex36 {
    float     x, y, z;              /* +0x00 */
    float     nx, ny, nz;           /* +0x0C normal */
    nfsu2_u32 colour;               /* +0x18 */
    float     u, v;                 /* +0x1C */
} nfsu2_vertex36;
NFSU2_ASSERT(vertex36, sizeof(nfsu2_vertex36) == 36);
#define NFSU2_BIN_TPK_EXTRA          0x33310005u  /* [static] ALIGNED16, nfsu2_tpk_extra */
#define NFSU2_TPK_FMT_DXT1           0x22         /* [static] texture format: DXT1 */
#define NFSU2_TPK_FMT_DXT3           0x24         /* [static] texture format: DXT3 */
#define NFSU2_TPK_FMT_DXT5           0x26         /* [static] texture format: DXT5 */
#define NFSU2_TPK_FMT_P8             0x08         /* [static] texture format: 8-bit palettised */

/* [static] texture pack header 0x33310001: name, path, path hash */
typedef struct nfsu2_tpk_hdr {
    nfsu2_u32 version;              /* +0x00 5 */
    char      name[0x1C];           /* +0x04 "TRACK" */
    char      path[0x40];           /* +0x20 "Location4\\TempTextures.tpk" */
    nfsu2_u32 pathHash;             /* +0x60 nfsu2_cshash(path), 206/206 */
    nfsu2_u32 unk64[6];             /* +0x64 0 on disk */
} nfsu2_tpk_hdr;
NFSU2_ASSERT(tpk_hdr, sizeof(nfsu2_tpk_hdr) == 0x7C);

/* [static] texture record 0x33310004: name, hash, data, size, format */
typedef struct nfsu2_tpk_texture {
    nfsu2_u32 unk00[3];             /* +0x00 0 on disk */
    char      name[24];             /* +0x0C truncated */
    nfsu2_u32 hash;                 /* +0x24 nfsu2_cshash(name) */
    nfsu2_u32 unk28;                /* +0x28 */
    nfsu2_u32 unk2C;                /* +0x2C */
    nfsu2_u32 dataOffset;           /* +0x30 into the pixels */
    nfsu2_u32 paletteOffset;        /* +0x34 */
    nfsu2_u32 dataLength;           /* +0x38 all mip levels */
    nfsu2_u32 paletteLength;        /* +0x3C */
    nfsu2_u32 unk40;                /* +0x40 bytes of the top mip level */
    nfsu2_u16 width, height;        /* +0x44 */
    nfsu2_u8  log2w, log2h;         /* +0x48 width == 1 << log2w */
    nfsu2_u8  format;               /* +0x4A NFSU2_TPK_FMT_* */
    nfsu2_u8  unk4B[3];             /* +0x4B */
    nfsu2_u8  mips;                 /* +0x4E mip levels */
    nfsu2_u8  unk4F[0x21];          /* +0x4F */
    nfsu2_ptr data;                 /* +0x70 runtime */
    nfsu2_ptr palette;              /* +0x74 runtime */
    nfsu2_u32 unk78;                /* +0x78 */
} nfsu2_tpk_texture;
NFSU2_ASSERT(tpk_texture, sizeof(nfsu2_tpk_texture) == 0x7C);

/* [static] texture extra record 0x33310005, partial: FourCC */
typedef struct nfsu2_tpk_extra {
    nfsu2_u32 unk00, unk04;         /* +0x00 5, 6 in the shipped packs */
    nfsu2_u32 unk08;                /* +0x08 0 or 1 */
    nfsu2_u32 unk0C, unk10;         /* +0x0C */
    char      fourcc[4];            /* +0x14 "DXT1", or zero */
    nfsu2_u32 unk18, unk1C;         /* +0x18 */
} nfsu2_tpk_extra;
NFSU2_ASSERT(tpk_extra, sizeof(nfsu2_tpk_extra) == 0x20);
#define NFSU2_BIN_TPK_PACKED         0x33310003u  /* [static] nfsu2_tpk_packed */
#define NFSU2_FN_TPK_STREAM_HEADER   0x00494500u  /* [static] index, count */
#define NFSU2_FN_TPK_PACKED_LOADED   0x00494C10u  /* [static] (buffer, entry) */
#define NFSU2_FN_STREAM_READ_ENTRY   0x0048D100u  /* [static] queues the read */
#define NFSU2_FN_STREAM_ENTRY_READ   0x0048CF90u  /* [static] expands, hands over */
#define NFSU2_FN_BSEARCH_U32         0x00488BC0u  /* [static] (key, base, n, keyOffset, stride) */
#define NFSU2_TPK_PACKED_TAIL        0x9C         /* [static] texture + extra */
#define NFSU2_TPK_PACKED_COMPRESSED  0x01         /* [static] flags bit */

/* [static] 0x33310003: a pack whose textures are stored compressed */
typedef struct nfsu2_tpk_packed {
    nfsu2_u32 hash;                 /* +0x00 the search key */
    nfsu2_u32 fileOffset;           /* +0x04 from the start of the file */
    nfsu2_u32 size;                 /* +0x08 bytes read: the whole blob */
    nfsu2_u32 expandedSize;         /* +0x0C = the blob's expanded size */
    nfsu2_u8  unk10;                /* +0x10 0 on disk */
    nfsu2_u8  flags;                /* +0x11 1 on disk = compressed; 0x10, 0x20 runtime */
    nfsu2_u16 refs;                 /* +0x12 runtime use count */
    nfsu2_ptr data;                 /* +0x14 runtime buffer */
} nfsu2_tpk_packed;
NFSU2_ASSERT(tpk_packed, sizeof(nfsu2_tpk_packed) == 0x18);
typedef nfsu2_tpk_packed nfsu2_solid_entry;
#define NFSU2_BIN_LIGHTS             0x00135003u  /* [static] nfsu2_light */
#define NFSU2_BIN_FLARES             0x00135102u  /* [static] nfsu2_flare */
#define NFSU2_BIN_EMITTERS           0x00035020u  /* [static] nfsu2_emitter_hdr, then nfsu2_emitter records */
#define NFSU2_BIN_EMITTER_DEFS       0x00035021u  /* [static] 0x220 each, by hash */
#define NFSU2_BIN_POINTS36           0x00036003u  /* [static] nfsu2_point36 */
#define NFSU2_BIN_LIGHT_TREE         0x00135002u  /* [static] nfsu2_spatial_tree_hdr */
#define NFSU2_BIN_POINT_TREE         0x00036002u  /* [static] nfsu2_spatial_tree_hdr */
#define NFSU2_BIN_LIGHT_PACK         0x80135000u  /* [static] light pack container 0x135001..0x135003 */
#define NFSU2_BIN_LIGHT_PACK_HDR     0x00135001u  /* [static] nfsu2_light_pack_hdr */
#define NFSU2_BIN_FLARE_PACK         0x80135100u  /* [static] flare pack container 0x135101, 0x135102 */
#define NFSU2_BIN_FLARE_PACK_HDR     0x00135101u  /* [static] nfsu2_flare_pack_hdr */
#define NFSU2_BIN_POINT_PACK         0x80036000u  /* [static] point-record pack container 0x36001..0x36003 */
#define NFSU2_BIN_POINT_PACK_HDR     0x00036001u  /* [static] nfsu2_point_pack_hdr */
#define NFSU2_BIN_LIGHT_MATERIALS    0x00135200u  /* [static] GLOBALB light materials (car paints, chrome) */
#define NFSU2_FN_LOAD_LIGHT_PACKS    0x0048E070u  /* [static] loads 0x80135000 / 0x80135100 / 0x135200 */
#define NFSU2_FN_LOAD_POINT_PACK     0x005DBF60u  /* [static] loads 0x80036000 */
#define NFSU2_LIGHT_PACKS            0x00830D14u  /* [static] loaded light packs */
#define NFSU2_POINT_PACKS            0x0088FFA0u  /* [static] loaded point packs */
#define NFSU2_FN_LOAD_SCENERY        0x005DF8A0u  /* [used] loads 0x80034100 and 0x34107 */
#define NFSU2_FN_LOAD_SOLID_LIST     0x00494060u  /* [static] loads 0x80134000 */
#define NFSU2_FN_PARSE_SOLID         0x00493BB0u  /* [static] parses one 0x80134010 */
#define NFSU2_FN_PARSE_MESH          0x005CC280u  /* [static] parses one 0x80134100 */
#define NFSU2_FN_SOLID_FILE_LOADED   0x0048DA00u  /* [static] list +0x78 / +0x0C */
#define NFSU2_FN_SEAM_NORMALS_CAR    0x00488F10u  /* [static] parts with +0x84 */
#define NFSU2_FN_SEAM_NORMALS_MERGE  0x00489200u  /* [static] 0x134018 by key */
#define NFSU2_FN_SEAM_NORMALS_APPLY  0x00488FF0u  /* [static] per 0x134019 record */
#define NFSU2_FN_SEAM_NORMAL_SINK    0x0050D290u  /* [static] ret 0x10: no effect */
#define NFSU2_FN_CARRENDERINFO_CTOR  0x00638190u  /* [static] 4 LODs x 0x7E slots */

/* [static] light pack head 0x135001, ALIGNED16 */
typedef struct nfsu2_light_pack_hdr {
    nfsu2_u32 next, prev;           /* +0x00 runtime links */
    nfsu2_u16 version;              /* +0x08 4, else the pack is skipped */
    nfsu2_u8  loaded;               /* +0x0A set to 1 at load */
    nfsu2_u8  unk0B;                /* +0x0B 0 on disk */
    nfsu2_u32 row;                  /* +0x0C stream row number */
    nfsu2_ptr tree;                 /* +0x10 runtime: the 0x135002 body */
    nfsu2_u32 unk14;                /* +0x14 0 on disk */
    nfsu2_ptr lights;               /* +0x18 runtime: the 0x135003 records */
    nfsu2_u16 count;                /* +0x1C 0x135003 records; not read by the loader */
    nfsu2_u16 unk1E;                /* +0x1E 0 on disk */
} nfsu2_light_pack_hdr;
NFSU2_ASSERT(light_pack_hdr, sizeof(nfsu2_light_pack_hdr) == 0x20);

/* [static] flare pack head 0x135101, ALIGNED16 */
typedef struct nfsu2_flare_pack_hdr {
    nfsu2_u32 next, prev;           /* +0x00 runtime links; 3, 3 on disk */
    nfsu2_u32 version;              /* +0x08 3, else the pack is skipped */
    nfsu2_u32 unk0C[9];             /* +0x0C 0 on disk */
    float     min[3];               /* +0x30 box holding every flare; not read by the loader */
    nfsu2_u32 pad3C;                /* +0x3C 0 on disk */
    float     max[3];               /* +0x40 */
    nfsu2_u32 pad4C;                /* +0x4C 0 on disk */
    nfsu2_u16 count;                /* +0x50 0x135102 records */
    nfsu2_u8  loaded;               /* +0x52 set to 1 at load */
    nfsu2_u8  unk53;                /* +0x53 0 on disk */
    nfsu2_u32 row;                  /* +0x54 stream row number */
    nfsu2_u32 flares[2];            /* +0x58 runtime list head; stale address on disk */
} nfsu2_flare_pack_hdr;
NFSU2_ASSERT(flare_pack_hdr, sizeof(nfsu2_flare_pack_hdr) == 0x60);

/* [static] point-record pack head 0x36001, ALIGNED16 */
typedef struct nfsu2_point_pack_hdr {
    nfsu2_u32 next, prev;           /* +0x00 runtime links */
    nfsu2_u32 version;              /* +0x08 2, else the pack is skipped */
    nfsu2_u32 row;                  /* +0x0C stream row number */
    nfsu2_u16 count;                /* +0x10 0x36003 records; the loader tests it for zero */
    nfsu2_u16 unk12;                /* +0x12 0 on disk */
    nfsu2_u32 loaded;               /* +0x14 runtime: 1 after load */
    nfsu2_ptr tree;                 /* +0x18 runtime: the 0x36002 body */
    nfsu2_ptr points;               /* +0x1C runtime: the 0x36003 records */
} nfsu2_point_pack_hdr;
NFSU2_ASSERT(point_pack_hdr, sizeof(nfsu2_point_pack_hdr) == 0x20);

/* [static] light record 0x135003: position, radius, colour, strength */
typedef struct nfsu2_light {
    nfsu2_u32 hash;                 /* +0x00 */
    nfsu2_u8  kind;                 /* +0x04 0 ambient term (nearest kept); 2, 3 into the 24-slot list */
    nfsu2_u8  unk05, unk06;         /* +0x05 2, 2 */
    nfsu2_u8  on;                   /* +0x07 1 = lit */
    nfsu2_u32 unk08;                /* +0x08 */
    nfsu2_u32 colour;               /* +0x0C */
    float     pos[3];               /* +0x10 */
    float     radius;               /* +0x1C */
    float     dir[3];               /* +0x20 */
    float     intensity;            /* +0x2C of the ambient term */
    float     innerRadius;          /* +0x30 full strength inside */
    float     unk34;                /* +0x34 = radius on disk */
    float     unk38;                /* +0x38 65354.0 on disk */
    nfsu2_u16 section;              /* +0x3C stream row number */
    char      name[0x22];           /* +0x3E "EL_StreetlightL_64" */
} nfsu2_light;
NFSU2_ASSERT(light, sizeof(nfsu2_light) == 0x60);

/* [static] flare record 0x135102, partial: hash, colour, position */
typedef struct nfsu2_flare {
    nfsu2_u32 next, prev;           /* +0x00 runtime */
    nfsu2_u32 hash;                 /* +0x08 */
    nfsu2_u32 colour;               /* +0x0C */
    float     pos[3];               /* +0x10 */
    float     unk1C;                /* +0x1C */
    float     dir[3];               /* +0x20 */
    nfsu2_u8  type;                 /* +0x2C */
    nfsu2_u8  unk2D;                /* +0x2D */
    nfsu2_u16 section;              /* +0x2E stream row number */
} nfsu2_flare;
NFSU2_ASSERT(flare, sizeof(nfsu2_flare) == 0x30);

/* [observed] emitter chunk 0x35020 head {row, loaded, 6, count} */
typedef struct nfsu2_emitter_hdr {
    nfsu2_u32 row;                  /* +0x00 stream row number */
    nfsu2_u32 loaded;               /* +0x04 runtime */
    nfsu2_u32 version;              /* +0x08 6 */
    nfsu2_u32 count;                /* +0x0C */
} nfsu2_emitter_hdr;
NFSU2_ASSERT(emitter_hdr, sizeof(nfsu2_emitter_hdr) == 0x10);

/* [observed] emitter record 0x35020: definition hash, group, basis, position */
typedef struct nfsu2_emitter {
    nfsu2_u32 next, prev;           /* +0x00 runtime */
    nfsu2_u32 nameHash;             /* +0x08 */
    nfsu2_u32 defHash;              /* +0x0C -> the 0x35021 definition */
    nfsu2_u32 unk10[3];             /* +0x10 */
    nfsu2_ptr def;                  /* +0x1C runtime: the definition */
    nfsu2_u32 unk20[2];             /* +0x20 */
    nfsu2_u16 unk28;                /* +0x28 */
    nfsu2_u16 row;                  /* +0x2A stream row number */
    nfsu2_u32 groupHash;            /* +0x2C barrier group */
    nfsu2_u32 unk30[4];             /* +0x30 */
    float     basis[12];            /* +0x40 orientation */
    float     pos[3];               /* +0x70 */
    nfsu2_u32 unk7C;                /* +0x7C */
    nfsu2_u32 unk80[4];             /* +0x80 */
    char      name[0x40];           /* +0x90 */
} nfsu2_emitter;
NFSU2_ASSERT(emitter, sizeof(nfsu2_emitter) == 0xD0);
#define NFSU2_EVENT_PASS_BY          0x00010007u  /* [static] nfsu2_point36.event */
#define NFSU2_HASH_TRIGGER_LAMPPOST  0xF40A48EFu  /* [static] cshash LAMPPOST */
#define NFSU2_HASH_TRIGGER_PILLAR    0x72F66B23u  /* [static] cshash PILLAR */
#define NFSU2_HASH_TRIGGER_TREE      0x001D5D4Fu  /* [static] cshash TREE */

/* [static] pass-by trigger 0x36003: a sound sphere, not collision */
typedef struct nfsu2_point36 {
    nfsu2_u32 hash;                 /* +0x00 */
    nfsu2_u32 event;                /* +0x04 event posted when a car enters (0x10007: pass-by sound) */
    nfsu2_u32 hash2;                /* +0x08 type hash: LAMPPOST, PILLAR, TREE */
    nfsu2_u32 unk0C;                /* +0x0C */
    float     pos[3];               /* +0x10 */
    float     radius;               /* +0x1C */
} nfsu2_point36;
NFSU2_ASSERT(point36, sizeof(nfsu2_point36) == 0x20);
#define NFSU2_SPATIAL_LIST_MAX       10           /* [static] nfsu2_spatial_node.list[] */
#define NFSU2_FN_TREE_QUERY          0x005747E0u  /* [static] thiscall(point) -> leaf node */
#define NFSU2_FN_TREE_NODE_HOLDS     0x005746E0u  /* [static] strict box test */
#define NFSU2_FN_TREE_DESCEND        0x00574730u  /* [static] the recursive walk */
#define NFSU2_FN_LIGHTS_NEAR         0x0048E3D0u  /* [static] one caller 0x0048ED60 */
#define NFSU2_FN_LIGHT_CONTRIB       0x004893A0u  /* [static] <= 10 lights a call */
#define NFSU2_FN_TRIGGERS_AT         0x005E03B0u  /* [static] the car's section */
#define NFSU2_FN_CAR_TRIGGERS        0x005F5580u  /* [static] switches on event */
#define NFSU2_FN_CAR_AUDIO_FOR       0x004690E0u  /* [static] makes Car+0x968, NFSU2_AUDIO_ENABLED only */

/* [static] box-tree head of 0x135002 / 0x36002, nodes follow */
typedef struct nfsu2_spatial_tree_hdr {
    nfsu2_ptr nodes;                /* +0x00 runtime: head + 0x10 */
    nfsu2_u16 leaves;               /* +0x04 = records */
    nfsu2_u16 inner;                /* +0x06 inner nodes */
    nfsu2_u16 count;                /* +0x08 all nodes, 0x30 each from +0x10 */
    nfsu2_u16 depth;                /* +0x0A a leaf alone = 1 */
    nfsu2_u32 pad0C;                /* +0x0C 0 */
} nfsu2_spatial_tree_hdr;
NFSU2_ASSERT(spatial_tree_hdr, sizeof(nfsu2_spatial_tree_hdr) == 0x10);

/* [static] box-tree node of 0x135002 / 0x36002 */
typedef struct nfsu2_spatial_node {
    float     centre[3];            /* +0x00 */
    nfsu2_s16 parent;               /* +0x0C -1 root; not read by the query */
    nfsu2_s16 count;                /* +0x0E > 0 children; <= 0 a leaf of -count records */
    float     half[3];              /* +0x10 half extents */
    nfsu2_s16 list[NFSU2_SPATIAL_LIST_MAX]; /* +0x1C children, or records (the leaf's own first) */
} nfsu2_spatial_node;
NFSU2_ASSERT(spatial_node, sizeof(nfsu2_spatial_node) == 0x30);
#define NFSU2_BIN_PLACED_PROPS       0x00034027u  /* [static] nfsu2_prop_chunk_hdr */
#define NFSU2_FN_UNLOAD_PROPS        0x005A8BD0u  /* [static] 0x34026 / 0x34027 */
#define NFSU2_FN_PROPS_ACTIVATE      0x005B0C30u  /* [static] per chunk */
#define NFSU2_FN_VIRGIN_SMOKEABLE_CTOR 0x005AD8F0u /* [static] (record, def) */
#define NFSU2_FN_SMOKEABLE_WAKE      0x005B1390u  /* [static] on the first hit */
#define NFSU2_FN_SMOKEABLE_CTOR      0x005B3240u  /* [static] the moving prop */
#define NFSU2_FN_SMOKEABLE_NUMBER    0x005A8B70u  /* [static] record -> bit index */
#define NFSU2_FN_SMOKEABLES_RESET    0x005B4220u  /* [static] zeroes the bits */
#define NFSU2_SMOKEABLE_BITS         0x0086AD78u  /* [static] 4096 bits */
#define NFSU2_SMOKEABLE_BITS_SIZE    0x200        /* [static] bytes of NFSU2_SMOKEABLE_BITS */
#define NFSU2_PROP_CHUNKS            0x0086B4C0u  /* [static] list, by first */
#define NFSU2_PROP_DEFS_LIST         0x0086B5A8u  /* [static] list of 0x34026 */

/* [static] placed-prop chunk head 0x34027; nfsu2_prop records follow */
typedef struct nfsu2_prop_chunk_hdr {
    nfsu2_u32 next, prev;           /* +0x00 runtime links */
    nfsu2_s16 section;              /* +0x08 the row's section number */
    nfsu2_s16 first;                /* +0x0A bit of record 0 */
    nfsu2_s16 count;                /* +0x0C */
    nfsu2_u8  loaded;               /* +0x0E set once the matrices are re-orthonormalised */
    nfsu2_u8  pad0F;                /* +0x0F 0 */
} nfsu2_prop_chunk_hdr;
NFSU2_ASSERT(prop_chunk_hdr, sizeof(nfsu2_prop_chunk_hdr) == 0x10);

/* [static] placed prop (smokeable) record 0x34027 */
typedef struct nfsu2_prop {
    nfsu2_u32 def;                  /* +0x00 nfsu2_prop_def.hash */
    nfsu2_u16 desc;                 /* +0x04 barrier descriptor id */
    nfsu2_u16 unk06;                /* +0x06 0 */
    nfsu2_u32 model;                /* +0x08 solid hash of the Smokeable */
    nfsu2_ptr object;               /* +0x0C runtime: the VirginSmokeable */
    float     boxMin[3];            /* +0x10 */
    nfsu2_u32 pad1C;                /* +0x1C 0 */
    float     boxMax[3];            /* +0x20 */
    nfsu2_u32 pad2C;                /* +0x2C 0 */
    float     rot[3][4];            /* +0x30 rows {x, y, z, 0} */
    float     pos[3];               /* +0x60 */
    float     one;                  /* +0x6C 1.0 */
} nfsu2_prop;
NFSU2_ASSERT(prop, sizeof(nfsu2_prop) == 0x70);

/* [static] prop definition 0x34026 */
typedef struct nfsu2_prop_def {
    nfsu2_u32 next, prev;           /* +0x00 runtime links */
    char      name[0x18];           /* +0x08 "ZCS_Barrel_A", <= 20 chars */
    float     body[0x18];           /* +0x20 the rigid-body block */
    nfsu2_u32 hash;                 /* +0x80 cshash(name) */
    nfsu2_u32 fx[2];                /* +0x84 effect hashes -> lists +0xF8, +0xF0 */
    nfsu2_u32 unk8C;                /* +0x8C 0 or 1 */
    nfsu2_ptr partPtr[4];           /* +0x90 runtime: part[] resolved */
    nfsu2_u32 part[4];              /* +0xA0 hashes of other definitions */
    float     unkB0[3];             /* +0xB0 to the rigid body +0x1F0 */
    nfsu2_u32 unkBC;                /* +0xBC */
    float     unkC0;                /* +0xC0 */
    float     unkC4;                /* +0xC4 to the Smokeable +0x150 */
    float     unkC8;                /* +0xC8 */
    float     unkCC;                /* +0xCC clamped when a Smokeable is made, written back */
    nfsu2_u32 tableIndex;           /* +0xD0 runtime: row of the 29 x 0x98 table at 0x00800EE4 */
    nfsu2_u32 tableHash;            /* +0xD4 the hash looked up in that table */
    nfsu2_u32 classIndex;           /* +0xD8 runtime: into NFSU2_PROP_CLASS_NAMES */
    nfsu2_u32 classHash;            /* +0xDC cshash of a class name, 0 none */
    float     unkE0;                /* +0xE0 raised to 0.3 when a Smokeable is made, written back */
    nfsu2_u32 unkE4[3];             /* +0xE4 */
    nfsu2_ptr lists[4];             /* +0xF0 runtime list heads; stale pointers on disk */
} nfsu2_prop_def;
NFSU2_ASSERT(prop_def, sizeof(nfsu2_prop_def) == 0x100);
#define NFSU2_BIN_ROADS              0x00034121u  /* [static] variable, 0x8C + 0x38 n */
#define NFSU2_BIN_ROAD_LINKS         0x00034122u  /* [static] lead + nfsu2_graph_link */
#define NFSU2_BIN_ROAD_JUNCTIONS     0x00034123u  /* [static] nfsu2_road_junction records, count = size / 0x114 */
#define NFSU2_ROAD_JUNCTION_SLOTS    16           /* [static] slots per junction record */
#define NFSU2_ROAD_JUNCTION_NONE     0x3F         /* [static] roadBits 19..24 value for no junction */
#define NFSU2_GRAPH_LINK_LEAD        4            /* [static] bytes before link 0 */
#define NFSU2_ROAD_ID_SLOTS          1500         /* [static] manager table, no bound test */
#define NFSU2_FN_JUNCTION_EDGE_DISTANCE 0x00410800u /* [static] a car to the crossing road's edge */
#define NFSU2_FN_JUNCTION_OTHER_POINT 0x00410AE0u /* [static] the other road's crossing point */
#define NFSU2_FN_JUNCTION_QUEUE      0x00408FB0u  /* [static] the waiting cars */
#define NFSU2_FN_JUNCTION_UPDATE     0x00409110u  /* [static] per frame, slot[] */
#define NFSU2_FN_AI_FORK             0x00418620u  /* [static] link forkRoad[] */
#define NFSU2_FN_LOAD_ROAD_GRAPH     0x005DEB80u  /* [static] loads the road graph: roads, links, junctions */
#define NFSU2_FN_ROAD_TABLE          0x005DE1C0u  /* [static] walks the roads into the manager table by roadId */
#define NFSU2_FN_GRAPH_RACE_AREA     0x005E41A0u  /* [static] race area: segment boxes + 150; sets road flags 6, 7, 9 */
#define NFSU2_FN_ROAD_RACE_DIST      0x005DD7E0u  /* [static] race distances on the roads the race area reaches */

/* [static] road graph road header 0x34121; nPoints road points follow */
typedef struct nfsu2_road_hdr {
    nfsu2_u32 next, prev;           /* +0x00 runtime */
    nfsu2_u16 unk08;                /* +0x08 1 */
    nfsu2_u16 roadId;               /* +0x0A index into the manager's table */
    nfsu2_u32 kind;                 /* +0x0C 0 -> the kind-0 list, else kind 1 */
    char      name[0x20];           /* +0x10 "TrackRoutesA10" */
    float     unk30;                /* +0x30 1.0 */
    nfsu2_u16 nPoints;              /* +0x34 the walker's count */
    nfsu2_u16 nPoints2;             /* +0x36 == nPoints */
    float     raceMin, raceMax;     /* +0x38 race files: distance range, set at load */
    float     length;               /* +0x40 polyline length */
    nfsu2_u16 unk44[8];             /* +0x44 0xFFFF on almost every road */
    float     unk54;                /* +0x54 */
    nfsu2_u32 unk58[2];             /* +0x58 0 */
    float     box[4];               /* +0x60 min x, min y, max x, max y */
    nfsu2_u32 flags;                /* +0x70 runtime bit 6 = enabled */
    nfsu2_u32 unk74;                /* +0x74 0x100 */
    float     unk78;                /* +0x78 999.0 */
    nfsu2_u32 unk7C;                /* +0x7C 0x100 */
    float     unk80;                /* +0x80 999.0 */
    nfsu2_u8  laneOn[8];            /* +0x84 1 = traffic lane: [0..3] lanes 2..5, [4..7] lanes 6..9 */
} nfsu2_road_hdr;
NFSU2_ASSERT(road_hdr, sizeof(nfsu2_road_hdr) == 0x8C);

/* [static] road graph point: position, height, widths, links, lanes */
typedef struct nfsu2_road_point {
    float     x, y;                 /* +0x00 */
    float     raceDist;             /* +0x08 race files: distance, set at load */
    nfsu2_u32 roadBits;             /* +0x0C bits 0..10 road id, 19..24 junction, 25 + 26 traffic spawn */
    nfsu2_u16 segLength;            /* +0x10 8.8: distance to the next point */
    nfsu2_s16 height;               /* +0x12 z x 8 */
    nfsu2_u16 halfLeft;             /* +0x14 8.8 half-width */
    nfsu2_u16 halfRight;            /* +0x16 8.8 */
    nfsu2_s16 dirX, dirY;           /* +0x18 unit direction / 32768 */
    nfsu2_u16 link[2];              /* +0x1C link index, 0xFFFF none */
    nfsu2_s8  sideSlope;            /* +0x20 / 128 */
    nfsu2_s8  grade;                /* +0x21 / 128 */
    nfsu2_s8  lane[10];             /* +0x22 lateral fraction / 128 */
    nfsu2_u8  laneSpeed[10];        /* +0x2C per lane, the traffic spawn speed */
    nfsu2_u16 unk36;                /* +0x36 0 */
} nfsu2_road_point;
NFSU2_ASSERT(road_point, sizeof(nfsu2_road_point) == 0x38);

/* [static] one of 16 slots of a road junction, bin 0x34123 */
typedef struct nfsu2_road_junction_slot {
    nfsu2_u8  on;                   /* +0x00 slot in use */
    nfsu2_u8  pad[3];               /* +0x01 padding */
    nfsu2_s32 index;                /* +0x04 compared with state */
    float     time;                 /* +0x08 time, tested against a limit by the update */
    float     unk0C;                /* +0x0C -1.0 on every shipped slot */
} nfsu2_road_junction_slot;
NFSU2_ASSERT(road_junction_slot, sizeof(nfsu2_road_junction_slot) == 0x10);

/* [static] road junction, bin 0x34123; selected by road point roadBits 19..24 */
typedef struct nfsu2_road_junction {
    nfsu2_u32 unk00;                /* +0x00 1 on every record */
    nfsu2_s16 road[2];              /* +0x04 road ids */
    nfsu2_u8  queue[2];             /* +0x08 runtime: per road, the waiting car with the least time */
    nfsu2_s16 point[2];             /* +0x0A the crossing point on road[i] */
    nfsu2_u16 pad0E;                /* +0x0E 0 */
    nfsu2_s32 state;                /* +0x10 -1 on disk; written by the slot walk */
    nfsu2_road_junction_slot slot[NFSU2_ROAD_JUNCTION_SLOTS]; /* +0x14 16 slots */
} nfsu2_road_junction;
NFSU2_ASSERT(road_junction, sizeof(nfsu2_road_junction) == 0x114);
#define NFSU2_BIN_PATHS              0x80034147u  /* [static] container of the race course tables */
#define NFSU2_BIN_COURSE_POINTS      0x00034148u  /* [static] nfsu2_course_point */
#define NFSU2_BIN_PATH_SEGMENTS      0x00034149u  /* [static] nfsu2_path_segment */
#define NFSU2_BIN_MARKERS            0x0003414Au  /* [static] nfsu2_marker, variable */
#define NFSU2_BIN_ROUTE_DEFS         0x0003414Cu  /* [static] nfsu2_route_def */
#define NFSU2_BIN_BARRIERS           0x0003414Du  /* [static] nfsu2_barrier */
#define NFSU2_ROUTE_DEF_POINTS       33           /* [static] control-point slots */
#define NFSU2_PATH_SEGMENT_TRACKS    7            /* [static] nfsu2_path_segment.track[] */
#define NFSU2_FN_SEGMENT_ADMITS      0x005D4F60u  /* [static] (segment, track id) */
#define NFSU2_FN_SEGMENT_SPLINE      0x005D5090u  /* [static] builds +0xA8 */
#define NFSU2_FN_SEGMENT_LAY_DISTANCE 0x005D52C0u /* [static] +0x74..+0x84 and the points' raceDist */
#define NFSU2_FN_ROUTE_LAY_SEGMENTS  0x005E48B0u  /* [static] every route segment */
#define NFSU2_FN_PATHS_READ          0x005D9A90u  /* [static] reads a Paths container in place */
#define NFSU2_FN_PATHS_INIT          0x005D5630u  /* [static] Paths fix-up: segment pointBase and link pointers */

/* [static] race course point 0x34148 */
typedef struct nfsu2_course_point {
    float     x, y;                 /* +0x00 */
    nfsu2_u16 segment;              /* +0x08 the 0x34149 segment index */
    nfsu2_u8  altNear;              /* +0x0A 0xFF none; alt[] tried while altNear <= 2 x distance < altFar */
    nfsu2_u8  altFar;               /* +0x0B */
    nfsu2_s16 alt[3];               /* +0x0C course points of this file, -1 none */
    nfsu2_u16 pad12;                /* +0x12 0 */
    float     raceDist;             /* +0x14 race distance */
} nfsu2_course_point;
NFSU2_ASSERT(course_point, sizeof(nfsu2_course_point) == 0x18);

/* [static] segment link slot */
typedef struct nfsu2_path_link {
    nfsu2_s16 segment;              /* +0x00 */
    nfsu2_u8  end;                  /* +0x02 1 = that segment's end, 0 = its start */
    nfsu2_u8  unk03;                /* +0x03 */
    nfsu2_u32 ptr;                  /* +0x04 written by the game, 0 on disk */
} nfsu2_path_link;
NFSU2_ASSERT(path_link, sizeof(nfsu2_path_link) == 8);

/* [static] race course segment 0x34149: points, links, layout, track list */
typedef struct nfsu2_path_segment {
    char      name[0x10];           /* +0x00 */
    nfsu2_u32 hash;                 /* +0x10 */
    nfsu2_u32 index;                /* +0x14 the segment's own index */
    nfsu2_u32 pointBase;            /* +0x18 written by the game, 0 on disk */
    nfsu2_s16 firstPoint;           /* +0x1C into 0x34148 */
    nfsu2_s16 endPoint;             /* +0x1E one past the last point (end exclusive) */
    nfsu2_s16 nPoints;              /* +0x20 */
    nfsu2_u8  nStartLinks;          /* +0x22 <= 4 */
    nfsu2_u8  nEndLinks;            /* +0x23 <= 4 */
    nfsu2_path_link startLink[4];   /* +0x24 4 link slots */
    nfsu2_path_link endLink[4];     /* +0x44 */
    float     length;               /* +0x64 */
    nfsu2_u32 entryEnd;             /* +0x68 runtime: the end the last build entered by (1 = last point) */
    float     splineLength;         /* +0x6C runtime: first point to last */
    float     leadIn;               /* +0x70 runtime: spline length up to the first point */
    float     distFirst;            /* +0x74 runtime: race distance at the first point */
    float     distLast;             /* +0x78 runtime: race distance at the last point */
    float     distScale;            /* +0x7C runtime: race distance per spline unit, sign = direction */
    float     distEnter;            /* +0x80 runtime: race distance on entry */
    float     distLeave;            /* +0x84 runtime: distEnter + |distScale| x splineLength */
    float     ends[2][2];           /* +0x88 x, y of the first and last point */
    float     box[4];               /* +0x98 min x, min y, max x, max y of the points */
    nfsu2_u32 freed;                /* +0xA8 the spline the game frees and rebuilds, 0 on disk */
    nfsu2_u8  nAllow;               /* +0xAC tracks admitted: the first nAllow of track[] */
    nfsu2_u8  nDeny;                /* +0xAD used when nAllow == 0: tracks refused */
    nfsu2_u16 track[NFSU2_PATH_SEGMENT_TRACKS]; /* +0xAE track ids */
    nfsu2_s16 nBarriers;            /* +0xBC <= 15 */
    nfsu2_s16 barrier[15];          /* +0xBE 0x3414D indices crossing it */
} nfsu2_path_segment;
NFSU2_ASSERT(path_segment, sizeof(nfsu2_path_segment) == 0xDC);

/* [observed] route definition 0x3414C: a track's control points */
typedef struct nfsu2_route_def {
    nfsu2_u16 trackId;              /* +0x00 the track it belongs to */
    nfsu2_s8  nPoints;              /* +0x02 control points used */
    nfsu2_u8  circuit;              /* +0x03 1 = circuit */
    nfsu2_u8  branch;               /* +0x04 */
    nfsu2_u8  unk05;                /* +0x05 */
    nfsu2_u16 unk06;                /* +0x06 */
    float     point[NFSU2_ROUTE_DEF_POINTS][2]; /* +0x08 x, y */
} nfsu2_route_def;
NFSU2_ASSERT(route_def, sizeof(nfsu2_route_def) == 0x110);
#define NFSU2_BIN_TRACK_POS          0x00034146u  /* [static] nfsu2_track_pos */

/* [observed] start grid / line record 0x34146: key, index, position, heading */
typedef struct nfsu2_track_pos {
    nfsu2_u32 next, prev;           /* +0x00 runtime */
    nfsu2_u32 keyHash;              /* +0x08 nfsu2_cshash of the key */
    nfsu2_u32 index;                /* +0x0C grid slot / line index */
    float     x, y, z;              /* +0x10 z selects the level */
    nfsu2_u32 unk1C;                /* +0x1C */
    nfsu2_u16 heading;              /* +0x20 65536 per turn, 0 = +x */
    nfsu2_u16 unk22;                /* +0x22 */
    nfsu2_u32 trackId;              /* +0x24 4000 in free roam */
    nfsu2_u32 unk28[2];             /* +0x28 */
} nfsu2_track_pos;
NFSU2_ASSERT(track_pos, sizeof(nfsu2_track_pos) == 0x30);
#define NFSU2_BIN_SMS                0x00034A17u  /* [static] stride NFSU2_SMS_STRIDE */
#define NFSU2_BIN_TRACKS             0x00034201u  /* [static] nfsu2_track_row */

/* [static] SMS table record 0x34A17 (GLOBALB.BUN) */
typedef struct nfsu2_sms_data {
    nfsu2_u16 nameOffset;           /* +0x00 into the career string pool */
    nfsu2_u8  type;                 /* +0x02 0x0F = engage tip */
    nfsu2_u8  mailbox;              /* +0x03 */
    nfsu2_u8  unk04[4];             /* +0x04 */
    nfsu2_u32 data;                 /* +0x08 per type: marker hash, race hash, stage index in the high word */
    nfsu2_u32 moneyReward;          /* +0x0C */
    nfsu2_u32 senderLabel;          /* +0x10 language label of the sender */
} nfsu2_sms_data;
NFSU2_ASSERT(sms_data, sizeof(nfsu2_sms_data) == 0x14);

/* [static] track table row 0x34201 (GLOBALB.BUN): name, world, id, map */
typedef struct nfsu2_track_row {
    char      name[0x20];           /* +0x00 "(4001) ..." */
    char      dir[0x20];            /* +0x20 "Location4\\Track_4001" */
    char      world[8];             /* +0x40 "L4RA": NFSU2_O_TRACKINFO_NAME */
    nfsu2_u8  unk48[0x3C];          /* +0x48 */
    nfsu2_u8  valid;                /* +0x84 1 on every row */
    nfsu2_u8  pointToPoint;         /* +0x85 copied to 0x0089E7B4 */
    nfsu2_u8  unk86[4];             /* +0x86 */
    nfsu2_s16 trackId;              /* +0x8A the key FindTrackInfo matches */
    nfsu2_u32 trackId2;             /* +0x8C == trackId */
    nfsu2_u32 unk90;                /* +0x90 */
    nfsu2_u32 modeBits;             /* +0x94 0x71 circuit, 0x34 sprint, 0x8 drift, 0x2 drag, 0x10 free roam */
    nfsu2_u32 length;               /* +0x98 shown in the race dialog */
    nfsu2_u32 unk9C[4];             /* +0x9C */
    float     mapX, mapY;           /* +0xAC minimap origin */
    float     mapSize;              /* +0xB4 px = (x - mapX) / mapSize * W */
    nfsu2_u8  unkB8[0x34];          /* +0xB8 */
    nfsu2_s8  maxTraffic[4][2];     /* +0xEC [level][dir], capped at 16 */
    nfsu2_u8  unkF4[0x34];          /* +0xF4 */
} nfsu2_track_row;
NFSU2_ASSERT(track_row, sizeof(nfsu2_track_row) == 0x128);

/* =====================================================================
 * PART 5 - FRONTEND AND GAMEFLOW
 * ===================================================================== */
#define NFSU2_MAPSCREEN_VTABLE       0x00797F20u  /* [static] vtable of the world-map screen (GameWorldMapScreen) */
#define NFSU2_O_MSVT_NOTIFY          0x08         /* [static] map-screen vtable slot: NotificationMessage handler */
#define NFSU2_O_MAPSCR_ELEMENT       0x4C         /* [static] map screen: pointer to its WorldMapElement */
#define NFSU2_O_MAPELEM_PTR          0x14         /* [static] map element: pointer to data holding the trigger zone */
#define NFSU2_O_ZONE_OBJ             0x00         /* [static] trigger zone: the marker object (position at obj+0x04) */
#define NFSU2_O_ZONE_RACE            0x04         /* [static] trigger zone: CareerRace pointer, same as offered[] holds */
#define NFSU2_O_ZONE_SHOP            0x08         /* [static] trigger zone: CareerShop pointer */
#define NFSU2_O_ZONE_SHOWCASE        0x0C         /* [static] trigger zone: ShowcaseData pointer */
#define NFSU2_O_ZONEOBJ_POS          0x04         /* [static] zone object: position of the marker */
#define NFSU2_FN_FNGOBJECT_CLONE_STUB 0x0040D080u /* [used] mov eax,[esp+4]; ret 4: the stub */
#define NFSU2_FN_FEOBJECT_CLONE      0x005545D0u  /* [static] allocates 0x5C and copy-constructs via 0x00554300 */
#define NFSU2_VTABLE_FEOBJECT_A      0x0079B8E0u  /* [static] slot +0x04 is Clone */
#define NFSU2_VTABLE_FEOBJECT_B      0x0079BAE4u  /* [static] and the same here */
#define NFSU2_FN_RETURN0_POP5        0x00570A70u  /* [static] [Return_0_Pop_5 */
#define NFSU2_O_FNGVT_CLONE          0x04         /* [static] screen vtable slot: Clone (a stub in every screen) */
#define NFSU2_O_FNGVT_MESSAGE        0x08         /* [static] screen vtable slot: MessageHandler, receives every message */
#define NFSU2_O_FNGVT_POLICY         0x0C         /* [static] screen vtable slot: 5-arg policy hook, usually returns 0 */

/* [static] frontend widget node, 0x5C bytes, one per visual element */
typedef struct nfsu2_ui_element {
    nfsu2_ptr vtable;               /* +0x00 */
    nfsu2_ptr nextSibling;          /* +0x04 pointer to the next sibling element */
    nfsu2_u32 unk08;                /* +0x08 */
    nfsu2_u32 key2;                 /* +0x0C second key, matched by the find-by-key2 lookup */
    nfsu2_u32 hash;                 /* +0x10 cshash of the widget name; its identity */
    nfsu2_u32 unk14;                /* +0x14 */
    nfsu2_u32 type;                 /* +0x18 element type (FEObjType) */
    nfsu2_u32 flags;                /* +0x1C element flag bits (NFSU2_UIELEM_F_*) */
    nfsu2_u32 unk20;                /* +0x20 */
    nfsu2_u32 textureHash;          /* +0x24 cshash of the texture name, not a pointer */
    nfsu2_u32 unk28;                /* +0x28 */
    nfsu2_ptr pos;                  /* +0x2C pointer to the element's UIPos */
    nfsu2_u32 unk30;                /* +0x30 */
    nfsu2_u32 unk34;                /* +0x34 */
    float     width;                /* +0x38 element width */
    float     height;               /* +0x3C element height */
    nfsu2_u32 unk40;                /* +0x40 */
    nfsu2_u32 unk44;                /* +0x44 */
    nfsu2_u32 unk48;                /* +0x48 */
    nfsu2_ptr firstAnimation;       /* +0x4C pointer to the first animation */
    nfsu2_ptr lastAnimation;        /* +0x50 pointer to the last animation */
    nfsu2_ptr currentAnimation;     /* +0x54 pointer to the current animation */
    nfsu2_ptr renderObject;         /* +0x58 pointer to the FERenderObject */
} nfsu2_ui_element;
NFSU2_ASSERT(ui_element, sizeof(nfsu2_ui_element) == 0x5C);
#define NFSU2_SIZEOF_UILABEL         0x78         /* [static] size of a text label widget (type 2) */
#define NFSU2_O_UILABEL_LANGHASH     0x60         /* [static] a LANGUAGE LABEL hash, looked up through the PART 6 table */
#define NFSU2_O_UILABEL_CUSTOMSTR    0x64         /* [static] a wide string, used when flags & 2 */
#define NFSU2_O_UILABEL_LEN68        0x68         /* [static] the bound NFSU2_FN_SET_LABEL_FMT terminates against */
#define NFSU2_SIZEOF_UICONTAINER     0x68         /* [static] size of a container widget (type 5) */
#define NFSU2_O_UICONT_NUMCHILDREN   0x60         /* [static] container: number of children */
#define NFSU2_O_UICONT_ROOT          0x64         /* [static] the recursion point */
#define NFSU2_UIELEM_TYPE_IMAGE      1            /* [static] widget type 1: image */
#define NFSU2_UIELEM_TYPE_STRING     2            /* [static] the LABEL, and 0x00537A4E gates on it */
#define NFSU2_UIELEM_TYPE_GROUP      5            /* [static] widget type 5: a container holding child widgets */
#define NFSU2_UIELEM_TYPE_MOVIE      7            /* [static] widget type 7: movie */
#define NFSU2_UIELEM_F_HIDDEN        0x0001       /* [static] widget flag: element is hidden */
#define NFSU2_UIELEM_F_CUSTOM_TEXT   0x0002       /* [static] use +0x64, not +0x60 */
#define NFSU2_UIELEM_F_CLICKABLE     0x0010       /* [static] widget flag: element accepts clicks */
#define NFSU2_UIELEM_F_HIDE_ON_INIT  0x0040       /* [static] widget flag: element starts hidden */
#define NFSU2_UIELEM_F_DIRTY         0x00400000   /* [static] widget flag: changed, UI update consumes it next frame */
#define NFSU2_UIELEM_F_DIRTY_B       0x01000000   /* [static] second widget dirty bit set by setters */
#define NFSU2_UIELEM_F_DIRTY_C       0x02000000   /* [static] third widget dirty bit set by setters */
#define NFSU2_FE_CANVAS_W            640          /* [static] x runs -320..320 */
#define NFSU2_FE_CANVAS_H            480          /* [static] y runs -240..240 */

/* [static] live screen instance: the element tree and its owner */
typedef struct nfsu2_fng_info {
    nfsu2_ptr next;                 /* +0x00 list link; next is the child screen */
    nfsu2_ptr prev;                 /* +0x04 list link; prev is the parent screen */
    nfsu2_u32 unk08;                /* +0x08 */
    nfsu2_ptr fngName;              /* +0x0C char* screen file name, printed by debug lines */
    nfsu2_u32 hash;                 /* +0x10 case-insensitive hash of fngName */
    nfsu2_u8  unk14[4];             /* +0x14 */
    nfsu2_u32 indexInLevelSorter;   /* +0x18 the screen's index in the level sorter */
    nfsu2_u32 controlMask;          /* +0x1C input control mask; 0 swallows every input message */
    nfsu2_u32 unk20[4];             /* +0x20 */
    nfsu2_ptr unk30;                /* +0x30 */
    nfsu2_u32 unk34[2];             /* +0x34 */
    nfsu2_ptr unk3C;                /* +0x3C */
    nfsu2_ptr package;              /* +0x40 the package record for this screen */
    nfsu2_u32 unk44[2];             /* +0x44 */
    nfsu2_ptr rootUIElement;        /* +0x4C root of the widget tree; where the visitor starts */
    nfsu2_u32 unk50[18];            /* +0x50 */
} nfsu2_fng_info;
NFSU2_ASSERT(fng_info, sizeof(nfsu2_fng_info) == 0x98);

/* [static] screen registry row, keyed by .fng filename; 180 rows */
typedef struct nfsu2_fng_data {
    nfsu2_ptr name;                 /* +0x00 char* screen file name, e.g. "UI_Main.fng" */
    nfsu2_ptr initHandler;          /* +0x04 controller factory function; NULL = none */
    nfsu2_u32 helpLanguageKey;      /* +0x08 hash of the HELP_* language label */
    nfsu2_u32 helpBarMask;          /* +0x0C help bar flags (PCHELPBARFLAGS) */
    nfsu2_u32 unk10;                /* +0x10 runtime slot, accessed by two registry accessors */
    nfsu2_u32 unk14;                /* +0x14 one of a few fixed values; reader not located */
    nfsu2_u32 unk18;                /* +0x18 0, 1 or 2 */
} nfsu2_fng_data;
NFSU2_ASSERT(fng_data, sizeof(nfsu2_fng_data) == 0x1C);
#define NFSU2_FNG_REGISTRY           0x007F7DC8u  /* [static] fngdata, 180 x 0x1C */
#define NFSU2_FNG_REGISTRY_END       0x007F9178u  /* [static] EXCLUSIVE, and it is live data */
#define NFSU2_FNG_REGISTRY_COUNT     180          /* [static] (END-BASE)/0x1C */
#define NFSU2_FNG_REGISTRY_STRIDE    0x1C         /* [static] screen registry row size, 0x1C bytes */
#define NFSU2_FENGPOOL_INDEX         0x007F9178u  /* [static] FEng pool id (reads 2); aliases the registry end address */
#define NFSU2_FENGPOOL_SIZE          0x007F917Cu  /* [static] FEng pool size in bytes; reads 400,000 */
#define NFSU2_FN_CREATE_FNGOBJECT    0x0050B790u  /* [static] CreateFNGObject */
#define NFSU2_FN_GET_FNGDATA         0x0050B840u  /* [static] GetFNGDataForHash */
#define NFSU2_FN_SET_FNG_INIT_HANDLER 0x0050B8E0u /* [static] (name, factory): claims a registry row */
#define NFSU2_FN_STRCMP_NOCASE       0x0043DCC0u  /* [static] what the registry, the level sorter and the pool selector all match on */
#define NFSU2_SITE_FNGREG_BASE_A     0x0050B79Cu  /* [static] mov esi,0x7F7DCC */
#define NFSU2_SITE_FNGREG_END_A      0x0050B7D8u  /* [static] cmp esi,0x7F917C */
#define NFSU2_SITE_FNGREG_BASE_B     0x0050B8EBu  /* [static] mov esi,0x7F7DC8 */
#define NFSU2_SITE_FNGREG_END_B      0x0050B906u  /* [static] cmp esi,0x7F9178 */
#define NFSU2_SITE_FNGREG_NULL_CHECK 0x0050B7CFu  /* [static] cmp [esi],0: the NULL-factory refusal */

/* [static] frontend singleton; +0x10 heads the circular screen stack */
typedef struct nfsu2_ui_data {
    nfsu2_ptr vtable;               /* +0x00 vtable pointer (UIData) */
    nfsu2_u8  unk04;                /* +0x04 */
    nfsu2_u8  unk05;                /* +0x05 */
    nfsu2_u8  unk06;                /* +0x06 */
    nfsu2_u8  unk07;                /* +0x07 */
    nfsu2_ptr msgQueueHost;         /* +0x08 pointer to a 0x5254-byte object holding the message queue */
    nfsu2_ptr dataC;                /* +0x0C pointer to a 0x3420-byte object */
    nfsu2_ptr stackNext;            /* +0x10 screen stack head; sentinel inside the object */
    nfsu2_ptr stackPrev;            /* +0x14 previous link of the screen stack */
} nfsu2_ui_data;
NFSU2_ASSERT(ui_data, sizeof(nfsu2_ui_data) == 0x18);

/* [static] screen-stack entry: a package name and its placement */
typedef struct nfsu2_level_sorter_entry {
    nfsu2_ptr next;                 /* +0x00 */
    nfsu2_ptr prev;                 /* +0x04 */
    nfsu2_ptr fngName;              /* +0x08 char* screen name, compared case-insensitively */
    nfsu2_u32 indexInLevelSorter;   /* +0x0C the z index, rewritten when the stack changes */
    nfsu2_u32 unk10;                /* +0x10 */
    nfsu2_u32 callerArg;            /* +0x14 the caller's argument */
    nfsu2_u32 placementFlags;       /* +0x18 placement flags */
} nfsu2_level_sorter_entry;
NFSU2_ASSERT(level_sorter_entry, sizeof(nfsu2_level_sorter_entry) == 0x1C);

/* [used] loaded frontend package; points into the decompressed blob */
typedef struct nfsu2_fe_package {
    nfsu2_ptr vtable;               /* +0x00 vtable pointer (0x0079B15C) */
    nfsu2_ptr next;                 /* +0x04 */
    nfsu2_ptr prev;                 /* +0x08 */
    nfsu2_ptr data;                 /* +0x0C the decompressed FEng blob */
    nfsu2_ptr binsection;           /* +0x10 section header; its dword[0] is 0x00030203 or 0x00030210 */
    nfsu2_ptr fngObject;            /* +0x14 the C++ controller */
    nfsu2_ptr fngInfo;              /* +0x18 the live element tree */
    nfsu2_u16 unk1C;                /* +0x1C */
    nfsu2_u16 unk1E;                /* +0x1E */
    nfsu2_ptr fngData;              /* +0x20 the package's row in the screen registry */
    nfsu2_u32 unk24[10];            /* +0x24 */
    nfsu2_u32 controlMask;          /* +0x4C */
    nfsu2_u32 unk50;                /* +0x50 cleared on unload */
} nfsu2_fe_package;
NFSU2_ASSERT(fe_package, sizeof(nfsu2_fe_package) == 0x54);
#define NFSU2_LEVEL_SORTER_POOL      0x008384B0u  /* [static] pLevelSorterSlotPool */
#define NFSU2_LEVEL_SORTER_SLOTS     32           /* [static] the open-screen cap */
#define NFSU2_FE_PACKAGE_LIST        0x008637B0u  /* [used] SomethingUI, the loaded-package list */
#define NFSU2_FE_PACKAGE_LIST_TAIL   0x008637B8u  /* [static] tail of the loaded frontend package list */
#define NFSU2_FN_FE_FIND_PACKAGE     0x0051BD10u  /* [used] FindFNGInEntriesOf- SomethingUI, cdecl(name) -> entry; 97 callers */
#define NFSU2_FN_FE_PACKAGE_TO_TOP   0x0051BB70u  /* [used] SomethingUI::MoveEntry- ForFNGToTopAndReturnIt, thiscall(list, name) */
#define NFSU2_FN_ROWS_RECOLOR        0x0051FD10u  /* [used] IconScroller::51FD10 */
#define NFSU2_FN_ROWS_REPAINT        0x0051FF40u  /* [used] thiscall(screen): runs every row's painter */
#define NFSU2_VTABLE_UIDATA          0x0079BCD8u  /* [static] vtable of the UIData frontend object */
#define NFSU2_VTABLE_FE_PACKAGE_LIST 0x0079B910u  /* [static] vtable of the loaded-package list */
#define NFSU2_VTABLE_FEPACKAGE       0x0079B15Cu  /* [static] SomethingUIImpl */
#define NFSU2_VTABLE_BASEFNGOBJECT   0x0079AC00u  /* [static] vtable of the base screen controller class */
#define NFSU2_VTABLE_UIMESSAGE       0x0079AB60u  /* [static] vtable of the UI message object */
#define NFSU2_O_UIDATA_STACK         0x10         /* [static] UIData: sentinel of the screen stack list */
#define NFSU2_FN_UIDATA_CTOR         0x005372E0u  /* [static] UIData constructor */
#define NFSU2_FN_ADD_FNG             0x00555D00u  /* [static] UIData::AddFNGToUIObject, pushes a screen; thiscall */
#define NFSU2_FN_SHOW_FNG_BY_NAME    0x00555E80u  /* [static] AddFngToUIObject_1: cdecl(name, mask), one call opens a screen */
#define NFSU2_FN_SHOW_FNG_OVER       0x00555F10u  /* [static] AddFngToUIObjectWrapper show over an anchor */
#define NFSU2_FN_SHOW_FNG            0x00537980u  /* [static] ShowFNG, cdecl 3 */
#define NFSU2_FN_UIDATA_SHOW_FNG     0x005377A0u  /* [static] UIData method that shows a screen package */
#define NFSU2_FN_POP_PACKAGE         0x00537580u  /* [static] THE pop; sends NFSU2_FEMSG_POPPED first */
#define NFSU2_FN_CLOSE_PACKAGE       0x00537750u  /* [static] unlink then pop */
#define NFSU2_FN_SWITCH_PACKAGES     0x0051CBA0u  /* [static] sends NFSU2_FEMSG_SWITCHED_AWAY */
#define NFSU2_FN_NUKE_ALL_SCREENS    0x00542390u  /* [static] closes every open frontend screen */
#define NFSU2_FN_GET_TOP_PACKAGE     0x0050C8E0u  /* [static] returns the topmost screen package */
#define NFSU2_FN_FIND_TOP_PACKAGE    0x0050CE30u  /* [static] (hashes[], n): skips the listed screens */
#define NFSU2_FN_GET_FNGINFO         0x0052CEF0u  /* [static] name -> FNGInfo*, the gateway to every widget call below */
#define NFSU2_FN_IS_FNG_LOADED       0x0052CF60u  /* [static] tests whether a named screen package is loaded */
#define NFSU2_FN_ADD_JOY_HANDLERS    0x0052CDD0u  /* [static] per-screen pad binding */
#define NFSU2_FN_MAKE_CONTROL_MASK   0x0050D2D0u  /* [static] builds a screen's controller input mask */
#define NFSU2_FN_SET_CONTROL_MASK    0x00537950u  /* [static] sets a screen's controller input mask */
#define NFSU2_FN_FE_TICK             0x005663B0u  /* [static] the per-frame FE tick that consumes the dirty bits */
#define NFSU2_FN_CRT_MALLOC          0x00575620u  /* [static] operator new: jmp to CRT malloc; 1,595 call sites, CRT heap */
#define NFSU2_FN_CRT_FREE            0x00575630u  /* [static] operator delete: jmp to CRT free; 1,214 call sites */
#define NFSU2_FN_FE_DEBUG_PRINT      0x0050D510u  /* [static] frontend debug print; stubbed to return 0 in retail */
#define NFSU2_FN_CIHASH              0x00505450u  /* [static] case-insensitive hash of screen, widget, message names */
#define NFSU2_FN_BASE_NOTIFY         0x0055B5C0u  /* [static] FNGObject::BaseNotify; every screen handler chains here */
#define NFSU2_FN_HANDLE_TEXTBOX      0x0054E5B0u  /* [static] text box message handler */
#define NFSU2_FN_SEND_MSG_TO_FNG     0x0055DDA0u  /* [static] cdecl(msg, fngName), 208 callers, synchronous */
#define NFSU2_FN_SEND_MSG_THIS       0x0055DC20u  /* [static] the thiscall twin */
#define NFSU2_FN_BROADCAST_MSG       0x0055DDE0u  /* [static] cdecl 2 -> the broadcast below */
#define NFSU2_FN_SEND_MSG_ALL        0x0055DC50u  /* [static] up to 32 packages */
#define NFSU2_FN_SEND_MSG_QUEUED     0x0051CDF0u  /* [static] sends a UI message deferred, not on caller stack */
#define NFSU2_FN_QUEUE_UI_MESSAGE    0x0051AA20u  /* [static] queues a UI message for later delivery */
#define NFSU2_O_UIMSG_PARAM          0x0C         /* [static] UIMessage: opaque parameter passed through to the handler */
#define NFSU2_O_UIMSG_TARGET         0x10         /* [static] UIMessage: routing; negative route code or a UIElement* */
#define NFSU2_O_UIMSG_ORIGIN         0x14         /* [static] UIMessage: FNGInfo* of the sending screen */
#define NFSU2_O_UIMSG_MSG            0x18         /* [static] UIMessage: the message id (a cshash) */
#define NFSU2_O_UIMSG_PAYLOAD        0x1C         /* [static] UIMessage: payload, SendMsgQueued's third argument */
#define NFSU2_FN_UI_PUMP             0x00541FC0u  /* [static] frontend message pump; drains the UI queue, 5 call sites */
#define NFSU2_O_UIHOST_MSG_QUEUE     0x4114       /* [static] UI message list on UIData+0x08's object (head at +0x411C) */
#define NFSU2_FN_UI_DELIVER_ELEMENT  0x005367E0u  /* [static] delivers a message to a UIElement, walking its +0x3C list */
#define NFSU2_FN_FNG_SCRIPT_RUN      0x0052C7C0u  /* [static] FNG script-binding interpreter; opcodes not decoded */
#define NFSU2_SITE_MSG_DISPATCH_A    0x0055DDC1u  /* [static] push fngInfo/0/0/msg */
#define NFSU2_SITE_MSG_DISPATCH_B    0x0055DC3Cu  /* [static] the second site */
#define NFSU2_FEMSG_POPPED           0xD9CA113Du  /* [static] "you are being popped", sent by NFSU2_FN_POP_PACKAGE */
#define NFSU2_FEMSG_SWITCHED_AWAY    0x5ECA113Du  /* [static] sent by NFSU2_FN_SWITCH_PACKAGES */
#define NFSU2_FEMSG_BACK_TO_MAIN     0x2C0E485Au  /* [static] handled by BaseNotify itself */
#define NFSU2_FNG_ANIM_FORWARD       0xDE6EFF34u  /* [static] cshash("FORWARD"): an animation/script name, not a message */
#define NFSU2_FEMSG_ITEM_SELECTED    0xD05FC3A3u  /* [static] the generic list selection */
#define NFSU2_FN_SET_LABEL_LANG      0x0050C900u  /* [used] (UILabel*, langHash) */
#define NFSU2_FN_SET_LABEL_LANG_H    0x00495460u  /* [static] (fng, elemHash, lang) */
#define NFSU2_FN_SET_LABEL_LANG_N    0x00495490u  /* [static] (fng, elemName, lang) */
#define NFSU2_FN_SET_LABEL_FMT       0x00537B30u  /* [observed] (UILabel*, fmt, ...) */
#define NFSU2_FN_SET_LABEL_FMT_H     0x00537B80u  /* [used] (fng, elemHash, fmt, ...): the general one */
#define NFSU2_FN_SET_LABEL_FMT_SHOW  0x00537BE0u  /* [used] SetNullableUILabel- FormattedStringAndMake- Visible (label, fmt, ...) */
#define NFSU2_FN_LANG_STRING         0x004FFA80u  /* [used] GetLanguageString(hash) -> char*; miss gives error string */
#define NFSU2_FN_SET_LABEL_WCHAR     0x00537AB0u  /* [static] sets a label's text from a wide string */
#define NFSU2_FN_UILABEL_SETSTRING   0x00535FE0u  /* [static] UILabel method: sets a char string */
#define NFSU2_FN_UILABEL_SETWCHAR    0x00535F40u  /* [static] UILabel method: sets a wide string */
#define NFSU2_FE_SCRATCH             0x00864218u  /* [static] the 1 KB vsprintf buffer */
#define NFSU2_FN_FIND_LABEL_BY_HASH  0x00537A10u  /* [static] gates on type == 2 */
#define NFSU2_FN_SET_TEXTURE         0x0050C990u  /* [static] (UIElement*, texHash) */
#define NFSU2_FN_SET_TEXTURE_BY_NAME 0x00495400u  /* [static] sets a widget texture by screen and element name */
#define NFSU2_FN_SET_TEXTURE_BY_HASH 0x00495430u  /* [static] sets a widget texture by screen and element hash */
#define NFSU2_FN_SHOW_ELEMENT        0x0050CA50u  /* [static] and its children */
#define NFSU2_FN_HIDE_ELEMENT        0x0050CA00u  /* [static] hides a widget element */
#define NFSU2_FN_SHOW_BY_NAME        0x00495500u  /* [static] shows a widget by screen name and element name */
#define NFSU2_FN_HIDE_BY_NAME        0x004954C0u  /* [static] hides a widget by screen name and element name */
#define NFSU2_FN_SHOW_BY_HASH        0x00495520u  /* [static] shows a widget by screen name and element hash */
#define NFSU2_FN_HIDE_BY_HASH        0x004954E0u  /* [static] hides a widget by screen name and element hash */
#define NFSU2_FN_FE_SET_CENTER       0x0051D4D0u  /* [static] sets a widget's center position (obj, x, y) */
#define NFSU2_FN_FE_GET_CENTER       0x0051D620u  /* [static] reads a widget's center position */
#define NFSU2_FN_FE_SET_COLOR        0x0051D7F0u  /* [static] sets a widget's color (obj, rgba) */
#define NFSU2_FN_SET_ANIM_BY_NAME    0x0051CF70u  /* [used] (elem,"Fade_Out",1) */
#define NFSU2_FN_SET_ANIM_BY_HASH    0x0051CFE0u  /* [static] starts a widget animation chosen by hash */
#define NFSU2_FN_SET_ANIM_H_NAME     0x00537C00u  /* [used] (fng, hash, name, b) */
#define NFSU2_FN_IS_SCRIPT_RUNNING   0x00537D40u  /* [static] tests whether a widget script is running */
#define NFSU2_FN_IS_ANIM_ONGOING     0x0051D040u  /* [static] tests whether a widget animation is still playing */
#define NFSU2_FN_GET_ELEM_TOPLEFT    0x0051D070u  /* [static] gets a widget's top-left corner */
#define NFSU2_FN_GET_ELEM_RIGHTBOT   0x0051D170u  /* [static] gets a widget's bottom-right corner */
#define NFSU2_FN_GET_ELEM_RECT       0x0051D9F0u  /* [static] gets a widget's bounding rectangle */
#define NFSU2_FN_IS_POINT_IN_ELEM    0x0052D020u  /* [static] tests whether a point lies inside a widget */
#define NFSU2_FN_SHOW_DIALOG         0x00558020u  /* [static] shows a dialog; 13 typed wrappers; reply comes as message */
#define NFSU2_FN_VISIT_UI            0x00504880u  /* [static] thiscall on FNGInfo */
#define NFSU2_FN_VISIT_CONTAINER     0x00504830u  /* [static] visits the children of a container widget */
#define NFSU2_FN_VISITOR_BY_HASH     0x005048D0u  /* [static] visitor callback: matches widget hash at +0x10 */
#define NFSU2_FN_UI_FIND_BY_KEY2     0x005048F0u  /* [static] visitor callback: matches second key at +0x0C */
#define NFSU2_FN_FIND_ELEM_BY_HASH   0x00517F80u  /* [static] FNGInfo::FindUIElement ByHash */
#define NFSU2_FN_CONNECT_RESOURCES   0x00518140u  /* [static] connects a screen's widgets to their resources */
#define NFSU2_FN_LIST_ADD_AFTER      0x005053B0u  /* [static] List::AddAfter; what links a cloned widget in */
#define NFSU2_FN_CREATE_OPTION_ROWS  0x004DBA50u  /* [static] the engine's OWN runtime widget creation, from a template row */
#define NFSU2_FN_DESTROY_OPTION_ROWS 0x004CB7C0u  /* [static] destroys the runtime-created option rows */
#define NFSU2_BIN_FNG_RAW            0x00030203u  /* [static] one package, raw */
#define NFSU2_BIN_FNG_COMPRESSED     0x00030210u  /* [static] and compressed */
#define NFSU2_MAGIC_FENG             0xE76E4546u  /* [static] 'FEn'+('g'|0x80) */
#define NFSU2_MAGIC_PKHD             0x64486B50u  /* [static] 'PkHd' chunk tag, the package header */
#define NFSU2_O_FENG_PKHD            0x08         /* [static] offset of the PkHd chunk in an FEng body */
#define NFSU2_O_FENG_VERSION         0x10         /* [static] gate: >= 0x00020000 */
#define NFSU2_O_PKHD_NAME            0x28         /* [static] package header: package file name, "<Name>.fng" */
#define NFSU2_FN_LOAD_FNG_SECTION    0x0051BD30u  /* [static] loads an .fng section; load table index 25, no direct callers */
#define NFSU2_FN_UNLOAD_FNG_SECTION  0x005425A0u  /* [static] index 25 of the unload table */
#define NFSU2_FN_LOAD_LANG_SECTION   0x005125B0u  /* [static] index 22, the NFSU2_BIN_LANGUAGE table */
#define NFSU2_FN_UNLOAD_LANG_SECTION 0x004FFAE0u  /* [static] unloads a language section; unload table index 22 */
#define NFSU2_FN_PACKAGE_ADD         0x0051BCA0u  /* [static] allocates the 0x54 record and appends it */
#define NFSU2_FN_HUFF_DECOMPRESS     0x005744C0u  /* [static] the alternate codec */
#define NFSU2_FN_HUFF_EXPAND         0x00573840u  /* [static] (EAX src, dst) */
#define NFSU2_O_HUFF_EXPANDED_SIZE   0x08         /* [static] u32 */
#define NFSU2_O_HUFF_COMPRESSED_SIZE 0x0C         /* [static] u32, header excluded */
#define NFSU2_O_HUFF_STREAM          0x10         /* [static] the code stream after the 0x10 header */
#define NFSU2_FN_PARSE_RESL          0x00518380u  /* [static] ResL/RsNm/RsRq */
#define NFSU2_FN_PARSE_OBJL          0x005554A0u  /* [static] ObjL/FObj/ObjD/Scrp/ MsgR/Butn */
#define NFSU2_FN_PARSE_TARG          0x005184E0u  /* [static] parses a package's Targ chunk */
#define NFSU2_FN_PARSE_PKGR          0x00551580u  /* [static] parses a package's PkgR chunk */
#define NFSU2_FN_PARSE_TYPS          0x005049A0u  /* [static] parses a package's TypS chunk */
#define NFSU2_FN_PACKAGE_STARTUP     0x0052B370u  /* [static] package startup run after the object tree is built */
#define NFSU2_SITE_PACKAGE_STARTUP   0x005557D4u  /* [static] call site of startup: tree built, not yet shown */
#define NFSU2_GAME_MODE_BITS         0x00850078u  /* [used] current game mode, one bit at a time; compare with == */
#define NFSU2_GAMEMODE_CAREER        0x0001       /* [used] set 0x00495A3D */
#define NFSU2_GAMEMODE_MAIN_MENU     0x0002       /* [static] offline main menu */
#define NFSU2_GAMEMODE_04            0x0004       /* [static] game mode bit 4; also accepted by per-car barrier setup */
#define NFSU2_GAMEMODE_ONLINE        0x0008       /* [static] set 0x004F98DF and four more */
#define NFSU2_GAMEMODE_OPTIONS       0x0010       /* [static] game mode bit 0x10: options menu */
#define NFSU2_GAMEMODE_QUICK_RACE    0x0020       /* [static] game mode bit 0x20: quick race */
#define NFSU2_GAMEMODE_CUSTOMIZE_OL  0x0100       /* [static] customize reached from online */
#define NFSU2_GAMEMODE_LAN           0x0200       /* [static] set 0x004AEE1A. THE value that sends the connect to 127.0.0.1 */
#define NFSU2_GAMEFLOW_STATE         0x008654A4u  /* [used] current gameflow state, 0-9; 6 = RACING */
#define NFSU2_GAMEFLOW_LOADDESC      0x0086515Cu  /* [used] object a gameflow state handler runs on; +0x08/+0x0C = load */
#define NFSU2_GAMEFLOW_STATE_NAMES   0x007FA9E0u  /* [used] 10 x char*, to 0x0079FFD4 */
#define NFSU2_GFSTATE_NONE           0            /* [static] gameflow state 0: none */
#define NFSU2_GFSTATE_LOADING_FRONTEND 1          /* [static] gameflow state 1: loading the frontend */
#define NFSU2_GFSTATE_UNLOADING_FRONTEND 2        /* [static] gameflow state 2: unloading the frontend */
#define NFSU2_GFSTATE_IN_FRONTEND    3            /* [used] gameflow state 3: in the frontend */
#define NFSU2_GFSTATE_LOADING_REGION 4            /* [static] gameflow state 4: loading a region */
#define NFSU2_GFSTATE_LOADING_TRACK  5            /* [static] gameflow state 5: loading a track */
#define NFSU2_GFSTATE_RACING         6            /* [used] gameflow state 6: racing */
#define NFSU2_GFSTATE_UNLOADING_TRACK 7           /* [static] gameflow state 7: unloading a track */
#define NFSU2_GFSTATE_UNLOADING_REGION 8          /* [static] gameflow state 8: unloading a region */
#define NFSU2_GFSTATE_EXIT_DEMO_DISC 9            /* [static] gameflow state 9: exit demo disc */
#define NFSU2_HOTPOS_DEST            0x00890140u  /* [static] hot-position destination; moving cars this way misbehaves */
#define NFSU2_HOTPOS_REQUEST         0x008900CEu  /* [used] hot-position request byte; driving it misbehaves */

/* [observed] cheat table row: pure data, a match only sets a latch byte */
typedef struct nfsu2_cheat {
    char      code[0x20];           /* +0x00 the typed code, NUL-padded */
    nfsu2_u32 cheatType;            /* +0x20 cheat type: 1, 2, 5, 6 or 7 */
    nfsu2_u32 cheatData;            /* +0x24 which cheat within the type; cshash for 6 and 7 */
    nfsu2_u32 groupId;              /* +0x28 rows sharing it are mutually exclusive; 0 on all */
    nfsu2_u32 confirmUiId;          /* +0x2C confirm UI id, copied to the screen on a match */
    nfsu2_u8  hasBeenTriggered;     /* +0x30 the latch; the only field any consumer reads */
    nfsu2_u8  survivesReset;        /* +0x31 0 lets the reset clear the latch; 1 on all rows */
    nfsu2_u8  cheatEnabled;         /* +0x32 per-row switch; matching bails when clear */
    nfsu2_u8  pad33;                /* +0x33 alignment padding, 0 in every dump */
} nfsu2_cheat;
NFSU2_ASSERT(cheat, sizeof(nfsu2_cheat) == 0x34);

/* [static] cheat keystroke ring plus the cheat table's base and count */
typedef struct nfsu2_cheat_input {
    nfsu2_ptr vtable;               /* +0x00 vtable pointer (0x007A0604) */
    nfsu2_u8  doCheatCheck;         /* +0x04 the gate; key handling returns early when 0 */
    nfsu2_u8  cheatExecuted;        /* +0x05 */
    nfsu2_u8  pad06[2];             /* +0x06 alignment padding, 0 in every dump */
    nfsu2_u32 lastConfirmUiId;      /* +0x08 confirm UI id of the last matched row */
    nfsu2_ptr cheats;               /* +0x0C pointer to the nfsu2_cheat[numCheats] table */
    nfsu2_u32 numCheats;            /* +0x10 count of cheat rows; 0x14 after InitCheats */
    char      typedCheat[0x20];     /* +0x14 32-byte ring of typed keys */
    nfsu2_u32 typedCheatLength;     /* +0x34 keystroke counter, not a length; zeroed on match */
    nfsu2_u32 unk38;                /* +0x38 zeroed by the constructor, unread */
} nfsu2_cheat_input;
NFSU2_ASSERT(cheat_input, sizeof(nfsu2_cheat_input) == 0x3C);
#define NFSU2_CHEAT_TABLE            0x007FB960u  /* [static] nfsu2_cheat[20] */
#define NFSU2_CHEAT_TABLE_END        0x007FBD70u  /* [static] end of the cheat table (exclusive); no slack after it */
#define NFSU2_CHEAT_COUNT            0x14         /* [static] number of cheat table rows (20) */
#define NFSU2_CHEAT_STRIDE           0x34         /* [static] cheat table row size, 0x34 bytes */
#define NFSU2_CHEAT_INPUT            0x00865930u  /* [static] the one instance */
#define NFSU2_CHEAT_INPUT_VTABLE     0x007A0604u  /* [static] vtable of the keystroke-ring cheat input object */
#define NFSU2_CHEAT_GATE_BYTE        0x00865934u  /* [static] == screen + 0x04 */
#define NFSU2_CHEATS_INITIALISED     0x00866634u  /* [static] bit 0 is InitCheats' once-guard */
#define NFSU2_CHEAT_MONEY_200        0x0086512Cu  /* [static] extra-money cheat string "regmybank" */
#define NFSU2_CHEAT_MONEY_1000       0x00865130u  /* [static] extra-money cheat string "ordermebaby" */
#define NFSU2_CHEAT_CAREER_NEVER     0x008383C8u  /* [static] the DoCareerCheat(0) arm; unreachable in retail */
#define NFSU2_CHEAT_STR_AD_BESTBUY   0x0079C1B8u  /* [static] the only literal the region gate hashes */
#define NFSU2_O_CHEATSCREEN_GATE     0x04         /* [static] +0x04: cheat-check enable byte (doCheatCheck) */
#define NFSU2_O_CHEATSCREEN_CHEATS   0x0C         /* [static] the repoint target */
#define NFSU2_O_CHEATSCREEN_COUNT    0x10         /* [static] +0x10: number of cheat table rows */
#define NFSU2_CHEATTYPE_VISUALS      1            /* [static] cheat type 1: visual-part unlock */
#define NFSU2_CHEATTYPE_PERFORMANCE  2            /* [static] cheat type 2: performance-part unlock */
#define NFSU2_CHEATTYPE_CAREER       5            /* [static] the ONLY type acted on at entry time; REGMEBABY */
#define NFSU2_CHEATTYPE_SPONSOR_CAR  6            /* [static] data = cshash SPONSOR_ */
#define NFSU2_CHEATTYPE_SPONSOR_VINYL 7           /* [static] data = cshash AD_* */
#define NFSU2_FN_CHEAT_INIT          0x00575770u  /* [static] ctor AND table builder */
#define NFSU2_FN_CHEAT_RESET_LATCH   0x00575FD0u  /* [static] no-op on this table */
#define NFSU2_FN_CHEAT_TRIGGERED     0x00576000u  /* [static] (this, type, data) */
#define NFSU2_FN_CHEAT_UNDO_GROUP    0x00576050u  /* [static] returns at once on 0 */
#define NFSU2_FN_CHEAT_EXTRA_MONEY   0x00576090u  /* [static] [0x86512C]+[0x865130] */
#define NFSU2_FN_CHEAT_APPLY_CAREER  0x005760A0u  /* [static] DoCareerCheat(data) */
#define NFSU2_FN_CHEAT_ENABLE        0x00579C90u  /* [static] turns the cheat keystroke sniffer on (gate = 1) */
#define NFSU2_FN_CHEAT_DISABLE       0x00579CA0u  /* [static] turns the cheat keystroke sniffer off (gate = 0) */
#define NFSU2_FN_CHEAT_MATCHED       0x00579CB0u  /* [static] CheatMatched(index) */
#define NFSU2_FN_CHEAT_CAR_BY_CHEAT  0x00579D30u  /* [static] (5,3) then carIndex 0x1B or 0x15 */
#define NFSU2_FN_CHEAT_IS_REGMEBABY  0x00579D60u  /* [static] hardwired (5,3) */
#define NFSU2_FN_CHEAT_IS_SPONSOR    0x00579D70u  /* [static] tests whether a cheat is of type 6 (sponsor car) */
#define NFSU2_FN_CHEAT_IS_VISUAL     0x00579D80u  /* [static] tests whether a cheat is of type 1 (visuals) */
#define NFSU2_FN_CHEAT_IS_PERF       0x00579D90u  /* [static] tests whether a cheat is of type 2 (performance) */
#define NFSU2_FN_CHEAT_IS_VINYL      0x00579DA0u  /* [static] tests whether a cheat is of type 7 (sponsor vinyl) */
#define NFSU2_FN_CHEAT_CHECK         0x0057B8B0u  /* [static] CheatCheck(key) */
#define NFSU2_FN_UI_HANDLE_KEY       0x0055DBD0u  /* [static] sole caller is the window procedure */
#define NFSU2_FN_MAIN_WNDPROC        0x005CCD60u  /* [static] main window procedure; its WM_CHAR feeds cheat input */
#define NFSU2_APP_ACTIVE             0x00870988u  /* [used] u32 WM_ACTIVATEAPP wParam; 0 parks the message pump in GetMessageA */
#define NFSU2_FN_CHEAT_CTOR_THUNK    0x0077DCA0u  /* [static] static-init (.CRT$XC) thunk that constructs the cheat input */
#define NFSU2_FN_CHEAT_DTOR_THUNK    0x007821D0u  /* [static] restores the vtable */
#define NFSU2_FN_LSSPLASH_CTOR       0x004A90F0u  /* [static] turns the sniffer ON */
#define NFSU2_FN_LSSPLASH_DTOR       0x004A92B0u  /* [static] splash screen destructor; turns the cheat sniffer off */
#define NFSU2_FN_STRLEN_NULLCHECK    0x0043DBB0u  /* [static] strlen helper that tolerates a null pointer */
#define NFSU2_FN_PLAY_UI_SOUND       0x0051DE60u  /* [static] plays a frontend UI sound */
#define NFSU2_FN_VISUAL_PART_AVAIL   0x00529D60u  /* [static] calls IsVisual AND IsVinyl */
#define NFSU2_FN_PERF_PART_AVAIL     0x00529E30u  /* [static] performance-part availability check; calls IsPerf */
#define NFSU2_FN_PERF_PART_AVAIL_B   0x0052A110u  /* [used] two IsPerf sites */
#define NFSU2_FN_VINYL_AVAIL         0x00515500u  /* [static] ORs IsVinyl in */
#define NFSU2_SITE_CHEAT_TABLE_BASE  0x00575F56u  /* [static] mov [esi+0xC],table */
#define NFSU2_SITE_CHEAT_TABLE_COUNT 0x00575F5Du  /* [static] mov [esi+0x10],0x14 */
#define NFSU2_SITE_CHEAT_ONCE_GUARD  0x0057578Eu  /* [static] test al,1 on the InitCheats once-guard bit */
#define NFSU2_SITE_CHEAT_ONCE_SET    0x005757B6u  /* [static] or ds:0x866634,1 */
#define NFSU2_SITE_CHEAT_REGION_GATE 0x00575F92u  /* [static] cmp _gameRegion,ebx */
#define NFSU2_SITE_CHEAT_BESTBUY_OFF 0x00575F9Au  /* [static] mov [ebp+0x32],bl */
#define NFSU2_SITE_WNDPROC_WM_CHAR   0x005CCF55u  /* [static] call UIHandleKey */
#define NFSU2_SITE_CHEAT_CHECK_CALL  0x0055DC12u  /* [static] call CheatCheck */
#define NFSU2_SITE_CHEAT_MATCH_CALL  0x0057B94Au  /* [static] call CheatMatched */
#define NFSU2_SITE_CHEAT_SNIFF_ON    0x004A9251u  /* [static] call Enable, ctor */
#define NFSU2_SITE_CHEAT_SNIFF_OFF   0x004A92E0u  /* [static] call Disable, dtor */

/* =====================================================================
 * PART 6 - REACHING THE DATA
 * ===================================================================== */
#define NFSU2_POOLS                  0x00828218u  /* [used] memory pool record array base; stride 0x58 */
#define NFSU2_POOL_STRIDE            0x58         /* [static] size of one memory pool record, 0x58 bytes */
#define NFSU2_N_POOL_SLOTS           8            /* [static] the `and 7` bound */
#define NFSU2_POOLS_END              0x008284D8u  /* [static] end of the pool record array (exclusive) */

/* [static] allocation header; every live block is on a pool list */
typedef struct nfsu2_alloc_hdr {
    nfsu2_ptr next;                 /* +0x00 next block link; list circular on the pool record */
    nfsu2_ptr prev;                 /* +0x04 previous block link */
    nfsu2_u8  poolId;               /* +0x08 pool id, the tag & 7 */
    nfsu2_u8  guard;                /* +0x09 guard byte, 0x22; cleared on free */
    nfsu2_u16 backOffset;           /* +0x0A distance from block start to this header */
    nfsu2_u32 blockSize;            /* +0x0C block size charged to the pool's used total */
    nfsu2_u32 userSize;             /* +0x10 size the caller asked for */
} nfsu2_alloc_hdr;
NFSU2_ASSERT(alloc_hdr, sizeof(nfsu2_alloc_hdr) == 0x14);

/* [static] one region of a memory pool, allocated by CRT malloc */
typedef struct nfsu2_pool_chunk {
    nfsu2_ptr next, prev;           /* +0x00 next chunk link */
    nfsu2_ptr base;                 /* +0x08 base address of the region */
    nfsu2_u32 size;                 /* +0x0C size of the region in bytes */
} nfsu2_pool_chunk;
NFSU2_ASSERT(pool_chunk, sizeof(nfsu2_pool_chunk) == 0x10);
#define NFSU2_ALLOC_HDR              0x14         /* [observed] before the ptr */
#define NFSU2_ALLOC_GUARD            0x22         /* [observed] guard byte value 0x22 stored in an allocation header */
#define NFSU2_O_POOL_LIVEHEAD        0x0C         /* [observed] +0x0C: head of the pool's live-allocation list */
#define NFSU2_O_POOL_LIVETAIL        0x10         /* [observed] +0x10: tail of the pool's live-allocation list */
#define NFSU2_O_POOL_CHUNKHEAD       0x14         /* [observed] +0x14: head of the pool's chunk (region) list */
#define NFSU2_O_POOL_CHUNKTAIL       0x18         /* [observed] +0x18: tail of the pool's chunk (region) list */
#define NFSU2_O_POOL_NTOTALEVER      0x20         /* [observed] lifetime allocs */
#define NFSU2_FN_POOL_FREE_PUBLIC    0x00440540u  /* [static] hdr = p - 0x14 */
#define NFSU2_FN_POOL_INTEGRITY      0x0043FEF0u  /* [static] walks both lists and asserts both guards */
#define NFSU2_FN_POOL_ADDBLOCK       0x00440090u  /* [static] (id, block, size) */
#define NFSU2_SITE_ALLOC_GUARD_SET   0x004404FBu  /* [static] the ONLY stamp */

/* [observed] free-block header of a memory pool */
typedef struct nfsu2_pool_free_block {
    nfsu2_ptr next;                 /* +0x00 next free block, or the sentinel */
    nfsu2_ptr prev;                 /* +0x04 previous free block, or the sentinel */
    nfsu2_u32 size;                 /* +0x08 block bytes, including the 0x10 header */
    nfsu2_u32 guard;                /* +0x0C guard word 0x44443333 */
} nfsu2_pool_free_block;
NFSU2_ASSERT(pool_free_block, sizeof(nfsu2_pool_free_block) == 0x10);
#define NFSU2_POOLBLK_GUARD          0x44443333u  /* [observed] guard dword in every free-block header */
#define NFSU2_POOLBLK_HDR            0x10         /* [observed] free-block header size, 0x10 bytes */
#define NFSU2_POOLS_BY_ID            0x00828154u  /* [static] the second index: pointers to the records */
#define NFSU2_POOL_SELECTOR_TABLE    0x0082802Cu  /* [static] u32[8], indexed by tag & 7 at 0x004403C1 */
#define NFSU2_FN_CREATE_POOL         0x00440330u  /* [static] (id, block, size, name); NO bound check */
#define NFSU2_FN_POOL_ALLOC          0x00440820u  /* [static] SomeAllocWrapper */
#define NFSU2_FN_POOL_ALLOC_TAGGED   0x00440390u  /* [static] the tag & 7 site */
#define NFSU2_FN_SETUP_POOLS         0x0057ED10u  /* [static] ??SetupPools: Online first, then Audio */
#define NFSU2_FENGPOOL_ARENA         0x008384A4u  /* [static] written once, read by no instruction */
#define NFSU2_O_POOL_NAME            0x00         /* [static] +0x00: pointer to the pool's name string in .rdata */
#define NFSU2_O_POOL_FREEHEAD        0x04         /* [static] +0x04: free-list sentinel, not the pool base */
#define NFSU2_O_POOL_FREETAIL        0x08         /* [static] +0x08: tail link of the pool's free list */
#define NFSU2_O_POOL_NLIVE           0x1C         /* [static] live allocations */
#define NFSU2_O_POOL_SIZE            0x24         /* [static] total, accumulates */
#define NFSU2_O_POOL_USED            0x28         /* [static] +0x28: bytes currently allocated in the pool */
#define NFSU2_O_POOL_PEAK            0x2C         /* [static] +0x2C: peak bytes allocated in the pool */
#define NFSU2_O_POOL_FREE            0x30         /* [static] +0x30: free bytes, only maintained after first alloc */
#define NFSU2_O_POOL_MINFREE         0x34         /* [static] +0x34: lowest free-byte figure seen in the pool */
#define NFSU2_O_POOL_FILLFLAGS       0x38         /* [static] 0xAA/0xEE enables */
#define NFSU2_POOL_MAIN              0x00828218u  /* [used] pool record for "Main Pool" */
#define NFSU2_POOL_FENG              0x008282C8u  /* [used] "FEngMemoryPool" */
#define NFSU2_POOL_ONLINE            0x00828320u  /* [used] pool record for "Online" */
#define NFSU2_POOL_CARS              0x00828378u  /* [used] pool record for "Cars" */
#define NFSU2_POOL_LANGUAGE          0x008283D0u  /* [used] "LanguageMemoryPool" */
#define NFSU2_POOL_AUDIO             0x00828428u  /* [used] "Audio Memory Pool" */
#define NFSU2_FN_CREATE_SLOTPOOL     0x00440DF0u  /* [static] creates a fixed-size slot pool */
#define NFSU2_FN_ALLOC_SLOTPOOL      0x00440B40u  /* [static] writes the header */
#define NFSU2_SITE_SLOTPOOL_NAME     0x00440B72u  /* [static] the ONLY name store */
#define NFSU2_SLOTPOOL_MAGIC         0x0000000Bu  /* [observed] at payload + 0x14 */
#define NFSU2_SLOTPOOL_HDR           0x30         /* [static] before the elements */
#define NFSU2_O_SLOTPOOL_NEXT        0x08         /* [static] extension block */
#define NFSU2_O_SLOTPOOL_NAME        0x0C         /* [observed] const char*, .rdata */
#define NFSU2_O_SLOTPOOL_TAG         0x14         /* [observed] == SLOTPOOL_MAGIC */
#define NFSU2_O_SLOTPOOL_FLAGS       0x20         /* [static] slot pool block flags */
#define NFSU2_O_SLOTPOOL_COUNT       0x24         /* [observed] slot pool element count */
#define NFSU2_O_SLOTPOOL_ITEMSZ      0x28         /* [observed] slot pool element size in bytes */
#define NFSU2_TEXINFO_TAIL           284          /* [used] runtime TextureInfo size, 0x11C bytes, at end of payload */
#define NFSU2_O_TEXINFO_NAME         0x0C         /* [observed] char[24], truncated */
#define NFSU2_O_TEXINFO_HASH         0x24         /* [observed] cshash of FULL name */
#define NFSU2_O_TEXINFO_WIDTH        0x44         /* [observed] u16, power of two */
#define NFSU2_O_TEXINFO_HEIGHT       0x46         /* [observed] u16, power of two */
#define NFSU2_O_TEXINFO_LOG2W        0x48         /* [static] u8, then u8 log2h */
#define NFSU2_O_TEXINFO_FORMAT       0x4A         /* [static] TextureInfo pixel format byte */
#define NFSU2_O_TEXINFO_FOURCC       0x90         /* [static] "DXT1", else zero */
#define NFSU2_MAGIC_SOLIDOBJECT      0x80134010u  /* [observed] mesh, name at +0xB4 */
#define NFSU2_O_SOLIDOBJECT_HASH     0x20         /* [observed] SolidObject name hash */
#define NFSU2_O_SOLIDOBJECT_NAME     0xB4         /* [observed] SolidObject mesh name, char[28] */
#define NFSU2_O_SOLIDLIST_PATH       0x30         /* [observed] SolidList file path, char[64] */
#define NFSU2_O_SOLIDLIST_GROUP      0x68         /* [static] SolidList group name */
#define NFSU2_MAGIC_TPK_HDR          0x33310001u  /* [observed] inside the TPK */
#define NFSU2_O_TPKHDR_NAME          0x04         /* [observed] char[24] pack name */
#define NFSU2_O_TPKHDR_FILE          0x20         /* [observed] char[32] .tpk name */
#define NFSU2_AUDIO_FINGERPRINT_LO   0x10         /* [static] payload window that */
#define NFSU2_AUDIO_FINGERPRINT_HI   0x3C         /* [static] matches the file on disk */
#define NFSU2_FN_RCMP_ALLOC          0x004FE2B0u  /* [static] allocates the "RCMP_Mem" track streaming arena */
#define NFSU2_RCMP_ARENA_PTR         0x0088F19Cu  /* [used] holds the START */
#define NFSU2_FN_FRAME_SCRATCH_INIT  0x0048CD60u  /* [static] allocates the two per-frame scratch buffers from the CRT heap */
#define NFSU2_FRAME_SCRATCH_SIZE     0x0082DA54u  /* [static] size of each scratch buffer, 0x64000 stock */
#define NFSU2_FRAME_SCRATCH_A        0x0082CC24u  /* [static] pointer to scratch buffer A */
#define NFSU2_FRAME_SCRATCH_B        0x0082CC28u  /* [static] pointer to scratch buffer B */
#define NFSU2_SECTION_ORPHAN_RELOC   0x008F5000u  /* [static] fifth PE section: mapped RW, unreferenced by code */
#define NFSU2_TEXT_LIB_D3DX9_BEGIN   0x0063BD30u  /* [static] library range start: D3DX9 ("D3DX_VERSION") */
#define NFSU2_TEXT_LIB_D3DX9_END     0x006D5610u  /* [static] library range end (exclusive): D3DX9 ("D3DX_VERSION") */
#define NFSU2_TEXT_LIB_DINPUT_DATA_BEGIN 0x006D5610u /* [static] library range start: DirectInput data formats (data, not code) */
#define NFSU2_TEXT_LIB_DINPUT_DATA_END 0x006D7100u /* [used] library range end (exclusive): DirectInput data formats (data, not code) */
#define NFSU2_TEXT_LIB_EAGL_BEGIN    0x006D7100u  /* [used] library range start: EAGL graphics library */
#define NFSU2_TEXT_LIB_EAGL_END      0x006E2350u  /* [static] library range end (exclusive): EAGL graphics library */
#define NFSU2_TEXT_LIB_REALGRAPH_BEGIN 0x006F4F00u /* [static] library range start: RealGraph (shpcreate.cpp) */
#define NFSU2_TEXT_LIB_REALGRAPH_END 0x006F5400u  /* [static] library range end (exclusive): RealGraph (shpcreate.cpp) */
#define NFSU2_TEXT_LIB_REALCORE_BEGIN 0x006F5400u /* [static] library range start: RealCore file system (big_vfs.cpp) */
#define NFSU2_TEXT_LIB_REALCORE_END  0x006FE500u  /* [static] library range end (exclusive): RealCore file system (big_vfs.cpp) */
#define NFSU2_TEXT_LIB_VP6_BEGIN     0x006FFCB6u  /* [static] library range start: On2 VP6 video decoder */
#define NFSU2_TEXT_LIB_VP6_END       0x00715ED9u  /* [static] library range end (exclusive): On2 VP6 video decoder */
#define NFSU2_TEXT_LIB_EA_SND_BEGIN  0x0071FE8Au  /* [static] library range start: EA audio library (SNDAUTHOR) */
#define NFSU2_TEXT_LIB_EA_SND_END    0x007359E0u  /* [static] library range end (exclusive): EA audio library (SNDAUTHOR) */
#define NFSU2_TEXT_LIB_EA_SPCH_BEGIN 0x007359E0u  /* [static] library range start: EA speech library (SPCHAUTHOR) */
#define NFSU2_TEXT_LIB_EA_SPCH_END   0x00738E20u  /* [static] library range end (exclusive): EA speech library (SPCHAUTHOR) */
#define NFSU2_TEXT_LIB_PATHFINDER_BEGIN 0x00738E20u /* [static] library range start: EA Pathfinder music engine */
#define NFSU2_TEXT_LIB_PATHFINDER_END 0x0073D5A0u /* [static] library range end (exclusive): EA Pathfinder music engine */
#define NFSU2_TEXT_LIB_GMUTIL_BEGIN  0x0073D5A0u  /* [static] library range start: EA GmUtil online SDK */
#define NFSU2_TEXT_LIB_GMUTIL_NET_BEGIN 0x0074A0B0u /* [static] GmUtil sub-range: UDP/TAPI transport */
#define NFSU2_TEXT_LIB_GMUTIL_RC4_BEGIN 0x00755230u /* [static] GmUtil sub-range: RC4 variant */
#define NFSU2_TEXT_LIB_GMUTIL_HTTP_BEGIN 0x00755500u /* [static] GmUtil sub-range: HTTP/TLS */
#define NFSU2_TEXT_LIB_GMUTIL_END    0x0075A600u  /* [static] library range end (exclusive): EA GmUtil online SDK */
#define NFSU2_TEXT_LIB_MD5_BEGIN     0x0075A600u  /* [static] library range start: MD5 */
#define NFSU2_TEXT_LIB_MD5_END       0x0075B01Cu  /* [static] library range end (exclusive): MD5 */
#define NFSU2_TEXT_LIB_SHA1_BEGIN    0x0075B070u  /* [static] library range start: SHA-1 */
#define NFSU2_TEXT_LIB_SHA1_END      0x0075B420u  /* [static] library range end (exclusive): SHA-1 */
#define NFSU2_TEXT_LIB_WS2_THUNKS_BEGIN 0x0075BBFAu /* [static] library range start: Winsock import thunks */
#define NFSU2_TEXT_LIB_WS2_THUNKS_END 0x0075BC7Eu /* [static] library range end (exclusive): Winsock import thunks */
#define NFSU2_TEXT_LIB_CRT_BEGIN     0x0075BC7Eu  /* [static] library range start: MSVC C runtime */
#define NFSU2_TEXT_LIB_CRT_END       0x0076EDA3u  /* [static] library range end (exclusive): MSVC C runtime */
#define NFSU2_TEXT_LIB_ZLIB_BEGIN    0x0076EDA3u  /* [static] library range start: zlib 1.1.4 */
#define NFSU2_TEXT_LIB_ZLIB_END      0x00770D16u  /* [static] library range end (exclusive): zlib 1.1.4 */
#define NFSU2_TEXT_LIB_IMP_THUNKS_BEGIN 0x00770D16u /* [static] library range start: import thunks (dsound/ddraw/tapi/netapi) */
#define NFSU2_TEXT_LIB_IMP_THUNKS_END 0x00770D5Eu /* [static] library range end (exclusive): import thunks (dsound/ddraw/tapi/netapi) */
#define NFSU2_TEXT_LIB_EH_FUNCLETS_BEGIN 0x00771158u /* [static] library range start: MSVC exception-handling funclets */
#define NFSU2_TEXT_LIB_EH_FUNCLETS_END 0x0077A700u /* [static] library range end (exclusive): MSVC exception-handling funclets */
#define NFSU2_FN_GET_LABEL_TEXT      0x004FF9D0u  /* [static] (edx=hash)->char* */
#define NFSU2_LANG_ANCHOR            0x008383C0u  /* [used] the table's statics */
#define NFSU2_LANG_COUNT             0x008383D0u  /* [used] 3925 for English */
#define NFSU2_LANG_BLOB              0x008383D4u  /* [used] the string blob */
#define NFSU2_LANG_ENTRIES           0x008383D8u  /* [used] u32 hash,u32 text* */
#define NFSU2_LANG_ENTRY_STRIDE      0x08         /* [static] language table entry size, 8 bytes (hash, text ptr) */
#define NFSU2_O_LANG_ENTRY_HASH      0x00         /* [static] +0x00: label hash of a language table entry */
#define NFSU2_O_LANG_ENTRY_TEXT      0x04         /* [static] THE WRITE TARGET */
#define NFSU2_BIN_LANGUAGE           0x00039000u  /* [static] language bundle section magic, 0x39000 */
#define NFSU2_O_LANG_COUNT           0x04         /* [static] payload-relative */
#define NFSU2_O_LANG_ENTRIES         0x08         /* [static] > u32 hash,u32 off */
#define NFSU2_O_LANG_BLOB            0x0C         /* [static] +0x0C: string blob offset in the language section */
#define NFSU2_SITE_PER_FRAME         0x005D2BBAu  /* [used] per-frame mov eax,[D3D9 device]; main-thread hook point */
#define NFSU2_SITE_PER_FRAME_NEXT    0x005D2BBFu  /* [static] the next instruction */
#define NFSU2_D3D9_DEVICE            0x00870974u  /* [used] _IDirect3DDevice9ptr */
#define NFSU2_SITE_COLL_REGISTER     0x005D80F0u  /* [observed] == NFSU2_FN_REGISTER */
#define NFSU2_SITE_GRAPH_PREBUILD    0x0057A725u  /* [static] loads track id, 16 bytes before the AI/GPS graph build */

/* =====================================================================
 * PART 7 - AUDIO AND MUSIC
 * ===================================================================== */
#define NFSU2_AUDIO_MANAGER          0x0082B884u  /* [static] soundEffectSystem? */
#define NFSU2_AUDIO_MUSIC_MANAGER    0x0082B974u  /* [static] the music/stream object; +0x17C is the stream handle */
#define NFSU2_AUDIO_ENABLED          0x007FAAA8u  /* [static] sizes the pool and gates the demux */
#define NFSU2_AUDIO_POOL_ID          0x007EC840u  /* [static] what tag & 7 resolves against */
#define NFSU2_AUDIO_POOL_BLOCK       0x0082C6D4u  /* [static] block pointer of the Audio Memory Pool */
#define NFSU2_AUDIO_POOL_SIZE        0x0082C6D8u  /* [static] the computed size */
#define NFSU2_AUDIO_DEBUG_ENABLE     0x0082BC4Cu  /* [static] audio debug-log flag; zero in retail, nonzero logs mixer */
#define NFSU2_O_AUDIOMGR_FE_MODE     0x90         /* [static] 1 = frontend, and the ctor sets it to 1 */
#define NFSU2_O_AUDIOMGR_BANK_A      0x74         /* [static] ids 0x17..0x5D */
#define NFSU2_O_AUDIOMGR_BANK_B      0x78         /* [static] ids 0x00..0x16 */
#define NFSU2_FN_AUDIO_SETUP         0x004859B0u  /* [static] pool + manager */
#define NFSU2_FN_AUDIO_MGR_CTOR      0x004585A0u  /* [static] audio manager constructor; object is 0xEC bytes */
#define NFSU2_FN_AUDIO_PLAY_ID       0x00458520u  /* [static] SoundEffectSystem:: PlaySound?; the demux */
#define NFSU2_FN_AUDIO_TICK          0x00483B40u  /* [static] the per-frame update */
#define NFSU2_FN_AUDIO_DEBUG_PRINT   0x004691C0u  /* [static] DebugPrint4691C0 */
#define NFSU2_FN_MIXER_POOLS         0x004678C0u  /* [static] creates the seven */
#define NFSU2_FN_FE_BANKS_LOAD       0x00486650u  /* [static] the frontend banks */
#define NFSU2_FN_EVENT_SYS_LOAD      0x00486510u  /* [static] six .csi tables */
#define NFSU2_SITE_AUDIO_TICK_LOOP   0x005814A8u  /* [static] audio tick call inside GameLoop */
#define NFSU2_SITE_AUDIO_TICK_WNDPROC 0x005CCDDEu /* [static] second audio tick, from the window proc during blocking */
#define NFSU2_FN_GAME_LOOP           0x005811C0u  /* [static] main game loop */
#define NFSU2_FRAME_TIME             0x00865198u  /* [static] frameTimeSecondsFor?? */
#define NFSU2_AUDIO_SLOTPOOLS        0x0082AF34u  /* [static] handles of the seven mixer slot pools */

/* [static] EA Trax table row; 27 rows of pointers in .rdata */
typedef struct nfsu2_trax_entry {
    nfsu2_ptr title;                /* +0x00 char* track title */
    nfsu2_ptr artist;               /* +0x04 char* artist name */
    nfsu2_ptr album;                /* +0x08 char* album name */
    nfsu2_ptr playWhen;             /* +0x0C points to the "frontend" or "in-game" string */
} nfsu2_trax_entry;
NFSU2_ASSERT(trax_entry, sizeof(nfsu2_trax_entry) == 0x10);

/* [static] jukebox per-track choice; rebuild the masks after writing */
typedef struct nfsu2_trax_config {
    nfsu2_u32 traxIndex;            /* +0x00 */
    nfsu2_u8  playWhen;             /* +0x04 0 Off, 1 Menu, 2 Racing, 3 All */
    nfsu2_u8  pad05[3];             /* +0x05 alignment padding, 0 on 27/27 in every dump */
} nfsu2_trax_config;
NFSU2_ASSERT(trax_config, sizeof(nfsu2_trax_config) == 0x08);
#define NFSU2_TRAX_ENTRIES           0x007ECD80u  /* [static] traxEntries, 27 x 0x10 */
#define NFSU2_TRAX_ENTRIES_END       0x007ECF30u  /* [static] end of the EA Trax entry table (exclusive) */
#define NFSU2_N_TRAX                 27           /* [static] EA Trax track count: 6 frontend + 21 in-game */
#define NFSU2_TRAX_CONFIG            0x0083ACB8u  /* [static] 27 x 0x08, and it is NFSU2_PROFILE_DATA + 0x2E8 */
#define NFSU2_O_PROFILE_TRAX_CONFIG  0x2E8        /* [static] profile offset of the 27-entry jukebox choice array */
#define NFSU2_TRAX_SHUFFLE           0x0083AA58u  /* [static] == NFSU2_PROFILE_DATA + 0x88; copied into the music object's +0x98 */
#define NFSU2_O_PROFILE_TRAX_SHUFFLE 0x88         /* [static] profile offset of the jukebox shuffle flag */
#define NFSU2_STR_PLAYWHEN_FE        0x00789BD8u  /* [static] "FE" play-when string (frontend tracks) */
#define NFSU2_STR_PLAYWHEN_IG        0x00789AF4u  /* [static] "IG" play-when string (in-game tracks) */
#define NFSU2_MUSIC_OVERRIDE         0x0082AFD4u  /* [static] track override; anything but -1 freezes auto-advance */
#define NFSU2_MUS_PATH_PTR           0x007ECD08u  /* [static] > "PFData/ MusicSFX.mus" */
#define NFSU2_MPF_PATH_PTR           0x007ECD10u  /* [static] pointer to "PFData/MusicSFX.mpf" path string */
#define NFSU2_FN_TRAX_PICK           0x0046B6F0u  /* [static] picks the next EA Trax track */
#define NFSU2_FN_TRAX_WRITE_MASKS    0x0046BAA0u  /* [static] writes the jukebox selection masks */
#define NFSU2_FN_MUSIC_TICK          0x0047B080u  /* [static] branches on the manager's +0x90 */
#define NFSU2_FN_TRAX_REBUILD_MASKS  0x00479220u  /* [static] rebuilds selection masks from the choice array */
#define NFSU2_FN_TRAX_PLAY_INDEX     0x0047AF90u  /* [static] thiscall(idx) on the music object: bounds-check, stop, play, retitle */
#define NFSU2_FN_TRAX_PLAY_SHIM      0x004580E0u  /* [static] two-argument shim that plays a Trax track */
#define NFSU2_FN_STREAM_PLAY         0x007399E0u  /* [static] audio library stream play; id = slot<<8 | index */
#define NFSU2_FN_STREAM_STOP         0x00739030u  /* [static] audio library stream stop */
#define NFSU2_FN_MPF_LOAD            0x00485A50u  /* [static] allocates filesize + 0x400 */
#define NFSU2_FN_MUS_OPEN            0x0047B660u  /* [static] opens the music (.mus) stream file */
#define NFSU2_SITE_TRAX_BOUND        0x0047AF95u  /* [static] cmp ebp,0x1B: the 27-track bound */
#define NFSU2_O_MUSIC_MASK_FE        0x84         /* [static] +0x84: frontend track mask, stock 0x3F */
#define NFSU2_O_MUSIC_REMAIN_FE      0x88         /* [static] +0x88: frontend remaining-tracks bag; picks clear bits */
#define NFSU2_O_MUSIC_MASK_IG        0x8C         /* [static] stock 0x7FFFFC0 */
#define NFSU2_O_MUSIC_REMAIN_IG      0x90         /* [static] +0x90: in-game remaining-tracks bag */
#define NFSU2_O_MUSIC_COUNT_FE       0x94         /* [static] +0x94: frontend track count, 6 */
#define NFSU2_O_MUSIC_SHUFFLE        0x98         /* [static] +0x98: music shuffle flag */
#define NFSU2_O_MUSIC_COUNT_IG       0x9C         /* [static] +0x9C: in-game track count, 21 */
#define NFSU2_O_MUSIC_VOLUME         0xBC         /* [static] read >> 8 at 0x0047B123 */
#define NFSU2_O_MUSIC_CURSOR_FE      0xA8         /* [static] +0xA8: frontend playlist cursor */
#define NFSU2_O_MUSIC_CURSOR_IG      0xAC         /* [static] +0xAC: in-game playlist cursor */
#define NFSU2_MPF_SAMPLES_OFFSET     0x1960       /* [static] offset of the samples table within the .mpf file */
#define NFSU2_N_MPF_SAMPLES          43           /* [static] sample entries in the .mpf samples table, 43 */
#define NFSU2_MPF_OFFSET_SCALE       0x80         /* [static] sample offsets in the .mpf are scaled by 0x80 */
#define NFSU2_MIX_SCENES             0x007ED0DCu  /* [static] mix scene record table, ten {name, id} records */
#define NFSU2_MIX_SCENE_BASE         0x007ED138u  /* [static] the SndBase record */
#define NFSU2_MIXMAP_TABLE           0x007EDE4Cu  /* [static] table of the four .mxb mixmaps */
#define NFSU2_FN_MIX_BIND            0x00735800u  /* [static] (ctlObj, record) */
#define NFSU2_FN_MIX_APPLY           0x00735880u  /* [static] applies a mix scene; negative return rebinds and retries */
#define NFSU2_FN_MIX_BIND_ALL        0x004587A0u  /* [static] once per scene */
#define NFSU2_SOUND_MATRIX           0x00837FE0u  /* [static] soundIdBanks, 26 x 27 */
#define NFSU2_SOUND_MATRIX_END       0x0083829Eu  /* [static] exclusive, 702 bytes */
#define NFSU2_SOUND_MATRIX_ROWS      26           /* [static] the event axis */
#define NFSU2_SOUND_MATRIX_COLS      27           /* [static] the widget axis */
#define NFSU2_SOUND_SILENT           0xFF         /* [static] sound matrix value 0xFF meaning no sound */
#define NFSU2_FN_SOUND_MATRIX_BUILD  0x0050CF40u  /* [static] Initialize SoundBankIdMapping: the only writer */
#define NFSU2_FN_PLAY_FE_SOUND       0x0050D150u  /* [static] plays a frontend sound from (event, widget) */
#define NFSU2_FE_SOUND_EVENTS        0x007F9438u  /* [static] 25 rows, UNREAD */
#define NFSU2_FE_SOUND_WIDGETS       0x007F9500u  /* [static] 27 rows, UNREAD */
#define NFSU2_FN_CAR_AUDIO_INDEX     0x00459240u  /* [static] switch mapping car type index to audio car index */
#define NFSU2_AUDIO_CAR_TABLE        0x007F2230u  /* [static] 12 bytes per (car, upgrade level) */
#define NFSU2_ENGINE_TABLE           0x007F0DE0u  /* [static] engine sound records; 43 x 0x4C bytes */
#define NFSU2_ENGINE_DECEL_TABLE     0x007F1AA8u  /* [static] deceleration grain set records; 37 x 0x34 bytes */
#define NFSU2_GEAR_TABLE             0x007F2860u  /* [static] gear sound records; 18 x 0x60 bytes */
#define NFSU2_TURBO_TABLE            0x007F3338u  /* [static] turbo sound records; 15 x 0x18 bytes */
#define NFSU2_O_ENGREC_HAS_DECEL     0x10         /* [static] engine record: has-deceleration-set flag */
#define NFSU2_O_ENGREC_DECEL_IDX     0x14         /* [static] engine record: deceleration table index */
#define NFSU2_O_ENGREC_MAXRPM        0x1C         /* [static] engine record: max RPM (float) */
#define NFSU2_O_ENGREC_IDLERPM       0x20         /* [static] engine record: idle RPM (float) */
#define NFSU2_FN_AI_ENGINE_PICK      0x00476BD0u  /* [static] picks an engine sound for AI and traffic cars */
#define NFSU2_AI_ENGINE_RESIDENT     0x0082A5A0u  /* [static] the six resident AI engine sound records */
#define NFSU2_AI_ENGINE_CURSOR       0x0082CB3Cu  /* [static] cursor into the AI engine sound picks */
#define NFSU2_AI_ENGINE_POOL_A       0x007ECAA8u  /* [static] ends on 0xFFFFFFFF */
#define NFSU2_AI_ENGINE_POOL_B       0x007ECAE4u  /* [static] second AI engine sound record pool */
#define NFSU2_AI_ENGINE_POOL_C       0x007ECB14u  /* [static] third AI engine sound record pool */
#define NFSU2_AUDIO_FILE_TABLE       0x007ED148u  /* [static] src2: 58 entries, six .csi then 12 directories then 40 bank names */
#define NFSU2_AUDIO_FILE_TABLE_END   0x007ED230u  /* [static] the 0xFFFFFFFF */

/* =====================================================================
 * PART 8 - ONLINE AND LAN
 * ===================================================================== */
#define NFSU2_RC_STATE_NAMES         0x00802170u  /* [static] 9 x char*, RCSTATE_NONE .. TUTORIAL */
#define NFSU2_RACE_RESULT_CODES      0x0080222Cu  /* [static] index 12 is the online disconnect */
#define NFSU2_FN_MAIN_MENU_HANDLER   0x004F98B0u  /* [static] MainFNGObject message handler; online branch is unconditional */
#define NFSU2_SITE_SET_MODE_ONLINE   0x004F98DFu  /* [static] mov [0x850078],8 */
#define NFSU2_SITE_SET_MODE_LAN      0x004AEE1Au  /* [static] mov [0x850078],0x200 */
#define NFSU2_FN_LAN_MENU_ENTRY      0x004AEDE0u  /* [static] sets LAN, then opens UI_PC_LAN_ServerSelect.fng */
#define NFSU2_FN_CREATE_LOGIN_FLOW   0x004EFFD0u  /* [static] CreateOL836370 */
#define NFSU2_LOGIN_FLOW             0x00836370u  /* [static] ol836370: a POINTER */
#define NFSU2_VTABLE_LOGIN_FLOW      0x007977F0u  /* [static] vtable of the online login-flow screen sequencer */
#define NFSU2_FN_LOGIN_FLOW_CTOR     0x004E3960u  /* [static] OL836370::ctor */
#define NFSU2_FN_LOGIN_FLOW_NEXT     0x004B9690u  /* [static] ContinueToNextFNG */
#define NFSU2_O_LOGINFLOW_LIST       0x138        /* [static] the circular head */
#define NFSU2_O_LOGINFLOW_TERMINAL   0x148        /* [static] name of the terminal screen at which the login walker ends */
#define NFSU2_FN_CREATE_SOCKET       0x0074A220u  /* [static] CreateNonBlocking Socket: the only socket factory */
#define NFSU2_FN_START_OL_THREAD     0x0074A1A0u  /* [static] starts the online timer thread */
#define NFSU2_FN_OL_THREAD           0x0074BA50u  /* [static] online thread body: Sleep(50) timer firing socket callbacks */
#define NFSU2_FN_NET_SEND            0x0074A5C0u  /* [static] non-blocking send/sendto wrapper */
#define NFSU2_FN_NET_RECV            0x0074A6D0u  /* [static] non-blocking recv/recvfrom wrapper */
#define NFSU2_FN_TRANSPORT_FACTORY   0x00743680u  /* [static] flags pick the class */
#define NFSU2_TRANSPORT_FLAGS_UDP    0x102        /* [static] the only literal */
#define NFSU2_SITE_SELECT_CALL       0x0074A881u  /* [static] the one select() */
#define NFSU2_PORT_EA_LOBBY          0x007FBE00u  /* [static] someOLNetworkPort, a u16: 20920 */
#define NFSU2_PORT_LOCAL_LOBBY       0x007FBE04u  /* [static] someLANNetworkPort, a u16: 9900 */
#define NFSU2_PORT_RACE_SESSION      0x007FBDFCu  /* [used] u16 race session port, value 3658 */
#define NFSU2_PORT_LAN_DISCOVERY     9999         /* [static] literal bytes in 0x00750160, broadcast to 255.255.255.255 */
#define NFSU2_PORT_BUDDY_DEFAULT     13505        /* [static] default buddy port 13505, pushed as 0x34C1 */
#define NFSU2_FN_LAN_DISCOVER        0x00750160u  /* [static] the 384-byte 'gEA' broadcast */
#define NFSU2_FN_LAN_DISCOVER_REPLY  0x0074FAA0u  /* [static] handles replies to the LAN discovery broadcast */
#define NFSU2_FN_LAN_COLLECT_REPLIES 0x00743AA0u  /* [static] into the 2 KB text buffer */
#define NFSU2_FN_ADDR_TO_DOTTED      0x00743140u  /* [static] host address stays a string; inet_addr is never imported */
#define NFSU2_STR_GMUTIL             0x007D28ACu  /* [static] the SDK's own tag; its wire format is $TAG=value with 4-char tags */
#define NFSU2_STR_RACE_MSG_NAMES     0x007A11B4u  /* [static] MSG_<R|U>_<SC|CS|BI> _<NAME>, in the clear */
#define NFSU2_FN_NET_QUANTIZERS      0x005EFAC0u  /* [static] Network89CF48::Init Quantizers; names the whole per-car state vector */
#define NFSU2_EA_HOSTNAME            0x007FBDBCu  /* [static] the one matchmaking host; the note above quotes it */
#define NFSU2_LOCAL_ADDRESS          0x007FBDDCu  /* [static] char[16], WRITABLE */
#define NFSU2_FN_CONNECT_TO_SERVER   0x00588630u  /* [static] ??ConnectToEAServer */
#define NFSU2_SITE_PICK_LOCAL        0x004CFFE5u  /* [static] the cmp against NFSU2_GAMEMODE_LAN */
#define NFSU2_SERVERDLL_START        0x00890120u  /* [used] _serverdll_StartServer */
#define NFSU2_SERVERDLL_STOP         0x00890124u  /* [used] cached StopServer proc from server.dll */
#define NFSU2_SERVERDLL_RUNNING      0x00890128u  /* [used] cached IsServerRunning proc from server.dll */
#define NFSU2_LAN_IS_HOST            0x008500C7u  /* [used] 1 host, 0 join */
#define NFSU2_SITE_START_SERVER      0x004A2F5Au  /* [static] call site that starts the LAN dedicated server */
#define NFSU2_FN_NEW_DROPS_POOL_ID   0x006D7110u  /* [static] (size, poolId) -> malloc(size): the pool id is ignored */
#define NFSU2_NETWORK_SINGLETON      0x0089CF48u  /* [static] the network singleton object */
#define NFSU2_FN_CREATE_ONLINE_POOL  0x005EFE30u  /* [static] creates the online memory pool (push 0x34800) */
#define NFSU2_O_NETWORK_POOL_BLOCK   0x60         /* [static] online pool block cached on the network singleton */
#define NFSU2_VTABLE_OL_GAMEROOM     0x0079602Cu  /* [static] PCOLGameRoomFNGObject */
#define NFSU2_FN_OL_GAMEROOM_CTOR    0x004E4320u  /* [static] online game room screen constructor; object ~0x11C4 bytes */
#define NFSU2_FN_OL_GAMEROOM_MSG     0x004E4A30u  /* [static] online game room screen message handler */
#define NFSU2_O_GAMEROOM_HANDLE      0x1170       /* [static] game room screen handle field */
#define NFSU2_O_GAMEROOM_MAXPLAYERS  0x117C       /* [static] initialised to 0xA */
#define NFSU2_VTABLE_LAN_BROWSER     0x00796420u  /* [static] PCLANServerSelect FNGObject */
#define NFSU2_O_LANBROWSER_BUFFER    0x100        /* [static] 0x800 bytes inline */
#define NFSU2_FN_OL_HUD_ROWS         0x004F80E0u  /* [static] builds per-player online HUD rows, 0x58 bytes each */
#define NFSU2_STR_ONLINE_PLAYER_FMT  0x00798C88u  /* [static] format string for ONLINE_PLAYER_%d element names */

/* =====================================================================
 * PART 9 - CAR PERFORMANCE AND THE DYNO
 * ===================================================================== */
#define NFSU2_O_CARTYPE_SPEC         0x110        /* [observed] base spec, 0x2B0 */
#define NFSU2_SIZEOF_CAR_SPEC        0x2B0        /* [observed] 0xAC dwords copied */
#define NFSU2_O_CARTYPE_UPGRADES     0x3C0        /* [observed] == SPEC + 0x2B0, the upgrade delta block */
#define NFSU2_O_SPEC_WHEELS          0x010        /* [observed] 4 wheel records */
#define NFSU2_SPEC_WHEEL_STRIDE      0x30         /* [observed] size of one wheel record in the car spec */
#define NFSU2_N_SPEC_WHEELS          4            /* [observed] 0,1 front; 2,3 rear */
#define NFSU2_O_SPEC_TYRES           0x0D0        /* [observed] spec offset of the two tyre blocks */
#define NFSU2_SPEC_TYRE_STRIDE       0x20         /* [observed] size of one tyre block in the car spec */
#define NFSU2_N_SPEC_TYRES           2            /* [observed] 0 front, 1 rear */
#define NFSU2_O_TYRE_GRIP            0x0C         /* [observed] within a tyre block */
#define NFSU2_O_SPEC_MASS            0x110        /* [observed] spec: car mass, f32 */
#define NFSU2_O_SPEC_BODY_DIMS       0x114        /* [observed] spec: body dimensions x,y,z, f32[3] */
#define NFSU2_O_SPEC_INERTIA         0x120        /* [observed] the tensor, DERIVED */
#define NFSU2_O_SPEC_INERTIA_YY      0x134        /* [observed] diagonal, 0x14 apart */
#define NFSU2_O_SPEC_INERTIA_ZZ      0x148        /* [observed] spec: ZZ diagonal of the inertia tensor */
#define NFSU2_O_SPEC_BRAKE           0x160        /* [observed] f32 brake scalar */
#define NFSU2_O_SPEC_SUSPENSION      0x170        /* [observed] the suspension block */
#define NFSU2_O_SPEC_DRIVELINE       0x1B0        /* [observed] f32 drivetrain efficiency */
#define NFSU2_O_SPEC_FINALDRIVE      0x1B8        /* [observed] spec: final drive ratio, f32 */
#define NFSU2_O_SPEC_FINALDRIVE_B    0x1BC        /* [observed] spec: second final drive ratio, f32 */
#define NFSU2_O_SPEC_DRIVETYPE       0x1C0        /* [observed] u32 0 FWD, 1 RWD, else AWD */
#define NFSU2_O_SPEC_NGEARS          0x1C8        /* [observed] u32, counted at 0x005A6C9F */
#define NFSU2_O_SPEC_GEARS           0x1D0        /* [observed] f32[8]: [reverse, neutral, 1st .. 6th] */
#define NFSU2_N_SPEC_GEARS           8            /* [observed] number of gear slots: reverse, neutral, 1st-6th */
#define NFSU2_O_SPEC_RPM_IDLE        0x1F0        /* [observed] spec: idle RPM, f32 */
#define NFSU2_O_SPEC_RPM_REDLINE     0x1F4        /* [observed] spec: redline RPM, f32 */
#define NFSU2_O_SPEC_RPM_LIMIT       0x1F8        /* [observed] f32 rev limiter */
#define NFSU2_O_SPEC_TORQUE          0x200        /* [observed] f32[9] engine curve */
#define NFSU2_N_SPEC_CURVE           9            /* [observed] both curves are 9 points */
#define NFSU2_O_SPEC_NITROUS         0x224        /* [observed] f32[9] nitrous curve */
#define NFSU2_O_SPEC_DRAG            0x260        /* [observed] spec: aerodynamic drag, f32 */
#define NFSU2_O_SPEC_DOWNFORCE_F     0x264        /* [observed] spec: front downforce, f32 */
#define NFSU2_O_SPEC_DOWNFORCE_R     0x268        /* [observed] spec: rear downforce, f32 */
#define NFSU2_O_SPEC_STEERING        0x270        /* [observed] steering / brake balance */
#define NFSU2_O_SPEC_SPEEDLIMIT      0x290        /* [observed] f32 mph; 0 = NO limiter, and the ECU part zeroes it; see 0x005A71F5 */
#define NFSU2_O_SPEC_TURBO           0x2A0        /* [observed] spec: turbo value, f32 */
#define NFSU2_O_SPEC_TURBO_B         0x2AC        /* [observed] f32, the last dword */
#define NFSU2_PERF_CLASS_THRESHOLDS  0x007A1A84u  /* [static] f32[4] 0/273/401/500: the performance class 0..3 bounds */
#define NFSU2_O_WCAR_TUNED           0x20         /* [observed] world car offset of the tuned performance block */
#define NFSU2_O_TUNED_DIRTY          0x04         /* [observed] u8, 0xFF = stale */
#define NFSU2_O_TUNED_STATS          0x0C         /* [observed] derived, read-only */
#define NFSU2_O_TUNED_0_60           0x14         /* [observed] tuned stats: 0-60 time in seconds, f32 */
#define NFSU2_O_TUNED_QUARTER        0x1C         /* [observed] tuned stats: quarter-mile time in seconds, f32 */
#define NFSU2_O_TUNED_TRAP_SPEED     0x20         /* [observed] tuned stats: quarter-mile trap speed, f32 */
#define NFSU2_O_TUNED_SPEC           0x30         /* [observed] the 0x2B0 spec */
#define NFSU2_O_TUNED_PARTS          0x2E0        /* [observed] == MCI + 0x2F0 */
#define NFSU2_O_TUNED_WORKING        0x374        /* [observed] == MCI + 0x384 */
#define NFSU2_O_MCI_PERF             0x10         /* [observed] menu car instance offset of the tuned performance block */
#define NFSU2_O_MCI_WORKING          0x384        /* [observed] the tuning set */

/* [observed] installed-parts block, 0x94 bytes: input to the perf recompute */
typedef struct nfsu2_car_parts {
    float     level[10];            /* +0x00 output; zeroed and rebuilt every recompute */
    nfsu2_u32 flag[10];             /* +0x28 one flag per category */
    nfsu2_u8  installed[68];        /* +0x50 installed-part flags, by purchase index */
} nfsu2_car_parts;
NFSU2_ASSERT(car_parts, sizeof(nfsu2_car_parts) == 0x94);
#define NFSU2_SIZEOF_CAR_PARTS       0x94         /* [used] size of the car parts block */
#define NFSU2_O_PARTS_LEVEL          0x00         /* [observed] f32[10], OUTPUT */
#define NFSU2_O_PARTS_FLAGS          0x28         /* [observed] parts block: one u32 flag per upgrade category */
#define NFSU2_O_PARTS_INSTALLED      0x50         /* [used] parts block: installed-part bytes, u8[68] */
#define NFSU2_N_UPGRADE_CATEGORIES   10           /* [observed] number of upgrade categories */
#define NFSU2_FN_SPEC_RECOMPUTE      0x005AC4F0u  /* [observed] rebuilds tuned spec from base spec and parts block */
#define NFSU2_FN_CATEGORY_ACCUM      0x005A64A0u  /* [static] step 2's per-index accumulator */
#define NFSU2_FN_APPLY_WEIGHT        0x005A6B50u  /* [static] applies upgrade category 0 (weight) to the spec */
#define NFSU2_FN_APPLY_TRANSMISSION  0x005A6BD0u  /* [static] applies category 1 (transmission) to the spec */
#define NFSU2_FN_APPLY_ENGINE        0x005A6D00u  /* [static] applies category 3 (engine) to the spec */
#define NFSU2_FN_APPLY_TURBO         0x005A6E30u  /* [static] applies category 4 to the spec */
#define NFSU2_FN_APPLY_SUSPENSION    0x005A6FA0u  /* [static] applies category 5 (suspension) to the spec */
#define NFSU2_FN_APPLY_BRAKES        0x005A7140u  /* [static] applies category 6 (brakes) to the spec */
#define NFSU2_FN_APPLY_ECU           0x005A71C0u  /* [static] applies category 7 (ECU) to the spec */
#define NFSU2_FN_APPLY_TYRES         0x005A7360u  /* [static] applies category 8 (tyres) to the spec */
#define NFSU2_FN_APPLY_AERO          0x005A74A0u  /* [static] applies category 9 (aero) to the spec */
#define NFSU2_SITE_APPLY_TURBO       0x005AC55Bu  /* [static] category 2, inline */
#define NFSU2_SITE_LEVELS_ZEROED     0x005AC53Du  /* [static] rep stos that zeroes the ten category levels */
#define NFSU2_SITE_INERTIA_DERIVED   0x005AC662u  /* [static] the tensor rebuild */
#define NFSU2_SITE_SPEEDLIMIT_ZERO   0x005A71F5u  /* [static] the ONLY writer */
#define NFSU2_FN_SPEC_APPLY_PARTS    0x005997E0u  /* [static] spec layer above recompute; reads the flag[10] words */
#define NFSU2_FN_SPEC_RECOMPUTE_B    0x005B4780u  /* [static] spec layer above the recompute */
#define NFSU2_FN_SPEC_REFRESH_INNER  0x005B4DC0u  /* [static] wrapper around the spec refresh */
#define NFSU2_FN_SPEC_GET_LAZY       0x005B5330u  /* [static] gates on the dirty byte at T+0x04 */
#define NFSU2_SIZEOF_DYNO_BLOCK      0x29         /* [static] TunedCar360, 41 bytes */
#define NFSU2_N_DYNO_PARAMS          25           /* [observed] number of dyno parameters, indices 0x00-0x18 */
#define NFSU2_N_DYNO_SCALARS         23           /* [observed] number of scalar dyno sliders, indices 0x00-0x16 */
#define NFSU2_DYNO_IDX_ECU_CURVE     0x17         /* [observed] dyno index of the 9-point ECU curve */
#define NFSU2_DYNO_IDX_TURBO_CURVE   0x18         /* [observed] dyno index of the 9-point turbo curve */
#define NFSU2_O_DYNO_ECU_CURVE       0x17         /* [observed] dyno block offset of ECU curve; byte at +sub */
#define NFSU2_O_DYNO_TURBO_CURVE     0x20         /* [observed] dyno block offset of turbo curve; byte at +sub */
#define NFSU2_N_DYNO_CURVE_POINTS    9            /* [observed] points in each dyno curve */
#define NFSU2_DYNO_STOCK_BYTE        100          /* [observed] the neutral value */
#define NFSU2_DYNO_MAX_BYTE          200          /* [observed] maximum dyno byte value (100 is stock) */
#define NFSU2_FN_DYNO_FIELD          0x0059B200u  /* [static] > &tuned[field] */
#define NFSU2_DYNO_FIELD_JUMPTABLE   0x0059B358u  /* [static] 25-entry jump table mapping dyno index to spec field */
#define NFSU2_SITE_DYNO_IDX_BOUND    0x0059B206u  /* [static] cmp ecx,0x18 bounds-checking the dyno index */
#define NFSU2_SITE_DYNO_INVERTED     0x005B2A3Au  /* [static] where 3, 7 and 9 land */

/* [observed] dyno tuning range row, bin 0x34A1A; a missing row locks a slider */
typedef struct nfsu2_dyno_range {
    nfsu2_s32 partSlot;             /* +0x00 index into installed[] */
    nfsu2_u8  level;                /* +0x04 higher-level row wins */
    nfsu2_u8  tuningIndex;          /* +0x05 tuning slider index, 0x00..0x18 */
    nfsu2_u8  mode;                 /* +0x06 2 selects inverted handling for indices 3, 7, 9 */
    nfsu2_u8  pad07;                /* alignment padding, 0 on 62/62 rows */
    float     a;                    /* +0x08 range endpoint */
    float     b;                    /* +0x0C range endpoint */
    nfsu2_u8  tail[8];              /* +0x10 unread by the accessors */
} nfsu2_dyno_range;
NFSU2_ASSERT(dyno_range, sizeof(nfsu2_dyno_range) == 0x18);
#define NFSU2_DYNO_RANGE_TABLE       0x0086B340u  /* [static] dyno range table base; bin 0x34A1A rows */
#define NFSU2_DYNO_RANGE_COUNT       0x0086B344u  /* [static] numBin34A1A; 62 */
#define NFSU2_N_DYNO_RANGES          62           /* [observed] rows in the dyno range table; missing row = locked slider */
#define NFSU2_DYNO_RANGE_STRIDE      0x18         /* [observed] size of one dyno range row */
#define NFSU2_BIN_DYNO_RANGES        0x00034A1Au  /* [static] bin section id of the dyno range table */
#define NFSU2_DYNO_MODE_INVERTIBLE   2            /* [observed] range row mode (+0x06) value that inverts indices 3,7,9 */
#define NFSU2_FN_DYNO_IS_TUNABLE     0x0059B080u  /* [static] guard: is this slider unlocked by an installed part */
#define NFSU2_FN_DYNO_SET            0x005B4670u  /* [static] writes the BYTE and the spec field */
#define NFSU2_FN_DYNO_GET            0x005B3E40u  /* [static] reads a dyno parameter */
#define NFSU2_FN_DYNO_RANGE          0x005B2980u  /* [static] returns a slider's range row; 13 callers */
#define NFSU2_FN_DYNO_RANGE_FIND     0x0059AE40u  /* [static] finds the highest-level installed range row; NULL = locked */
#define NFSU2_FN_DYNO_RESET          0x0059AFE0u  /* [static] TunedCar360::59AFE0 */
#define NFSU2_FN_DYNO_READ           0x0059AEE0u  /* [static] converts a dyno byte to a signed fraction */
#define NFSU2_FN_DYNO_WRITE          0x0059AF80u  /* [static] converts a signed fraction to a dyno byte */
#define NFSU2_FN_DYNO_APPLY          0x005B3EE0u  /* [static] the store SET makes */
#define NFSU2_SITE_DYNO_SET_WRITE    0x005B46A9u  /* [static] call FN_DYNO_APPLY, unconditional */
#define NFSU2_SITE_DYNO_SET_GUARD    0x005B46E4u  /* [static] call IS_TUNABLE: gates SIBLINGS 10..15, and runs AFTER the write */
#define NFSU2_SITE_DYNO_GEARLOOP_INIT 0x005B46DCu /* [static] mov edi,0xA starting the gear-ratio sibling loop */
#define NFSU2_SITE_DYNO_GEARLOOP_TOP 0x005B46E1u  /* [static] head of the gear-ratio sibling loop */
#define NFSU2_SITE_DYNO_GEARLOOP_NEXT 0x005B470Cu /* [static] inc edi; cmp 0xF */
#define NFSU2_SITE_X290_STORE_GAME1  0x005DEF7Eu  /* [static] store to a +0x290 field, inside function 0x005DEF40 */
#define NFSU2_SITE_X290_STORE_GAME2  0x005F29ADu  /* [static] store to a +0x290 field, inside function 0x005F1FD0 */
#define NFSU2_SITE_X290_STORE_GAME3  0x00631F2Eu  /* [static] store to a +0x290 field, inside function 0x00631E20 */
#define NFSU2_SITE_X290_STORE_GAME4  0x00631F94u  /* [static] second +0x290 store inside function 0x00631E20 */
#define NFSU2_SITE_X290_STORE_LIB1   0x0070226Cu  /* [static] store to a +0x290 field, in CRT/library code */
#define NFSU2_SITE_X290_STORE_LIB2   0x007022FDu  /* [static] second +0x290 store in CRT/library code */
#define NFSU2_SITE_X290_STORE_LIB3   0x00703AE0u  /* [static] third +0x290 store in CRT/library code */
#define NFSU2_PLAYER_TUNED_SPEC      0x008901B0u  /* [static] = 0x00890160 + 0x20 + 0x30 */
#define NFSU2_DYNO_SESSION_PTR       0x0083A540u  /* [static] VALID ONLY DURING a dyno session */
#define NFSU2_N_DYNO_PRESETS         5            /* [observed] saved dyno presets per car; trailing gap is padding */
#define NFSU2_DYNO_PRESET_STRIDE     0x29         /* [static] size of one saved dyno preset, 0x29 bytes */
#define NFSU2_FN_DYNO_PRESET_LABEL   0x00549760u  /* [static] 0 callers, vtable */
#define NFSU2_DYNO_PRESET_INDEX      0x0083A63Cu  /* [static] current dyno preset index, 0..4 */
#define NFSU2_DYNO_PRESET_CIRCUIT    0            /* [static] dyno preset 0: Circuit */
#define NFSU2_DYNO_PRESET_DRAG       1            /* [static] dyno preset 1: Drag */
#define NFSU2_DYNO_PRESET_DRIFT      2            /* [static] dyno preset 2: Drift */
#define NFSU2_DYNO_PRESET_STREET_X   3            /* [static] dyno preset 3: Street X */
#define NFSU2_DYNO_PRESET_URL        4            /* [static] dyno preset 4: URL */
#define NFSU2_LABEL_TUNING_CIRCUIT   0x5AE1D9E5u  /* [static] label hash for 'Tuning Circuit' */
#define NFSU2_LABEL_TUNING_DRAG      0x5B4967F0u  /* [static] label hash for 'Tuning Drag' */
#define NFSU2_LABEL_TUNING_DRIFT     0xC476882Bu  /* [static] label hash for 'Tuning Drift' */
#define NFSU2_LABEL_TUNING_STREET_X  0xCA169C60u  /* [static] label hash for 'Tuning Street X' */
#define NFSU2_LABEL_TUNING_URL       0xCC76DEE5u  /* [static] label hash for 'Tuning URL' */
#define NFSU2_FN_MAIN                0x00580E00u  /* [used] main(); opens push 1; push "speed2.exe"; 1 caller */
#define NFSU2_FN_LOAD_GLOBALB        0x0057FB40u  /* [static] loads the GLOBALB bundle; pushes the .LZC and .BUN names */
#define NFSU2_SITE_GLOBALB_LZC_IMM   0x0057FB4Bu  /* [used] imm32 of the push */
#define NFSU2_STR_GLOBALB_LZC        0x007A0D38u  /* [used] "GLOBAL\GLOBALB.LZC" */
#define NFSU2_SITE_GLOBALB_BUN_IMM   0x0057FB67u  /* [used] imm32 of the push */
#define NFSU2_STR_GLOBALB_BUN        0x007A0D24u  /* [used] "GLOBAL\GLOBALB.BUN" */
#define NFSU2_N_GLOBALB_PATH_MAX     0x3B         /* [used] max .BUN path length (0x3B bytes) including the NUL */
#define NFSU2_SAVE_LEAF_PTR          0x007F66A0u  /* [used] char* save leaf; 1 reader, 0x004A9C80 */
#define NFSU2_STR_SAVE_LEAF          0x0078E8F4u  /* [used] "NFS Underground 2" */
#define NFSU2_SAVE_DEVICE_ANCHOR     0x00836498u  /* [used] struct836498; 138 refs */
#define NFSU2_O_SAVE_DEVICE_SLOT     0x5C         /* [used] > -> the device */
#define NFSU2_O_SAVE_DEVICE_ROOT     0x174        /* [used] char[0x104] root */
#define NFSU2_O_SAVE_DEVICE_NONEMPTY 0x5          /* [used] u8: save folder is non-empty flag */
#define NFSU2_FN_SAVE_DIR_NONEMPTY   0x004A9C40u  /* [static] stdcall, ret 8 */
#define NFSU2_FN_PSA_MOVIE_MSG       0x004C53D0u  /* [static] LSPSAMovieFNGObject:: MessageHandler; reads +5 at 0x004C53F7 */
#define NFSU2_FN_SAVE_SET_ROOT       0x006FCCFEu  /* [static] strncpy(this+0x174, path, 0x104), ret 4 */
#define NFSU2_FN_SAVE_SET_ROOT_THUNK 0x006FC01Eu  /* [static] ecx = *ecx; jmp */
#if defined(__GNUC__)
#  define NFSU2_MAYBE_UNUSED __attribute__((unused))
#else
#  define NFSU2_MAYBE_UNUSED
#endif

/* The game's string hash, 0x0043DB50: h0 = 0xFFFFFFFF, h = h*33 + c. */
static NFSU2_MAYBE_UNUSED nfsu2_u32 nfsu2_cshash(const char *s)
{
    nfsu2_u32 h = 0xFFFFFFFFu;
    while (*s) h = h * 33u + (nfsu2_u8)*s++;
    return h;
}
#undef NFSU2_ASSERT
#endif
