# Atak OS A2

Atak OS A2 is a hobby operating system for `x86` and `x86_64`.
Its kernel is Atak. The separate [Atak OS 2](https://github.com/Siyamimertcode/Atak-OS-Linux) uses Linux.
It boots from BIOS or experimental x86_64 UEFI and has its own bootloader, scheduler, filesystem, GUI, and basic network stack.

## Atak OS A2 · UEFI Preview 4

[Kurulum paketini indir](https://github.com/Siyamimertcode/Atak-OS/releases/download/a2-uefi-preview.4/Atak-OS-A2-UEFI.zip) · [Kurulum ve uyumluluk](KURULUM.md) · [Sürüm dosyaları ve SHA-256](https://github.com/Siyamimertcode/Atak-OS/releases/tag/a2-uefi-preview.4)

Windows x64 üzerinde Python 3.11+ ve QEMU x64 ile ZIP'i çıkarıp **Atak-Windows.cmd** dosyasını açın.
Sol üstteki **Atak OS A2** menüsünden uygulamalara, ayarlara, sistem izleyicisine ve güç seçeneklerine erişebilirsiniz.
Yön tuşları ve Enter ile seçim yapabilir, Esc ile iptal edebilirsiniz. Masaüstü simgeleri imlecin altında vurgulanır.

![Atak OS sistem menüsü](Atak%20OS%20A2%20Screenshot/23-Sistem-Menusu.png)

[Masaüstü simgelerinin üzerine gelindiğinde görünen vurgu](Atak%20OS%20A2%20Screenshot/24-Simge-Vurgusu.png)

## Live USB ve UEFI kurulumu

[Kurulum kılavuzu](KURULUM.md) · [GitHub indirmeleri](https://github.com/Siyamimertcode/Atak-OS/releases)

UEFI önizlemesini önce sanal makinede deneyin. `make uefi` GPT disk imajını,
`make test-uefi` ayrıca VDI dosyasını üretir. UEFI açılışında Enter masaüstünü
başlatır. I tuşu önceden hazırlanmış ayrı bir ATAKDEST bölümüne önyükleme
dosyalarını kurar. **Varsayılan oturum dosyaları RAM'dedir.** QEMU üzerinde
`bash tools/run-uefi.sh --persistent` komutuyla başlatıp N tuşuna basarak
ayrı bir AtakFS v1 sanal NVMe diski kullanabilirsiniz.
Preview 3, bu diskte dizin günlüğünü ve kesintiden sonra kurtarmayı destekler.
Sanal makine kapalıyken `python3 tools/atakfs.py tools/AtakFS.img --check`
ile kaynak dizininden başlatılan oturumun diskini salt okunur inceleyebilirsiniz.
Fiziksel laptop uyumluluğu doğrulanmadı. Aşağıdaki BIOS imajları sanal makine
içindir ve ilk ATA diskine yazabilir.

![Atak OS A2 masaüstü](Atak%20OS%20A2%20Screenshot/01-Masaustu.png)

[Atak OS A2 ekran görüntüleri](Atak%20OS%20A2%20Screenshot/) · [Önceki sürüm](Atak%202.0%20Screenshot/)

## Eski BIOS sürümünü Windows üzerinde başlatma

[Atak OS A2.cmd](Atak%20OS%20A2.cmd) dosyasını çift tıklayın. Windows tarafında Python 3,
Tk ve Pillow, WSL tarafında Ubuntu ve aşağıdaki derleme araçları gerekir.
Başlatıcı x86_64 sistemini QEMU NAT ve RTL8139 ile çalıştırır. Gelen bağlantı
yönlendirmesi yoktur. Ana pencerenin adı **Atak OS A2 | Masaüstü**.

Windows masaüstüne Atak logolu bir kısayol eklemek için depoda PowerShell ile
`./tools/install-shortcut.ps1` çalıştırın. Kısayol bu klasördeki görüntüleyiciyi
açar. Pencere zaten açıksa aynı oturumu öne getirir.

İlk açılışta derlenmiş imajdan bağımsız bir `atak-a2-release-user.img` diski oluşturulur.
Sonraki açılışlar aynı diski kullanır. Yeni derleme bu diski güncellemez.
Yeni sürümü denemek için sanal makineyi kapattıktan sonra kullanıcı diskini
başka bir adla yedekleyin. Eski dosyalar yeni diske otomatik aktarılmaz.
Görüntüleyici günlüğü `obj/viewer-a2.log`, çekirdek günlüğü `obj/atak-a2-release-live.log` içindedir.

| Tuş | İşlev |
| --- | --- |
| F9 | Windows görüntüleyicisinde oturumu kilitle. İlk kullanımda geçici PIN veya parola seçilir |
| F10 | Konuk ekranının sessiz WebP kaydını başlat veya durdur. En fazla 15 saniye |
| F12 | Kaydın dışında, konuk ekranını özgün çözünürlükte PNG olarak al |
| Ctrl+J | Yerel Asistan ve araçlar. Tab ile araç değiştir, Esc ile çık |
| Ctrl+Sol / Sağ | Üç sanal masaüstü arasında geç |
| F11 | Görüntüleyicide tam ekranı açar veya kapatır |
| Ctrl+Boşluk | Uygulama arama. Ok tuşları ve Enter ile seçim |
| Ctrl+L | Atak Search ve adres alanı |
| Ctrl+T | Terminal. Komut listesi için `help` |
| Ctrl+E | Dosyalar. F2 ad değiştirir, Enter açar, Backspace üst klasöre gider |
| Ctrl+N | Atak Not. Ctrl+S açık belgeyi kaydeder |
| Sol ve sağ ok | Takvimde ay değiştirir. Home bugüne döner |
| Page Up ve Page Down | Atak Search ve Dosyalar içinde sayfa değiştirir |

Sağ üstteki simgeler Denetim Merkezi'ni açar. Masaüstü satırı yüzen Dock ve
klasik alt çubuk arasında geçiş yapar. Klasik düzende ağ simgesini kullanın.
Ayarlar’da QEMU standart VGA ile 1024×768, 1280×1024, 1600×900 veya 1920×1080 seçilebilir. 15 saniye içinde onaylanmayan mod geri alınır. Ekran tercihleri /system/display.cfg içinde saklanır. Sistem İzleyici'de
Enter ile sanal makinenin DNS bağlantısını sınayabilirsiniz. Saat varsayılan
olarak İstanbul saatini kullanır. Atak Not 1023 bayta kadar metin düzenler.
Hesap Makinesi tam sayılarla çalışır, % kalan işlemini yapar.

### Masaüstü ve araçlar

Koyu görünüm varsayılandır. Ayarlar'daki Görünüm bölümünden pencere hareketleri ve sağ üstteki Sistem kartı yönetilir. CPU, sanal işlemcinin son 100 zamanlayıcı kesmesinde bekleme dışında geçirdiği örneklerin oranıdır. RAM, çekirdeğin kullandığı sayfa çerçevelerinin oranıdır. Karta tıklamak Sistem İzleyici'yi açar.

Bilgisayarım simgesine çift tıkladığınızda kök dizin, Dosyalar simgesine çift tıkladığınızda masaüstü klasörü açılır. Masaüstündeki altı kısayol birbirinin üzerine sürüklenerek sıralanabilir. Dosyalar, Atak Not ve Atak Search pencerelerinde sağ alt köşeden boyutlandırma, başlık çubuğundan büyütme ve yeterli genişlikte kenara sürükleyerek ekranı bölme desteklenir. Her uygulamanın tek örneği vardır. Başka masaüstünde açıldığında oraya taşınır.

Dosyalar'dan silme öğeyi Çöp Sepeti'ne taşır. Sepetteki öğeyi seçip Geri yükle'yi kullanın. Hedefte aynı isim varsa önce adını değiştirin. Sepet içinden silme kalıcıdır. Terminal silme işlemleri sepeti kullanmaz. Dosya sistemi 64 dizin girdisiyle sınırlıdır. Diskin dizin alanı boşsa ilk açılışta hazırlanır. Geçersiz dizin verilerinde açılış durur.

Ctrl+J ile açılan Asistan önceden tanımlı komutları yerel olarak işler. Örneğin “RAM kullanımı”, “koyu tema” ve “indirilenleri aç”. “ara İstanbul” web araması yapar. Tasks yedi görevi saklar. Clock kronometre ve üç zamanlayıcı sunar. Paint tek bir 150×80 çizimi, Code ise 1200 bayta kadar tek C belgesini düzenler. Ctrl+S ile kaydedin. Code derleme yapmaz.

F9 kilidi yalnızca açık Windows görüntüleyicisini kapsar. Kullanıcı hesabı oluşturmaz, diski şifrelemez ve program kapanınca sıfırlanır. F10 ve F12 dosyaları Windows'ta proje içindeki `Captures` klasörüne kaydedilir. Kayıt en fazla 800×600, saniyede yaklaşık beş karedir.

### Atak Search

Kaynak dizininden yerel Windows UEFI önizlemesi için `tools/launch_windows.pyw` bu bilgisayardaki
`obj/win` altında QEMU, OVMF ve `make uefi` ile üretilen imajı kullanır.
Bu dosyalar Git deposunda yer almaz. `make clean` yerel çalışma ortamını da kaldırır.
Bu başlatıcı RTL8139 ile QEMU NAT açar. Web isteklerini ayrı bir COM2 kanalıyla
Windows'taki Python yardımcısına iletir. HTTPS doğrulamasını yardımcı yapar.
Aramalar Türkçe Vikipedi'ye gönderilebilir. `atak://help` çevrimdışı çalışır.
Ctrl+1–4 sekme seçer, Ctrl+W geçerli sekmeyi temizler ve ilk sekmeye döner.
Atak Not'ta Ctrl+P, açık metni kaydetmeden Atak Search'te önizler.
`atak://note` ve `atak://help` ağ bağlantısı olmadan açılır. Metni düzenledikten
sonra Ctrl+P ile tekrar açabilir veya önizleme sekmesinde Ctrl+R ile yenileyebilirsiniz.
Önizleme başlık, paragraf, satır sonu, liste öğesi, alıntı ve tam HTTP(S) adresli
bağlantıları destekler. Örnek olarak `<h1>Merhaba</h1><p>Atak Not</p>` yazın.
Metin web yardımcısına gönderilmez. Dış bağlantılar ancak kullanıcı açtığında
yardımcıya iletilir. CSS, betikler ve görseller işlenmez.
Sağ üstte kırmızı kapatır, sarı küçültür, yeşil büyütür veya önceki boyuta döner.
Sabit boyutlu uygulamalarda büyütme pasiftir.

Üç normal sekme ve bir gizli sekme bulunur. Bir istek tamamlandığında Ctrl+Tab ile geçiş yapılabilir. Ctrl+D favoriyi ekler veya kaldırır. Ctrl+R adresi yeniden yükler. Ctrl+S görüntülenen metni /home/user/Downloads içine kaydeder. Son 12 adres ve 12 favori diskte tutulur. Ana sayfada her listenin son beş kaydı gösterilir. Gizli sekme geçmişe yazmaz ve uygulama kapanırken temizlenir. Gizli sekmede kaydedilen dosyalar diskte kalır. Ağ istekleri bağlantı sağlayıcısından gizlenmez.


Bir adres veya arama sözcüğü yazıp Enter'a basın. Atak Search yerel dizin
ve oturum geçmişindeki eşleşmeleri sıralar ve Türkçe Vikipedi'den öneriler
getirir. Aramalar bu servise gönderilir. Tab bağlantıları seçer, Enter açar,
Esc geri döner. Ana düğmesi son ziyaretleri gösterir.

Uygulama ve çizim çekirdekte çalışır. Eski BIOS başlatıcısının WSL içinde
açtığı `tools/bridge.py` yardımcısı COM2 üzerinden klavye, fare ve sayfa
verilerini iletir. `tools/pusula.py` herkese açık IPv4 adreslerinde HTTP ve
HTTPS üzerinden yalnızca GET kullanır. HTTPS sertifikası ana sistemde
doğrulanır. Yerel adresler ve özel portlar kapalıdır. İlk 1 MiB içerikten
en fazla 64 metin satırı ve 24 bağlantı gösterilir. JavaScript, form,
medya ve oturum açma desteği yoktur. Doğrudan QEMU hedefleri Atak Search
yardımcısını başlatmaz. Terminalin ağ komutları çekirdeğin ayrı ağ yığınını
kullanır.

## Requirements

- `gcc` with 32-bit output support
- `ld`
- `nasm`
- `objcopy`
- Python 3, ImageMagick 6 or 7, and DejaVu Sans / Sans Mono (Ubuntu packages `python3 imagemagick fonts-dejavu-core`) for the embedded UI
- `qemu-system-i386`
- `qemu-system-x86_64`

## Build

`tools/build_ui.py` generates the logo sizes and Turkish text masks during
the build. The glyphs use DejaVu Sans and DejaVu Sans Mono
([font license](assets/DejaVu-LICENSE.txt)).

Default i386 build with exported compatibility artifacts:

```bash
make all
```

Architecture-specific builds:

```bash
make all-i386
make all-x86_64
```

Only build packaged user programs:

```bash
make user-programs
make user-programs-x86_64
```

Clean generated files:

```bash
make clean
```

## Run

To check the taskbar, menu hit targets and desktop cell bounds on the host
after building, run the layout tests from the project root.

```bash
gcc -Wall -Wextra -Werror -ffunction-sections -fdata-sections -Wl,--gc-sections $(find kernel -type d | sed 's/^/-I/') tests/desktop_layout.c kernel/apps/desktop.c -o obj/layout-test
./obj/layout-test
PYTHONPATH=tools python3 -m unittest discover -s tests -v
PYTHONPATH=tools python3 tests/display_qemu.py
PYTHONPATH=tools python3 tests/desktop_qemu.py
```

Launch a virtual machine with one of the following targets.

```bash
make run-i386
make run-net-i386
make run-x86_64
make run-x86_64-gui
make run-x86_64-net
```

`make run-net` is an alias for `make run-x86_64-net`.

### Windows with Ubuntu and WSLg

Run this from PowerShell in the project directory with the build tools and
QEMU installed inside Ubuntu.

```powershell
wsl.exe -d Ubuntu -- make run-x86_64-net
```

This opens the x86_64 desktop with an RTL8139 adapter and QEMU user-mode
networking. Click the terminal icon in the Dock and type `net`
to inspect the DHCP lease. The serial log prints `[smoke] suite ok` after
the boot tests pass. The live HTTPS test requires access to `www.python.com`
and a matching public key pin.

Close QEMU before rebuilding. Rebuilding the disk image recreates its
filesystem, so keep a backup of any guest files you want to preserve.

## Output

Main build artifacts are written under:

- `obj/i386/atak-a2.img`
- `obj/x86_64/atak-a2-x86_64.img`

The default `make all` target also exports:

- `kernel.bin`
- `boot/boot.bin`
- `boot/stage2.bin`
- `atak-a2.img`

## Userspace

- `i386` kernel builds and runs `ELF32` userspace
- `x86_64` kernel builds and runs `ELF64` userspace
