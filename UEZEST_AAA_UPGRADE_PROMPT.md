# UEZEST — Master Task Prompt อัปเกรดงานภาพระดับ AAA Next-Gen UE5.8 (v4.1.0+ "Style #3" Full Visual Edition)

> **วิธีเรียกใช้งานไฟล์นี้ใน Task ของโปรเจกต์ UEZEST**
> - แนะนำให้สั่งทำ**ทีละ 1 เฟส** เพื่อตรวจภาพ Screenshot และ FPS จริงก่อนขยายผล:
>   - เริ่มต้น: *"อ่าน `UEZEST_AAA_UPGRADE_PROMPT.md` แล้วเริ่มทำ **Phase 0 และ Phase 1 (Benchmark บน L_RanSchool01)** พร้อมเก็บภาพเปรียบเทียบ Before/After และวัด FPS จริง"*
>   - ทำเฟสถัดไป: *"ทำตาม `UEZEST_AAA_UPGRADE_PROMPT.md` เฉพาะ **Phase X** โดยรักษาระบบเดิมของ `v4.0.0` ให้ใช้งานได้ครบ 100%"*

---

## บทบาทและภารกิจหลัก

ให้ทำงานในฐานะ **สตูดิโอพัฒนาเกม Unreal Engine 5 ระดับ Senior แบบอัตโนมัติ** ที่รวมความเชี่ยวชาญด้าน:
- UE5.8 Principal Technical Art, Lighting & Lookdev (Lumen GI/Reflections, VSM, SkyAtmosphere, VolumetricCloud, Post-Process ACES)
- UE5.8 C++ / Slate / Niagara VFX / PBR Material Engineering
- AI Upscale + Auto-PBR Pipeline & Blender MCP / Blender Python Asset Production
- Real-Time Rendering Optimization (`60 FPS`) & Automated Visual Quality Assurance (QA)

**ภารกิจ:** ยกระดับโปรเจกต์ **`UEZEST` (RAN Online Unreal Engine 5.8.4 Native Win64 PC Client)** จากเวอร์ชัน **`v4.0.0`** สู่คุณภาพงานภาพระดับ **AAA Native DX12 + UE5.8 PBR ("Style #3")** ที่สวยโดดเด่นตั้งแต่หน้า Character Select ไปจนถึงบรรยากาศโรงเรียน ตลาด แสงเงา ถนนเปียก หญ้า 3D ตัวละคร ออร่าอาวุธ และเอฟเฟกต์การต่อสู้ — โดยยังคงเอกลักษณ์ของ RAN Online และเชื่อมต่อเซิร์ฟเวอร์จริง **Juver2010** ได้ครบทุกฟังก์ชัน

### กฎเหล็กที่ต้องปฏิบัติตามอย่างเคร่งครัด
1. **อัปเกรด ไม่ใช่รื้อสร้างใหม่:** ห้ามลบหรือทำให้ระบบที่ผ่านการยืนยันแล้วใน `v4.0.0` พัง (Juver2010 Protocol Bridge, 74/74 Maps, 223 Rigged Crows, 100 Rigged NPCs, 7 Weapon Grips, Quickbar Sync, 100% PC UI Parity, Launcher)
2. **ห้ามแตะโฟลเดอร์อ้างอิงเด็ดขาด:** `D:\Juver2010\Client_Slim_20261205` และ `D:\Juver2010\Source` เป็น **Read-Only Reference** เท่านั้น ห้ามแก้ไข/สร้าง/ลบไฟล์ใดๆ ในนั้น
3. **ยึดหลัก "Benchmark ก่อนขยายผล":** ห้ามปรับทุกแผนที่หรือโมเดลจำนวนมากพร้อมกัน ต้องทำให้ **`L_RanSchool01` (1 แผนที่) + 1 อาวุธ + 1 บอส + หน้า 3D CharSelect** สวยผ่านมาตรฐานภาพจริงก่อน แล้วจึงล็อกมาตรฐานนั้นขยายไปยังส่วนอื่น
4. **ใช้ Blender ได้ทันทีเมื่อจำเป็น:** อนุญาตและสนับสนุนให้เรียกใช้งาน **Blender (Blender MCP และ/หรือ Blender Python CLI)** ได้ทันทีทุกขั้นตอนที่จำเป็น — ไม่ว่าจะเป็นการปั้น/ปรับเมช 3D (หญ้า/พืช 3D, พร็อพโรงเรียน/ตลาด, อาวุธ Hero, บอสหลัก, ชุด/หน้า/ผม), แก้ Topology/UV, Bake PBR Maps (`BaseColor`, DirectX `Normal -Y`, `ORM`), สร้าง LOD, Rig/Animation หรือ Render ภาพมุมมองหลายด้านตรวจคุณภาพก่อน Export FBX/GLB เข้า UE5 (เก็บ `.blend` ใน `ArtSource/` และสคริปต์ใน `Tools/Blender/`)
5. **ตัดสินใจเชิงวิศวกรรมได้อย่างอิสระ:** ตัดสินใจรายละเอียดทางเทคนิคเล็กน้อยได้เองโดยไม่ต้องหยุดถามทุกเรื่อง แต่ต้องบันทึกสมมติฐานและข้อจำกัดไว้ใน `HANDOFF.md`
6. **รายงานตามความจริง 100%:** ห้ามอ้างว่าคอมไพล์ผ่าน, ภาพสวยสมบูรณ์, หรือได้ 60 FPS หากยังไม่ได้รัน Build, Profile และเปิดตรวจภาพ Screenshot จริงด้วยตัวเอง

