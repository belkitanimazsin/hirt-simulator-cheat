# DOSTOYEVSKI — Hırt Simulator Mod Menu (ARM64 IL2CPP)

**Hedef:** `com.fetaone.hirtsimulator` (Unity 6000.5.0f1, IL2CPP `arm64-v8a`, Metadata v106)  
**Yöntem:** `libmain.so` `DT_NEEDED` enjeksiyonu + gömülü DEX (`InMemoryDexClassLoader`) + canlı `libil2cpp.so` bellek yaması / ARM64 trampoline hook'ları. Root gerektirmez.

---

## Dosya Yapısı

- `modmenu/ModMenu.java` — Yüzen **`D`** butonu, 4 sekmeli Android arayüzü (`Hileler`, `Silah/Aim`, `Teleport`, `Ayarlar`), FOV çemberi ve `DOSTOYEVSKI | Kimse yenilmez değildir.` watermark katmanı.
- `modmenu/modmenu.cpp` — `libmmod.so` C++ kaynağı. `libil2cpp.so` yüklendiğinde:
  - `PlayerController.Update` ve `Silah.Hedef` fonksiyonlarını 16-byte ARM64 trampoline ile hook'lar.
  - `menu_dex.h` içindeki DEX'i `InMemoryDexClassLoader` ile yükleyip JNI native metodlarını (`setCheat`, `doAction`, `setAirbrakeSpeed`, `setTpDistance`, `setFov`) bağlar.
- `modmenu/menu_dex.h` — `ModMenu.java` derlenip `d8` ile üretilmiş `classes.dex` C++ byte dizisi.
- `patch_and_build.py` — `libil2cpp.so` anti-tamper yamalarını (`Guvenlik`, `Butunluk`, `SaveData.DefterDenetle`, `TestMenu.get_Etkin`) uygular, `libmain.so` içine `libmmod.so` ekler, split APK'ları paketler, `zipalign` + `apksigner` ile imzalar.

---

## Özellikler

### Hileler
- **Sınırsız Para (9.9M)** (`SaveData.Coz`)
- **Bedava Alışveriş** (`GameState.TrySpend`)
- **Ölümsüzlük (God)** (`GameState.Damage`)
- **Açlık / Susuzluk Yok** (`GameState.Needs`)
- **Polis / Aranma Yok** (`Aranma.get_Yildiz` & `Aranma.Suc`)
- **2x Hareket Hızı** (`GameState.get_HareketCarpani`)
- **Düşmeme (No Ragdoll)** (`PlayerController.Tumble`)
- **NPC Bloklayamaz** (`YayaDovus.Bloklar`)
- **Airbrake (Uçma)** (kamera yönünde yerçekimsiz & çarpışmasız uçuş, hız ayarlı)

### Silah / Aim
- **Silah Ver (9mm + 99 Şarjör)** (`Silah.DokuzlukVer` + `Silah.SarjorTamamla`)
- **Aimbot + Wallshot (FOV)** (`Silah.Hedef` hook'u ile FOV içindeki en yakın canlı hedefi duvar arkası dahil vurma)
- **FOV'daki Herkesi Bum!** (FOV içindeki tüm canlı `YayaDovus` NPC'lerine `MotorCarpti(999)` uygular)
- **Sınırsız Mermi (Inf Ammo)** (`Silah.AtesEt` mermi azaltma `nop`)
- **Sekmesiz Silah (No Recoil)** (`Silah.SekmeEkle`)
- **Rapid Fire** (`Tur.atesAralik = 0.03f`)
- **Anti-Aim (Kamera Sabit)** (`Silah.get_HirtAnimator()` transform rotasyonu; `Camera.main` etkilenmez)
- **FOV Çemberi Göster** (`5°–90°` ayarlı ekran ortası çember)

### Teleport & İlerleme
- **İleri Işınlan** / **+15m Yukarı Işınlan** (`TestMenu.Koy`)
- **Konum Kaydet** / **Kaydedilen Konuma Dön**
- **Alıcıya Işınlan** (`TestMenu.AliciyaGit`)
- **Motoru Getir** (`TestMenu.MotoruGetir`)
- **+1000 Saygınlık (Rep)** (`GameState.AddReputation`)
- **+6 Saat İleri** (`GameState.SkipHours`)
- **Geliştirici Menüsü (`TestMenu`)** (`TestMenu.Open`)

---

## Gereksinimler

- Python 3
- Android Studio JDK (`javac`, `keytool`)
- Android SDK `build-tools/36.0.0` (`d8`, `zipalign`, `apksigner`) ve `platforms/android-37.0/android.jar`
- Android NDK `22.0.7026061` (`aarch64-linux-android24-clang++`)
- `adb` (USB hata ayıklama açık cihaz)

---

## Derleme ve Kurulum (PowerShell)

1. **`ModMenu.java` -> `menu_dex.h`:**
   ```powershell
   javac --release 8 -cp "$env:LOCALAPPDATA\Android\Sdk\platforms\android-37.0\android.jar" -d modmenu\classes modmenu\ModMenu.java
   d8 --min-api 26 --output modmenu (Get-ChildItem modmenu\classes -Recurse -Filter *.class).FullName
   ```
   Ardından `modmenu\classes.dex` dosyasını `modmenu\menu_dex.h` içine `MENU_DEX[]` olarak yazın.

2. **`modmenu.cpp` -> `libmmod.so`:**
   ```powershell
   & "$env:LOCALAPPDATA\Android\Sdk\ndk\22.0.7026061\toolchains\llvm\prebuilt\windows-x86_64\bin\aarch64-linux-android24-clang++.cmd" `
     -std=c++17 -O2 -shared -fPIC -static-libstdc++ modmenu\modmenu.cpp -o modmenu\libmmod.so -llog -ldl
   ```

3. **APK Yamalama & İmzalama (`patch_and_build.py`):**
   `apks/` ve `extracted/` klasörleri hazır olduğunda:
   ```powershell
   python patch_and_build.py
   ```

4. **Cihaza Kurulum (Play Lisans kontrolü için `-i com.android.vending` şart):**
   ```powershell
   adb install-multiple --no-incremental -r -i com.android.vending `
     patched_apks\base.apk `
     patched_apks\split_UnityDataAssetPack.apk `
     patched_apks\split_config.arm64_v8a.apk `
     patched_apks\split_config.xhdpi.apk
   ```
