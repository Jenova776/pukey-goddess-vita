# File formats

Notes on the formats the engine reads (Unreal Engine 5.6, content cooked for Windows), checked byte by byte with the scripts in `tools/`.
They only describe file structure; no game content is included here. Code comments point to this document; some of them also cite where a value
came from (executable address, asset, dump) or research tools that are not part of this repository.

- Engine: **Unreal Engine 5** (5.5/5.6 according to utoc v8), internal project codename **"Bacchus"**
  (C++ module `/Script/Bacchus`, Gameplay Ability System, "ChobiScript" event system). Publisher: Alliance Arts.
- `Content\Paks\*-Windows.pak`: PakFile **v12**, index NOT encrypted, mount `../../../`, 4633 entries,
  **Oodle** compression. Names in the full directory index have no null terminator. Contains 85 MP4 (461 MB),
  .ufont fonts (TTF/OTF, 117 MB; NotoSerifSC alone is 41 MB), .locres localization, .ini configs.
  An entry's data starts at `offset + 53` (repeated FPakEntry).
- `*-Windows.utoc/.ucas`: IoStore TOC **v8**, flags Compressed|Indexed, 5970 chunks, 64 KiB blocks,
  **all** blocks in Oodle (audio included). 4179 .uasset, 1162 .ubulk, 22 .umap (zen packages).
  Block: off 5B LE, csize 3B, usize 3B, method 1B. OffsetAndLength: 5B+5B big-endian.
- MP4 videos: H.264 + AAC, 1920x1080 / **2560x1440**, 24–30 fps, 5–16 Mbps → beyond the Vita decoder.
  The character "Fam" and the player's hands are mostly videos (MI_Fam_Movie).
- Game content in `PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/` (Art 962 MB, Audio 137 MB, EventScript 78 MB,
  Gameplay 6 MB). Prefixes: T_ textures, DA_ data assets, GA_ abilities, BP_, WB_ widgets, EVE_/BAR_/BATTLE_ (voice/events).
- utoc directory index: FStrings may be **UTF-16** (negative length), handled in pk_iostore.c.
- **Zen package (UE 5.6)**: summary 0x3C bytes = 15×u32 (bHasVersioningInfo, HeaderSize, Name(idx,num), PackageFlags,
  CookedHeaderSize, ImportedPublicExportHashes, ImportMap, ExportMap, ExportBundleEntries, DepBundleHeaders,
  DepBundleEntries, ImportedPackageNames, **CellImportMap, CellExportMap**). Name map: u32 N, u32 bytes, u64 hashver,
  u64[N], u16 **big-endian** header[N] (**bit 15 = UTF-16, bits 0–14 = character count**; it is NOT a negative i16), strings. Then: **i64 PadSize + PadSize bytes**,
  i64 BulkDataMapSize, FBulkDataMapEntry 32 B (off, dup, size, u32 flags, pad). ExportMap 72 B; export data at `HeaderSize + CookedSerialOffset`.
- **Texture (UTexture2D)**: unversioned properties (no schema) → anchor on the `PF_xxx` FString preceded by SizeX, SizeY,
  PackedData (bit30 = OptData +8 B). Then FirstMip, NumMips and, per mip: i32 index into the bulk map, inline payload (if flags lack
  0x100/0x800, at `HeaderSize + bulk.off`) or in the `.ubulk` (offset = bulk.off), SizeX/Y/Z; i32 bIsVirtual; FName None.
  Inline bulk data is relative to the start of the export, which only matters when the texture is not export 0.
- **Pak v12, entries**: the encoded bitfield stores `BlockSize>>11` (low bits lost) → with 1 block, BlockSize = uncompressed
  size (the serialized FPakEntry has the right value). Data at `offset + 53` (+ `4 + 16*nblocks` if compressed);
  compressed blocks are contiguous. `src/core/pk_pak.c`, test `build_pc\pak_test.exe <pak> all|dump` (4633 ok, 699 MB).
