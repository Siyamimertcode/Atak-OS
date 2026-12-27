# Atak OS A2 · UEFI önizlemesi

**Önce sanal makinede deneyin.** Varsayılan Live ve kurulu oturumlarda belgeler ve ayarlar RAM'dedir, yeniden başlatınca silinir. QEMU için isteğe bağlı kalıcı AtakFS oturumu aşağıda açıklanmıştır. Kurucu yalnızca önyükleyiciyi, Atak Kernel'i, gömülü programları ve görselleri kopyalar. Sistemi önemli dosyalarınız için kullanmayın.

[GitHub sürümleri](https://github.com/Siyamimertcode/Atak-OS/releases) içinden `Atak-OS-A2-UEFI.zip` dosyasını indirin ve çıkarın. Paketin SHA-256 değerini Windows üzerinde `Get-FileHash .\Atak-OS-A2-UEFI.zip` ile kontrol edebilirsiniz. Bu sürüm için kaynak paketi `Atak-OS-A2-UEFI-source.zip` adını taşır.

## Windows'ta hızlı başlangıç

1. Windows x64 üzerinde Python 3.11 veya üzerini ve QEMU x64'ü kurun. WinGet kullanıyorsanız PowerShell'de `winget install -e --id Python.Python.3.13` ve `winget install -e --id SoftwareFreedomConservancy.QEMU` komutlarını çalıştırabilirsiniz.
2. ZIP'in tamamını yazılabilir yeni bir klasöre çıkarın. Pakette OVMF ve Windows başlatıcısı bulunur. WSL gerekmez. QEMU farklı bir dizindeyse `ATAK_QEMU` ortam değişkenini `qemu-system-x86_64.exe` dosyasının tam yoluna ayarlayın.
3. `Atak-Windows.cmd` dosyasını çift tıklayın. Başlatıcı ilk açılışta 16 MiB boyutlu `AtakFS.img` oluşturur ve UEFI menüsünde N seçeneğini otomatik seçer. Aynı klasördeki bu dosyayı koruyun. Eski sürümden geçerken önce sanal makineyi kapatın ve diskin yedeğini alın.
4. Sol üstteki **Atak OS A2** menüsünden **Bilgisayarı Kapat** veya **Yeniden Başlat** seçin. Esc işlemi iptal eder. Bu komutlar sanal makineye uygulanır. İkinci açılışta kayıtlı dosyaları görmek için aynı başlatıcıyı kullanın.

İsteğe bağlı olarak çıkarılan klasörde PowerShell ile `.\install-shortcut.ps1` çalıştırıp masaüstüne Atak logolu kısayol ekleyebilirsiniz. Klasörü yerinde bırakın. Bu adım diske işletim sistemi kurulumu yapmaz.

Günlükler `session/boot.log` ve `session/launcher.log` içindedir. Kalıcı disk bağlanamazsa RAM oturumu uyarısına dikkat edin. Klasik alt çubukta sistem menüsüne sol alttan erişilir. Uygulama listesi için Ctrl+Space kullanabilirsiniz.

## VirtualBox

1. Yeni bir x86_64 sanal makine oluşturun. Tür olarak Other/Unknown (64-bit) seçin. ISO alanını boş bırakın ve otomatik kurulumu atlayın.
2. EFI'yi etkinleştirin. Sanal makinede Secure Boot kapalı olmalı. 1 sanal işlemci, 512 MiB RAM, en az 16 MiB video belleği ve PS/2 fare kullanın.
3. Mevcut disk olarak `Atak-OS-A2-UEFI.vdi` dosyasını bağlayın. Açılışta Enter'a basın. Kurulum gerekmez.
4. Firmware dosyayı otomatik bulamazsa Boot From File ile `EFI/BOOT/BOOTX64.EFI` seçin.

VDI biçimi QEMU ile sınanır. VirtualBox üzerinde fiziksel giriş ve görüntü uyumluluğu ayrıca doğrulanmalıdır.

## QEMU

Ubuntu 24.04 veya WSLg ile Ubuntu üzerinde `qemu-system-x86` ve `ovmf` paketleri gerekir. Çıkarılan dizinde `bash run-uefi.sh` komutunu çalıştırın. Windows'ta Ubuntu ve WSLg hazırsa `Atak-UEFI.cmd` dosyasını çift tıklayın. Günlükte `[smoke] suite ok` satırını arayın. İzolasyon testi sırasında bir alt sürecin 14 numaralı sayfa hatasıyla kapanması beklenir.

### Fare ve klavye

QEMU penceresinde masaüstü açılınca imleç pencere içindeki konumu izler. Pencereye odaklanmak için boş alana tıklayın. Ctrl+T Terminal'i, Ctrl+E Dosyalar'ı açar. Seri günlükte `[input] VMMouse absolute` görünmelidir. Sanal fare algılanamazsa PS/2 kullanılır. Bu durumda QEMU'nun fareyi yakalaması için pencereye tıklayın. Varsayılan GTK kısayoluyla bırakmak için Ctrl+Alt+G kullanın.

### QEMU ile kalıcı AtakFS v1 oturumu

1. Paketi yazılabilir bir klasöre çıkarın. WSL Ubuntu veya Linux içinde Python 3 gerekir.
2. Windows'ta `Atak-Persistent.cmd` dosyasını açın. Linux'ta `bash run-uefi.sh --persistent` çalıştırın. İlk açılışta ayrı bir 16 MiB `AtakFS.img` oluşturulur. Bu dosyayı sonraki sürümlere geçerken yedekleyin.
3. Altı saniyelik açılış menüsünde **N** tuşuna basın. Her açılışta bu seçimi tekrarlayın. Enter veya zaman aşımı RAM oturumu açar.
4. Seri günlükte `[nvme] AtakFS v1 mounted` satırını doğrulayın. Eksik veya tanınmayan birimlerde oturum geçici RAM diskine döner. Depolama deneysel düzeydedir.

### Kurtarma ve salt okunur denetim

Önce sanal makineyi kapatın. `AtakFS.img` dosyasını ayrı bir konuma yedekleyin. Preview 2 imajlarını dönüştürmeniz gerekmez. Sonra `python3 atakfs.py AtakFS.img --check` çalıştırın. Araç dizin ilişkilerini, yinelenen adları, veri alanlarının sınırlarını, çakışmaları ve varsa işlem günlüğünü kontrol eder. Dosya içeriklerinin doğruluğunu garanti etmez.

`recovery pending: True` geçerli bir dizin güncellemesinin beklediğini gösterir. Diski Preview 3 ile N modunda açın ve seri günlükte `[fs] journal recovered` satırını arayın. Önceki sürümler günlüğü okuyamaz. Bozuk günlük hatası alırsanız orijinal imajı koruyun.

Kalıcı mod, mevcut dosyanın yeni içeriğini ayrı ve bitişik bir alana yazar. Yeterli boş alan yoksa güncelleme başarısız olabilir. Dizin kaydı için 2056–2064 numaralı sektörler kullanılır. Kurtarma, sanal diskin 512 baytlık sektörleri atomik yazdığı ve kalıcı yazma komutlarını uyguladığı varsayımına dayanır. Birden fazla dosyayı kapsayan işlemler tek adımda kurtarılmaz.

NVMe sürücüsü şimdilik QEMU PCI 1b36:0010 denetleyicisini, 512 bayt sektörleri ve 1 numaralı ad alanını destekler. AtakFS v1 en fazla 64 dizin girdisi içerir. Bu sayı sistem dosyalarını da kapsar. Fiziksel NVMe diskleri bu sürümde desteklenmez.

### Dosya aktarımı ve grafik

FAT32 önyükleme bölümünün köküne `ATAKIN.TXT` koyarsanız UEFI yükleyicisi en fazla 16 KiB boyutunda, boş olmayan bu dosyayı masaüstüne aktarır. Mevcut dosyayı korur. Bu işlem firmware'in dosya protokolünü kullanır. Oturum sırasında genel bir FAT32 sürücüsü sunulmaz.

Sanal makine kapalıyken bir dosyayı dışarı almak için örnek komut aşağıdadır. Hedef dosya önceden mevcut olmamalıdır.

```sh
python3 atakfs.py AtakFS.img --extract /home/user/Desktop/readme.txt readme-export.txt
```

QEMU standart VGA ile Bochs PCI MMIO sürücüsü çözünürlük değiştirebilir. Diğer UEFI adaptörlerinde firmware'in GOP görüntü tamponu kullanılır. Bu sürümde çizim CPU üzerinde yapılır. AMD, NVIDIA ve Intel için yerel 3B hızlandırma yoktur.

## Live USB

1. İçeriğini yedeklediğiniz, ayrı ve boş bir FAT32 UEFI USB belleği hazırlayın. Paket içindeki `EFI` klasörünü belleğin köküne kopyalayın. Mevcut bir EFI dizinini değiştirmeyin. Önyükleyici, çekirdek ve başlangıç dosyaları tek EFI dosyasındadır.
2. Tek seferlik açılış menüsünden USB'nin UEFI girdisini seçin. Enter ile başlatın veya 6 saniye bekleyin. Esc firmware'e döner.
3. Yükleyici imzasızdır. Secure Boot zorunluysa sanal makine kullanın. Mevcut bilgisayarınızın güvenlik ayarlarını değiştirmeniz gerekmez.

`Atak-OS-A2-UEFI.img` tam GPT disk imajıdır ve QEMU ile doğrudan kullanılabilir. Fiziksel sistem diskine yazmayın. İmaj yazma işlemi hedef bölüm tablosunun üzerine yazar.

## Ayrı diske önyükleme dosyalarını kurma

Yalnızca deney için ayrılmış ayrı bir disk kullanın. Kurucu bölüm oluşturmaz, biçimlendirme yapmaz ve Windows ile çift açılış yapılandırmaz. Bilgisayarınızın mevcut EFI sistem bölümünü kullanmayın.

1. Hedefte daha önce hazırlanmış, boş, yazılabilir, tercihen en az 100 MiB boyutunda bir FAT32 EFI sistem bölümü (GPT ESP) bulunmalıdır. Birim etiketi tam olarak `ATAKDEST` olmalıdır. Etiket ve yazılabilirlik denetlenir. Bölüm türünü ve doğru fiziksel diski siz kontrol edin.
2. Live USB ile açın. İlk 6 saniye içinde **I** tuşuna basın. Tek bir uygun hedef bağlayın. Aynı etikette birden fazla hedef veya mevcut bir EFI klasörü varsa kurulum reddedilir.
3. Ekrandaki hedef yolunu ve kapasiteyi kontrol edin. **Y** dosyayı oluşturur. Diğer tuşlar iptal eder. Hata oluşursa boş dizinler kalabilir.
4. `Install: Success` mesajından sonra bilgisayarı kapatın, USB'yi çıkarın ve hedef diskten açın. Kurucu NVRAM girdisi eklemez. Gerekirse firmware menüsünden `EFI/BOOT/BOOTX64.EFI` dosyasını seçin.

## Donanım ve sınırlar

- x86_64 UEFI, kullanılabilir düşük bellek bölgeleri, 1 GiB altında 48 MiB kesintisiz alan, GOP RGB/BGR 32 bit 1024×720 ile 1920×1080 arasında bir mod, legacy PIC/PIT ve PS/2 uyumlu giriş gerekir. 256 MiB veya daha fazla RAM önerilir.
- Firmware USB veya NVMe üzerinden EFI dosyasını okuyabilir. Çekirdek bu aygıtlarda kalıcı depolama sağlamaz. USB HID, I²C touchpad, Wi-Fi ve modern güç yönetimi genel olarak desteklenmez. ARM ve Apple Silicon bu paketin kapsamı dışındadır.
- Masaüstü ve bileştirici çekirdekte çalışır. Harici ELF64 süreçleri için özel sayfa tabloları kullanılır. Yerleşik uygulamalar ortak alan kullanır. Tam güvenlik izolasyonu ve SMP sağlanmaz.
- Windows'ta Atak-Windows.cmd, Atak Search için COM2 web yardımcısını açar. HTTPS sertifikalarını Windows'taki Python doğrular. Arama ifadeleri Türkçe Vikipedi'ye gönderilebilir. Diğer UEFI başlatma yollarında çevrimdışı rehber ve Atak Not önizlemesi kullanılabilir. Atak AI deneysel düzeydedir.
- Fiziksel laptop uyumluluğu doğrulanmadı. BIOS için geliştirici imajlarını fiziksel bilgisayarda başlatmayın. Eski ATA yolu ilk diske yazabilir.

## Kaynaktan oluşturma

Ubuntu 24.04 üzerinde kaynak dizininde aşağıdaki komutları kullanın.

```sh
sudo apt install build-essential gcc-multilib nasm imagemagick fonts-dejavu-core python3 gnu-efi gdisk dosfstools mtools qemu-system-x86 qemu-utils ovmf
make -j4 uefi
make test-uefi
make test-storage
python3 tests/input_qemu.py
```

Çıktılar `obj/efi/` altındadır. Test komutu VDI dosyasını da oluşturur ve geçici sanal diskte kurulumu sınar. Derleme ve test için yönetici yetkisi gerekmez.
