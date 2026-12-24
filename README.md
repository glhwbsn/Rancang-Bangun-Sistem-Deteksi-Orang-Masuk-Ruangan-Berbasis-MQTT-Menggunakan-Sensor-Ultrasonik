# Sistem Deteksi Orang Masuk Ruangan Berbasis MQTT Menggunakan Sensor Ultrasonik

Proyek IoT untuk mendeteksi dan menghitung jumlah orang yang masuk ke dalam ruangan menggunakan mikrokontroler **ESP32-C3 Super Mini**, sensor jarak ultrasonik **HC-SR04**, protokol **MQTT**, dan **dashboard monitoring web** berbasis WebSocket (*standalone* HTML).

---

## Latar Belakang

Pemantauan jumlah orang yang masuk ke suatu ruangan (seperti ruang kelas, laboratorium, atau ruang rapat) secara manual kurang efisien dan tidak menyediakan data *real-time*. Dengan memanfaatkan sensor ultrasonik **HC-SR04** yang dipasang pada area pintu dan dihubungkan ke **ESP32-C3 Super Mini**, setiap perlintasan orang dapat dideteksi berdasarkan perubahan jarak secara otomatis.

Data deteksi dan telemetri dikirim secara ringan melalui protokol **MQTT** ke broker (misalnya Eclipse Mosquitto), lalu ditampilkan secara langsung pada halaman web [dashboard/dashboard-pintu1.html](dashboard/dashboard-pintu1.html) melalui koneksi MQTT over WebSocket.

---

## Arsitektur Sistem

```text
+-----------+   GPIO 6 (Trig)    +---------------------+   WiFi + MQTT    +-----------------------+
|  HC-SR04  | <----------------- | ESP32-C3 Super Mini | ---------------> |     Broker MQTT       |
| Ultrasonik| -----------------> |   (PubSubClient)    |   TCP Port 1883  | (mis. Mosquitto 2.x)  |
+-----------+   GPIO 7 (Echo*)   +---------------------+                  +-----------------------+
                                                                                      ^
              *wajib pembagi tegangan 5V -> 3.3V                                      | WebSocket
                                                                                      | Port 9001
                                                                                      v
                                                                      +--------------------------------+
                                                                      | dashboard/dashboard-pintu1.html|
                                                                      | (Browser Web Client)           |
                                                                      +--------------------------------+
```

---

## Fitur Utama

### Firmware ESP32-C3 (`src/main.cpp`)
- **Peredam Noise Sensor**: Mengambil 3 sampel pembacaan ultrasonik dan memilih nilai median (`readDistanceCm()`) untuk menghindari lonjakan data palsu.
- **Deteksi dengan Hysteresis, Konfirmasi, & Cooldown**:
  - Orang terdeteksi jika jarak `<= 40.0 cm` selama `2` pembacaan berturut-turut (`CONFIRM_READS = 2`).
  - Pintu dianggap kembali kosong jika jarak `> 50.0 cm` (`THRESHOLD_CM + HYSTERESIS_CM`) atau di luar jangkauan (`-1`).
  - Jeda minimal antar-hitungan `1500 ms` (`COOLDOWN_MS`) mencegah satu orang terhitung berulang kali saat melintas.
- **Status Perangkat Real-time (LWT)**: Menggunakan MQTT *Last Will and Testament* pada topic status sehingga broker otomatis mem-publish `"offline"` (retained) bila ESP32 terputus mendadak, dan `"online"` saat terhubung.
- **Telemetri & Event**: Mengirim event masuk seketika saat orang terdeteksi, jumlah hitungan (`retained`), dan telemetri berkala setiap `10 detik` (jarak, status keberadaan, total hitungan, RSSI WiFi, dan uptime).
- **Remote Reset**: Mendukung perintah `"reset"` melalui topic perintah MQTT untuk mengembalikan counter ke `0`.
- **Stabilitas WiFi ESP32-C3 Super Mini**: Menggunakan pengaturan `WiFi.setTxPower(WIFI_POWER_8_5dBm)` dan *auto-reconnect* MQTT setiap `5 detik`.