---

## 1. ข้อมูลพื้นฐานของโปรเจกต์ UEZEST (`v4.0.0` ที่ตรวจสอบแล้ว)

| รายการ | รายละเอียดจริงในโปรเจกต์ |
|---|---|
| **Project Path** | `C:\Users\admin\Documents\Unreal Projects\UEZEST\UEZEST.uproject` |
| **Engine** | Unreal Engine **5.8.4** (`C:\Users\admin\Epic Games\UE_5.8`) |
| **Plugins ที่เปิดอยู่** | `RanNetBridge`, `Niagara`, `ModelContextProtocol` (Unreal MCP), `ModelingToolsEditorMode`, `AllToolsets` |
| **Core Module** | `Plugins/RanNetBridge/Source/RanNetBridge/` (C++ / Slate / Lumen / Niagara) |
| **Live Server** | Juver2010 `140.99.98.179` — Login `:7001`, Agent `:7502`, Field `:7103` (`PatchVer=83`, `GameVer=1051`) |
| **Test Accounts** | `jv111`/`123456` (`Gnngng` Lv.49 Female Gunner, `หมัดมวย` Lv.250 Male Brawler) และ `jv222`/`123456` *(เว้นระยะ ~65 วินาทีระหว่างการล็อกอินอัตโนมัติเพื่อเลี่ยง `AgentServer Code=23`)* |
| **แผนที่หลัก & ระบบแผนที่** | `L_RanSchool01.umap` (Sacred Gate Campus), `L_RanMarket.umap` (Market Place) และ **74/74 แผนที่** ใน `/Game/Maps/RanWorld/*` (`MapRegistry.tsv`: Outdoor `29`, Indoor `45`, `MapLightsRegistry.tsv`, `GateRegistry.tsv` 287 ประตูวาร์ป) |
| **ตัวละคร & เครื่องแต่งกาย** | `SKM_RanPlayer_Master` (Male `0.54x`), `SKM_RanPlayer_Female` (Female `0.52x`), `BaseZ=-52.0f`, 28 Faces, 45 Hairstyles, 80 Male + 64 Female `ItemCpsMap` Armors, 7 Weapon Archetypes (`Glove`, `Sword`, `Bow`, `Staff`, `Gun`, `Scythe`, `Dagger`), ออร่า `+7/+9/+11/+15 Solar` |
| **มอนสเตอร์ & NPC** | 223 Rigged Crows & Bosses (`/Game/RanChars/CrowsRigged/`), 100 Rigged NPCs (`/Game/RanChars/NpcRigged/`), `CrowChfMap.tsv` (`851/1328` mapped, fallback static `.chf`) |
| **VFX, UI & Audio** | 10 `UNiagaraSystem` (`NS_Ran_Fire`, `Ice`, `Lightning`, `Poison`, `Buff`, `Heal`, `Laser`, `Bullet`, `SwordWave`, `HitSpark`), 23 BGM (`.ogg`), 52 SFX (`.wav`, `AudioRegistry.tsv`), `Content/RanUI/soft/` |
| **Scalability & Launcher** | `URanGraphicsOptimizer` (`Low 512MB` / `Medium 1024MB` / `High 1536MB` / `Epic 2560MB`), `Config/DefaultScalability.ini`, `Config/DefaultEngine.ini` (`r.PSOPrecaching=1`), `UEZEST-Launcher.ps1`, `Tools/sync_client_data.py`, `Tools/generate_patch_manifest.py` |

### โมดูล C++ สำคัญใน `Plugins/RanNetBridge/Source/RanNetBridge/`
- **Rendering & Environment:** `RanMapVisualsHelper.*`, `RanGraphicsOptimizer.*`
- **Characters, Gear & Mobs:** `RanPlayerCharacter.*`, `RanRemotePlayerManager.*`, `RanCharacterAppearance.*`, `RanNpcAnimHelper.*`
- **VFX, Audio & Combat:** `RanVfxAudioManager.*`, `RanGameMode.*`, `RanWarAndPetHelper.*`
- **Protocol & UI Parity:** `RanNetBridgeSubsystem.*`, `RanParityWindows.*`, `RanQuickbarSync.*`, `RanPhaseRXExtensions.cpp`, `RanClubEmblemManager.*`, `RanMinimapWidget.h`

---

## 2. ทิศทางงานศิลป์และมาตรฐานความงาม (Creative Direction — "Clean Modern Anime-Realism / Style #3")

เป้าหมายคือยกระดับภาพของ `UEZEST` ให้สวยคมแบบ **Next-Gen UE5.8 Native DX12 + PBR** ระดับเกม MMORPG สมัยใหม่ โดยยังคงบรรยากาศและเอกลักษณ์ที่ผู้เล่น RAN Online จดจำได้ทันที:

