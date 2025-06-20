#include <WiFi.h>
#include <WebServer.h>
#include <EEPROM.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <ESPmDNS.h>

// --- Definisi & Variabel Global (Tidak Berubah) ---
WebServer server(80);
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "pool.ntp.org", 3600 * 7); // GMT+7
SemaphoreHandle_t alarmMutex;

#define EEPROM_SIZE 512

struct Alarm {
  int id;
  char time[6];
  bool days[7];
  int soundFile;
  bool active;
  bool hasRungToday;
};
const int MAX_ALARMS = 20;
Alarm alarms[MAX_ALARMS];
int alarmCount = 0;

struct WifiCredentials {
  uint32_t magic_number;
  char ssid[33];
  char password[65];
};
const int WIFI_CREDS_ADDR = 400;
const uint32_t MAGIC_NUMBER = 0xDEADBEEF;

String triggeredAlarmTime = "";

// --- Fungsi EEPROM (Tidak Berubah) ---
void saveAlarmsToEEPROM() {
  xSemaphoreTake(alarmMutex, portMAX_DELAY);
  EEPROM.put(0, alarmCount);
  for (int i = 0; i < alarmCount; ++i) {
    EEPROM.put(sizeof(int) + (i * sizeof(Alarm)), alarms[i]);
  }
  EEPROM.commit();
  xSemaphoreGive(alarmMutex);
}

void loadAlarmsFromEEPROM() {
  xSemaphoreTake(alarmMutex, portMAX_DELAY);
  EEPROM.get(0, alarmCount);
  if (alarmCount < 0 || alarmCount > MAX_ALARMS) { alarmCount = 0; }
  for (int i = 0; i < alarmCount; ++i) {
    EEPROM.get(sizeof(int) + (i * sizeof(Alarm)), alarms[i]);
  }
  xSemaphoreGive(alarmMutex);
}

void saveWifiCredentials(const WifiCredentials& creds) {
  EEPROM.put(WIFI_CREDS_ADDR, creds);
  EEPROM.commit();
}

bool loadWifiCredentials(WifiCredentials& creds) {
  EEPROM.get(WIFI_CREDS_ADDR, creds);
  if (creds.magic_number != MAGIC_NUMBER) {
    memset(&creds, 0, sizeof(WifiCredentials));
    return false;
  }
  return true;
}