- **.ufont** = `u32 font_size` + sfnt TTF/OTF (checksums verified with `tools\font_inspect.py`); there may be garbage afterwards.
- The pak's **.locres** files are engine-only (unused). **Game texts** = `Bacchus/Text/DA_LocalizeTextData_*.uasset` (17
  files, 1447 keys, 15 inline languages, pt-BR included; codes vary in case: `pt-BR`/`pt-br`). Export:
  u16 `0x0501`, TArray<FString> languages, TArray<Entry>; Entry = u16 `0x0500`, FString key, TArray<FString> texts;
  u32 0. Python: `tools\text_inspect.py`; C: `src/core/pk_text.c` (loads 1 language, hashed by key).
- Format census (1108 textures): BC7 510, DXT5 303, DXT1 157, BC5 78, BGRA8 55, G8 12, FloatRGBA 10, R16F 2, BC6H 1.
  Native on the Vita: DXT1/DXT5/BGRA8/G8. **BC7/BC5/float → PC converter.**
- **Audio (USoundWave)** = UE's Bink Audio ("UEBA"), 898 sounds (699 mono, 199 stereo; 48 kHz and 44.1 kHz), 115 min.
  bulk[0] inline 28 B: `"ABEU"`, u8 ver, u8 channels, u16, u32 rate, u32 samples, ... bulk[1..] = streaming chunks
  (inline or in the .ubulk), each: `"SEEK"` table = u8 0, u16 samples/frame (1920 @48k), u32 first sample,
  u16 n, u16 0, u16[n] → **15 + 2n bytes**; then frames: u16 `0x9999`, u16 size (0xFFFF → u16 size + u16
  duration), payload. Payload = Bink Audio **DCT "version 2"** (7-bit quantizer indices; 1 or more blocks per
  frame, 32-bit aligned). DCT-III with **2/N scale and weight 1 on DC** (matched against ffmpeg). Python:
  `tools\ueba_inspect.py` (rebuilds .binka for `ffmpeg -f binka`). C: `src/core/pk_binka.c` + `pk_ueba.c`.

- **Property reflection (schema)**: UE5 properties are *unversioned* (no names) → the schema comes from the executable.
  `tools\exe_reflect.py <exe> schema.json` reads the UHT tables (FClassParams/FStructParams/FPropertyParams;
  structs live in .data) → 5163 classes, 6430 structs; `tools\schema_pack.py` → `schema.bin` ("PKSC" v1, 1.4 MB;
  on the Vita: `conv/schema.bin`). Native class names of an export: ScriptObjects table in `global.utoc` (chunk type 5,
  FMappedName & 0x3FFFFFFF). **Index order: the class's own properties first, then the super's** (recursive),
  each taking ArrayDim slots. Header: u16 fragments (Skip = v&0x7F, HasZeroes 0x80, IsLast 0x100, Value = v>>9),
  zero mask u8/u16/u32[]. Binary structs (native Serialize): Vector/Rotator/Quat (doubles, LWC), Color, Guid,
  Box, SoftObjectPath (2 FName + FString), GameplayTagContainer, PerPlatformX (u32 cooked + value), PerQualityLevelX,
  RichCurveKey (27 B: 3 u8 + 6 f32), **InstancedStruct (i32 FPackageIndex of the struct + i32 size + data)**. An enum inside a
  TArray/TMap/TSet is serialized as an FName; outside containers it is the byte. Python: `tools\uprops.py`; C: `pk_uprops.c`.
- **ImportedPackageNames** (zen): name batch + `u32 number[n]` (k>0 → suffix `_{k-1}`, e.g. `Bone_14`). Import
  FPackageObjectIndex: 2 type bits (0 export, 1 script, 2 package, 3 null); package = `(v>>32)&0x3FFFFFFF`.
- **UStaticMesh (UE 5.6)**: props | u32 bHasGuid | strip(2) | bool32 bCooked | i32 BodySetup | i32 NavCollision |
  FGuid | TArray<i32> Sockets | i32 nLOD | LODs. LOD: strip(2), TArray<Section 5×i32 + 5×bool32>, bounds 7 doubles,
  f32 MaxDeviation, bool32 bIsLODCookedOut, bool32 bInlined, u32 bHasRayTracingGeometry, buffers (positions f32×3,
  tangents 2×FPackedNormal int8, where TangentZ = normal, UV half2/float2, colors, u16/u32 indices, reversed/depth-only indices,
  samplers). **MinLOD > 0: the first LODs have no buffers → use the first one with data** (SM_Toilet01 = LOD4). Details in
  `tools\mesh_inspect.py`. C: `pk_smesh.c`, 170/170 of the game's StaticMeshes (710k vertices, 630k triangles).
