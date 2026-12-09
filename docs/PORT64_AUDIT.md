# 64-bit port audit (milestones 11a-11d): decisions and the layout inventory

Status: **finished** (2026-12-09). The x86-64 standalone is what players run; the 32-bit build stays the harness inside the retail process.
The rules still in force are in `docs/working/RECONSTRUCTION.md` ("64-bit"). This file keeps what code and tests cite: the decisions D1-D9
(section 1), the generated inventory (section 2, kept current by `scripts/guest_layouts.py --inventory` and `tests/test_guest_layouts.py`)
and the checks (section 4). The work logs (section 0, what the code did on 2026-11-08; section 3, the risks for 11b; sections 5-7, what
11b, 11c and 11d built, including the 5.4 worklist that code comments cite) are archived in the plans folder:
`plans/Complete/Original Decomp Plans [complete].md/PORT64_AUDIT_LOG[complete].md`.

## 1. Decisions

**D1. Handle scheme: a guest arena. Every pointer inside game memory stays a 32-bit guest address.**
- The 64-bit standalone reserves one 4 GiB range of address space (reserved, committed on demand). A host pointer is
  `arena_base + guest_address`; the 32-bit builds keep `arena_base = 0`.
- Nothing is committed below 0x00010000, so a null guest pointer still faults.
- Images, fixtures, state blocks and the comparisons are unchanged, because the bytes are the same.
- The address the retail code works with is the handle. A `pointer<T>` field becomes `GuestPtr<T>` (a `u32` wrapper),
  not a host pointer.
- Rejected:
  - *Native 64-bit pointers in structs* would change the layout of 59 types and break every image and fixture.
  - *Per-type handle tables* would need translation on every image load, and they would break retail's pointer
    arithmetic and array compares.

**D2. Host objects that retail keeps in game memory become host handles.** These are files, DirectDraw surfaces, HAL
textures, sound buffers and the window. Each stays a `u32` from a host table, never a host pointer, as the
`SurfaceStore` handle already is. Every allocation retail makes through the CRT comes from a **guest heap inside the
arena**: `crt_new` and the surface pixel allocator. A `Lock` answers a guest address, so the Kits keep writing pixels
through memory. The 5.6 note "surface pixel writes go through a store service" is therefore not needed.

**D3. `RetailMemory` splits into a production backend and a fixture backend, behind one accessor class.**
- The flat arena backend (base, size, optional guard) is the production path.
- The sparse region backend, which faults outside its regions, is built only by the fixture loader and the replays.
- The backend choice is the one branch `live_` already costs; there are no virtual calls per access.
- This meets 5.6's "no `RetailMemory` in a production path" without touching the ~40k Kit call sites.
- **Built in 11d s2 (section 7.4):** the choice is per compilation, not per access: `OPENTONY_GUEST_MEMORY_FLAT=1` on the DLLs' runtime
  archive leaves the arena backend alone (no `live_` branch either); every other target is the fixture build (sparse plus arena).

**D4. Typed structs are generated views, not overlays.**
- A generator turns `re/types` into `src/runtime/guest_layouts_generated.hpp`. Each fixed layout gets
  `kSize`/`kOffset` constants and explicit-width accessors over (memory, `GuestPtr`). A `pointer<T>` field becomes a
  `GuestPtr<T>`.
- `re/types` stays the single source of truth.
- Views work over both backends, and they avoid host struct packing and aliasing questions.

**D5. Toolchain: the x86-64 standalone uses the pinned llvm-mingw (`x86_64-w64-mingw32`), not clang-cl.**
- MinGW keeps an 80-bit x87 `long double` on x86-64; the MSVC ABI makes it 64-bit, which would silently change
  `math_kit`'s results.
- Assert `LDBL_MANT_DIG == 64` in `math_kit.hpp`.

**D6. `kTextureClut` (0x0056c540) and the CLUT words of texture records: do not emulate retail stack addresses.**
- These words are retail's ESP at a call inside the 8-bit loader (0x00456a70). They depend on the OS stack placement
  and caller frame sizes, not on the game. The frames are equal with them different.
- Under D1, the port's locals have arena addresses anyway.
- The mask class `stack-address-clut` becomes permanent. A future zone-comparison gate masks the same class of word in
  texture records (Open items, "Standalone, outside `.data`", first line, closes with this decision).

**D7. The scratch window stays a guest range at `kScratchBase` through 11d.**
- The arena covers 0x7ff00800, so `alias_live` is not needed in 64-bit.
- Turning it into real (guest) stack frames is **not** required for 64-bit. It would move every local the fixtures
  map, so it is deferred; re-entrancy stays fixed per native (own query record) as today.

**D8. Staging order.**
D1 means **the Kits need no change to run on 64-bit**, so the 64-bit standalone comes before typed structs:
- **11b, the first 64-bit target: the whole standalone on x86-64, `boot-menu` first, then all 14 gated scenarios.**
  Work:
  - Build the arena and the guest heap, and port the 93 host casts to `arena_base + word`.
  - Turn host objects into handles (D2).
  - Load the image into the arena instead of the reserving section.
  - Add an x86-64 standalone build with the D5 toolchain and gate it next to the 32-bit one.
- **11c-11d: typed views (D4), Kit by Kit, leaf first along the include graph.** Each step is gated by the 32-bit and
  64-bit scenarios plus the fixtures.
  1. `math`, `collision`, `heap`.
  2. `core`, `m3d`, `rail`, `mmu`.
  3. `camera`, `video`, `world`, `skater`, `render`, `bit`.
  4. `createobj`.
  5. The independent Kits and non-Kit runtime files, smallest first.
- With 11b in place, 11c-11d are a refactor with a working oracle and can be cut short without blocking Phase 5's
  done-when.

**D9. Duplicate layouts (done in 11a).**
- **Collision cache slots.** `SColCache`, `CollisionModelCacheEntry` and `RuntimeCollisionModelCacheEntry` described the same 20-slot array at
  0x00567a70. They disagreed: `CollisionModelCacheEntry` had model at +0 and model_data at +4. The trace-validated natives
  (`collision_cache.cpp`, `collision_query.cpp`) use item +0, model +4, face_count +8, first face index +0xc, so `SColCache` (the name bound in
  `re/symbols`) is canonical and the other two are aliases. `CollisionModelCacheEntry` was wrong.