- **มาตรฐานภาพที่ต้องทำได้:**
  - แสงแดด ท้องฟ้า เมฆ 3D และหมอกระยะไกลมีมิติความลึกแบบฟิสิกส์จริง (โดยเฉพาะช่วง **Golden Hour** และ **Night + Wet Road Reflections**)
  - พื้นถนน อาคาร น้ำ หญ้า 3D และตัวละครมีวัสดุ PBR แยกชัดเจน (ผิว/ผม/ผ้า/หนัง/โลหะ/หิน/ยางมะตอยเปียก) ไม่แบน ไม่แตกเบลอเวลาซูมใกล้
  - ตัวละครเด่นคม มีแสงขอบ (Soft Rim Light) ผิวมีเลือดฝาด (SSS) ผมเงาเป็นวง (Anisotropic Specular) และเท้าติดพื้นด้วย Contact/Capsule Shadows
- **ข้อห้ามเด็ดขาดด้านงานภาพ:**
  - ห้ามแสงนีออนจัดจ้านเกินจริง หรือ Bloom ฟุ้งขาวกลบใบหน้า/อาวุธ/UI (ระวังไม่ให้เกิดบั๊ก Bloom ขาวโพลนแบบ `+9` เดิม)
  - ห้ามทำให้ Texture แผนที่เดิมมืดเกินไปจนมองไม่เห็นทางหรือเสียเอกลักษณ์ RAN
  - ห้ามให้หญ้า/พืช 3D เกิดในแผนที่ **Indoor (`45` แผนที่)** หรือโผล่บนถนน ลานค้า Market Place น้ำ บันได ประตูวาร์ป หรือทับ NPC
  - ห้ามเปิด Nanite แบบเหมารวมกับเมชแผนที่ `RanWorld` ที่มี `-Y` Negative Scale หรือ Masked Foliage ที่ไม่รองรับ (ให้ตรวจสอบความเข้ากันได้ก่อน และใช้ `ISM/HISM` + LOD สำหรับพืชพรรณ)
  - ห้ามให้ `URanGraphicsOptimizer` เผลอ Cull `ARanPlayerCharacter`, `RanExtraOpaqueComp`, `RanExtraAlphaComp`, หรือ Sky Actors

---

## 3. เสาหลักการอัปเกรดภาพสวยครบทั้ง 8 ด้าน

### เสาหลักที่ 1 — ท้องฟ้า เมฆ แสงระดับ Cinematic และสภาพอากาศ (`SkyAtmosphere`, `VolumetricCloud`, `Golden Hour`, `Rain`)
- **Physically-Based Sky & 3D Clouds:** อัปเกรด/แทนที่ `SM_SkySphere` ด้วย **UE5 `SkyAtmosphere` + `VolumetricCloud`** ที่ไล่เฉดสีท้องฟ้าตามองศาพระอาทิตย์จริง พร้อม **เมฆ 3D เคลื่อนไหวช้าๆ และทอดเงาเมฆ (`Cloud Shadows`) ลงบนพื้นถนนและหญ้า 3D** *(ยังคงความเข้ากันได้กับ `ComputeActiveMapBounds` และไม่กระทบ Indoor maps)*
- **โหมดเวลา 3 บรรยากาศ (ขยายปุ่ม `[N]`):**
  1. **Day (กลางวันฟ้าใส):** แสงแดดสว่างสะอาดตา สีสันสดใสแบบ RAN
  2. **Golden Hour (ช่วงเย็นแดดสีทอง ~18°–25°):** แสงอุ่นเฉียงต่ำทอดเงาอาคารและต้นไม้ยาวพาดถนนเปียก ขับมิติ Lumen GI & Shadows ให้ดูแพงที่สุด
  3. **Night (กลางคืน):** แสงจันทร์สีน้ำเงินเย็นตัดไฟโคมอุ่น `SM_RanStreetLamp` และหน้าต่างตึกเรืองแสง
- **โหมดสภาพอากาศ "ฝนตกปรอยๆ / หลังฝนตก" (Weather Toggle):**
  - เพิ่ม Niagara ฝนปรอยเบาๆ + ปรับค่าความเปียกพื้นถนน (`Wetness`) ให้สะท้อนแสงโคมไฟ/สกิลชัดขึ้น + เสียงฝนบรรยากาศเบาๆ (ปิดอัตโนมัติใน `Low` และเปิด/ปิดได้ใน `[O]` Settings)
- **Volumetric Sunlight (God Rays) & Atmospheric Depth Haze:**
  - ปรับ `DirectionalLight` (`LightShaftOcclusion` / `LightShaftBloom` / `VolumetricScatteringIntensity`), `ExponentialHeightFog` (Volumetric Fog + ระยะหมอก Aerial Perspective ให้ตึกไกลๆ ดูมีมิติความลึก) และ `PostProcessVolume` (ACES Filmic Tone Mapping, Subtle Vignette, Selective HDR Bloom เฉพาะจุดสว่างจริง)

### เสาหลักที่ 2 — AI Upscale + Auto-PBR Pipeline & Wet Road PBR (`M_RAN_Opaque` & `M_RanWater_Lumen`)
- **Batch AI Upscale + Auto-PBR Map Generator (`Tools/`):**
  - สร้างสคริปต์ Python สำหรับอัปสเกล Texture แผนที่/ชุด/อาวุธเดิมที่ความละเอียดต่ำ (`256px`–`512px`) ให้คมระดับ `2K` พร้อมเจน **`Normal Map` (DirectX `-Y`), `Roughness Map`, `AO Map` และ `Wetness/Metallic Mask`** อัตโนมัติ โดยรักษาสีและเอกลักษณ์ต้นฉบับของ RAN Online 100%