- **Materials**: MaterialInstanceConstant (Parent, TextureParameterValues, VectorParameterValues, BasePropertyOverrides)
  → chain up to the base Material. Base color: parameter named "Color Map"/"Base"/"Albedo"; otherwise the base Material
  lists the textures of its expressions in `ReferencedDefaultTextures` (picked by name: `_C`, `_D`, BaseColor). The tint
  "<param> Tint" is a **LinearColor** (apply ^(1/2.2) against the sRGB texture). C: `pk_material.c`.
- **Maps**: LevelStreamingAlwaysLoaded/Dynamic.WorldAsset (SoftObjectPath) → sublevels. StaticMeshComponent:
  StaticMesh, Relative{Location,Rotation,Scale3D}, AttachParent (FPackageIndex of an export), OverrideMaterials.
  World = parent × T·R·S (UE's FRotationMatrix). BP components only store the delta from the template. C: `pk_scene.c`.
- **Component templates**: the instance export only stores the delta; `template_index` (FPackageObjectIndex type 2)
  = imported package + index into `ImportedPublicExportHashes` (summary +24, u64[]) → export with that `public_hash` in
  the BP package; the chain may continue (up to 4 levels). `pk_zen_resolve_object` / `pk_zen_find_public`.
- Paths `/Engine/X` → `Engine/Content/X.uasset` in the utoc (BasicShapes/Plane etc. are used by the game).
- **Fam video**: MP4 with a pure green background; the `BaseM_ChromaKey` material has its logic in the compiled shader →
  approximate key `g - max(r,b) > 0.25` + despill; Brightness 0.95 / Saturation −0.05 come from MI_Fam_Movie.
- **DXT1** is uploaded as `GL_COMPRESSED_RGB_S3TC_DXT1_EXT` (UE's 3-color mode is RGB; as RGBA it opened holes).

- **Fonts (UFont / CompositeFont)**: the UI uses `Bacchus/Gameplay/Font/Composite/Font_Main` (56 widgets) and `Font_Heading` (15).
  Default/Latin: **Font_Main = Oswald-Medium**, **Font_Heading = NotoSerif-Black**; sub-fonts per culture/range (ja
  Shippori/NotoSerifJP, zh MiSans/NotoSerifSC, ko MinSans/NotoSerifKR, Thai, NotoSansSymbols, NotoEmoji, Tibetan); SC/JA fallback.
  `FFontData` = native Serialize: bool32 cooked, i32 FontFaceAsset (FPackageIndex → import → FontFace package),
  [if 0: FString + 2×u8], i32 SubFaceIndex (tools\uprops.py). Oswald lacks ■●█, Ⅰ–Ⅴ and language names in their own script.
  UE size = points at 96 DPI (px/em = pt·96/72) in a 1920×1080 layout → ×0.5 on the Vita.
  C: `pk_font.c` (stb_truetype 1.28, `third_party/stb`, public domain/MIT; tries the .pak, then `conv/Font/<face>.ufont`),
  `src/gfx/pk_ui.c` (dynamic hashed G8 1024² atlas, 2D CG shader, text + rectangles, family with fallback faces).
  Extraction: `python tools/convert_fonts.py` → `data_out/Font` (Oswald, NotoSerif-Black, NotoSansSymbols, promptfont).
  PC test: `build_pc\font_test.exe <pak> <utoc> data_out/Font out.pgm`. Kerning only from the `kern` table (stb does not read GPOS here).

- **Cooked Blueprint class (`*_C` export)**: unversioned props of the native UClass (e.g. WidgetBlueprintGeneratedClass),
  `u32 bHasGuid` (+16), `i32 SuperStruct`, `TArray<i32> Children`, `i32 n` FField: FName type, FName name, i32 ArrayDim,
  i32 ElementSize, u64 PropertyFlags, u16 RepIndex, FName RepNotifyFunc, u8 BlueprintReplicationCondition + per-type data
  (Object/Struct/Byte/Delegate/Interface/SoftObject: i32; Class/SoftClass: 2×i32; Bool: 6×u8; Enum: i32 + FField;
  Array/Set/Optional: FField; Map: 2 FField; FieldPath: FName); then i32 BytecodeBufferSize, i32 size, bytecode,
  UClass::Serialize. BP class instance: index = the class's own props, then the super's (BP or native).
  Python: `tools/bpclass_inspect.py`, `tools/bpschema.py` (`--full` for no truncation); C: `pk_bpclass.c` registers the type
  `"BP:<package>#<hash>"` in PkSchema (`pk_schema_add_type`). `DeprecateSlateVector2D` = binary, 2 floats.
- **UMG (WidgetBlueprint)**: `WidgetTree` export (outer = `*_C` class) → `RootWidget`; panel → `Slots[]` → slot
  (`Content`, slot layout); a widget with a BP class is an instance (its tree comes from the class package). **Missing values come
  from the archetype** (`template_index`: BP CDO → ... → native CDO), recursively inside structs (a non-zero struct is a delta; zero =
  all zero). Native constructor defaults (not in the assets) = UE 5.6 code: CanvasPanelSlot Offsets
  (0,0,100,30); OverlaySlot Left/Top; Vertical/HorizontalBoxSlot Fill/Fill, Size Automatic; ButtonSlot/BorderSlot padding
  (4,2,4,2) Center; TextBlock font 24, shadow (1,1) transparent; SlateBrush 32×32 DrawAs Image(3), white Tint.
  Enums: HAlign Fill0/Left1/Center2/Right3; Visibility Visible0/Collapsed1/Hidden2/HitTestInvisible3/Self4; Justify 0/1/2;
  DrawAs 0 none/1 Box/2 Border/3 Image/4 RoundedBox. Colors are linear → sRGB when drawn. Font_Main only has the "Main"
  typeface ("Default" falls back to it). Layout = SConstraintCanvas (anchors/offsets/alignment/autosize), boxes, overlay, sizebox,
  scalebox, switcher; RenderTransform about the pivot. **BP scripts are not executed**: the behavior of each screen is reimplemented in C.
  Python tree: `tools/widget_tree.py /Game/...`; C: `pk_widget.c` (no GL; draw list in 1920×1080 space) +
  `src/gfx/pk_uiw.c` (textures/9-slice/video on the Vita). PC test: `bash tools/ui_test.sh /Game/... w/x` → PPM.

- **UMG animations** (WidgetAnimation `<Name>_INST`): AnimationBindings (WidgetName + AnimationGuid) → MovieScene
  ObjectBindings → MovieSceneFloatTrack (PropertyBinding RenderOpacity) / MovieScene2DTransformTrack (Translation[0..1],
  Rotation, Scale[0..1], Shear[0..1]). `MovieSceneFloatChannel` (native Serialize): u8 pre/post-extrapolation, i32 4 +
  TArray<i32> times (ticks), i32 28 + TArray value {f32 value, arrive/leave tangents, weights, u8 weight mode, u8 interp
  (0 linear/1 constant/2 cubic), u8 tangent mode, pad}, default f32 (f64 in Double), bool32 has default, FFrameRate
  (2×i32), bool32 bShowCurve. `MovieSceneFrameRange` = `<BiBi` (10 B). Duration = PlaybackRange.upper / tick.
  **`MovieScene2DTransformSection.TransformMask.Mask`** (`EMovieScene2DTransformChannel`: bit 0=TX, 1=TY, 2=Rot,
  3=SX, 4=SY, 5=ShX, 6=ShY; default `0x7F`) selects which channels the section applies (e.g. `Focus_HandLeft` has `Mask=2`, only
  `TranslationY`, leaving `Hand_L` with `Scale=(-1,1)`).
- **PaperSprite** as a brush: BakedSourceTexture + BakedSourceUV/Dimension normalized by the texture size.
  **ProgressBar**: WidgetStyle.BackgroundImage/FillImage, FillColorAndOpacity, Percent (LeftToRight only).
