// --- Pustaka ---
#include <WiFi.h>
#include <WebServer.h>
#include <EEPROM.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <ESPmDNS.h>
#include <time.h>
#include <Wire.h>             // Untuk komunikasi I2C
#include "RTClib.h"           // Pustaka untuk RTC DS3231

// --- Objek & Definisi Global ---
WebServer server(80);
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "pool.ntp.org", 3600 * 7); // GMT+7
SemaphoreHandle_t alarmMutex;
RTC_DS3231 rtc;               // Objek untuk RTC DS3231

// --- Variabel Global ---
bool useNTP = true;           // true untuk NTP (Online), false untuk RTC (Offline)
String triggeredAlarmTime = "";

// --- Definisi EEPROM ---
#define EEPROM_SIZE 512
#define WIFI_CREDS_ADDR 400
#define EEPROM_ADDR_USE_NTP 500 // Alamat untuk menyimpan mode jam
const uint32_t MAGIC_NUMBER = 0xDEADBEEF;

// --- Struktur Data ---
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

// --- Fungsi EEPROM ---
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

void saveTimeMode() {
  EEPROM.writeBool(EEPROM_ADDR_USE_NTP, useNTP);
  EEPROM.commit();
}

void loadTimeMode() {
  if (EEPROM.read(EEPROM_ADDR_USE_NTP) == 0xFF) { 
    useNTP = true; 
  } else {
    useNTP = EEPROM.readBool(EEPROM_ADDR_USE_NTP);
  }
}

