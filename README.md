# Bongo Cat Mver: Whale Girl Edition

[![Build & Release](https://github.com/Larkshinnn/bongocat-osu/actions/workflows/release.yml/badge.svg)](https://github.com/Larkshinnn/bongocat-osu/actions/workflows/release.yml)
[![Latest release](https://img.shields.io/github/v/release/Larkshinnn/bongocat-osu?label=download)](https://github.com/Larkshinnn/bongocat-osu/releases/latest)

Overlay karakter yang ikut "mengetik" setiap kali kamu menekan keyboard, cocok untuk stream atau
rekaman layar. Ini fork dari [Bongo Cat Mver](https://github.com/MMmmmoko/Bongo-Cat-Mver) tanpa
Live2D, dengan karakter *maid whale girl*, speech bubble yang menampilkan tombol yang ditekan,
karakter yang bisa diganti atau di-import, dan jendela pengaturan sendiri.

## Download & pakai

1. Buka halaman **[Releases](https://github.com/Larkshinnn/bongocat-osu/releases/latest)**.
2. Di bagian *Assets*, download `BongoCatMver-vX.Y.Z-windows-x64.zip`.
3. Extract ke satu folder (jangan dijalankan langsung dari dalam zip).
4. Jalankan `BongoCatMver.exe`.

Tidak perlu install apa pun. Butuh Windows 10/11 64-bit. Kalau Windows SmartScreen muncul, pilih
*More info → Run anyway* (exe-nya tidak ditandatangani).

## Fitur

- **Karakter mengetik.** Setiap tombol yang ditekan memunculkan frame mengetik acak, dan saat tidak
  ada tombol ditekan karakter kembali ke pose diam.
- **Speech bubble tombol.** Satu bubble untuk satu tombol: menekan `A`, `B`, `C` menampilkan
  "A", lalu "B", lalu "C". Tanda `+` hanya muncul untuk tombol yang memang ditahan (`Ctrl + C`,
  `Shift + A`, atau `W + D` kalau `W` ditahan lebih dari 200 ms), jadi mengetik cepat tidak jadi
  "1 + 2". Semua tombol punya nama: `Space`, `Tab`, `Enter`, `Shift`, panah, `F1`, `Num 5`, dan
  seterusnya.
- **Transform karakter.** Flip horizontal/vertikal, rotasi, skala, dan geser, lewat settings
  atau shortcut. Bubble tidak ikut berubah.
- **Ganti/import karakter.** Import karakter sendiri dari PNG, JPG, BMP, atau GIF lewat settings.
- **Jendela settings.** Semua pengaturan berlaku langsung dan otomatis tersimpan ke `config.json`.

## Shortcut

Shortcut tetap jalan walaupun jendela lain yang aktif (misalnya saat kamu sedang di game atau
editor). Semuanya bisa diganti di settings.

| Aksi | Default |
|---|---|
| Buka settings | `Ctrl+Alt+S` (atau klik kanan di jendela karakter) |
| Flip horizontal | `Ctrl+Alt+H` |
| Flip vertikal | `Ctrl+Alt+V` |
| Putar kiri / kanan (15°) | `Ctrl+Alt+,` / `Ctrl+Alt+.` |
| Reset transform | `Ctrl+Alt+0` |
| Muat ulang `config.json` | `Ctrl+R` (saat jendela karakter aktif) |

`BongoCatMver.exe --settings` membuka jendela settings langsung saat program dibuka.

## Pakai di OBS

Latar jendela berwarna hijau (`#00FF00`) dengan alpha 0, jadi bisa dibuat transparan:

- **Game Capture** → *Capture specific window* → pilih `[BongoCatMver.exe]` → centang
  **Allow Transparency**. Cara ini paling rapi.
- Atau **Window Capture** + filter **Color Key** (Green).

Langkah lengkapnya ada di [`BongoCatMver/obs-setup.txt`](BongoCatMver/obs-setup.txt), yang juga ikut
di dalam zip.

## Karakter sendiri

Cara termudah lewat settings (`Ctrl+Alt+S`):

1. Isi **Nama**.
2. **Gambar idle...**: pose saat diam (opsional).
3. **Frame mengetik...**: satu atau beberapa gambar. Kalau GIF, semua frame-nya dipakai.
4. Klik **Import**. Gambar otomatis disejajarkan dan di-crop, lalu karakternya langsung dipakai.

Gambar dengan latar transparan (PNG/GIF) hasilnya paling bagus. Karakter juga bisa ditambahkan
manual sebagai folder:

```
characters/<nama>/idle.png      pose diam
characters/<nama>/type_0.png    frame mengetik (type_0 sampai type_63)
characters/<nama>/type_1.png
```

Pilihan **Klasik (img/keyboard)** memakai susunan gambar lama Bongo Cat Mver dari `img/keyboard`.

## Konfigurasi

Semua pengaturan disimpan di `config.json` (di folder yang sama dengan exe). Biasanya cukup lewat
settings; kalau mau diedit manual, bagian yang ditambahkan fork ini:

| Kunci | Isi |
|---|---|
| `mode` | `2` = keyboard (karakter), `1` = standar (mouse + keyboard, aset `img/standard`) |
| `keyboard.character` | nama folder di `characters/`, atau `""` untuk Klasik |
| `keyboard.bubble` | `enable`, `x`, `y`, `tail_x`, `tail_y`, `font_size`, `timeout_ms`, `max_chars`, `hold_ms` |
| `transform` | `flip_h`, `flip_v`, `rotation` (derajat), `scale` (persen), `offset` [x, y], `rotate_step` |
| `hotkeys` | kombinasi tombol sebagai daftar kode virtual-key, mis. `[17, 18, 72]` = Ctrl+Alt+H; `[]` = mati |
| `decoration.rgb` | warna latar (default hijau untuk OBS) |
| `decoration.window_size` | ukuran jendela |

## Build dari source

Butuh [MSYS2](https://www.msys2.org/) (UCRT64). Program ini memakai **SFML 2**, sedangkan MSYS2
sekarang menyediakan SFML 3, jadi SFML 2 di-build dulu dari source:

```bash
# di terminal "MSYS2 UCRT64"
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,freetype,openal,flac,libvorbis,libogg}
cd BongoCatMver
bash tools/build-sfml2.sh      # sekali saja, hasilnya di third_party/
bash build-mode2.sh            # hasil: build/BongoCatMver.exe + DLL + aset
```

Dari Windows bisa juga menjalankan `BongoCatMver\build-mode2.bat` (MSYS2 di `C:\msys64`). Kalau
MSYS2-mu masih punya paket `mingw-w64-ucrt-x86_64-sfml` versi 2.x, langkah `build-sfml2.sh` boleh
dilewati.

`build/config.json` ditimpa dari `BongoCatMver/config.mode2.json` setiap kali build. Ubah file itu
kalau ingin mengganti pengaturan bawaan rilis.

## Rilis otomatis

Workflow [`.github/workflows/release.yml`](.github/workflows/release.yml) berjalan di GitHub
Actions:

- **Push ke `master`**: build di Windows, lalu membuat release baru `v1.0.<nomor run>` (ditandai
  *Latest*) berisi zip siap pakai dan catatan perubahan otomatis.
- **Pull request**: hanya build. Zip-nya bisa diambil dari tab *Actions* → *Artifacts*.
- **Manual**: tab *Actions* → *Build & Release* → *Run workflow*.
- Commit yang hanya mengubah dokumentasi (`*.md`) tidak membuat release.
- Ganti `VERSION_BASE` di workflow untuk naik versi, misalnya `"1.1"` atau `"2.0"`.

## Struktur repo

```
BongoCatMver/            program utama (C++ / SFML)
  src/, include/         kode
  characters/            character pack (whale ada di sini)
  img/, Resources/       aset mode klasik/standar dan font
  tools/                 script pembuat aset & build SFML 2
  config.mode2.json      config bawaan rilis
BongoCatMverUI/          UI WPF lama dari Bongo Cat Mver (tidak dipakai lagi)
CatUILauncher/           launcher lama (tidak dipakai lagi)
```

## Kredit & lisensi

- [Bongo Cat Mver](https://github.com/MMmmmoko/Bongo-Cat-Mver) oleh MMmmmoko, dasar program ini.
  Lisensi MIT, lihat [`LICENSE`](LICENSE).
- [bongocat-osu](https://github.com/kuroni/bongocat-osu) oleh kuroni, awalnya dibuat oleh
  [HamishDuncanson](https://github.com/HamishDuncanson).
- Karakter whale girl: frame animasi dari
  [rice-loving-whale](https://github.com/touche-s/rice-loving-whale) (MIT), lihat
  `BongoCatMver/characters/whale/CREDITS.txt`.
- Library: [SFML](https://www.sfml-dev.org/) (zlib), [jsoncpp](https://github.com/open-source-parsers/jsoncpp)
  (MIT/public domain), serta FreeType, OpenAL Soft, libFLAC, dan libvorbis yang ikut sebagai DLL di
  dalam rilis.