// =================================================================
// PERBAIKAN CSS: Penyesuaian Padding Mobile
// =================================================================
String getModernCSS() {
  return R"rawliteral(
  <style>
    @import url('https://fonts.googleapis.com/css2?family=Poppins:wght@400;500;600;700&display=swap');
    :root {
      --bg-color: #121212;
      --surface-color: #242424; 
      --primary-color: #bb86fc;
      --primary-variant: #3700b3;
      --secondary-color: #03dac6;
      --text-color: #e0e0e0;
      --text-headline: #ffffff;
      --danger-color: #cf6679;
      --success-color: #4CAF50;
      --warning-color: #ffc107;
      --border-color: rgba(255, 255, 255, 0.12);
    }
    * { margin: 0; padding: 0; box-sizing: border-box; }
    body {
      font-family: 'Poppins', sans-serif;
      background-color: var(--bg-color);
      color: var(--text-color);
      line-height: 1.6;
      -webkit-font-smoothing: antialiased;
      -moz-osx-font-smoothing: grayscale;
    }
    /* DIGANTI: Padding disesuaikan untuk mobile (atas/bawah 30px, kiri/kanan 15px) */
    .container { 
      padding: 30px 15px; 
      max-width: 1200px; 
      margin: 0 auto; 
    }
    h1, h2 { color: var(--text-headline); font-weight: 700; }
    h1 { text-align: center; font-size: 2.5em; margin-bottom: 30px; display: flex; align-items: center; justify-content: center; gap: 15px; }
    h2 { font-size: 1.5em; margin-bottom: 20px; border-bottom: 2px solid var(--primary-color); padding-bottom: 10px; }
    .card {
      background-color: var(--surface-color);
      border-radius: 12px;
      padding: 25px;
      margin-bottom: 25px;
      border: 1px solid var(--border-color);
      box-shadow: 0 8px 24px rgba(0,0,0,0.3);
      transition: transform 0.2s ease-in-out, box-shadow 0.2s ease-in-out;
    }
    .card:hover { transform: translateY(-4px); box-shadow: 0 12px 28px rgba(0,0,0,0.4); }
    .main-grid { display: grid; grid-template-columns: 1fr; gap: 25px; }
    @media (min-width: 992px) { 
        .main-grid { grid-template-columns: 400px 1fr; }
        /* Kembalikan padding ke nilai semula untuk layar besar */
        .container { padding: 30px 20px; }
    }
    
    label { font-weight: 500; margin-bottom: 8px; display: block; color: var(--text-headline); }
    .input-wrapper { position: relative; }
    input[type="time"], input[type="text"], input[type="password"], select {
      width: 100%;
      padding: 12px 15px;
      border-radius: 8px;
      border: 1px solid var(--border-color);
      background-color: var(--bg-color);
      color: var(--text-color);
      font-size: 1em;
      transition: all 0.2s ease;
    }
    input[type="time"]:focus, input[type="text"]:focus, input[type="password"]:focus, select:focus {
      outline: none;
      border-color: var(--primary-color);
      box-shadow: 0 0 0 3px rgba(187, 134, 252, 0.3);
    }
    .password-toggle {
        position: absolute;
        top: 50%;
        right: 15px;
        transform: translateY(-50%);
        cursor: pointer;
        color: var(--text-color);
    }

    .clock {
      font-size: 3.5em; font-weight: 700; text-align: center;
      color: var(--text-headline); letter-spacing: 3px;
      text-shadow: 0 0 15px rgba(187, 134, 252, 0.4);
      margin-bottom: 20px;
    }
    
    .day-selector { display: flex; justify-content: space-between; gap: 5px; margin: 20px 0; }
    .day-selector label {
      flex: 1;
      text-align: center;
      border: 1px solid var(--border-color);
      border-radius: 8px;
      cursor: pointer;
      transition: all 0.2s ease;
      background-color: transparent;
      padding: 0;
      overflow: hidden;
    }
    .day-selector label:hover {
        border-color: var(--primary-color);
    }
    .day-selector span {
        display: block;
        padding: 10px 5px;
        color: var(--text-color);
        font-weight: 500;
        transition: all 0.2s ease;
    }
    .day-selector input[type="checkbox"] { display: none; }
    .day-selector input[type="checkbox"]:checked + span {
      background-color: var(--primary-color);
      color: var(--bg-color);
      font-weight: 700;
    }
    
    .button, input[type="submit"] {
      width: 100%;
      padding: 12px;
      border-radius: 8px;
      border: 1px solid transparent;
      font-size: 1em;
      font-weight: 600;
      cursor: pointer;
      transition: all 0.2s ease;
      text-decoration: none;
      display: inline-block;
      text-align: center;
    }
    .button:hover, input[type="submit"]:hover {
        transform: translateY(-2px);
    }
    .button-primary, input[type="submit"] {
      background-color: var(--primary-color);
      color: var(--bg-color);
      border-color: var(--primary-color);
    }
    .button-primary:hover, input[type="submit"]:hover {
       box-shadow: 0 4px 15px rgba(187, 134, 252, 0.3);
       background-color: var(--secondary-color);
       border-color: var(--secondary-color);
    }
    .button-secondary {
      background-color: var(--surface-color);
      border: 1px solid var(--border-color);
      color: var(--secondary-color);
    }
    .button-secondary:hover {
      background-color: var(--secondary-color);
      color: var(--bg-color);
      border-color: var(--secondary-color);
      box-shadow: 0 4px 15px rgba(3, 218, 198, 0.3);
    }
    .button-danger {
      background-color: var(--danger-color);
      color: var(--text-headline);
      border-color: var(--danger-color);
    }
    .button-danger:hover {
      box-shadow: 0 4px 15px rgba(207, 102, 121, 0.4);
      opacity: 0.9;
    }

    table { width: 100%; border-collapse: separate; border-spacing: 0 10px; }
    th { text-align: left; padding: 10px 15px; color: var(--text-headline); font-weight: 600; font-size: 0.9em; text-transform: uppercase; letter-spacing: 0.5px; }
    tr.list-item { background-color: var(--surface-color); border-radius: 8px; transition: background-color 0.2s; }
    tr.list-item:hover { background-color: var(--primary-variant); }
    td { padding: 15px; vertical-align: middle; }
    td:first-child { border-top-left-radius: 8px; border-bottom-left-radius: 8px; }
    td:last-child { border-top-right-radius: 8px; border-bottom-right-radius: 8px; }
    
    .status-badge { display: inline-flex; align-items: center; gap: 6px; padding: 4px 10px; border-radius: 20px; font-weight: 500; font-size: 0.9em; }
    .status-waiting { background-color: rgba(255, 193, 7, 0.2); color: var(--warning-color); }
    .status-done { background-color: rgba(3, 218, 198, 0.2); color: var(--secondary-color); }
    
    .actions a { color: var(--text-color); text-decoration: none; margin: 0 8px; font-size: 1.2em; transition: color 0.2s ease; }
    .action-edit:hover { color: var(--secondary-color); }
    .action-reset:hover { color: var(--warning-color); }
    .action-delete:hover { color: var(--danger-color); }
    
    @media (max-width: 768px) {
      thead { display: none; }
      tr.list-item { display: block; padding: 15px; margin-bottom: 15px; border: 1px solid var(--border-color); }
      td { display: block; text-align: right; position: relative; padding: 10px 0; border-bottom: 1px solid var(--border-color); }
      td:last-child { border-bottom: none; }
      td::before { content: attr(data-label); position: absolute; left: 0; font-weight: 600; color: var(--text-headline); }
    }

    @media (min-width: 768px) {
        tr.list-item td:not(:last-child) {
            border-right: 1px solid var(--border-color);
        }
    }
    
    .toast-container { position: fixed; top: 20px; right: 20px; z-index: 1000; }
    .toast {
        display: flex; align-items: center; padding: 15px 20px; margin-bottom: 10px;
        color: var(--text-headline); border-radius: 8px; box-shadow: 0 4px 12px rgba(0,0,0,0.2);
        opacity: 0; transform: translateX(100%); transition: all 0.4s ease-in-out;
    }
    .toast.show { opacity: 1; transform: translateX(0); }
    .toast.success { background-color: var(--secondary-color); color: var(--bg-color); }
    .toast.error { background-color: var(--danger-color); }
    .toast.info { background-color: var(--primary-color); color: var(--bg-color);}
    .toast i { margin-right: 10px; font-size: 1.2em; }
  </style>
  )rawliteral";
}