// --- Fungsi CSS Lengkap ---
String getModernCSS() {
  return R"rawliteral(
  <style>
    @import url('https://fonts.googleapis.com/css2?family=Poppins:wght@400;500;600;700&display=swap');
    :root { --bg-color: #121212; --surface-color: #242424; --primary-color: #bb86fc; --primary-variant: #3700b3; --secondary-color: #03dac6; --text-color: #e0e0e0; --text-headline: #ffffff; --danger-color: #cf6679; --success-color: #4CAF50; --warning-color: #ffc107; --border-color: rgba(255, 255, 255, 0.12); }
    * { margin: 0; padding: 0; box-sizing: border-box; }
    body { font-family: 'Poppins', sans-serif; background-color: var(--bg-color); color: var(--text-color); line-height: 1.6; -webkit-font-smoothing: antialiased; -moz-osx-font-smoothing: grayscale; }
    .container { padding: 30px 15px; max-width: 1200px; margin: 0 auto; }
    h1, h2 { color: var(--text-headline); font-weight: 700; }
    h1 { text-align: center; font-size: 2.5em; margin-bottom: 30px; display: flex; align-items: center; justify-content: center; gap: 15px; }
    h2 { font-size: 1.5em; margin-bottom: 20px; border-bottom: 2px solid var(--primary-color); padding-bottom: 10px; }
    .card { background-color: var(--surface-color); border-radius: 12px; padding: 25px; margin-bottom: 25px; border: 1px solid var(--border-color); box-shadow: 0 8px 24px rgba(0,0,0,0.3); transition: transform 0.2s ease-in-out, box-shadow 0.2s ease-in-out; }
    .card:hover { transform: translateY(-4px); box-shadow: 0 12px 28px rgba(0,0,0,0.4); }
    .main-grid { display: grid; grid-template-columns: 1fr; gap: 25px; }
    @media (min-width: 992px) { .main-grid { grid-template-columns: 400px 1fr; } .container { padding: 30px 20px; } }
    label { font-weight: 500; margin-bottom: 8px; display: block; color: var(--text-headline); }
    .input-wrapper { position: relative; }
    input[type="time"], input[type="date"], input[type="text"], input[type="password"], select { width: 100%; padding: 12px 15px; border-radius: 8px; border: 1px solid var(--border-color); background-color: var(--bg-color); color: var(--text-color); font-size: 1em; transition: all 0.2s ease; }
    input[type="time"]:focus, input[type="date"]:focus, input[type="text"]:focus, input[type="password"]:focus, select:focus { outline: none; border-color: var(--primary-color); box-shadow: 0 0 0 3px rgba(187, 134, 252, 0.3); }
    .password-toggle { position: absolute; top: 50%; right: 15px; transform: translateY(-50%); cursor: pointer; color: var(--text-color); }
    .clock { font-size: 3.5em; font-weight: 700; text-align: center; color: var(--text-headline); letter-spacing: 3px; text-shadow: 0 0 15px rgba(187, 134, 252, 0.4); margin-bottom: 10px; }
    .date-display { font-size: 1.1em; font-weight: 500; text-align: center; color: var(--text-color); margin-top: -10px; margin-bottom: 25px; }
    .mode-switcher { display: flex; align-items: center; justify-content: center; gap: 15px; margin-bottom: 20px; }
    .mode-switcher span { font-size: 1.1em; font-weight: 500; }
    .switch { position: relative; display: inline-block; width: 60px; height: 34px; }
    .switch input { opacity: 0; width: 0; height: 0; }
    .slider { position: absolute; cursor: pointer; top: 0; left: 0; right: 0; bottom: 0; background-color: #4A4A4A; transition: .4s; border-radius: 34px; }
    .slider:before { position: absolute; content: ""; height: 26px; width: 26px; left: 4px; bottom: 4px; background-color: white; transition: .4s; border-radius: 50%; }
    input:checked + .slider { background-color: var(--primary-color); }
    input:focus + .slider { box-shadow: 0 0 1px var(--primary-color); }
    input:checked + .slider:before { transform: translateX(26px); }
    .day-selector { display: flex; justify-content: space-between; gap: 5px; margin: 20px 0; }
    .day-selector label { flex: 1; text-align: center; border: 1px solid var(--border-color); border-radius: 8px; cursor: pointer; transition: all 0.2s ease; background-color: transparent; padding: 0; overflow: hidden; }
    .day-selector label:hover { border-color: var(--primary-color); }
    .day-selector span { display: block; padding: 10px 5px; color: var(--text-color); font-weight: 500; transition: all 0.2s ease; }
    .day-selector input[type="checkbox"] { display: none; }
    .day-selector input[type="checkbox"]:checked + span { background-color: var(--primary-color); color: var(--bg-color); font-weight: 700; }
    .button, input[type="submit"] { width: 100%; padding: 12px; border-radius: 8px; border: 1px solid transparent; font-size: 1em; font-weight: 600; cursor: pointer; transition: all 0.2s ease; text-decoration: none; display: inline-block; text-align: center; }
    .button:hover, input[type="submit"]:hover { transform: translateY(-2px); }
    .button-primary, input[type="submit"] { background-color: var(--primary-color); color: var(--bg-color); border-color: var(--primary-color); }
    .button-primary:hover, input[type="submit"]:hover { box-shadow: 0 4px 15px rgba(187, 134, 252, 0.3); background-color: var(--secondary-color); border-color: var(--secondary-color); }
    .button-secondary { background-color: var(--surface-color); border: 1px solid var(--border-color); color: var(--secondary-color); }
    .button-secondary:hover { background-color: var(--secondary-color); color: var(--bg-color); border-color: var(--secondary-color); box-shadow: 0 4px 15px rgba(3, 218, 198, 0.3); }
    .button-danger { background-color: var(--danger-color); color: var(--text-headline); border-color: var(--danger-color); }
    .button-danger:hover { box-shadow: 0 4px 15px rgba(207, 102, 121, 0.4); opacity: 0.9; }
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
    @media (max-width: 768px) { thead { display: none; } tr.list-item { display: block; padding: 15px; margin-bottom: 15px; border: 1px solid var(--border-color); } td { display: block; text-align: right; position: relative; padding: 10px 0; border-bottom: 1px solid var(--border-color); } td:last-child { border-bottom: none; } td::before { content: attr(data-label); position: absolute; left: 0; font-weight: 600; color: var(--text-headline); } }
    @media (min-width: 768px) { tr.list-item td:not(:last-child) { border-right: 1px solid var(--border-color); } }
    .toast-container { position: fixed; top: 20px; right: 20px; z-index: 1000; }
    .toast { display: flex; align-items: center; padding: 15px 20px; margin-bottom: 10px; color: var(--text-headline); border-radius: 8px; box-shadow: 0 4px 12px rgba(0,0,0,0.2); opacity: 0; transform: translateX(100%); transition: all 0.4s ease-in-out; }
    .toast.show { opacity: 1; transform: translateX(0); }
    .toast.success { background-color: var(--secondary-color); color: var(--bg-color); }
    .toast.error { background-color: var(--danger-color); }
    .toast.info { background-color: var(--primary-color); color: var(--bg-color);}
    .toast i { margin-right: 10px; font-size: 1.2em; }
  </style>
  )rawliteral";
}

// --- Fungsi Pembangun Halaman HTML Utama ---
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
            <div id="date" class="date-display"></div>
            <div class="mode-switcher">
                <span style="color: #FFC107;"><i class="fa-solid fa-satellite-dish"></i> Offline (RTC)</span>
                <label class="switch">
                    <input type="checkbox" id="timeModeSwitch" )rawliteral";
    if (useNTP) { html += " checked"; }
    html += R"rawliteral(>
                    <span class="slider"></span>
                </label>
                <span style="color: #03DAC6;"><i class="fa-solid fa-wifi"></i> Online (NTP)</span>
            </div>
            <a href="/wifi" class="button button-secondary"><i class="fa-solid fa-cogs"></i> Pengaturan WiFi</a>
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

        <div class="card">
            <h2><i class="fa-solid fa-stopwatch"></i> Atur Jam Offline (RTC)</h2>
            <form action="/set-rtc-manual" method="post" id="rtcForm">
                <div style="margin-top: 15px;">
                    <label for="rtc_date">Tanggal</label>
                    <input type="date" id="rtc_date" name="date" required>
                </div>
                <div style="margin-top: 15px;">
                    <label for="rtc_time">Waktu</label>
                    <input type="time" id="rtc_time" name="time" step="1" required>
                </div>
                <div style="margin-top: 25px;">
                    <input type="submit" value="Simpan Waktu Manual">
                </div>
            </form>
            <div style="text-align: center; margin: 20px 0 10px 0; font-weight: 500; color: var(--text-color);">ATAU</div>
            <button type="button" id="syncNtpBtn" class="button button-secondary"><i class="fa-solid fa-cloud-arrow-down"></i> Sync Jam dari Online (NTP)</button>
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
      tableRows += "<tr><td colspan='5' style='text-align:center; padding: 20px;'>Belum ada alarm. Silakan tambahkan.</td></tr>";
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
        tableRows += "<a href='/reset-status?id=" + String(tempAlarms[i].id) + "' class='action-reset' title='Reset Status' onclick='return confirm(\"Reset status alarm ini?\")'><i class='fa-solid fa-arrow-rotate-left'></i></a>";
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
    const container = document.getElementById('toast-container'); if(!container) return;
    const toast = document.createElement('div');
    const icons = { success: 'fa-check-circle', error: 'fa-times-circle', info: 'fa-info-circle' };
    toast.className = `toast ${type}`;
    toast.innerHTML = `<i class="fas ${icons[type]}"></i> ${message}`;
    container.appendChild(toast);
    setTimeout(() => toast.classList.add('show'), 10);
    setTimeout(() => { toast.classList.remove('show'); setTimeout(() => { if(container.contains(toast)) container.removeChild(toast); }, 500); }, 4000);
  }
  function pollServerForAlarms() { fetch('/check-events').then(response => response.json()).then(data => { if (data && data.alarm_time) { showToast('Waktunya alarm pukul ' + data.alarm_time + '!', 'info'); setTimeout(() => location.reload(), 1500); } }).catch(error => {}); }
  setInterval(pollServerForAlarms, 5000);
  function updateClock() { fetch('/time').then(response => response.text()).then(data => { if(data) document.getElementById('clock').innerText = data; }).catch(err => {}); }
  function updateDate() { fetch('/date').then(response => response.text()).then(data => { if(data) document.getElementById('date').innerText = data; }).catch(err => {}); }
  updateClock(); updateDate(); setInterval(updateClock, 1000); setInterval(updateDate, 30000);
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
  document.getElementById('timeModeSwitch').addEventListener('change', function() {
      const isChecked = this.checked;
      const newMode = isChecked ? 'Online (NTP)' : 'Offline (RTC)';
      showToast('Mengganti mode ke ' + newMode + '...', 'info');
      fetch('/set-time-mode?use_ntp=' + (isChecked ? '1' : '0')).then(response => { if (response.ok) { setTimeout(() => location.reload(), 1500); } else { showToast('Gagal mengganti mode.', 'error'); } });
  });
  document.getElementById('syncNtpBtn').addEventListener('click', function() {
      showToast('Menyinkronkan RTC dengan NTP...', 'info');
      fetch('/sync-rtc-ntp', { method: 'POST' })
          .then(response => response.json())
          .then(data => {
              if (data.success) {
                  showToast('Sinkronisasi RTC berhasil!', 'success');
                  setTimeout(() => location.reload(), 1500);
              } else {
                  showToast('NTP sedang tidak tersedia.', 'error');
              }
          })
          .catch(error => { showToast('Error saat sinkronisasi.', 'error'); });
  });
  document.addEventListener('DOMContentLoaded', function() {
    const params = new URLSearchParams(window.location.search);
    const status = params.get('status');
    if (status) {
      const messages = { add_ok: 'Alarm berhasil ditambahkan!', edit_ok: 'Alarm berhasil diperbarui!', delete_ok: 'Alarm berhasil dihapus!', reset_ok: 'Status alarm berhasil direset!', add_fail: 'Gagal menambah alarm.', no_time: 'Aksi gagal, tidak ada sumber waktu valid.', rtc_ok: 'Jam RTC berhasil diatur manual!', rtc_fail: 'Gagal mengatur jam RTC.', mode_changed: 'Mode jam berhasil diubah!' };
      const type = (status.includes('_ok') || status.includes('changed')) ? 'success' : 'error';
      if(messages[status]) showToast(messages[status], type);
      window.history.replaceState({}, document.title, "/");
    }
  });
  document.getElementById('alarmForm').addEventListener('submit', function(event) {
    const checkedDays = document.querySelectorAll('.day-selector input[type="checkbox"]:checked');
    if (checkedDays.length === 0) { showToast('Anda harus memilih setidaknya satu hari.', 'error'); event.preventDefault(); }
  });