### Dashboard Web (`dashboard/dashboard-pintu1.html`)
- **Mandiri (Single-File)**: Library `mqtt.js` sudah tertanam langsung di dalam file HTML; cukup dibuka langsung di browser tanpa server web atau CDN eksternal.
- **Monitoring Real-Time**: Menampilkan jumlah orang masuk, status perangkat (`Online`/`Offline`), kondisi pintu (`Ada orang di pintu` / `Kosong`), jarak sensor (`cm` + *progress bar*), sinyal WiFi (`dBm`), serta waktu pembaruan terakhir.
- **Grafik & Riwayat Event**: Grafik garis HTML5 `<canvas>` untuk 60 titik telemetri terakhir (`0–400 cm`) dan tabel riwayat hingga 20 event masuk terbaru.
- **Kontrol & Keamanan Dasar**: Tombol **Reset hitungan** dengan konfirmasi, dukungan koneksi `ws://` / `wss://` (autentikasi maupun anonim), penyimpanan konfigurasi non-password di `localStorage`, serta tema terang/gelap otomatis (`prefers-color-scheme`).

---

## Dokumentasi Sistem

### 1. Tampilan Dashboard Web (`dashboard/dashboard-pintu1.html`)
Dashboard terhubung ke broker melalui WebSocket (`127.0.0.1:9001`), menampilkan status ESP32 `Online`, total orang masuk, kondisi pintu, jarak sensor terkini (`236.6 cm`), sinyal WiFi (`-43 dBm`), grafik telemetri jarak sensor, dan riwayat event masuk beserta tombol reset hitungan:

![Dashboard Deteksi Orang Masuk Ruangan](docs/images/dashboard-web.png)

### 2. Log Broker Mosquitto (`TCP :1883` & `WebSocket :9001`)
Broker Mosquitto `2.1.4` menerima koneksi dari ESP32-C3 (`esp32-pintu1-a6bdf5f0` di port `1883`), klien subscriber lokal (`mosquitto_sub`), serta dashboard web (`dashboard-c2a2c8` di port WebSocket `9001`), termasuk pendaftaran *Last Will* pada topic `status` dan pertukaran `PINGREQ`/`PINGRESP`:

![Log Broker Mosquitto](docs/images/mosquitto-broker-log.png)

### 3. Aliran Pesan Topic MQTT (`mosquitto_sub`)
Pantauan pesan pada topic `kampus/lab-iot/pintu1/#` yang memperlihatkan perintah `cmd reset`, pembaruan `count`, event deteksi orang masuk (`event`), dan pengiriman telemetri periodik tiap 10 detik (`telemetry`):

![Output Mosquitto Subscriber](docs/images/mosquitto-subscriber-output.png)

---

## Kebutuhan Perangkat Keras & Pinout

| Komponen | Keterangan |
|---|---|
| Mikrokontroler | ESP32-C3 Super Mini (target PlatformIO: `esp32-c3-devkitm-1`) |
| Sensor | HC-SR04 Ultrasonic Distance Sensor |
| Pendukung | Resistor pembagi tegangan (mis. `1 kΩ` & `2 kΩ`), kabel jumper, kabel USB-C data |

### Koneksi Pin

| Pin HC-SR04 | Pin ESP32-C3 | Catatan |
|---|---|---|
| `VCC` | `5V` | Catu daya sensor HC-SR04 |
| `GND` | `GND` | Ground bersama |
| `TRIG` | `GPIO 6` | Output trigger dari ESP32 (`PIN_TRIG = 6`) |
| `ECHO` | `GPIO 7` | **Wajib lewat pembagi tegangan `5V → 3.3V`** (`PIN_ECHO = 7`) |

> **Penting:** Pin GPIO ESP32-C3 bekerja pada level logika **3.3V**, sedangkan pin `ECHO` HC-SR04 mengeluarkan sinyal **5V**. Gunakan pembagi tegangan agar pin `GPIO 7` tidak rusak.

---

## Struktur Folder & File

```text
.
├── .vscode/                   # Konfigurasi IDE VS Code & PlatformIO
├── .log/                      # Catatan riwayat pembaruan proyek
│   └── PROJECT_UPDATE_LOG.md
├── dashboard/                 # Antarmuka dashboard web monitoring
│   └── dashboard-pintu1.html  # Dashboard monitoring web standalone (MQTT over WebSocket)
├── docs/
│   └── images/                # Foto / tangkapan layar dokumentasi sistem
│       ├── dashboard-web.png
│       ├── mosquitto-broker-log.png
│       └── mosquitto-subscriber-output.png
├── include/
│   ├── README                 # Informasi direktori header PlatformIO
│   ├── secrets.h.example      # Template konfigurasi WiFi, broker MQTT, dan topic
│   └── secrets.h              # Konfigurasi lokal aktif (diabaikan oleh .gitignore)
├── lib/                       # Direktori library lokal (opsional)
├── src/
│   └── main.cpp               # Kode utama firmware ESP32-C3
├── test/                      # Direktori unit test PlatformIO
├── .gitignore                 # Mengecualikan .pio, file IDE sementara, dan include/secrets.h
├── README.md                  # Dokumentasi utama proyek
└── platformio.ini             # Konfigurasi build, board, USB-CDC, dan library PlatformIO
```