// =================================================================
// PERBAIKAN 2: HALAMAN WIFI DENGAN UX LEBIH BAIK
// =================================================================
String buildWifiPage() {
    WifiCredentials creds;
    loadWifiCredentials(creds);
    String html = R"rawliteral(
<!DOCTYPE HTML><html><head><title>Pengaturan WiFi</title><meta name="viewport" content="width=device-width, initial-scale=1">
<link rel="stylesheet" href="https://cdnjs.cloudflare.com/ajax/libs/font-awesome/6.5.1/css/all.min.css">
)rawliteral";
    html += getModernCSS();
    html += R"rawliteral(
    </head><body>
    <div id="toast-container" class="toast-container"></div>
    <div class="container">
    <h1><i class="fa-solid fa-wifi"></i> Pengaturan WiFi</h1>
    <div class="card">
        <h2>Konfigurasi Jaringan</h2>
        <form action="/savewifi" method="post" id="wifiForm">
            <div>
                <label for="ssid">Nama Jaringan WiFi (SSID)</label>
                <input type="text" id="ssid" name="ssid" required value=")rawliteral";
    html += creds.ssid;
    html += R"rawliteral(" placeholder="Ketik nama WiFi di sini">
            </div>
            <div style="margin-top: 20px;">
                <label for="password">Password WiFi</label>
                <div class="input-wrapper">
                    <input type="password" id="password" name="password" placeholder="Kosongkan jika tidak ingin ganti password">
                    <i class="fa-solid fa-eye password-toggle" id="togglePassword"></i>
                </div>
            </div>
            <div style="margin-top: 25px;">
                <input type="submit" value="Simpan & Hubungkan Ulang">
            </div>
        </form>
    </div>
    <div class="card">
        <h2>Aksi Lainnya</h2>
        <div style="display: grid; grid-template-columns: 1fr 1fr; gap: 15px; margin-top: 20px;">
            <button type="button" id="restartBtn" class="button button-secondary"><i class="fa-solid fa-power-off"></i> Restart ESP32</button>
            <button type="button" id="eraseBtn" class="button button-danger"><i class="fa-solid fa-eraser"></i> Hapus Konfigurasi</button>
        </div>
    </div>
    <div style="text-align: center; margin-top: 20px;">
        <a href="/" class="button-secondary" style="background: transparent;"><i class="fa-solid fa-arrow-left"></i> Kembali ke Alarm</a>
    </div>
    </div>
    <script>
      function showToast(message, type = 'info') {
        const container = document.getElementById('toast-container');
        const toast = document.createElement('div');
        const icons = { success: 'fa-check-circle', error: 'fa-times-circle', info: 'fa-info-circle' };
        toast.className = `toast ${type}`;
        toast.innerHTML = `<i class="fas ${icons[type]}"></i> ${message}`;
        container.appendChild(toast);
        setTimeout(() => toast.classList.add('show'), 10);
        setTimeout(() => {
            toast.classList.remove('show');
            setTimeout(() => container.removeChild(toast), 500);
        }, 4000);
      }
      document.addEventListener('DOMContentLoaded', function() {
        const params = new URLSearchParams(window.location.search);
        if (params.get('status') === 'saved') {
          showToast('Konfigurasi WiFi disimpan!', 'success');
        }
        document.getElementById('togglePassword').addEventListener('click', function (e) {
            const password = document.getElementById('password');
            const type = password.getAttribute('type') === 'password' ? 'text' : 'password';
            password.setAttribute('type', type);
            this.classList.toggle('fa-eye-slash');
        });
        document.getElementById('restartBtn').addEventListener('click', function() {
          if (confirm('Anda yakin ingin me-restart ESP32?')) {
            showToast('Me-restart ESP32...', 'info');
            fetch('/restart', { method: 'POST' }).then(() => setTimeout(() => window.location.href = '/', 3000));
          }
        });
        document.getElementById('eraseBtn').addEventListener('click', function() {
          if (confirm('PERINGATAN: Yakin ingin MENGHAPUS konfigurasi WiFi? Aksi ini tidak dapat dibatalkan.')) {
            showToast('Menghapus konfigurasi WiFi...', 'error');
            fetch('/erase', { method: 'POST' }).then(() => setTimeout(() => window.location.href = '/', 3000));
          }
        });
      });
    </script>
    </body></html>)rawliteral";
    return html;
}