</script>
</body></html>)rawliteral";
    return html;
}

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

// --- Definisi Semua Fungsi Handler ---

void handleRoot() { server.send(200, "text/html", buildHtmlPage()); }
void handleWifiPage() { server.send(200, "text/html", buildWifiPage()); }
void handleNotFound(){ server.send(404, "text/plain", "404: Not found"); }

void handleTime() {
  char timeBuffer[9];
  if (useNTP) {
    if (WiFi.status() == WL_CONNECTED) { server.send(200, "text/plain", timeClient.getFormattedTime()); } 
    else { server.send(200, "text/plain", "--:--:--"); }
  } else {
    DateTime now = rtc.now();
    sprintf(timeBuffer, "%02d:%02d:%02d", now.hour(), now.minute(), now.second());
    server.send(200, "text/plain", timeBuffer);
  }
}

void handleDate() {
  char dateBuffer[64];
  const char* days[] = {"Minggu", "Senin", "Selasa", "Rabu", "Kamis", "Jumat", "Sabtu"};
  const char* months[] = {"Januari", "Februari", "Maret", "April", "Mei", "Juni", "Juli", "Agustus", "September", "Oktober", "November", "Desember"};
  if (useNTP) {
    if (WiFi.status() == WL_CONNECTED) {
      time_t epochTime = timeClient.getEpochTime();
      struct tm* timeinfo = localtime(&epochTime);
      sprintf(dateBuffer, "%s, %d %s %d", days[timeinfo->tm_wday], timeinfo->tm_mday, months[timeinfo->tm_mon], 1900 + timeinfo->tm_year);
      server.send(200, "text/plain", dateBuffer);
    } else { server.send(200, "text/plain", "Tidak ada koneksi"); }
  } else {
    DateTime now = rtc.now();
    sprintf(dateBuffer, "%s, %d %s %d", days[now.dayOfTheWeek()], now.day(), months[now.month() - 1], now.year());
    server.send(200, "text/plain", dateBuffer);
  }
}