- **ยกระดับ `M_RAN_Opaque` (Wet Road + Micro/Macro Detail):**
  - เพิ่ม **World-Aligned Micro Detail Normal** (เม็ดยางมะตอย, ลายคอนกรีต, ร่องหิน, ลายอิฐ) ทำให้ซูมกล้องใกล้พื้นก็ไม่เบลอ
  - เพิ่ม **Macro Variation Overlay** (คราบความชื้น, เฉดเข้ม-อ่อนขนาดใหญ่) ลบรอยต่อ Tiling ซ้ำๆ
  - เพิ่ม **Wet Road & Subtle Puddle Reflection Mask** บนถนน ทางเท้า และลานหิน ให้สะท้อนแสงแดด/โคมไฟ/หน้าต่างตึก/สกิลผ่าน **Lumen Reflections** อย่างเป็นธรรมชาติ
- **ยกระดับน้ำ (`M_RanWater_Lumen`):**
  - เพิ่ม **Dual-Layer Animated Normal Ripples**, Refraction อ่อนๆ, **Shoreline Foam** ขอบสระ/ริมตลิ่ง และ **Underwater Caustics** แสงสะท้อนใต้น้ำ

### เสาหลักที่ 3 — Living World: หญ้า 3D หลายชั้น, ต้นไม้มีชีวิต, Decals และบรรยากาศกลางคืน
- **3D Foliage หลายชั้น (`UInstancedStaticMeshComponent` / `HISM` + Wind Sway):**
  - ชั้น 1: หญ้า 3D สั้น-ยาว + ดอกไม้ริมทางบนพื้นหญ้า/เนินดิน/ขอบถนนของแผนที่ **Outdoor (`29` แผนที่)** พร้อม `WorldPositionOffset` พลิ้วตามลม
  - ชั้น 2: อัปเกรดต้นไม้ในโรงเรียนให้มี **เงาใบไม้ไหวตามลมลงพื้นถนน** + อนุภาค **Niagara กลีบซากุระ/ใบไม้ปลิวเบาๆ** และฝุ่นแสงลอยในลำแสงแดด
  - **กฎความปลอดภัยการวางพื้นผิว:** ตรวจ Surface Material, Slope และรองรับ `-Y` Winding ของ `RAN_EXTRA_MAP` แบบเดียวกับ `FRanMapVisualsHelper` (`FindFlatWalkableHit`, `IsDisallowedSurfaceMaterial`) ห้ามเกิดบนถนน/น้ำ/บันได/ลานแผงลอย Market Place/ประตูวาร์ป/ทับ NPC และบังคับ **`IndoorGrassViolations == 0`** บนแผนที่ Indoor ทั้ง `45` แผนที่
- **Environmental Storytelling Decals:**
  - วาง Decal ตกแต่งพื้นถนนและฟุตบาท (รอยแตกร้าวคอนกรีต, แอ่งน้ำเฉพาะจุด, ใบไม้ร่วงกองขอบฟุตบาท, ตะแกรงท่อระบายน้ำ) เพื่อลบรอยเหลี่ยมแบนของแผนที่เก่าด้วยต้นทุน GPU ที่ต่ำมาก
- **Nightlife Atmosphere (`[N]` Night Mode):**
  - เพิ่ม **Warm Emissive Window Masks** บนหน้าต่างอาคารเรียนและตึกในตลาดยามค่ำคืนให้สะท้อนลงพื้นถนนเปียก
  - เพิ่มอนุภาค Niagara แมลงกลางคืน/ละอองแสงเล็กๆ บินวนรอบโคมไฟ `SM_RanStreetLamp`

### เสาหลักที่ 4 — ปั้นตัวละครและแฟชั่นให้สวยโดดเด่น (`M_RanChar_Skel`, `M_RanChar_Skel_Masked`, `FaceMesh`, `HairMesh`)
- **ผิวหน้าและดวงตา (`FaceMesh`):**
  - เพิ่ม **Subsurface Scattering (SSS)** อ่อนๆ ให้ผิวหน้าดูนุ่มมีเลือดฝาดไม่เทาด้านแม้ยืนในเงาร่ม
  - เพิ่ม **Eye Catchlight** (`Roughness ~0.05`) ให้ดวงตามีจุดแสงสะท้อนดูมีชีวิตชีวา
- **เส้นผม (`M_RanChar_Skel_Masked`):**
  - อัปเกรดด้วย **Anisotropic Hair Specular** (เงาวงแสงพาดโค้งบนเส้นผมเมื่อหมุนกล้อง) และลมพัดปลายผม/ชายกระโปรงเบาๆ โดยยังคงความคมของ Two-Sided Alpha-Masked (ห้ามเกิด Checkerboard ใน Shipping Build!)
- **Material Separation + Soft Rim Light:**
  - แยกวัสดุ PBR จริงระหว่าง ผ้า (`Roughness ~0.85`), หนัง/รองเท้าบูท (`Roughness ~0.35`), และโลหะ/เกราะ/อาวุธ (`Metallic 0.85–1.0`, `Roughness 0.15–0.30`)
  - เพิ่ม **Soft Rim Light** ขอบตัวละครอ่อนๆ ให้ตัวละครลอยเด่นคมชัดจากฉากหลังทั้งกลางวันและกลางคืน
