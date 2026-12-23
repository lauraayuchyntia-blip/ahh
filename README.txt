HamsterBall Android (static recompile) - cara pakai
1. Buat repo GitHub PRIVATE baru, upload ISI folder ini (semua file, termasuk folder hb_pack/ dan .github/).
   hb_pack/ berisi kode game hasil recompile + data game punyamu sendiri -> jangan dibuat public.
2. Tab Actions -> workflow "build-apk" jalan otomatis (bisa 30-60 menit, kompilasi 18 MB kode C).
3. Download artifact HamsterBall-apk -> install APK.
Kontrol: sentuh+geser = gerakin mouse (menu: tap langsung klik), tap 2 jari atau tombol Back = ESC (pause).
Kalau build musik (libopenmpt) gagal, workflow otomatis build ulang tanpa musik (SFX tetap ada).