void handleSetTimeMode() {
  if (server.hasArg("use_ntp")) {
    useNTP = server.arg("use_ntp") == "1";
    saveTimeMode();
    server.sendHeader("Location", "/?status=mode_changed");
    server.send(302, "text/plain", "OK");
  } else { server.send(400, "text/plain", "Bad Request"); }
}

void handleSetRTCManual() {
  if (server.hasArg("date") && server.hasArg("time")) {
    String dateStr = server.arg("date");
    String timeStr = server.arg("time");
    int year, month, day, hour, minute, second;
    if (sscanf(dateStr.c_str(), "%d-%d-%d", &year, &month, &day) == 3 && sscanf(timeStr.c_str(), "%d:%d:%d", &hour, &minute, &second) == 3) {
      rtc.adjust(DateTime(year, month, day, hour, minute, second));
      server.sendHeader("Location", "/?status=rtc_ok");
      server.send(302, "text/plain", "OK");
      return;
    }
  }
  server.sendHeader("Location", "/?status=rtc_fail");
  server.send(302, "text/plain", "Failed");
}

void handleSyncRtcNtp() {
  // Waktu NTP dianggap valid jika lebih besar dari 1 Jan 2024 (epoch: 1704067200)
  if (WiFi.status() == WL_CONNECTED && timeClient.getEpochTime() > 1704067200) {
    rtc.adjust(DateTime(timeClient.getEpochTime()));
    server.send(200, "application/json", "{\"success\":true}");
  } else {
    server.send(200, "application/json", "{\"success\":false}");
  }
}