// =================================================================
// PERBAIKAN HTML: Judul & Ikon Lonceng Statis
// =================================================================
String buildHtmlPage() {
    String html = R"rawliteral(
<!DOCTYPE HTML><html><head>
<title>Alarm Sekolah</title>
<meta name="viewport" content="width=device-width, initial-scale=1">
<link rel="stylesheet" href="https://cdnjs.cloudflare.com/ajax/libs/font-awesome/6.5.1/css/all.min.css">
)rawliteral";
    html += getModernCSS();
    html += R"rawliteral(
    </head><body>
    <div id="toast-container" class="toast-container"></div>
    <div class="container">
    <h1><i class="fa-solid fa-bell" style="color: var(--secondary-color);"></i> Alarm Sekolah</h1>
    <div class="main-grid">
        <div class="form-column">
            <div class="card">
                <div id="clock" class="clock">Memuat...</div>
                <a href="/wifi" class="button button-secondary"><i class="fa-solid fa-wifi"></i> Pengaturan WiFi</a>
            </div>
            <div class="card">
                <h2 id="form-title">Tambah Alarm</h2>
                <form id="alarmForm" action="/add" method="post">
                    <input type="hidden" id="alarmId" name="id" value="-1">
                    <div><label for="time">Waktu Alarm</label><input type="time" id="time" name="time" required></div>
                    <div class="day-selector">
                        <label><input type="checkbox" name="day" value="0"><span>Sen</span></label>
                        <label><input type="checkbox" name="day" value="1"><span>Sel</span></label>
                        <label><input type="checkbox" name="day" value="2"><span>Rab</span></label>
                        <label><input type="checkbox" name="day" value="3"><span>Kam</span></label>
                        <label><input type="checkbox" name="day" value="4"><span>Jum</span></label>
                        <label><input type="checkbox" name="day" value="5"><span>Sab</span></label>
                        <label><input type="checkbox" name="day" value="6"><span>Min</span></label>
                    </div>
                    <div><label for="sound">Pilih Nada</label><select id="sound" name="sound">)rawliteral";
    for (int s = 1; s <= 15; s++) { html += "<option value='" + String(s) + "'>Nada " + String(s) + "</option>"; }
    html += R"rawliteral(</select></div>
                    <div style="display: grid; gap: 10px; grid-template-columns: 1fr 1fr; margin-top: 20px;">
                      <input type="submit" value="Simpan Alarm">
                      <button type="button" class="button button-secondary" onclick="resetForm()">Batal</button>
                    </div>
                </form>
            </div>
        </div>
        <div class="list-column">
            <div class="card">
                <h2>Daftar Alarm</h2>
                <table>
                    <thead><tr>
                      <th><i class="fa-solid fa-clock"></i> Waktu</th>
                      <th><i class="fa-solid fa-calendar-days"></i> Hari</th>
                      <th><i class="fa-solid fa-music"></i> Nada</th>
                      <th><i class="fa-solid fa-toggle-on"></i> Status Hari Ini</th>
                      <th><i class="fa-solid fa-cogs"></i> Aksi</th>
                    </tr></thead>
                    <tbody>
    )rawliteral";
    
    Alarm tempAlarms[MAX_ALARMS];
    int tempAlarmCount;
    xSemaphoreTake(alarmMutex, portMAX_DELAY);
    tempAlarmCount = alarmCount;
    memcpy(tempAlarms, alarms, sizeof(alarms));
    xSemaphoreGive(alarmMutex);

    String tableRows = "";
    const char* dayNames[] = {"Sen", "Sel", "Rab", "Kam", "Jum", "Sab", "Min"};
    if (tempAlarmCount == 0) {
      tableRows += "<tr><td colspan='5' style='text-align:center; padding: 20px;'>Belum ada alarm. Silakan tambahkan dari form di samping.</td></tr>";
    } else {
      for (int i = 0; i < tempAlarmCount; ++i) {
        tableRows += "<tr class='list-item'><td data-label='Waktu'>" + String(tempAlarms[i].time) + "</td><td data-label='Hari'>";
        String daysStr = "", daysIndices = "";
        for (int j = 0; j < 7; ++j) {
          if (tempAlarms[i].days[j]) {
            if (!daysStr.isEmpty()) { daysStr += ", "; daysIndices += ","; }
            daysStr += dayNames[j]; daysIndices += String(j);
          }
        }
        if(daysStr.isEmpty()) daysStr = "Tidak ada";
        tableRows += daysStr + "</td>";
        tableRows += "<td data-label='Nada'>" + String(tempAlarms[i].soundFile) + "</td>";
        
        if(tempAlarms[i].hasRungToday){
            tableRows += "<td data-label='Status'><span class='status-badge status-done' title='Alarm hari ini sudah berbunyi'><i class='fa-solid fa-check-circle'></i> Selesai</span></td>";
        } else {
            tableRows += "<td data-label='Status'><span class='status-badge status-waiting' title='Menunggu jadwal alarm'><i class='fa-solid fa-hourglass-half'></i> Menunggu</span></td>";
        }

        tableRows += "<td data-label='Aksi' class='actions'>";
        tableRows += "<a href='#' class='action-edit' title='Edit Alarm' onclick='editAlarm(" + String(tempAlarms[i].id) + ", \"" + String(tempAlarms[i].time) + "\", \"" + daysIndices + "\", " + String(tempAlarms[i].soundFile) + ")'><i class='fa-solid fa-pencil'></i></a>";
        tableRows += "<a href='/reset-status?id=" + String(tempAlarms[i].id) + "' class='action-reset' title='Reset Status (atur ke Menunggu)' onclick='return confirm(\"Reset status alarm ini agar bisa berbunyi lagi hari ini?\")'><i class='fa-solid fa-arrow-rotate-left'></i></a>";
        tableRows += "<a href='/delete?id=" + String(tempAlarms[i].id) + "' class='action-delete' title='Hapus Alarm' onclick='return confirm(\"Yakin ingin menghapus alarm ini?\")'><i class='fa-solid fa-trash'></i></a>";
        tableRows += "</td></tr>";
      }
    }
    html += tableRows;
    html += R"rawliteral(
                    </tbody>
                </table>
            </div>
        </div>
    </div>
    </div>
    <script>
      function showToast(message, type = 'info') {
        const container = document.getElementById('toast-container');
        if(!container) return;
        const toast = document.createElement('div');
        const icons = { success: 'fa-check-circle', error: 'fa-times-circle', info: 'fa-info-circle' };
        toast.className = `toast ${type}`;
        toast.innerHTML = `<i class="fas ${icons[type]}"></i> ${message}`;
        container.appendChild(toast);
        setTimeout(() => toast.classList.add('show'), 10);
        setTimeout(() => {
            toast.classList.remove('show');
            setTimeout(() => { if(container.contains(toast)) container.removeChild(toast); }, 500);
        }, 4000);
      }

      function pollServerForAlarms() {
        fetch('/check-events')
          .then(response => response.json())
          .then(data => {
            if (data && data.alarm_time) {
              showToast('Waktunya alarm pukul ' + data.alarm_time + '!', 'info');
              setTimeout(() => location.reload(), 1500);
            }
          })
          .catch(error => {});
      }
      setInterval(pollServerForAlarms, 5000);

      function updateClock() { fetch('/time').then(response => response.text()).then(data => { if(data) document.getElementById('clock').innerText = data; }).catch(err => {}); }
      setInterval(updateClock, 1000);
      
      function editAlarm(id, time, days, sound) {
        document.getElementById('form-title').innerText = 'Edit Alarm';
        document.getElementById('alarmForm').action = '/edit';
        document.getElementById('alarmId').value = id;
        document.getElementById('time').value = time;
        document.getElementById('sound').value = sound;
        const dayCheckboxes = document.querySelectorAll('.day-selector input[type="checkbox"]');
        dayCheckboxes.forEach(cb => cb.checked = false);
        const daysArray = days.split(',');
        if (days) { daysArray.forEach(dayIndex => { if(dayCheckboxes[dayIndex]) dayCheckboxes[dayIndex].checked = true; }); }
        document.querySelector('.form-column').scrollIntoView({ behavior: 'smooth' });
      }

      function resetForm() {
        document.getElementById('form-title').innerText = 'Tambah Alarm';
        document.getElementById('alarmForm').action = '/add';
        document.getElementById('alarmForm').reset();
        document.getElementById('alarmId').value = -1;
        document.querySelectorAll('.day-selector input[type="checkbox"]').forEach(cb => cb.checked = false);
      }
      
      document.addEventListener('DOMContentLoaded', function() {
        const params = new URLSearchParams(window.location.search);
        const status = params.get('status');
        if (status) {
          const messages = {
            add_ok: 'Alarm berhasil ditambahkan!',
            edit_ok: 'Alarm berhasil diperbarui!',
            delete_ok: 'Alarm berhasil dihapus!',
            reset_ok: 'Status alarm berhasil direset!',
            add_fail: 'Gagal menambah alarm.',
            no_wifi: 'Aksi gagal. ESP32 tidak terhubung ke WiFi untuk sinkronisasi waktu.'
          };
          const type = (status.includes('_ok')) ? 'success' : 'error';
          if(messages[status]) showToast(messages[status], type);
          window.history.replaceState({}, document.title, "/");
        }
      });

      document.getElementById('alarmForm').addEventListener('submit', function(event) {
        const checkedDays = document.querySelectorAll('.day-selector input[type="checkbox"]:checked');
        if (checkedDays.length === 0) {
          showToast('Anda harus memilih setidaknya satu hari.', 'error');
          event.preventDefault();
        }
      });
    </script>
    </body></html>)rawliteral";
    return html;
}