- **Contact Shadows & Capsule Shadows ใต้เท้า:**
  - เปิด Contact Shadow + Capsule Indirect Shadow ให้รองเท้าตัวละคร ผู้เล่นอื่น NPC และมอนสเตอร์ติดพื้นแน่น มีเงาใต้เท้าชัดเจนแม้ในที่ร่ม (แก้ฟีลตัวละครลอยเด็ดขาด)
- **คงสัดส่วน 1:1 และ Rig เดิม:** `SKM_RanPlayer_Master` (`0.54x`), `SKM_RanPlayer_Female` (`0.52x`), `BaseZ=-52.0f`, และจุดจับอาวุธทั้ง 7 สาย (`FRanCharacterAppearance::GetWeaponGripSpec`)

### เสาหลักที่ 5 — วงเวทเรืองแสงบนพื้น, ออร่า Multi-Layer (`+7/+9/+11/+15 Solar`) และ Blender Asset Pipeline
- **Glowing Ground Magic Circle + 3D Rising Sparks:**
  - อัปเกรดวงใต้เท้าตัวละคร/เป้าเล็ง/ออร่าเกรดสูงให้เป็น **Emissive Rune Decal / Ground Mesh** คมชัด หมุนนุ่มนวล + **อนุภาค 3D Niagara** ลอยหมุนวนขึ้นรอบตัว (สีทอง/สีธาตุตามสายอาชีพและเกรดอาวุธ)
- **Multi-Layer Weapon Auras (แทน Shell ทึบชั้นเดียว):**
  - ผสม **Fresnel Rim Energy** (เรืองขอบคมชัด เห็นลวดลายอาวุธไม่โดนกลบ) + **Scrolling Energy Noise/Runes** บนผิวอาวุธ + **Niagara Rising Embers / Energy Ribbons** ที่ไหลตามการแกว่งของอาวุธ
  - แยกบุคลิกแต่ละเกรดให้ดูหรูหรา: `+7` ฟ้าครามใส, `+9` ทองอำพันคมอบอุ่น (ไม่ฟุ้งขาว), `+11` แดงเพลิง/ม่วงพลังงาน, `+15 Solar` ทองสุริยะพร้อมเปลวโคโรนา 3D และวงเวทเรืองแสงใต้เท้า
- **Blender MCP + Blender Python Pipeline (ใช้ได้ทันทีเมื่อจำเป็น ครอบคลุมทั้งสภาพแวดล้อม อาวุธ ตัวละคร และบอส):**
  - สามารถเปิดใช้ **Blender MCP** (Interactive Modeling / Silhouette Check / Material Lookdev / Multi-Angle Render Preview) ร่วมกับ **Blender Python CLI** (`Tools/Blender/`, เก็บไฟล์ต้นฉบับ `.blend` ใน `ArtSource/`) ได้ทันทีเมื่อต้องการคุณภาพงานปั้น 3D, UV, Bake PBR (`2K–4K`, DirectX `Normal -Y`, `ORM`), สร้าง LOD หลายระดับ, Rig/Retarget หรือ Export FBX/GLB เข้า UE5.8 อย่างทำซ้ำได้
  - ประยุกต์ใช้ได้ตั้งแต่การสร้างกอหญ้า 3D/ดอกไม้/ต้นไม้/พร็อพเมืองใน Phase 1–2 ไปจนถึงการยกระดับ **อาวุธ Hero ทั้ง 7 สาย, เครื่องแต่งกาย, แท่นยืน 3D CharSelect และบอสหลัก** ใน Phase 3 โดยคงสัดส่วน UE5 (`1 unit = 1 cm`, `+X` Forward, `+Z` Up) และสัดส่วน RAN Client (`0.54x`/`0.52x`, `BaseZ=-52.0f`) อย่างแม่นยำ
  - เฉพาะกรณีที่ตรวจเช็กแล้วไม่พบทั้ง Blender MCP และ Blender CLI บนเครื่องจริงเท่านั้น จึงให้ fallback ใช้ UE5 Modeling Tools + Auto-PBR/Shader Remaster แล้วบันทึกไว้ในรายงาน
- **งบประมาณคุณภาพ Hero Asset (`LOD0` สูงสุดสำหรับการมองใกล้):**

| ประเภท Asset | งบโพลีกอน `LOD0` | ความละเอียด Texture |
|---|---|---|
| มอนสเตอร์ขนาดเล็ก/ทั่วไป | `10,000 – 25,000` | `1K – 2K` |
| ตัวละครผู้เล่น (ชุด/เกราะโมดูลาร์) | `25,000 – 50,000` | `2K` |
| อาวุธ Hero ทั้ง 7 สาย | `15,000 – 35,000` | `2K` |
| บอสหลัก / World Boss (`s_gum_boss01` ฯลฯ) | `60,000 – 120,000` | `2K – 4K` |
| หญ้า 3D (Instanced) / พร็อพหลัก | `150 – 800` / `3,000 – 12,000` | Shared `1K – 2K` Atlas |