void handleCheckEvents() {
  xSemaphoreTake(alarmMutex, portMAX_DELAY);
  if (triggeredAlarmTime != "") {
    String jsonResponse = "{\"alarm_time\":\"" + triggeredAlarmTime + "\"}";
    server.send(200, "application/json", jsonResponse);
    triggeredAlarmTime = "";
  } else { server.send(200, "application/json", "{}"); }
  xSemaphoreGive(alarmMutex);
}

void handleSaveWifi() {
  if (server.hasArg("ssid")) {
    WifiCredentials creds;
    loadWifiCredentials(creds);
    creds.magic_number = MAGIC_NUMBER;
    strncpy(creds.ssid, server.arg("ssid").c_str(), sizeof(creds.ssid));
    if (server.arg("password").length() > 0) { strncpy(creds.password, server.arg("password").c_str(), sizeof(creds.password)); }
    saveWifiCredentials(creds);
    server.sendHeader("Location", "/wifi?status=saved");
    server.send(302, "text/plain", "Found");
  } else { server.send(400, "text/plain", "Bad Request"); }
}

void handleEraseWifi() {
  server.send(200, "text/plain", "ERASING");
  delay(100);
  for (int i = 0; i < sizeof(WifiCredentials); i++) { EEPROM.write(WIFI_CREDS_ADDR + i, 0); }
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
  time_t now_epoch = 0;
  if (useNTP && WiFi.status() == WL_CONNECTED) { now_epoch = timeClient.getEpochTime(); } 
  else if (!useNTP && !rtc.lostPower()) { now_epoch = rtc.now().unixtime(); }
  
  if (now_epoch == 0) {
    server.sendHeader("Location", "/?status=no_time");
    server.send(302, "text/plain", "No valid time source");
    return;
  }

  struct tm* timeinfo = localtime(&now_epoch);
  char currentTimeStr[6];
  sprintf(currentTimeStr, "%02d:%02d", timeinfo->tm_hour, timeinfo->tm_min);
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
    
    int currentDay = (timeinfo->tm_wday + 6) % 7;
    bool isScheduledForToday = false;
    for(int i=0; i<server.args(); i++){ if(server.argName(i) == "day" && server.arg(i).toInt() == currentDay) { isScheduledForToday = true; break; } }
    
    alarms[alarmCount].hasRungToday = (isScheduledForToday && newAlarmTime <= currentTimeStr);
    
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
        alarms[i].hasRungToday = false;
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
      if (alarms[i].id == id) { alarms[i].hasRungToday = false; break; }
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


// --- Task & Setup/Loop ---

void alarmCheckTask(void *pvParameters) {
  for(;;) {
    if (WiFi.status() == WL_CONNECTED) { timeClient.update(); }

    time_t now_epoch = 0;
    if (useNTP && WiFi.status() == WL_CONNECTED) { now_epoch = timeClient.getEpochTime(); } 
    else if (!useNTP && !rtc.lostPower()) { now_epoch = rtc.now().unixtime(); }

    if (now_epoch < 1704067200) { // Jika waktu belum valid (sebelum 1 Jan 2024), jangan lakukan apa-apa
      vTaskDelay(5000 / portTICK_PERIOD_MS); 
      continue; 
    }

    struct tm* timeinfo = localtime(&now_epoch);
    char currentTime[6];
    sprintf(currentTime, "%02d:%02d", timeinfo->tm_hour, timeinfo->tm_min);
    int currentDay = (timeinfo->tm_wday + 6) % 7;
    
    static int lastDay = -1;
    if(lastDay != -1 && currentDay != lastDay) {
      xSemaphoreTake(alarmMutex, portMAX_DELAY);
      for (int i = 0; i < alarmCount; ++i) { alarms[i].hasRungToday = false; }
      xSemaphoreGive(alarmMutex);
      saveAlarmsToEEPROM();
    }
    lastDay = currentDay;
    
    bool changesMade = false;
    xSemaphoreTake(alarmMutex, portMAX_DELAY);
    for (int i = 0; i < alarmCount; ++i) {
      if (alarms[i].active && alarms[i].days[currentDay] && !alarms[i].hasRungToday && strcmp(alarms[i].time, currentTime) == 0) {
        triggeredAlarmTime = String(alarms[i].time);
        alarms[i].hasRungToday = true;
        changesMade = true;
        Serial.print("ALARM BERBUNYI: "); Serial.println(alarms[i].time);
      }
    }
    xSemaphoreGive(alarmMutex);
    
    if(changesMade) { saveAlarmsToEEPROM(); }
    
    vTaskDelay(1000 / portTICK_PERIOD_MS);
  }
}

void setup() {
  Serial.begin(115200);
  alarmMutex = xSemaphoreCreateMutex();
  
  Wire.begin();
  if (!rtc.begin()) { Serial.println("Tidak dapat menemukan modul RTC DS3231!"); }
  if (rtc.lostPower()) { Serial.println("RTC kehilangan daya, waktu mungkin tidak akurat!"); }

  if (!EEPROM.begin(EEPROM_SIZE)) { return; }
  loadTimeMode();
  loadAlarmsFromEEPROM();

  WiFi.mode(WIFI_OFF); delay(100);
  WifiCredentials creds;
  bool credsValid = loadWifiCredentials(creds);
  if (credsValid) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(creds.ssid, creds.password);
    int connect_timeout = 20;
    while (WiFi.status() != WL_CONNECTED && connect_timeout > 0) { delay(500); connect_timeout--; }
  }
  
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.mode(WIFI_AP);
    IPAddress apIP(192, 168, 4, 1);
    WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
    WiFi.softAP("AlarmSekolah-Setup");
  }

  if (WiFi.status() == WL_CONNECTED) { timeClient.begin(); }
  if (MDNS.begin("alarm")) {}

  server.on("/", HTTP_GET, handleRoot);
  server.on("/wifi", HTTP_GET, handleWifiPage);
  server.on("/time", HTTP_GET, handleTime);
  server.on("/date", HTTP_GET, handleDate);
  server.on("/set-time-mode", HTTP_GET, handleSetTimeMode);
  server.on("/set-rtc-manual", HTTP_POST, handleSetRTCManual);
  server.on("/sync-rtc-ntp", HTTP_POST, handleSyncRtcNtp); // Endpoint baru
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

  xTaskCreatePinnedToCore(alarmCheckTask, "AlarmTask", 4096, NULL, 2, NULL, 1);
}

void loop() {
  server.handleClient();
  vTaskDelay(5);
}