// --- Handler (Sebagian Besar Tidak Berubah, Hanya Redirect Disesuaikan) ---
void handleRoot() { server.send(200, "text/html", buildHtmlPage()); }
void handleWifiPage() { server.send(200, "text/html", buildWifiPage()); }
void handleTime() {
  if (WiFi.getMode() == WIFI_STA && WiFi.status() == WL_CONNECTED) {
    timeClient.update();
    server.send(200, "text/plain", timeClient.getFormattedTime());
  } else { server.send(200, "text/plain", "Mode Setup"); }
}
void handleCheckEvents() {
  xSemaphoreTake(alarmMutex, portMAX_DELAY);
  if (triggeredAlarmTime != "") {
    String jsonResponse = "{\"alarm_time\":\"" + triggeredAlarmTime + "\"}";
    server.send(200, "application/json", jsonResponse);
    triggeredAlarmTime = "";
  } else {
    server.send(200, "application/json", "{}");
  }
  xSemaphoreGive(alarmMutex);
}
void handleSaveWifi() {
  if (server.hasArg("ssid")) {
    WifiCredentials creds;
    loadWifiCredentials(creds);
    creds.magic_number = MAGIC_NUMBER;
    strncpy(creds.ssid, server.arg("ssid").c_str(), sizeof(creds.ssid));
    if (server.arg("password").length() > 0) { // Hanya update password jika diisi
      strncpy(creds.password, server.arg("password").c_str(), sizeof(creds.password));
    }
    saveWifiCredentials(creds);
    server.sendHeader("Location", "/wifi?status=saved"); // Redirect dengan status
    server.send(302, "text/plain", "Found");
  } else {
    server.send(400, "text/plain", "Bad Request");
  }
}
void handleEraseWifi() {
  server.send(200, "text/plain", "ERASING");
  delay(100);
  for (int i = 0; i < sizeof(WifiCredentials); i++) {
    EEPROM.write(WIFI_CREDS_ADDR + i, 0);
  }
  EEPROM.commit();
  delay(1000);
  ESP.restart();
}
void handleRestart() {
  server.send(200, "text/plain", "RESTARTING");
  delay(100);
  ESP.restart();
}
void handleAdd() {
  if (WiFi.getMode() != WIFI_STA || WiFi.status() != WL_CONNECTED) {
      server.sendHeader("Location", "/?status=no_wifi");
      server.send(302, "text/plain", "Not Connected to WiFi");
      return;
  }
  timeClient.update();
  String currentTime = timeClient.getFormattedTime().substring(0, 5);
  String newAlarmTime = server.arg("time");

  bool success = false;
  xSemaphoreTake(alarmMutex, portMAX_DELAY);
  if (alarmCount < MAX_ALARMS && server.hasArg("time") && server.hasArg("sound") && server.hasArg("day")) {
    int nextId = (alarmCount == 0) ? 1 : alarms[alarmCount - 1].id + 1;
    alarms[alarmCount].id = nextId;
    strncpy(alarms[alarmCount].time, newAlarmTime.c_str(), 5); alarms[alarmCount].time[5] = '\0';
    alarms[alarmCount].soundFile = server.arg("sound").toInt();
    for(int i=0; i<7; ++i) alarms[alarmCount].days[i] = false;
    for(int i=0; i<server.args(); i++){ if(server.argName(i) == "day") { alarms[alarmCount].days[server.arg(i).toInt()] = true; } }
    alarms[alarmCount].active = true;
    
    int currentDay = (timeClient.getDay() + 6) % 7;
    bool isScheduledForToday = false;
    for(int i=0; i<server.args(); i++){
        if(server.argName(i) == "day" && server.arg(i).toInt() == currentDay) {
            isScheduledForToday = true;
            break;
        }
    }
    alarms[alarmCount].hasRungToday = (isScheduledForToday && newAlarmTime <= currentTime);
    
    alarmCount++;
    success = true;
  }
  xSemaphoreGive(alarmMutex);
  if(success) saveAlarmsToEEPROM();

  server.sendHeader("Location", success ? "/?status=add_ok" : "/?status=add_fail");
  server.send(302, "text/plain", "");
}
void handleEdit() {
  if (server.hasArg("id") && server.hasArg("time") && server.hasArg("sound") && server.hasArg("day")) {
    int id = server.arg("id").toInt();
    xSemaphoreTake(alarmMutex, portMAX_DELAY);
    for (int i = 0; i < alarmCount; ++i) {
      if (alarms[i].id == id) {
        strncpy(alarms[i].time, server.arg("time").c_str(), 5); alarms[i].time[5] = '\0';
        alarms[i].soundFile = server.arg("sound").toInt();
        for(int j=0; j<7; ++j) alarms[i].days[j] = false;
        for(int j=0; j<server.args(); j++){ if(server.argName(j) == "day") { alarms[i].days[server.arg(j).toInt()] = true; } }
        alarms[i].hasRungToday = false; // Selalu reset status saat edit
        break;
      }
    }
    xSemaphoreGive(alarmMutex);
    saveAlarmsToEEPROM();
  }
  server.sendHeader("Location", "/?status=edit_ok");
  server.send(302, "text/plain", "");
}
void handleResetStatus() {
  if (server.hasArg("id")) {
    int id = server.arg("id").toInt();
    xSemaphoreTake(alarmMutex, portMAX_DELAY);
    for (int i = 0; i < alarmCount; i++) {
      if (alarms[i].id == id) {
        alarms[i].hasRungToday = false;
        break;
      }
    }
    xSemaphoreGive(alarmMutex);
    saveAlarmsToEEPROM();
  }
  server.sendHeader("Location", "/?status=reset_ok");
  server.send(302, "text/plain", "OK");
}
void handleDelete() {
  if (server.hasArg("id")) {
    int id = server.arg("id").toInt();
    xSemaphoreTake(alarmMutex, portMAX_DELAY);
    for (int i = 0; i < alarmCount; ++i) {
      if (alarms[i].id == id) {
        for (int j = i; j < alarmCount - 1; ++j) { alarms[j] = alarms[j + 1]; }
        alarmCount--;
        break;
      }
    }
    xSemaphoreGive(alarmMutex);
    saveAlarmsToEEPROM();
  }
  server.sendHeader("Location", "/?status=delete_ok");
  server.send(302, "text/plain", "");
}
void handleNotFound(){ server.send(404, "text/plain", "404: Not found"); }