- **Camera object.** `CCamera` and `RuntimeSkaterCameraObject` were two partial views of the same 1652-byte object (same offsets and widths,
  different names). `CCamera` is canonical: its two skater links now point at `RuntimeGameplaySkater`, and the alias description lists the
  skater-side names. `RuntimeGameplaySkater`'s camera field points at `CCamera`.
- `tony types verify` is valid (129 types, 988 fields; 10 duplicate fields gone).

## 2. Inventory of recovered layouts (generated)

One row per type in `re/types`. "Asserted" says what `src/runtime/guest_layouts_generated.hpp` checks at compile time, in the 32-bit and the 64-bit
builds: `mirror` = a packed mirror struct with the size and every field offset; `constants and bounds` = offsets and `offset + size <= type size`
only (the type has overlay groups, a field of unknown width, or no fields).

<!-- inventory:begin (scripts/guest_layouts.py --inventory writes this block) -->

| Type | File | Kind | Size | Fields | Pointers | Asserted |
|---|---|---|---|---|---|---|
| CCamera | camera.yml | fixed_layout | 1652 | 91 | 6 | constants and bounds |
| CollisionCandidateCellSourceHeader | collision.yml | fixed_layout | 12 | 3 | 0 | mirror |
| CollisionCandidateHeadArrayEntry | collision.yml | fixed_layout | 4 | 1 | 1 | mirror |
| CollisionFaceAabbRecord | collision.yml | fixed_layout | 28 | 7 | 0 | mirror |
| CollisionFaceCache | collision.yml | fixed_layout | 14000 | 1 | 0 | mirror |
| CollisionFacePrefix | collision.yml | fixed_layout | 16 | 6 | 0 | mirror |
| CollisionModelCache | collision.yml | fixed_layout | 320 | 1 | 0 | mirror |
| CollisionModelCacheEntry | collision.yml | alias of SColCache | | | | |
| CollisionModelDataHeader | collision.yml | fixed_layout | 28 | 7 | 0 | mirror |
| CollisionNormalRecord | collision.yml | fixed_layout | 8 | 4 | 0 | mirror |
| CollisionVertexRecord | collision.yml | fixed_layout | 8 | 4 | 0 | mirror |
| CollisionZoneGridRecord | collision.yml | fixed_layout | 1632 | 9 | 1 | mirror |
| LinkedCollisionObjectElement | collision.yml | fixed_layout | 76 | 8 | 2 | mirror |
| LinkedCollisionObjectListLinks | collision.yml | fixed_layout | 56 | 5 | 2 | mirror |
| LinkedCollisionObjectPrefix | collision.yml | fixed_layout | 36 | 7 | 1 | mirror |
| RetailTimerState | timing.yml | fixed_layout | 20 | 5 | 0 | mirror |
| RuntimeAnimatedObject | trg.yml | fixed_layout | unrecovered | 23 | 0 | mirror |
| RuntimeAnimationDecompressedChannelFrame | animation.yml | fixed_layout | 12 | 1 | 0 | mirror |
| RuntimeAnimationLinkPoseRecord | animation.yml | fixed_layout | 12 | 1 | 0 | mirror |
| RuntimeAnimationObjectPoseState | animation.yml | fixed_layout | unrecovered | 9 | 6 | mirror |
| RuntimeAnimationObjectRenderState | animation.yml | fixed_layout | unrecovered | 2 | 0 | constants and bounds |
| RuntimeAnimationObjectState | animation.yml | fixed_layout | unrecovered | 15 | 0 | mirror |
| RuntimeAnimationPoseJoint | animation.yml | fixed_layout | 24 | 4 | 0 | mirror |
| RuntimeAnimationRecord | animation.yml | fixed_layout | 8 | 2 | 0 | mirror |
| RuntimeAnimationTable | animation.yml | fixed_layout | unrecovered | 2 | 0 | constants and bounds |
| RuntimeAudioBankRecord | audio.yml | fixed_layout | 40 | 3 | 2 | mirror |
| RuntimeBaddyObject | trg.yml | fixed_layout | unrecovered | 36 | 0 | mirror |
| RuntimeBitBlood | bit.yml | fixed_layout | unrecovered | 3 | 0 | mirror |
| RuntimeBitChunk | bit.yml | fixed_layout | unrecovered | 13 | 0 | mirror |
| RuntimeBitEmitter | bit.yml | fixed_layout | unrecovered | 7 | 0 | mirror |
| RuntimeBitFlat | bit.yml | fixed_layout | unrecovered | 4 | 0 | mirror |
| RuntimeBitFrag | bit.yml | fixed_layout | unrecovered | 5 | 0 | mirror |
| RuntimeBitFt4 | bit.yml | fixed_layout | unrecovered | 11 | 0 | mirror |
| RuntimeBitGLine | bit.yml | fixed_layout | unrecovered | 3 | 0 | mirror |
| RuntimeBitGLineBit | bit.yml | fixed_layout | unrecovered | 24 | 0 | mirror |
| RuntimeBitGPolyline | bit.yml | fixed_layout | unrecovered | 10 | 0 | mirror |
| RuntimeBitGenPoly | bit.yml | fixed_layout | unrecovered | 5 | 0 | mirror |
| RuntimeBitGlassPiece | bit.yml | fixed_layout | unrecovered | 17 | 0 | mirror |
| RuntimeBitGlow | bit.yml | fixed_layout | unrecovered | 1 | 0 | mirror |
| RuntimeBitLinked | bit.yml | fixed_layout | unrecovered | 1 | 0 | mirror |
| RuntimeBitMotionBlur | bit.yml | fixed_layout | unrecovered | 4 | 0 | mirror |
| RuntimeBitNonRendered | bit.yml | fixed_layout | unrecovered | 1 | 0 | mirror |
| RuntimeBitObject | bit.yml | fixed_layout | unrecovered | 5 | 0 | mirror |
| RuntimeBitPixel | bit.yml | fixed_layout | unrecovered | 1 | 0 | mirror |
| RuntimeBitPolyline | bit.yml | fixed_layout | unrecovered | 6 | 0 | mirror |
| RuntimeBitQuad | bit.yml | fixed_layout | unrecovered | 3 | 0 | mirror |
| RuntimeBitRibbon | bit.yml | fixed_layout | unrecovered | 7 | 0 | mirror |
| RuntimeBitSimpleAnim | bit.yml | fixed_layout | unrecovered | 6 | 0 | mirror |
| RuntimeBitSmokeGenerator | bit.yml | fixed_layout | unrecovered | 11 | 0 | mirror |
| RuntimeBitSmokeTrail | bit.yml | fixed_layout | unrecovered | 4 | 0 | mirror |
| RuntimeBitSpark | bit.yml | fixed_layout | unrecovered | 16 | 0 | mirror |
| RuntimeBitSpecial | bit.yml | fixed_layout | unrecovered | 1 | 0 | mirror |
| RuntimeBitWobbly | bit.yml | fixed_layout | unrecovered | 3 | 0 | mirror |
| RuntimeBufferedStreamObject | core.yml | fixed_layout | unrecovered | 5 | 1 | mirror |
| RuntimeCameraPointPayload | trg.yml | fixed_layout | unrecovered | 2 | 0 | mirror |
| RuntimeCameraPointRegistry | trg.yml | fixed_layout | 144 | 2 | 0 | mirror |
| RuntimeCameraQuaternion | camera.yml | fixed_layout | 20 | 5 | 0 | mirror |
| RuntimeCameraRig | camera.yml | fixed_layout | 180 | 27 | 0 | mirror |
| RuntimeCareerSaveImage | career-runtime.yml | fixed_layout | 7680 | 16 | 0 | constants and bounds |
| RuntimeCareerSelectUpdateObject | auto-runtime.yml | fixed_layout | unrecovered | 2 | 0 | mirror |
| RuntimeCareerSkaterRecord | career-runtime.yml | fixed_layout | 260 | 3 | 0 | mirror |
| RuntimeCdParksLabelTable | text.yml | fixed_layout | unrecovered | 2 | 2 | mirror |
| RuntimeCharacterTrickConfig | bin.yml | fixed_layout | 260 | 5 | 0 | mirror |
| RuntimeClippedVertex | collision.yml | fixed_layout | 8 | 4 | 0 | mirror |
| RuntimeCollisionFaceCacheRecord | psx.yml | fixed_layout | 28 | 7 | 0 | mirror |
| RuntimeCollisionModelCacheEntry | psx.yml | alias of SColCache | | | | |
| RuntimeCollisionObject | collision.yml | fixed_layout | 48 | 8 | 1 | mirror |
| RuntimeCollisionQueryRecord | physics.yml | alias of SLineInfo | | | | |
| RuntimeCreateAppearanceContext | bin.yml | fixed_layout | unrecovered | 10 | 5 | constants and bounds |
| RuntimeCreateScreensEditorObject | auto-runtime.yml | fixed_layout | unrecovered | 19 | 0 | mirror |
| RuntimeCreateScreensEditorPersonalObject | auto-runtime.yml | fixed_layout | unrecovered | 10 | 0 | mirror |
| RuntimeCreateScreensSaveObject | auto-runtime.yml | fixed_layout | unrecovered | 11 | 0 | mirror |
| RuntimeCreateScreensSelectObject | auto-runtime.yml | fixed_layout | unrecovered | 12 | 0 | mirror |
| RuntimeCreateScreensStatObject | auto-runtime.yml | fixed_layout | unrecovered | 13 | 0 | mirror |
| RuntimeCreateScreensUiBoxObject | auto-runtime.yml | fixed_layout | unrecovered | 6 | 0 | mirror |
| RuntimeCreateScreensUiConfirmObject | auto-runtime.yml | fixed_layout | unrecovered | 5 | 0 | mirror |
| RuntimeCreateTextureManagerPrefix | bin.yml | fixed_layout | 1032 | 2 | 1 | mirror |
| RuntimeCreateTextureRecord | bin.yml | fixed_layout | 28 | 5 | 0 | mirror |
| RuntimeCreateobjDefDefinitionObject | auto-runtime.yml | fixed_layout | unrecovered | 3 | 0 | mirror |
| RuntimeCreateobjMiscTrickObject | auto-runtime.yml | fixed_layout | unrecovered | 3 | 0 | mirror |
| RuntimeCreateobjObjectSkaterObject | auto-runtime.yml | fixed_layout | unrecovered | 16 | 0 | mirror |
| RuntimeCreateobjScreenKeyconfigObject | auto-runtime.yml | fixed_layout | unrecovered | 24 | 0 | mirror |
| RuntimeCreateobjSmallSpoolerObject | auto-runtime.yml | fixed_layout | unrecovered | 9 | 0 | mirror |
| RuntimeCreateobjSmallTextureObject | auto-runtime.yml | fixed_layout | unrecovered | 3 | 0 | mirror |
| RuntimeCreateobjTextureApplyObject | auto-runtime.yml | fixed_layout | unrecovered | 10 | 0 | mirror |
| RuntimeCreditsBitmapObject | auto-runtime.yml | fixed_layout | unrecovered | 4 | 0 | mirror |
| RuntimeCreditsBitmapRecord | text.yml | fixed_layout | 16 | 2 | 1 | mirror |
| RuntimeCreditsMusicMarker | text.yml | fixed_layout | 24 | 4 | 0 | mirror |
| RuntimeCreditsMusicObject | auto-runtime.yml | fixed_layout | unrecovered | 6 | 0 | mirror |
| RuntimeCreditsTextManager | text.yml | fixed_layout | unrecovered | 10 | 2 | mirror |
| RuntimeCreditsTextObject | auto-runtime.yml | fixed_layout | unrecovered | 5 | 0 | mirror |
| RuntimeCreditsTextRecord | text.yml | fixed_layout | 68 | 3 | 1 | mirror |
| RuntimeCullBox | collision.yml | fixed_layout | 48 | 8 | 0 | mirror |
| RuntimeCustomParkCell | custom-park.yml | fixed_layout | 16 | 2 | 0 | mirror |
| RuntimeCustomParkDiskCell | custom-park.yml | fixed_layout | 8 | 3 | 0 | mirror |
| RuntimeCustomParkDiskHeader | custom-park.yml | fixed_layout | 12 | 3 | 0 | mirror |
| RuntimeCustomParkDiskItemRecord | custom-park.yml | fixed_layout | 36 | 6 | 0 | constants and bounds |
| RuntimeCustomParkItemRecord | custom-park.yml | fixed_layout | 44 | 8 | 0 | mirror |
| RuntimeD3DPolygonCommandHeader | renderer.yml | fixed_layout | unrecovered | 4 | 1 | constants and bounds |
| RuntimeD3DPolygonRecord | renderer.yml | fixed_layout | 48 | 6 | 2 | constants and bounds |
| RuntimeD3DPrimitiveDispatchTable | renderer.yml | fixed_layout | 1024 | 1 | 1 | mirror |
| RuntimeEditorCommandBase | trg.yml | fixed_layout | unrecovered | 3 | 0 | mirror |
| RuntimeEditorCommandC | trg.yml | fixed_layout | unrecovered | 4 | 0 | mirror |
| RuntimeEditorCommandE | trg.yml | fixed_layout | unrecovered | 5 | 0 | mirror |
| RuntimeEditorCommandF | trg.yml | fixed_layout | unrecovered | 4 | 0 | mirror |
| RuntimeEditorCommandG | trg.yml | fixed_layout | unrecovered | 3 | 0 | mirror |
| RuntimeEditorEndCommand | trg.yml | fixed_layout | unrecovered | 2 | 0 | mirror |
| RuntimeEditorLinkCommand | trg.yml | fixed_layout | unrecovered | 8 | 0 | mirror |
| RuntimeEditorNodeCommand | trg.yml | fixed_layout | unrecovered | 8 | 0 | mirror |
| RuntimeEquipCashWindow | equip.yml | fixed_layout | 876 | 11 | 3 | mirror |
| RuntimeEquipDeckItem | equip.yml | fixed_layout | 40 | 12 | 2 | mirror |
| RuntimeEquipDeckRack | equip.yml | fixed_layout | 1760 | 24 | 4 | mirror |
| RuntimeEquipDeckSet | equip.yml | fixed_layout | 92 | 4 | 1 | mirror |
| RuntimeEquipNameWindow | equip.yml | fixed_layout | 540 | 9 | 1 | mirror |
| RuntimeEquipRackBase | equip.yml | fixed_layout | 20 | 6 | 1 | mirror |
| RuntimeEquipSpoolNode | equip.yml | fixed_layout | 8 | 2 | 2 | mirror |
| RuntimeEquipSpoolQueue | equip.yml | fixed_layout | 24 | 6 | 4 | mirror |
| RuntimeEquipStatDots | equip.yml | fixed_layout | 72 | 6 | 2 | mirror |
| RuntimeEquipTruckRack | equip.yml | fixed_layout | 760 | 15 | 1 | mirror |
| RuntimeEquipView | equip.yml | fixed_layout | 80 | 7 | 2 | mirror |
| RuntimeEquipWindow | equip.yml | fixed_layout | 1012 | 13 | 7 | mirror |
| RuntimeExplosionObject | core.yml | fixed_layout | unrecovered | 11 | 2 | mirror |
| RuntimeExplosionParticle | core.yml | fixed_layout | 16 | 4 | 0 | mirror |
| RuntimeFont | font.yml | fixed_layout | 332 | 14 | 1 | mirror |
| RuntimeFontDiskGlyphRecord | font.yml | fixed_layout | 16 | 4 | 0 | mirror |
| RuntimeFontGlyphEntry | font.yml | fixed_layout | 8 | 4 | 1 | mirror |
| RuntimeFontGlyphImage | font.yml | fixed_layout | 92 | 6 | 0 | mirror |
| RuntimeFrontElement | frontend.yml | fixed_layout | 40 | 10 | 1 | mirror |
| RuntimeFrontMenuCmenuObject | auto-runtime.yml | fixed_layout | unrecovered | 7 | 0 | mirror |
| RuntimeFrontMenuProperties | frontend.yml | fixed_layout | 380 | 13 | 1 | mirror |
| RuntimeFrontendEffectsEffectObject | auto-runtime.yml | fixed_layout | unrecovered | 1 | 0 | mirror |
| RuntimeFrontendEffectsFallingObject | auto-runtime.yml | fixed_layout | unrecovered | 1 | 0 | mirror |
| RuntimeFrontendEffectsZoomObject | auto-runtime.yml | fixed_layout | unrecovered | 1 | 0 | mirror |
| RuntimeFrontendWindowElementObject | auto-runtime.yml | fixed_layout | unrecovered | 1 | 0 | mirror |
| RuntimeFrontendWindowObject | auto-runtime.yml | fixed_layout | unrecovered | 1 | 0 | mirror |
| RuntimeFrontendWindowSpriteObject | auto-runtime.yml | fixed_layout | unrecovered | 1 | 0 | mirror |
| RuntimeFrontendWindowTextObject | auto-runtime.yml | fixed_layout | unrecovered | 1 | 0 | mirror |
| RuntimeGameplaySkater | player.yml | fixed_layout | 13624 | 268 | 11 | mirror |
| RuntimeGameplayTrickScoreState | bin.yml | fixed_layout | unrecovered | 7 | 2 | mirror |
| RuntimeGapDefinition | gap-runtime.yml | fixed_layout | 44 | 5 | 0 | mirror |
| RuntimeGenGap | gen-runtime.yml | fixed_layout | unrecovered | 20 | 0 | mirror |
| RuntimeGenIn | gen-runtime.yml | fixed_layout | unrecovered | 14 | 0 | mirror |
| RuntimeGenOut | gen-runtime.yml | fixed_layout | unrecovered | 20 | 0 | mirror |
| RuntimeGenPoint | gen-runtime.yml | fixed_layout | unrecovered | 6 | 0 | mirror |
| RuntimeGenPolygon | gen-runtime.yml | fixed_layout | unrecovered | 10 | 0 | mirror |
| RuntimeGenPolygonList | gen-runtime.yml | fixed_layout | unrecovered | 3 | 0 | mirror |
| RuntimeGeneratedGapMember | custom-park.yml | fixed_layout | 88 | 21 | 4 | mirror |
| RuntimeGeneratedParkPiece | custom-park.yml | fixed_layout | 568 | 20 | 4 | mirror |
| RuntimeGoalsCompetitionCompObject | auto-runtime.yml | fixed_layout | unrecovered | 12 | 0 | mirror |
| RuntimeGoalsDisplaysCompObject | auto-runtime.yml | fixed_layout | unrecovered | 20 | 0 | mirror |
| RuntimeGoalsLightsLightObject | auto-runtime.yml | fixed_layout | unrecovered | 19 | 0 | mirror |
| RuntimeGoalsWindowsLevelpicObject | auto-runtime.yml | fixed_layout | unrecovered | 26 | 0 | mirror |
| RuntimeGoalsWindowsVideoObject | auto-runtime.yml | fixed_layout | unrecovered | 13 | 0 | mirror |
| RuntimeGteRegisterFile | math.yml | fixed_layout | 288 | 21 | 0 | mirror |
| RuntimeHandicapPanelObject | auto-runtime.yml | fixed_layout | unrecovered | 9 | 0 | mirror |
| RuntimeHandicapWindowObject | auto-runtime.yml | fixed_layout | unrecovered | 4 | 0 | mirror |
| RuntimeHeapBlockHeader | heap.yml | fixed_layout | 8 | 2 | 1 | mirror |
| RuntimeHeapGlobals | heap.yml | fixed_layout | 56 | 8 | 1 | mirror |
| RuntimeHeapZoneBounds | heap.yml | fixed_layout | 8 | 2 | 0 | mirror |
| RuntimeInputActionStateRecord | input.yml | fixed_layout | 16 | 5 | 0 | mirror |
| RuntimeIntVector3 | math.yml | fixed_layout | 12 | 3 | 0 | mirror |
| RuntimeLevelEditorCameraObject | auto-runtime.yml | fixed_layout | unrecovered | 19 | 0 | mirror |
| RuntimeLevelEditorCursorObject | auto-runtime.yml | fixed_layout | unrecovered | 48 | 0 | mirror |
| RuntimeLevelEditorGlobalMenuObject | auto-runtime.yml | fixed_layout | unrecovered | 14 | 0 | mirror |
| RuntimeLevelEditorObjectObject | auto-runtime.yml | fixed_layout | unrecovered | 39 | 0 | mirror |
| RuntimeLevelEditorUiObject | auto-runtime.yml | fixed_layout | unrecovered | 33 | 0 | mirror |
| RuntimeLevelEventState | trg.yml | variable_record | unrecovered | 12 | 0 | no (variable record) |
| RuntimeLevelGenMapsFreeObject | auto-runtime.yml | fixed_layout | unrecovered | 6 | 0 | mirror |
| RuntimeLevelGenPiecesBuildObject | auto-runtime.yml | fixed_layout | unrecovered | 8 | 0 | mirror |
| RuntimeLevelSelectClassesBannerObject | auto-runtime.yml | fixed_layout | unrecovered | 4 | 0 | mirror |
| RuntimeLevelSelectClassesGlobeObject | auto-runtime.yml | fixed_layout | unrecovered | 8 | 0 | mirror |
| RuntimeLevelSelectClassesMenuObject | auto-runtime.yml | fixed_layout | unrecovered | 8 | 0 | mirror |
| RuntimeLevelSelectClassesNameObject | auto-runtime.yml | fixed_layout | unrecovered | 8 | 0 | mirror |
| RuntimeLightSet | math.yml | fixed_layout | 32 | 2 | 0 | mirror |
| RuntimeListObject | core.yml | fixed_layout | unrecovered | 25 | 2 | mirror |
| RuntimeM3DTransformedVertex | renderer.yml | fixed_layout | 28 | 7 | 0 | mirror |
| RuntimeMainmenuScreensCardObject | auto-runtime.yml | fixed_layout | unrecovered | 15 | 0 | mirror |
| RuntimeMainmenuScreensWheelObject | auto-runtime.yml | fixed_layout | unrecovered | 11 | 0 | mirror |
| RuntimeMainmenuWindowObject | auto-runtime.yml | fixed_layout | unrecovered | 20 | 0 | mirror |
| RuntimeMatrixTransform | math.yml | fixed_layout | 32 | 2 | 0 | mirror |
| RuntimeMenuListsGridObject | auto-runtime.yml | fixed_layout | unrecovered | 14 | 0 | mirror |
| RuntimeMenuListsListObject | auto-runtime.yml | fixed_layout | unrecovered | 16 | 0 | mirror |
| RuntimeMenuListsScrollObject | auto-runtime.yml | fixed_layout | unrecovered | 22 | 0 | mirror |
| RuntimeMenuScreensNameObject | auto-runtime.yml | fixed_layout | unrecovered | 14 | 0 | mirror |
| RuntimeMenuScreensWrapperObject | auto-runtime.yml | fixed_layout | unrecovered | 11 | 0 | mirror |
| RuntimeMenuToolkitControlObject | auto-runtime.yml | fixed_layout | unrecovered | 6 | 0 | mirror |
| RuntimeMenuToolkitDotsObject | auto-runtime.yml | fixed_layout | unrecovered | 6 | 0 | mirror |
| RuntimeMenuToolkitPropertiesObject | auto-runtime.yml | fixed_layout | unrecovered | 12 | 0 | mirror |
| RuntimeMenuToolkitRowObject | auto-runtime.yml | fixed_layout | unrecovered | 17 | 0 | mirror |
| RuntimeMenuToolkitSliderObject | auto-runtime.yml | fixed_layout | unrecovered | 4 | 0 | mirror |
| RuntimeMenuToolkitTextObject | auto-runtime.yml | fixed_layout | unrecovered | 12 | 0 | mirror |
| RuntimeMmuDisplayName | save-runtime.yml | fixed_layout | 33 | 1 | 0 | mirror |
| RuntimeMmuFileRecord | save-runtime.yml | fixed_layout | 148 | 3 | 1 | mirror |
| RuntimeMmuPromptGroup | save-runtime.yml | fixed_layout | 520 | 3 | 2 | mirror |
| RuntimeMmuSaveHeader | save-runtime.yml | fixed_layout | 512 | 7 | 0 | mirror |
| RuntimeMmuSaveManager | save-runtime.yml | fixed_layout | 2892 | 10 | 2 | constants and bounds |
| RuntimeMmuScreen | save-runtime.yml | fixed_layout | 3536 | 23 | 13 | mirror |
| RuntimeNetMouseEditObject | auto-runtime.yml | fixed_layout | unrecovered | 6 | 0 | mirror |
| RuntimeNetmenuSummaryObject | auto-runtime.yml | fixed_layout | unrecovered | 5 | 0 | mirror |
| RuntimeOptionsControlsCheatsObject | auto-runtime.yml | fixed_layout | unrecovered | 5 | 0 | mirror |
| RuntimeOptionsControlsObject | auto-runtime.yml | fixed_layout | unrecovered | 12 | 0 | mirror |
| RuntimeOptionsGapsObject | auto-runtime.yml | fixed_layout | unrecovered | 14 | 0 | mirror |
| RuntimeOptionsMenuObject | auto-runtime.yml | fixed_layout | unrecovered | 22 | 0 | mirror |
| RuntimeOptionsMenuStepObject | auto-runtime.yml | fixed_layout | unrecovered | 13 | 0 | mirror |
| RuntimeOptionsPagesCardObject | auto-runtime.yml | fixed_layout | unrecovered | 2 | 0 | mirror |
| RuntimeOptionsPagesMovieObject | auto-runtime.yml | fixed_layout | unrecovered | 3 | 0 | mirror |
| RuntimeOptionsPagesReplayObject | auto-runtime.yml | fixed_layout | unrecovered | 1 | 0 | mirror |
| RuntimeOptionsPagesSoundObject | auto-runtime.yml | fixed_layout | unrecovered | 6 | 0 | mirror |
| RuntimeOptionsScoresObject | auto-runtime.yml | fixed_layout | unrecovered | 10 | 0 | mirror |
| RuntimePaletteCacheRecord | texture.yml | fixed_layout | 24 | 6 | 5 | mirror |
| RuntimePaletteRecord | texture.yml | fixed_layout | unrecovered | 5 | 1 | mirror |
| RuntimePcSystemVideoObject | auto-runtime.yml | fixed_layout | unrecovered | 5 | 0 | mirror |
| RuntimePcTextureRecord | texture.yml | fixed_layout | 44 | 14 | 6 | mirror |
| RuntimePkrFileRecord | fileio.yml | fixed_layout | 48 | 5 | 0 | mirror |
| RuntimePkrPackageHeader | core.yml | fixed_layout | 16 | 3 | 0 | mirror |
| RuntimePlatformObject | trg.yml | fixed_layout | unrecovered | 46 | 0 | mirror |
| RuntimePlayerHookPacketRecord | animation.yml | fixed_layout | 8 | 4 | 0 | mirror |
| RuntimePlayerHookPacketTemplate | animation.yml | fixed_layout | 20 | 2 | 0 | mirror |
| RuntimePlayerSelectLoadObject | auto-runtime.yml | fixed_layout | unrecovered | 10 | 0 | mirror |
| RuntimePlayerSelectPanelsBioObject | auto-runtime.yml | fixed_layout | unrecovered | 6 | 0 | mirror |
| RuntimePlayerSelectPanelsDotsObject | auto-runtime.yml | fixed_layout | unrecovered | 2 | 0 | mirror |
| RuntimePlayerSelectPanelsHeaderObject | auto-runtime.yml | fixed_layout | unrecovered | 2 | 0 | mirror |
| RuntimePlayerSelectPanelsMenuObject | auto-runtime.yml | fixed_layout | unrecovered | 6 | 0 | mirror |
| RuntimePlayerSelectUiCounterObject | auto-runtime.yml | fixed_layout | unrecovered | 5 | 0 | mirror |
| RuntimePlayerSelectUiFlagObject | auto-runtime.yml | fixed_layout | unrecovered | 2 | 0 | mirror |
| RuntimePlayerSelectUiMedalObject | auto-runtime.yml | fixed_layout | unrecovered | 4 | 0 | mirror |
| RuntimePlayerSelectUiPromptObject | auto-runtime.yml | fixed_layout | unrecovered | 2 | 0 | mirror |
| RuntimePlayerSelectViewObject | auto-runtime.yml | fixed_layout | unrecovered | 21 | 0 | mirror |
| RuntimePlayerSelectWindowObject | auto-runtime.yml | fixed_layout | unrecovered | 13 | 0 | mirror |
| RuntimePlayerSpoolEntry | psx.yml | fixed_layout | 40 | 6 | 1 | mirror |
| RuntimePlayerSpoolManager | psx.yml | fixed_layout | 2576 | 4 | 1 | mirror |
| RuntimePowerupObject | trg.yml | fixed_layout | 256 | 47 | 4 | mirror |
| RuntimePreEntry | pre.yml | variable_record | unrecovered | 4 | 0 | no (variable record) |
| RuntimePreManager | pre.yml | fixed_layout | 324 | 2 | 1 | mirror |
| RuntimePsxBlockmapCellSourceHeader | psx.yml | fixed_layout | 12 | 3 | 0 | mirror |
| RuntimePsxColourPulseInterval | psx.yml | fixed_layout | 4 | 4 | 0 | mirror |
| RuntimePsxColourPulseList | psx.yml | fixed_layout | unrecovered | 5 | 0 | constants and bounds |
| RuntimePsxDrawAreaPrimitive | math.yml | fixed_layout | 16 | 3 | 0 | mirror |
| RuntimePsxFaceHeader | psx.yml | fixed_layout | 4 | 2 | 0 | mirror |
| RuntimePsxFaceRecord | psx.yml | fixed_layout | unrecovered | 7 | 1 | mirror |
| RuntimePsxGeometryRecord | psx.yml | fixed_layout | 8 | 4 | 0 | mirror |
| RuntimePsxMaterialRecord | texture.yml | fixed_layout | 44 | 7 | 4 | mirror |
| RuntimePsxModelPacketHeader | psx.yml | fixed_layout | unrecovered | 14 | 0 | constants and bounds |
| RuntimePsxObjectRecord | psx.yml | fixed_layout | 76 | 19 | 2 | constants and bounds |
| RuntimePsxPostModelTagHeader | psx.yml | fixed_layout | 8 | 2 | 0 | mirror |
| RuntimePsxRect | math.yml | fixed_layout | 8 | 4 | 0 | mirror |
| RuntimePsxRegionSlot | psx.yml | fixed_layout | 68 | 14 | 8 | mirror |
| RuntimePsxRgbColourEntry | psx.yml | fixed_layout | 4 | 1 | 0 | mirror |
| RuntimePsxRgbColourTable | psx.yml | fixed_layout | unrecovered | 1 | 0 | constants and bounds |
| RuntimePsxSlotArrays | psx.yml | fixed_layout | unrecovered | 8 | 8 | mirror |
| RuntimePsxSpoolQueueEntry | psx.yml | fixed_layout | 17 | 5 | 0 | mirror |
| RuntimePsxTextureWibItem | psx.yml | fixed_layout | 16 | 4 | 0 | mirror |
| RuntimePsxTextureWibList | psx.yml | fixed_layout | unrecovered | 4 | 0 | constants and bounds |
| RuntimeQ12Matrix | math.yml | fixed_layout | 18 | 1 | 0 | mirror |
| RuntimeRailLookupEntry | trg.yml | fixed_layout | 4 | 2 | 0 | mirror |
| RuntimeRelocatableModuleNode | core.yml | fixed_layout | 52 | 5 | 4 | mirror |
| RuntimeRenderAnimModelObject | auto-runtime.yml | fixed_layout | unrecovered | 3 | 0 | mirror |
| RuntimeRenderImageBmpObject | auto-runtime.yml | fixed_layout | unrecovered | 5 | 0 | mirror |
| RuntimeRenderImageObject | auto-runtime.yml | fixed_layout | unrecovered | 15 | 0 | mirror |
| RuntimeRenderImageSlicedObject | auto-runtime.yml | fixed_layout | unrecovered | 18 | 0 | mirror |
| RuntimeRenderImageSpriteObject | auto-runtime.yml | fixed_layout | unrecovered | 13 | 0 | mirror |
| RuntimeRenderState | core.yml | fixed_layout | unrecovered | 4 | 0 | mirror |
| RuntimeReplayBitReader | replay.yml | fixed_layout | 12 | 3 | 1 | mirror |
| RuntimeReplayHeaderFields | replay.yml | fixed_layout | 56 | 9 | 0 | mirror |
| RuntimeReplayHighlightRange | replay.yml | fixed_layout | 8 | 2 | 0 | mirror |
| RuntimeReplayPlaybackHighlightSlot | replay.yml | fixed_layout | 8 | 3 | 0 | mirror |
| RuntimeReplayPlaybackState | replay.yml | fixed_layout | unrecovered | 11 | 4 | mirror |
| RuntimeReplayStreamBuffer | replay.yml | fixed_layout | 524288 | 2 | 0 | constants and bounds |
| RuntimeResourceStream | fileio.yml | fixed_layout | 56 | 7 | 4 | mirror |
| RuntimeScreenPrimitive | core.yml | fixed_layout | 28 | 15 | 0 | constants and bounds |
| RuntimeShellHelpersEffectObject | auto-runtime.yml | fixed_layout | unrecovered | 16 | 0 | mirror |
| RuntimeShellHelpersPieObject | auto-runtime.yml | fixed_layout | unrecovered | 5 | 0 | mirror |
| RuntimeShellHelpersTextwinObject | auto-runtime.yml | fixed_layout | unrecovered | 35 | 0 | mirror |
| RuntimeShortTransform | math.yml | fixed_layout | 24 | 2 | 0 | mirror |
| RuntimeShortVector3 | math.yml | fixed_layout | 6 | 3 | 0 | mirror |
| RuntimeSkaterCameraObject | player.yml | alias of CCamera | | | | |
| RuntimeSkaterMovementState | physics.yml | fixed_layout | unrecovered | 100 | 1 | mirror |
| RuntimeSkaterTrickScriptState | bin.yml | fixed_layout | unrecovered | 29 | 5 | mirror |
| RuntimeSkaterWindowHelpersColourObject | auto-runtime.yml | fixed_layout | unrecovered | 18 | 0 | mirror |
| RuntimeSkaterWindowHelpersInitialsObject | auto-runtime.yml | fixed_layout | unrecovered | 1 | 0 | mirror |
| RuntimeSkaterWindowHelpersModelObject | auto-runtime.yml | fixed_layout | unrecovered | 8 | 0 | mirror |
| RuntimeSkaterWindowHelpersNumberObject | auto-runtime.yml | fixed_layout | unrecovered | 6 | 0 | mirror |
| RuntimeSkaterWindowHelpersStepperObject | auto-runtime.yml | fixed_layout | unrecovered | 13 | 0 | mirror |
| RuntimeSkaterWindowsAppearanceObject | auto-runtime.yml | fixed_layout | unrecovered | 14 | 0 | mirror |
| RuntimeSkaterWindowsPersonalObject | auto-runtime.yml | fixed_layout | unrecovered | 15 | 0 | mirror |
| RuntimeSkaterWindowsStatsPointsObject | auto-runtime.yml | fixed_layout | unrecovered | 6 | 0 | mirror |
| RuntimeSkaterWindowsStatsStatObject | auto-runtime.yml | fixed_layout | unrecovered | 12 | 0 | mirror |
| RuntimeSkaterWindowsSyncAppearanceObject | auto-runtime.yml | fixed_layout | unrecovered | 4 | 0 | mirror |
| RuntimeSoundBufferDescriptor | audio.yml | fixed_layout | 36 | 4 | 1 | mirror |
| RuntimeSoundDescriptionRecord | audio.yml | fixed_layout | 52 | 4 | 0 | mirror |
| RuntimeSourcePaletteLookupNode | texture.yml | fixed_layout | 24 | 5 | 3 | mirror |
| RuntimeTextureSetManagerPrefix | bin.yml | fixed_layout | 26120 | 2 | 0 | mirror |
| RuntimeTextureSetRecord | bin.yml | fixed_layout | 68 | 9 | 1 | mirror |
| RuntimeTrickDescriptor | bin.yml | variable_record | unrecovered | 5 | 0 | no (variable record) |
| RuntimeTrickInputHistory | bin.yml | fixed_layout | unrecovered | 6 | 0 | mirror |
| RuntimeTrickInputHistoryEntry | bin.yml | fixed_layout | 8 | 3 | 0 | mirror |
| RuntimeTrickKeyTableEntry | bin.yml | variable_record | unrecovered | 5 | 0 | no (variable record) |
| RuntimeTrickManagerPrefix | bin.yml | fixed_layout | 5132 | 3 | 1 | mirror |
| RuntimeTrickObject | trg.yml | fixed_layout | 24 | 8 | 3 | mirror |
| RuntimeTrickPendingStartRecord | bin.yml | fixed_layout | 16 | 4 | 0 | mirror |
| RuntimeTrickPointStack | bin.yml | fixed_layout | unrecovered | 4 | 0 | constants and bounds |
| RuntimeTrickPointStackEntry | bin.yml | fixed_layout | 40 | 1 | 0 | mirror |
| RuntimeTrickRecord | bin.yml | fixed_layout | 40 | 5 | 0 | mirror |
| RuntimeTrickScreensInputPanelObject | auto-runtime.yml | fixed_layout | unrecovered | 8 | 0 | mirror |
| RuntimeTrickScreensInputUpdateObject | auto-runtime.yml | fixed_layout | unrecovered | 9 | 0 | mirror |
| RuntimeTrickScreensMenuObject | auto-runtime.yml | fixed_layout | unrecovered | 13 | 0 | mirror |
| RuntimeTrickScreensScreenObject | auto-runtime.yml | fixed_layout | unrecovered | 9 | 0 | mirror |
| RuntimeTricksSectionPointers | bin.yml | fixed_layout | unrecovered | 7 | 7 | mirror |
| RuntimeTriggerLinkRecord | trg.yml | fixed_layout | 24 | 10 | 3 | mirror |
| RuntimeTriggerObjectHeader | trg.yml | fixed_layout | unrecovered | 13 | 2 | mirror |
| RuntimeTriggerRailRecord | trg.yml | fixed_layout | 40 | 8 | 3 | mirror |
| RuntimeTriggerScriptObject0xab | trg.yml | fixed_layout | 204 | 7 | 3 | mirror |
| RuntimeTriggerSubtype0x00cb | trg.yml | fixed_layout | 500 | 45 | 8 | mirror |
| RuntimeTriggerSubtype0x0192 | trg.yml | fixed_layout | 536 | 21 | 3 | mirror |
| RuntimeTriggerTrafficObject | trg.yml | fixed_layout | 488 | 24 | 4 | mirror |
| RuntimeTypeTaggedListNode | core.yml | fixed_layout | unrecovered | 4 | 1 | mirror |
| RuntimeVideoShortsObject | auto-runtime.yml | fixed_layout | unrecovered | 3 | 0 | mirror |
| RuntimeViewportRecord | core.yml | fixed_layout | 164 | 2 | 0 | mirror |
| RuntimeViewportRect | core.yml | fixed_layout | 24 | 6 | 0 | mirror |
| RuntimeWaveFormatEx | audio.yml | fixed_layout | 18 | 7 | 0 | mirror |
| SColCache | collision.yml | fixed_layout | 16 | 4 | 2 | mirror |
| SFaceCache | collision.yml | fixed_layout | 28 | 7 | 0 | mirror |
| SLineInfo | collision.yml | fixed_layout | 144 | 24 | 2 | mirror |