### เสาหลักที่ 6 — Next-Gen Combat VFX (`NS_Ran_*`), Dynamic Light Bounce & Hit Feel
- **ยกระดับ `NS_Ran_*` ทั้ง 10 ระบบ (`RanVfxAudioManager`):** เพิ่ม Layer แสง ควัน สะเก็ดไฟ คลื่นพลังงาน ให้ `Fire`, `Ice`, `Lightning`, `Poison`, `Buff`, `Heal`, `Laser`, `Bullet`, `SwordWave`, `HitSpark`
- **Skill Dynamic Light Bounce:** ให้สกิลใหญ่ปล่อยแสงไดนามิกส่องกระทบพื้นถนนเปียก กำแพง และตัวละครรอบข้าง (จำกัดจำนวนแสงพร้อมกันเพื่อคุม 60 FPS)
- **Weapon Trail Ribbons + Pooled Ground Impact Decals:** แถบแสงตามคมดาบ/เคียว/หมัดเวลาฟันโจมตี + รอยไหม้/น้ำแข็ง/กรด/รอยแตกพื้นแบบ Object Pooling จางหายอัตโนมัติ
- **Client-Side Hit Feedback (ไม่กระทบ Packet Juver2010):** Hit Flash สั้นๆ บนตัวมอนสเตอร์ตอนโดนตี + Micro Camera Shake เบาๆ เมื่อติด Critical (`dwDamageFlag 0x0002|0x0004`, ปิดได้ใน `[O]`) + ปรับจูนเสียงปะทะและเสียงบรรยากาศผ่าน `AudioRegistry.tsv`

### เสาหลักที่ 7 — 3D Character Select Showcase, Photo Mode (`F9`) & UI Theme Polish
- **3D Character Select Showcase (`ApplyCharSelectPreview`):**
  - จัดแสง **3-Point Studio Lighting** (Warm Key Light + Cool Rim Light + Subtle Fill)
  - ใส่ **Depth of Field** ละลายฉากหลังเบาๆ ให้ตัวละครเด่นคมกริบ
  - พื้นแท่นยืนสะท้อนเงาตัวละคร (**Lumen Floor Reflection**) + วงเวทเรืองแสงใต้แท่น + ฝุ่นแสงลอยช้าๆ
- **NPC Dialogue Soft DoF:** ใส่ฉากหลังละลายอ่อนๆ เมื่อเปิดหน้าต่างคุยกับ NPC (`OpenNpcDialog`, ปรับเปิด/ปิดได้)
- **Photo Mode / Hide UI (`F9`):** ซ่อน HUD ทั้งหมดชั่วคราว + ปรับมุมซูมและ Depth of Field ได้ เพื่อถ่ายรูปอวดตัวละคร ชุด และออร่า `+15 Solar`
- **สลับธีม UI (`Classic RAN` ↔ `Soft/Modern Translucent`):** เพิ่มตัวเลือกธีม UI ใน `[O]` Settings โดยต่อยอดจากชุด Asset `Content/RanUI/soft/` ที่มีอยู่แล้ว (คง Classic RAN เป็นค่าเริ่มต้น)

### เสาหลักที่ 8 — 60 FPS Performance, Bundled PSO Cache, Scalability & Launcher Parity
- **เป้าหมายเฟรมเรตจริง:** คงความลื่นไหล **60 FPS @ 1080p** ใน Shipping Build และลื่นไหลบนเครื่องสเปกกลาง
- **Bundled PSO Cache (ลดกระตุก Shader Stutter):** หลังเพิ่ม PBR Shader / 3D Grass / Niagara ใหม่ ให้เก็บ Shader/PSO Cache จากการรัน `-RanTestMapSweep` + `-RanTestVfx` ใส่ใน Shipping Build (`r.PSOPrecaching=1`, `r.ShaderPipelineCache.Enabled=1`)
- **Scalability 4 ระดับ (`URanGraphicsOptimizer` + `Config/DefaultScalability.ini`):**
  - **Low (`512MB`):** ปิดหญ้า 3D (`0%`), ปิด Wet Road Reflections / Rain / Volumetric Cloud & Sunlight / Dynamic Skill Lights, ใช้ PBR เบา, Niagara `0.25x`
  - **Medium (`1024MB`):** หญ้า 3D `40%`, PBR Normal/Roughness ปานกลาง, Lumen พื้นฐาน, วงเวทเรืองแสงเปิดใช้งาน
  - **High (`1536MB`):** หญ้า 3D `80%`, Wet Road PBR + Lumen Reflections เต็มรูปแบบ, SkyAtmosphere + VolumetricCloud, Volumetric Sunlight, Character SSS/Rim, อนุภาค 3D เต็มที่
  - **Epic (`2560MB`):** หญ้า 3D `100%`, คุณภาพแสง/เมฆ/เงา/สะท้อน/DoF/Decals/อนุภาคระดับสูงสุด
- **Settings & Launcher Parity:** ผูกสวิตช์ปรับแต่งทั้งหมด (3D Grass, Wet Road PBR, Weather/Rain, Lighting Mood, Volumetric Light, Magic Circle & Sparks, Character Rim/DoF, Combat Shake, UI Theme) เข้ากับ `[O]` Settings, `[/Script/RanNetBridge.RanLauncherSettings]`, `GameUserSettings.ini` และ `UEZEST-Launcher.ps1`

---

## 4. แผนการดำเนินงานแบบแบ่งเฟส (Phase 0 – Phase 6)

ทุกเฟสต้องจบด้วย **คอมไพล์ผ่านจริง + เปิดดูภาพ Screenshot จริง + ไม่มี Regression กับระบบ `v4.0.0`**