// --- Task & Setup/Loop (Tidak Berubah) ---
void alarmCheckTask(void *pvParameters) {
  for(;;) {
    if (WiFi.getMode() == WIFI_STA && WiFi.status() == WL_CONNECTED) {
      timeClient.update();
      int seconds = timeClient.getSeconds();
      int millisToNextMinute = (60 - seconds) * 1000;
      if (millisToNextMinute < 500) millisToNextMinute += 60000;
      vTaskDelay(millisToNextMinute / portTICK_PERIOD_MS);
      timeClient.update();
      static int lastDay = -1;
      int currentDay = (timeClient.getDay() + 6) % 7;
      xSemaphoreTake(alarmMutex, portMAX_DELAY);
      if(lastDay != -1 && currentDay != lastDay) {
        for (int i = 0; i < alarmCount; ++i) {
          alarms[i].hasRungToday = false;
        }
      }
      lastDay = currentDay;
      String currentTime = timeClient.getFormattedTime().substring(0, 5);
      bool changesMade = false;
      for (int i = 0; i < alarmCount; ++i) {
        if (alarms[i].active && alarms[i].days[currentDay] && !alarms[i].hasRungToday && String(alarms[i].time) <= currentTime) {
          triggeredAlarmTime = String(alarms[i].time);
          alarms[i].hasRungToday = true;
          changesMade = true;
        }
      }
      xSemaphoreGive(alarmMutex);
      if(changesMade){
        saveAlarmsToEEPROM();
      }
    } else {
        vTaskDelay(5000 / portTICK_PERIOD_MS);
    }
  }
}