<!-- inventory:end -->

## 4. How the audit is kept honest, and what the checks found

1. **Layout asserts (done).** `scripts/guest_layouts.py` generates `src/runtime/guest_layouts_generated.hpp` from `re/types`: sizes, field
   offsets and, for 108 layouts, a packed mirror struct with `static_assert`s on its size and every offset (`GuestPtr<T>`, from
   `src/runtime/guest_ptr.hpp`, for pointers). The other 16 get offsets and `offset + size <= type size` bounds (overlay groups, a field of unknown
   width, or no fields). `tests/test_guest_layouts.py` checks that the header and the inventory above are current, that every sized layout has its
   constants, that the header compiles with the host g++, the 32-bit llvm-mingw and the 64-bit llvm-mingw, and that a changed size fails to compile.
   `python scripts/guest_layouts.py` and `--inventory` regenerate after a change to `re/types`.
2. **Inventory (done).** Section 2.
3. **Kit offsets (done as a worklist).** `python scripts/kit_offset_report.py` writes `build/guest/kit_offsets.md`: raw accesses and distinct
   literal offsets per source group (skater 3726 / 369, level 3159 / 224, world 2637 / 325, render 2059 / 103, bit 1502 / 127, camera 1403 / 154,
   core 1334 / 103; about 40k accesses in all). It does not map an offset to a type, because the base type is only known at the call site; 11c does
   that Kit by Kit, with the 32-bit scenarios and the fixtures as the oracle.
4. **File formats (done, no exception).** `src/assets`, `src/trg`, `src/camera` and `src/collision` read scalars at explicit offsets with
   explicit widths (`read_i16` and friends, `memcpy` of a scalar); the only pointer casts are `Bytef*` for zlib. No host struct is overlaid on file
   bytes. The packed structs under `src/capture/win32` and `src/hooks/hal` are the 32-bit capture/host side, not retail formats.
5. **D9 merges (done)** above; `tony types verify` is valid.

Left for 11b (not audit work): everything in section 1 D1-D3 and D5-D8 is a decision, not code. 11b builds the guest arena, the guest heap and the
handle tables for host objects, then the x86-64 standalone.