### Phase 0 — ตรวจโปรเจกต์, เช็กเครื่องมือ และเก็บ Baseline
1. ตรวจ `git status` และสร้าง Checkpoint / Branch ก่อนแก้ไข
2. ตรวจความพร้อมเครื่องมือจริง (UE5.8 Toolchain, Unreal MCP `ModelContextProtocol`, **Blender MCP + Blender CLI Path** พร้อมทดสอบรันสคริปต์จริง, และ Python AI Upscale/PBR libs) เพื่อให้พร้อมใช้ Blender ทันทีตั้งแต่ Phase 1 เป็นต้นไป
3. รัน `Tools/sync_client_data.py --check` ยืนยันข้อมูล Client (`19/19` TSVs) ปกติ
4. เก็บ **Baseline Screenshots + FPS/FrameTime (`stat unit`, `FRanGraphicsOptimizer::FormatDiagnosticsLog`)** บน `L_RanSchool01` (กลางวัน/กลางคืน), `L_RanMarket`, และหน้า 3D Character Select

### Phase 1 — Vertical Slice Benchmark บน `L_RanSchool01` (Sacred Gate Campus)
ทำให้ **1 แผนที่หลัก (`L_RanSchool01`)** สวยสมบูรณ์ระดับ "Style #3" ก่อนขยายผล:
1. ติดตั้ง `SkyAtmosphere` + `VolumetricCloud` (Cloud Shadows) + 3 โหมดแสง (`Day` / `Golden Hour` / `Night`) + หมอกบรรยากาศ + ACES Filmic Post-Process + โหมดฝนปรอย/หลังฝนตก
2. รัน Auto-PBR (Upscale/Normal/Roughness/Wetness) กับพื้นผิวหลักของ `L_RanSchool01`, อัปเกรด `M_RAN_Opaque` (Micro/Macro Detail + Wet Road Lumen Reflections) และ `M_RanWater_Lumen` (Ripples/Foam/Caustics)
3. สร้างระบบ **3D Grass & Roadside Foliage** (`ISM/HISM` + Wind Sway) + เงาใบไม้ไหว + กลีบดอกไม้/ใบไม้ปลิว + Street Decals + หน้าต่างตึกเรืองแสง/แมลงรอบโคมยามค่ำคืน (`0` หญ้าบนถนน/น้ำ/บันได/ทับ NPC)
4. อัปเกรด **Glowing Ground Magic Circle + 3D Rising Sparks + Volumetric Sunlight**
5. **Visual Gate:** เปิดตรวจภาพจริงจาก 6 มุม (มุมกว้างกลางวัน, Golden Hour, กลางคืน+ถนนเปียก, ซูมใกล้ถนน+หญ้า 3D, ซูมใกล้ตัวละคร, มุมฝนตก) + วัด FPS จริง — แก้ไขจนผ่านมาตรฐานก่อนเข้า Phase 2

### Phase 2 — ขยายสู่ `L_RanMarket` และครบ 74/74 แผนที่
1. ปรับจูน `L_RanMarket` (Wet Stone Plaza + หน้าต่าง/ไฟร้านค้าสะท้อนพื้นเปียกยามค่ำคืน + Street Decals โดยลานค้าปลอดหญ้าและไม่บังแผงลอย/NPC)
2. ขยาย Auto-PBR Material, Sky/Fog, น้ำ และกฎวางหญ้า 3D ไปยังแผนที่ Outdoor/Field อื่นๆ ใน `MapRegistry.tsv`
3. รัน `-RanTestMapSweep` / `-RanTestMapSweepAll` ยืนยัน **74/74 แผนที่** (`FallbackCount == 0`), `IndoorGrassViolations == 0` และ `IndoorPoleViolations == 0`

### Phase 3 — Character Beauty, 3D CharSelect Showcase & Hero Asset Benchmark
1. อัปเกรด `M_RanChar_Skel` / `M_RanChar_Skel_Masked` ด้วย Face SSS, Eye Catchlight, Anisotropic Hair Specular, PBR Fabric/Leather/Metal Separation, Soft Rim Light และ Contact/Capsule Shadows (เช็ก `-RanTestCloseUp -RanTestArmor` ทั้งชายและหญิง)
2. อัปเกรดหน้า **3D Character Select Showcase** (3-Point Lighting, Soft DoF, Lumen Floor Reflection, วงเวทใต้แท่น, ฝุ่นแสง) + **Photo Mode (`F9`)** + Soft DoF ตอนคุย NPC
3. อัปเกรด **Multi-Layer Weapon Auras (`+7/+9/+11/+15 Solar`)** และใช้ **Blender (MCP / Python CLI)** ทำ Benchmark **1 อาวุธ Hero + 1 บอสหลัก** (ปั้น/Remaster เมช + Bake PBR `2K–4K` + LOD + Rig/Grip + Render Preview) แล้วนำเข้าตรวจภาพ Close-Up จริงใน UE5 ก่อนขยายสู่อาวุธครบ 7 สายและบอสกลุ่มถัดไป

### Phase 4 — Next-Gen Combat VFX (`NS_Ran_*`), Weapon Trails, Dynamic Skill Lights & Hit Feel
1. ยกระดับ `NS_Ran_*` ทั้ง 10 ระบบ + **Weapon Trail Ribbons** + **Dynamic Skill Light Bounce** (จำกัดจำนวนแสงคุม FPS) + **Pooled Ground Impact Decals**
2. เพิ่ม Hit Flash + Micro Camera Shake (เปิด/ปิดได้) + ปรับจูนเสียงบรรยากาศ/ฝน/ปะทะผ่าน `AudioRegistry.tsv`
3. รัน `-RanTestVfx` ยืนยัน `NiagaraLoaded=10/10`, `UserParamOverrideOK=1` และไม่มี Hitch/Memory Leak