void setup() {
  Serial.begin(115200);
  alarmMutex = xSemaphoreCreateMutex();
  if (!EEPROM.begin(EEPROM_SIZE)) { return; }
  WiFi.mode(WIFI_OFF); delay(100);
  WifiCredentials creds;
  bool credsValid = loadWifiCredentials(creds);
  bool connected = false;
  if (credsValid) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(creds.ssid, creds.password);
    int connect_timeout = 20; // 10 detik timeout
    while (WiFi.status() != WL_CONNECTED && connect_timeout > 0) {
      delay(500); connect_timeout--;
    }
    if (WiFi.status() == WL_CONNECTED) {
      connected = true;
    }
  }
  if (connected) {
    timeClient.begin();
    if (MDNS.begin("alarm")) {}
  } else {
    WiFi.mode(WIFI_AP);
    IPAddress apIP(192, 168, 4, 1);
    WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
    WiFi.softAP("AlarmSekolah-Setup");
    if (MDNS.begin("alarm")) {}
  }
  loadAlarmsFromEEPROM();
  server.on("/", HTTP_GET, handleRoot);
  server.on("/wifi", HTTP_GET, handleWifiPage);
  server.on("/time", HTTP_GET, handleTime);
  server.on("/check-events", HTTP_GET, handleCheckEvents);
  server.on("/savewifi", HTTP_POST, handleSaveWifi);
  server.on("/erase", HTTP_POST, handleEraseWifi);
  server.on("/restart", HTTP_POST, handleRestart);
  server.on("/reset-status", HTTP_GET, handleResetStatus);
  server.on("/add", HTTP_POST, handleAdd);
  server.on("/edit", HTTP_POST, handleEdit);
  server.on("/delete", HTTP_GET, handleDelete);
  server.onNotFound(handleNotFound);
  server.begin();

  xTaskCreatePinnedToCore(
    alarmCheckTask, "AlarmTask", 4096, NULL, 2, NULL, 1
  );
}

void loop() {
  server.handleClient();
  vTaskDelay(5);
}