---

## Kontrak Topic MQTT

Dengan `ROOM_TOPIC` default `kampus/lab-iot/pintu1`:

| Topic | Arah | Retained | Format / Payload |
|---|---|---|---|
| `<base>/status` | ESP32 → Broker | Ya | `"online"` saat terhubung, `"offline"` via LWT bila terputus |
| `<base>/count` | ESP32 → Broker | Ya | Angka total orang masuk dalam teks (contoh: `"0"`, `"12"`) |
| `<base>/event` | ESP32 → Broker | Tidak | JSON: `{"event":"entry","count":1,"distance_cm":54.2,"uptime_s":45}` |
| `<base>/telemetry` | ESP32 → Broker | Tidak | JSON: `{"distance_cm":120.5,"present":false,"count":1,"rssi":-58,"uptime_s":50}` |
| `<base>/cmd` | Dashboard → ESP32 | Tidak | `"reset"` untuk mengatur ulang `entryCount` ke `0` |

---

## Persiapan Konfigurasi

### 1. Buat `include/secrets.h`
Salin file [include/secrets.h.example](include/secrets.h.example) menjadi `include/secrets.h`, lalu sesuaikan nilainya:

```cpp
#pragma once

#define WIFI_SSID   "NamaWiFi"
#define WIFI_PASS   "PasswordWiFi"

#define MQTT_HOST   "192.168.1.10"   // IP laptop/server yang menjalankan Mosquitto
#define MQTT_PORT   1883
#define MQTT_USER   "esp32_pintu1"
#define MQTT_PASS   "password_mqtt"

#define DEVICE_ID   "esp32-pintu1"
#define ROOM_TOPIC  "kampus/lab-iot/pintu1"   // dasar semua topic
```

> Catatan: ESP32-C3 hanya mendukung jaringan WiFi **2.4 GHz**.

### 2. Siapkan Broker MQTT (Mosquitto)
Pastikan broker Mosquitto memiliki dua listener aktif (TCP `1883` untuk ESP32 dan WebSocket `9001` untuk dashboard web). Contoh baris konfigurasi pada `mosquitto.conf`:

```conf
listener 1883
allow_anonymous false
password_file C:\Program Files\mosquitto\passwd.txt

listener 9001
protocol websockets
```

Pastikan juga akun user di `passwd.txt` sesuai dengan `MQTT_USER`/`MQTT_PASS` pada `secrets.h` dan user yang dipakai di dashboard (misalnya `esp32_pintu1` dan `monitor`).

---

## Cara Upload Firmware ke ESP32-C3 Menggunakan PlatformIO

Konfigurasi di [platformio.ini](platformio.ini):
- Environment: `esp32-c3-supermini`
- Platform: `espressif32`, Board: `esp32-c3-devkitm-1`, Framework: `arduino`
- Serial Monitor: `115200` baud (menggunakan USB-CDC bawaan ESP32-C3: `-DARDUINO_USB_MODE=1`, `-DARDUINO_USB_CDC_ON_BOOT=1`)
- Library: `knolleary/PubSubClient@^2.8`

### Opsi A: Menggunakan VS Code (PlatformIO IDE Extension)
1. Buka folder proyek ini di **Visual Studio Code** (pastikan ekstensi **PlatformIO IDE** sudah terpasang).
2. Hubungkan board **ESP32-C3 Super Mini** ke PC/laptop menggunakan kabel USB-C yang mendukung transfer data.
3. Tunggu PlatformIO selesai menginisialisasi proyek dan mengunduh dependensi `PubSubClient`.
4. Pada toolbar bawah VS Code atau panel **PlatformIO (ikon kepala semut)** di sidebar:
   - Pilih environment **`env:esp32-c3-supermini`**.
   - Klik **Build** (ikon centang `✓`) untuk memastikan kompilasi berhasil tanpa error.
   - Klik **Upload** (ikon panah kanan `→`) untuk mem-flash firmware ke ESP32-C3.
   - Klik **Serial Monitor** (ikon colokan) untuk melihat log koneksi WiFi, MQTT, dan pembacaan jarak pada kecepatan `115200` baud.

### Opsi B: Menggunakan PlatformIO CLI (`pio`)
Jalankan perintah berikut dari root folder proyek:

```powershell
# 1. Build firmware (kompilasi & unduh library otomatis)
pio run -e esp32-c3-supermini

# 2. Upload firmware ke ESP32-C3
pio run -e esp32-c3-supermini --target upload

# 3. Buka Serial Monitor (115200 baud)
pio device monitor -b 115200
```

Atau gabungkan upload dan monitor dalam satu perintah:

```powershell
pio run -e esp32-c3-supermini --target upload --target monitor
```

Jika port COM tidak terdeteksi otomatis, tentukan port secara manual (ganti `COM3` sesuai Device Manager):

```powershell
pio run -e esp32-c3-supermini --target upload --upload-port COM3
```

### Tips Jika Upload Gagal / Port Tidak Terdeteksi (ESP32-C3 Super Mini)
1. Masuk ke **Download/Bootloader Mode** secara manual:
   - Tahan tombol **BOOT** pada board.
   - Tekan dan lepas tombol **RST / RESET**.
   - Lepas tombol **BOOT**.
2. Jalankan ulang perintah **Upload**.
3. Jika setelah upload selesai program belum berjalan otomatis, tekan tombol **RST / RESET** sekali.

---

## Cara Menjalankan Dashboard Web

1. Pastikan broker Mosquitto sudah berjalan dengan listener WebSocket (port default `9001`).
2. Buka file [dashboard/dashboard-pintu1.html](dashboard/dashboard-pintu1.html) langsung di browser (Chrome, Edge, atau Firefox).
3. Isi form **Koneksi broker**:
   - **Host / IP broker**: `127.0.0.1` (jika dibuka di PC yang sama dengan broker) atau IP laptop/server.
   - **Port WebSocket**: `9001`.
   - **Username & Password**: sesuai konfigurasi broker Mosquitto.
   - **Topic dasar**: `kampus/lab-iot/pintu1` (harus sama dengan `ROOM_TOPIC` di `include/secrets.h`).
4. Klik **Hubungkan**. Setelah status berubah menjadi **Terhubung ke broker**, data status ESP32, jarak, grafik telemetri, dan riwayat event masuk akan tampil secara otomatis.

---

## Parameter Kalibrasi Sensor (`src/main.cpp`)

| Konstanta | Nilai Default | Fungsi |
|---|---|---|
| `THRESHOLD_CM` | `40.0f` | Batas jarak deteksi orang di pintu (`<= 40 cm`) |
| `HYSTERESIS_CM` | `10.0f` | Margin agar pintu baru dianggap kosong bila jarak `> 50 cm` |
| `CONFIRM_READS` | `2` | Jumlah pembacaan berturut-turut untuk konfirmasi keberadaan orang |
| `SAMPLE_MS` | `100` | Interval pembacaan sensor (ms) |
| `COOLDOWN_MS` | `1500` | Jeda minimal antar-hitungan orang masuk (ms) |
| `TELEMETRY_MS` | `10000` | Interval pengiriman telemetri rutin ke MQTT (ms) |
| `MQTT_RETRY_MS` | `5000` | Jeda percobaan ulang saat koneksi MQTT terputus (ms) |

---

## Troubleshooting

- **`Menghubungkan ke MQTT... gagal, rc=-2`**:
  - ESP32 gagal membuka koneksi TCP ke `MQTT_HOST:MQTT_PORT`.
  - Pastikan IP di `secrets.h` sesuai dengan IPv4 aktif laptop/server broker (`ipconfig`), Mosquitto sedang berjalan dengan `listener 1883` (bukan mode lokal `127.0.0.1` saja), dan **Windows Defender Firewall** tidak memblokir `mosquitto.exe` atau port `1883` (sering terjadi jika profil WiFi terdeteksi sebagai **Public** — ubah ke **Private** atau izinkan rule inbound-nya).
- **`gagal, rc=4` atau `rc=5`**:
  - Username/password MQTT di `include/secrets.h` salah atau belum terdaftar di `password_file` Mosquitto.
- **WiFi tidak terhubung (`WiFi belum terhubung...`)**:
  - Periksa `WIFI_SSID` dan `WIFI_PASS`, serta pastikan WiFi berada pada pita **2.4 GHz**.
- **Dashboard statusnya `Terhubung ke broker` tetapi semua nilai `-`**:
  - Pastikan ESP32 sudah menyala dan terhubung ke broker yang sama serta memakai `ROOM_TOPIC` yang identik dengan **Topic dasar** di dashboard.
  - Periksa pembagi tegangan pin `ECHO` dan pastikan sensor HC-SR04 mendapat catu daya `5V`.