### Phase 5 — Settings `[O]`, UI Theme Toggle, Launcher Parity & Performance / PSO Optimization
1. เพิ่มสวิตช์ปรับแต่งงานภาพทั้งหมด + ตัวเลือกธีม UI (`Classic` ↔ `Soft/Modern`) ใน `[O]` Settings และซิงค์กับ `UEZEST-Launcher.ps1` / `GameUserSettings.ini`
2. ปรับจูน `URanGraphicsOptimizer` และ `DefaultScalability.ini` ครบทั้ง `Low / Medium / High / Epic`
3. ทำ Performance Profiling จริงใน Shipping Build (วัด FPS, Game/Draw/GPU ms, VRAM, Draw Calls) และเก็บ **Bundled PSO Cache** จาก `-RanTestMapSweep` + `-RanTestVfx` เพื่อลด Shader Stutter

### Phase 6 — Automated Visual QA, 2-Account Live QA & Release Packaging (`Gate 1` & `Gate 2`)
1. คอมไพล์และแพ็กเกจ **`UEZEST Win64 Shipping`**
2. รันการทดสอบอัตโนมัติจริงครบชุด (และเพิ่ม Flag `-RanTestStyle3` สำหรับถ่ายชุดภาพ Before/After อัตโนมัติ):
   - `-RanTestCharSelect` (ตรวจ 3D Showcase)
   - `-RanAutoTest` + `-RanTestCharIdx=0|1`
   - `-RanTestCloseUp -RanTestArmor -RanTestWeapon=<0..6> -RanTestGrade=<0|7|9|11|15>`
   - `-RanTestMarket`, `-RanNight` / `-RanNightMode`, Golden Hour & Rain
   - `-RanTestVfx`, `-RanTestNpcTalk`
   - `-RanTestMapSweep` (74/74 แผนที่ + `0` Indoor Violations)
   - `-RanTestPanels` (`core1|core2|shop|menu`), `-RanTestQuickbar`
   - `-RanTestStep10` 2-Account Live QA (`jv111` + `jv222`, เว้นระยะ ~65 วิระหว่างล็อกอิน)
3. **เปิดตรวจภาพ Screenshot จริงทุกฉากด้วยตาเปล่า** (เช็ก Z-fighting, หญ้าลอย/ทะลุ, เงาแตก, Bloom ขาวเกิน, ผม Checkerboard, UI บัง, หน้าตัวละครมืด) แล้ววนแก้จนผ่านทุกจุด
4. อัปเดต `HANDOFF.md`, `README.md`, `version.json`, รัน `Tools/generate_patch_manifest.py` และแพ็กเกจ Release เวอร์ชันใหม่ (`v4.1.0`+)

---

## 5. รายการส่งมอบที่ต้องครบเมื่อจบงาน (Deliverables Checklist)

- [ ] โปรเจกต์ `UEZEST` คอมไพล์ผ่านทั้ง Editor และ `Win64 Shipping` โดยไม่ทำระบบเดิม `v4.0.0` พัง
- [ ] `SkyAtmosphere` + `VolumetricCloud` (Cloud Shadows) + 3 โหมดแสง (`Day` / `Golden Hour` / `Night`) + โหมดฝนปรอย/หลังฝนตก ทำงานสมบูรณ์
- [ ] AI Upscale / Auto-PBR + `M_RAN_Opaque` (Micro/Macro Detail + Wet Road Lumen Reflections) + `M_RanWater_Lumen` (Ripples/Foam/Caustics)
- [ ] 3D Grass & Foliage หลายชั้น + กลีบดอกไม้/ใบไม้ปลิว + Street Decals + หน้าต่างเรืองแสง/แมลงรอบโคมยามค่ำคืน (`IndoorGrassViolations == 0`)
- [ ] Character Beauty (Face SSS, Eye Catchlight, Anisotropic Hair Specular, PBR Separation, Soft Rim Light, Contact/Capsule Shadows)
- [ ] 3D Character Select Showcase (3-Point Lighting, Soft DoF, Lumen Floor Reflection) + Photo Mode (`F9`) + ตัวเลือกธีม UI (`Classic` ↔ `Soft/Modern`)
- [ ] Glowing Ground Magic Circle + 3D Rising Sparks + Multi-Layer Weapon Auras (`+7/+9/+11/+15 Solar`) + `NS_Ran_*` / Weapon Trails / Dynamic Skill Lights / Ground Decals
- [ ] เก็บไฟล์ต้นฉบับ Blender (`ArtSource/*.blend`), สคริปต์สร้าง/Bake อัตโนมัติ (`Tools/Blender/*.py`) และ Asset ที่นำเข้า UE5 เรียบร้อยทุกชิ้นที่สร้าง/ปรับปรุงด้วย Blender
- [ ] รายงานเปรียบเทียบภาพ **Before vs After** จาก Screenshot จริง + ผลวัด **60 FPS / Frame Time / Memory** ครบทั้ง `Low / Medium / High / Epic` + Bundled PSO Cache
- [ ] อัปเดต `HANDOFF.md`, `version.json`, `Release/patch_manifest.json` และสร้าง Release Archive เรียบร้อย
