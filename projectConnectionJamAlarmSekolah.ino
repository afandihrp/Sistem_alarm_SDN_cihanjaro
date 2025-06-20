#include <WiFi.h>
#include <WebServer.h>
#include <EEPROM.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <ESPmDNS.h> // Tambahkan library mDNS

WebServer server(80);
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "pool.ntp.org", 3600 * 7);

#define EEPROM_SIZE 512

struct Alarm {
  int id;
  char time[6];
  bool days[7];
  int soundFile;
  bool active;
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

void saveAlarmsToEEPROM() {
  EEPROM.put(0, alarmCount);
  for (int i = 0; i < alarmCount; ++i) {
    EEPROM.put(sizeof(int) + (i * sizeof(Alarm)), alarms[i]);
  }
  EEPROM.commit();
}

void loadAlarmsFromEEPROM() {
  EEPROM.get(0, alarmCount);
  if (alarmCount < 0 || alarmCount > MAX_ALARMS) { alarmCount = 0; }
  for (int i = 0; i < alarmCount; ++i) {
    EEPROM.get(sizeof(int) + (i * sizeof(Alarm)), alarms[i]);
  }
}

void saveWifiCredentials(const WifiCredentials& creds) {
  EEPROM.put(WIFI_CREDS_ADDR, creds);
  EEPROM.commit();
}

bool loadWifiCredentials(WifiCredentials& creds) {
  Serial.println("Membaca kredensial dari EEPROM...");
  EEPROM.get(WIFI_CREDS_ADDR, creds);
  if (creds.magic_number != MAGIC_NUMBER) {
    Serial.println(" -> Magic number EEPROM tidak valid. Kredensial dianggap kosong.");
    memset(&creds, 0, sizeof(WifiCredentials));
    return false;
  }
  Serial.println(" -> Magic number EEPROM valid. Kredensial dimuat.");
  return true;
}

String getCommonCSS() {
  return R"rawliteral(
  <style>
    :root {
      --primary-color: #007bff; --primary-hover: #0056b3; --background-color: #f4f7f6;
      --card-background: #ffffff; --text-color: #333; --border-color: #e0e0e0;
      --danger-color: #dc3545; --danger-hover: #c82333; --success-color: #28a745;
    }
    * { box-sizing: border-box; }
    body { font-family: 'Roboto', sans-serif; margin: 0; background-color: var(--background-color); color: var(--text-color); line-height: 1.6; }
    .container { padding: 15px; max-width: 800px; margin: 0 auto; }
    .card { background-color: var(--card-background); border-radius: 8px; box-shadow: 0 4px 6px rgba(0,0,0,0.1); padding: 20px; margin-bottom: 20px; }
    h1, h2 { margin-top: 0; color: var(--text-color); }
    h1 { text-align: center; }
    h2 { border-bottom: 2px solid var(--primary-color); padding-bottom: 10px; }
    label { font-weight: 500; margin-bottom: 5px; display: block; }
    input[type="time"], input[type="text"], input[type="password"], input[type="submit"], button, select, a.button {
      width: 100%; padding: 12px; border-radius: 5px; border: 1px solid var(--border-color); font-size: 1em; margin-top: 5px;
    }
    .button, .button-primary, input[type="submit"] { background-color: var(--primary-color); color: white; border: none; font-weight: 500; cursor: pointer; text-decoration: none; display: inline-block; text-align: center; }
    .button-primary:hover, input[type="submit"]:hover { background-color: var(--primary-hover); }
    .button-secondary { background-color: #6c757d; color: white; border: none; text-align: center; padding: 12px; border-radius: 5px; cursor: pointer; text-decoration: none; display: inline-block;}
    .button-secondary:hover { background-color: #5a6268; }
    .button-danger { background-color: var(--danger-color); color: white; border: none; text-align: center; cursor: pointer; text-decoration: none; display: inline-block;}
    .button-danger:hover { background-color: var(--danger-hover); }
    .form-actions { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin-top: 20px; }
    .message { padding: 10px; margin-bottom: 15px; border-radius: 5px; color: white; background-color: var(--success-color); }
    @media (min-width: 768px) { .container { padding: 30px; } }
  </style>
  )rawliteral";
}

String buildWifiPage() {
    WifiCredentials creds;
    loadWifiCredentials(creds);

    String html = R"rawliteral(
<!DOCTYPE HTML><html><head><title>Pengaturan WiFi</title><meta name="viewport" content="width=device-width, initial-scale=1">)rawliteral";
    html += getCommonCSS();
    html += R"rawliteral(
    <style>
      .wifi-status { font-style: italic; color: #555; margin-bottom: 15px; padding: 10px; background-color: #e9ecef; border-radius: 5px; }
      .action-buttons { margin-top: 20px; display: grid; gap: 10px; }
    </style>
    </head><body><div class="container">
    <h1>Pengaturan WiFi</h1>)rawliteral";

    if (server.hasArg("saved")) {
      html += "<div class='message'>Konfigurasi WiFi berhasil disimpan.</div>";
    }

    html += R"rawliteral(
    <div class="card wifi-config-card">
        <h2>Konfigurasi Jaringan</h2>
        <div class="wifi-status">
            Mode Saat Ini: <strong>)rawliteral";
            html += (WiFi.getMode() == WIFI_AP) ? "Access Point" : "Station";
            html += R"rawliteral(</strong><br>
            SSID Aktif: <strong>)rawliteral";
            html += (WiFi.getMode() == WIFI_AP) ? WiFi.softAPSSID() : WiFi.SSID();
            html += R"rawliteral(</strong>
        </div>
        <form action="/savewifi" method="post" id="wifiForm">
            <div>
                <label for="ssid">Nama Jaringan WiFi (SSID):</label>
                <input type="text" id="ssid" name="ssid" required value=")rawliteral";
                html += creds.ssid;
                html += R"rawliteral(" placeholder="Ketik nama WiFi di sini">
            </div>
            <div style="margin-top: 15px;">
                <label for="password">Password WiFi:</label>
                <input type="text" id="password" name="password" placeholder="Ketik password baru (biarkan kosong jika tidak berubah)">
            </div>
            <div style="margin-top: 20px;">
                <input type="submit" value="Simpan Konfigurasi">
            </div>
        </form>
    </div>
    <div class="card action-buttons">
        <h2>Aksi Lainnya</h2>
        <button type="button" id="restartBtn" class="button button-primary">Restart ESP32 untuk Terapkan Perubahan</button>
        <button type="button" id="eraseBtn" class="button button-danger">Hapus Konfigurasi Tersimpan</button>
    </div>
    <div style="text-align: center; margin-top: 20px;">
      <a href="/" class="button-secondary">Kembali ke Alarm</a>
    </div>
    </div>
    <script>
      document.getElementById('restartBtn').addEventListener('click', function() {
        if (confirm('Anda yakin ingin me-restart ESP32? Perubahan yang belum disimpan akan hilang.')) {
          document.body.innerHTML = '<div class="container"><h1>Merestart...</h1><p>Perangkat sedang dimulai ulang.</p></div>';
          fetch('/restart', { method: 'POST' });
        }
      });
      document.getElementById('eraseBtn').addEventListener('click', function() {
        if (confirm('PERINGATAN: Anda yakin ingin MENGHAPUS SEMUA konfigurasi WiFi yang tersimpan? Perangkat akan restart.')) {
          document.body.innerHTML = '<div class="container"><h1>Menghapus Konfigurasi...</h1><p>Perangkat sedang direset dan akan dimulai ulang.</p></div>';
          fetch('/erase', { method: 'POST' });
        }
      });
    </script>
    </body></html>)rawliteral";
    return html;
}

String buildHtmlPage() {
    String html = R"rawliteral(
<!DOCTYPE HTML><html><head><title>Alarm Sekolah</title><meta name="viewport" content="width=device-width, initial-scale=1">)rawliteral";
    html += getCommonCSS();
    html += R"rawliteral(
    <style>
      .clock { font-size: 2.5em; font-weight: 700; text-align: center; margin-bottom: 20px; color: var(--primary-color); letter-spacing: 2px; }
      .day-selector { display: flex; flex-wrap: wrap; gap: 10px; margin: 15px 0; }
      .day-selector label { display: flex; align-items: center; gap: 5px; background-color: #f0f0f0; padding: 8px 12px; border-radius: 20px; cursor: pointer; font-weight: 400; margin-bottom: 0; }
      .day-selector input[type="checkbox"] { display: none; }
      .day-selector input[type="checkbox"]:checked + span { color: var(--primary-color); font-weight: 700; }
      table { width: 100%; border-collapse: collapse; }
      table tr { display: block; background-color: var(--card-background); border: 1px solid var(--border-color); border-radius: 8px; padding: 15px; margin-bottom: 15px; }
      table td { display: block; text-align: right; padding-left: 50%; position: relative; border-bottom: 1px dotted var(--border-color); margin-bottom: 10px; }
      table td:last-child { border-bottom: none; margin-bottom: 0; }
      table td::before { content: attr(data-label); position: absolute; left: 0; width: 45%; padding-right: 10px; font-weight: bold; text-align: left; }
      .actions a { text-decoration: none; padding: 6px 10px; border-radius: 5px; color: white; margin: 0 5px; font-size: 0.9em; }
      .action-edit { background-color: #28a745; } .action-edit:hover { background-color: #218838; }
      .action-delete { background-color: var(--danger-color); } .action-delete:hover { background-color: var(--danger-hover); }
      @media (min-width: 768px) {
        table thead { display: table-header-group; } table tr { display: table-row; border: 0; border-bottom: 1px solid var(--border-color); border-radius: 0; padding: 0; }
        table td { display: table-cell; text-align: left; padding: 12px; position: static; padding-left: 12px; border: none; }
        table td::before { display: none; } .actions { text-align: right !important; }
      }
    </style>
    </head><body><div class="container">
    <h1>Alarm Sekolah</h1>
    <div class="card">
        <div id="clock" class="clock">Memuat...</div>
        <a href="/wifi" class="button-primary" style="width:100%; text-align:center;">Pengaturan WiFi</a>
    </div>

    <div class="card alarm-form-card">
      <h2 id="form-title">Tambah Alarm Baru</h2>
      <form id="alarmForm" action="/add" method="post">
        <input type="hidden" id="alarmId" name="id" value="-1">
        <div><label for="time">Waktu Alarm:</label><input type="time" id="time" name="time" required></div>
        <div class="day-selector">
          <label><input type="checkbox" name="day" value="0"><span>Sen</span></label><label><input type="checkbox" name="day" value="1"><span>Sel</span></label>
          <label><input type="checkbox" name="day" value="2"><span>Rab</span></label><label><input type="checkbox" name="day" value="3"><span>Kam</span></label>
          <label><input type="checkbox" name="day" value="4"><span>Jum</span></label><label><input type="checkbox" name="day" value="5"><span>Sab</span></label>
          <label><input type="checkbox" name="day" value="6"><span>Min</span></label>
        </div>
        <div><label for="sound">Pilih Nada Alarm:</label><select id="sound" name="sound">)rawliteral";
          for (int s = 1; s <= 15; s++) { html += "<option value='" + String(s) + "'>Nada " + String(s) + "</option>"; }
    html += R"rawliteral(</select></div>
        <div class="form-actions"><input type="submit" value="Simpan Alarm"><button type="button" class="button-secondary" onclick="resetForm()">Batal</button></div>
      </form>
    </div>

    <div class="alarm-list-card">
      <h2>Daftar Alarm</h2>
      <table><thead><tr><th>Waktu</th><th>Hari</th><th>Nada</th><th>Aksi</th></tr></thead><tbody>
    )rawliteral";
    String tableRows = "";
    const char* dayNames[] = {"Sen", "Sel", "Rab", "Kam", "Jum", "Sab", "Min"};
    for (int i = 0; i < alarmCount; ++i) {
      tableRows += "<tr><td data-label='Waktu'>" + String(alarms[i].time) + "</td><td data-label='Hari'>";
      String daysStr = "", daysIndices = "";
      for (int j = 0; j < 7; ++j) {
        if (alarms[i].days[j]) {
          if (!daysStr.isEmpty()) { daysStr += ", "; daysIndices += ","; }
          daysStr += dayNames[j]; daysIndices += String(j);
        }
      }
      if(daysStr.isEmpty()) daysStr = "Tidak ada";
      tableRows += daysStr + "</td>";
      tableRows += "<td data-label='Nada'>Nada " + String(alarms[i].soundFile) + "</td>";
      tableRows += "<td data-label='Aksi' class='actions'>";
      tableRows += "<a href='#' class='action-edit' onclick='editAlarm(" + String(alarms[i].id) + ", \"" + String(alarms[i].time) + "\", \"" + daysIndices + "\", " + String(alarms[i].soundFile) + ")'>Edit</a>";
      tableRows += "<a href='/delete?id=" + String(alarms[i].id) + "' class='action-delete' onclick='return confirm(\"Yakin ingin menghapus alarm ini?\")'>Hapus</a>";
      tableRows += "</td></tr>";
    }
    html += tableRows;
    html += R"rawliteral(
        </tbody></table></div></div>
    <script>)rawliteral";

    html += "const serverAlarms = [";
    for (int i = 0; i < alarmCount; i++) {
        if (alarms[i].active) {
            html += "{time:\"" + String(alarms[i].time) + "\",days:[";
            for (int j = 0; j < 7; j++) {
                html += String(alarms[i].days[j]);
                if (j < 6) html += ",";
            }
            html += "]}";
            if (i < alarmCount - 1) {
                html += ",";
            }
        }
    }
    html += "];";

    html += R"rawliteral(
      let lastTriggeredKey = '';
      function checkClientAlarms() {
        const now = new Date();
        const hours = String(now.getHours()).padStart(2, '0');
        const minutes = String(now.getMinutes()).padStart(2, '0');
        const currentTime = `${hours}:${minutes}`;
        const currentDay = (now.getDay() + 6) % 7; 
        const currentKey = `${currentTime}-${currentDay}`;
        for (const alarm of serverAlarms) {
          if (alarm.time === currentTime && alarm.days[currentDay]) {
            if (currentKey !== lastTriggeredKey) {
              alert(`Alarm pukul ${alarm.time} nyala!`);
              lastTriggeredKey = currentKey;
            }
            break;
          }
        }
        if (lastTriggeredKey.split('-')[0] !== currentTime) {
            lastTriggeredKey = '';
        }
      }
      setInterval(checkClientAlarms, 1000);

      function updateClock() { fetch('/time').then(response => response.text()).then(data => { if(data) document.getElementById('clock').innerText = data; }).catch(err => console.log('Gagal update jam')); }
      setInterval(updateClock, 1000);
      function editAlarm(id, time, days, sound) {
        document.getElementById('form-title').innerText = 'Edit Alarm'; document.getElementById('alarmForm').action = '/edit';
        document.getElementById('alarmId').value = id; document.getElementById('time').value = time; document.getElementById('sound').value = sound;
        const dayCheckboxes = document.querySelectorAll('.day-selector input[type="checkbox"]');
        dayCheckboxes.forEach(cb => cb.checked = false); const daysArray = days.split(',');
        if (days) { dayCheckboxes.forEach((cb, index) => { if(daysArray.includes(String(index))) { cb.checked = true; } }); }
        window.scrollTo({ top: 0, behavior: 'smooth' });
      }
      function resetForm() {
        document.getElementById('form-title').innerText = 'Tambah Alarm Baru'; document.getElementById('alarmForm').action = '/add';
        document.getElementById('alarmForm').reset(); document.getElementById('alarmId').value = -1; document.getElementById('sound').value = 1;
      }
      document.getElementById('alarmForm').addEventListener('submit', function(event) {
        const checkedDays = document.querySelectorAll('.day-selector input[type="checkbox"]:checked');
        if (checkedDays.length === 0) { alert('Anda harus memilih setidaknya satu hari alarm.'); event.preventDefault(); }
      });
    </script>
    </body></html>)rawliteral";
    return html;
}

void handleRoot() { server.send(200, "text/html", buildHtmlPage()); }
void handleWifiPage() { server.send(200, "text/html", buildWifiPage()); }
void handleTime() {
  if (WiFi.getMode() == WIFI_STA && WiFi.status() == WL_CONNECTED) {
    timeClient.update();
    server.send(200, "text/plain", timeClient.getFormattedTime());
  } else { server.send(200, "text/plain", "Mode Setup"); }
}
void handleSaveWifi() {
  Serial.println("\n[HTTP] Menerima permintaan untuk menyimpan kredensial WiFi...");
  if (server.hasArg("ssid")) {
    WifiCredentials creds;
    loadWifiCredentials(creds); 
    
    creds.magic_number = MAGIC_NUMBER;
    strncpy(creds.ssid, server.arg("ssid").c_str(), sizeof(creds.ssid));
    if (String(server.arg("password")).length() > 0 || strlen(creds.ssid) != strlen(server.arg("ssid").c_str())) {
      strncpy(creds.password, server.arg("password").c_str(), sizeof(creds.password));
    }
    
    Serial.print("  -> SSID untuk disimpan: ["); Serial.print(creds.ssid); Serial.println("]");
    Serial.println("Menyimpan kredensial ke EEPROM...");
    saveWifiCredentials(creds);
    Serial.println("Kredensial disimpan.");
    
    server.sendHeader("Location", "/wifi?saved=1");
    server.send(302, "text/plain", "Found");
  } else { 
    server.send(400, "text/plain", "Bad Request"); 
  }
}
void handleEraseWifi() {
  Serial.println("\n[HTTP] Menerima permintaan untuk MENGHAPUS kredensial WiFi...");
  server.send(200, "text/plain", "ERASING");
  delay(100);

  for (int i = 0; i < sizeof(WifiCredentials); i++) {
    EEPROM.write(WIFI_CREDS_ADDR + i, 0);
  }
  EEPROM.commit();
  Serial.println("EEPROM telah dihapus. Merestart...");
  delay(1000);
  ESP.restart();
}
void handleRestart() {
  Serial.println("\n[HTTP] Menerima permintaan untuk RESTART...");
  server.send(200, "text/plain", "RESTARTING");
  delay(100);
  ESP.restart();
}
void handleAdd() {
  if (alarmCount < MAX_ALARMS && server.hasArg("time") && server.hasArg("sound") && server.hasArg("day")) {
    int nextId = (alarmCount == 0) ? 1 : alarms[alarmCount - 1].id + 1;
    alarms[alarmCount].id = nextId;
    strncpy(alarms[alarmCount].time, server.arg("time").c_str(), 5); alarms[alarmCount].time[5] = '\0';
    alarms[alarmCount].soundFile = server.arg("sound").toInt();
    for(int i=0; i<7; ++i) alarms[alarmCount].days[i] = false;
    for(int i=0; i<server.args(); i++){ if(server.argName(i) == "day") { alarms[alarmCount].days[server.arg(i).toInt()] = true; } }
    alarms[alarmCount].active = true; alarmCount++; saveAlarmsToEEPROM();
  }
  server.sendHeader("Location", "/"); server.send(302, "text/plain", "");
}
void handleEdit() {
  if (server.hasArg("id") && server.hasArg("time") && server.hasArg("sound") && server.hasArg("day")) {
    int id = server.arg("id").toInt();
    for (int i = 0; i < alarmCount; ++i) {
      if (alarms[i].id == id) {
        strncpy(alarms[i].time, server.arg("time").c_str(), 5); alarms[i].time[5] = '\0';
        alarms[i].soundFile = server.arg("sound").toInt();
        for(int j=0; j<7; ++j) alarms[i].days[j] = false;
        for(int j=0; j<server.args(); j++){ if(server.argName(j) == "day") { alarms[i].days[server.arg(j).toInt()] = true; } }
        saveAlarmsToEEPROM(); break;
      }
    }
  }
  server.sendHeader("Location", "/"); server.send(302, "text/plain", "");
}
void handleDelete() {
  if (server.hasArg("id")) {
    int id = server.arg("id").toInt();
    for (int i = 0; i < alarmCount; ++i) {
      if (alarms[i].id == id) {
        for (int j = i; j < alarmCount - 1; ++j) { alarms[j] = alarms[j + 1]; }
        alarmCount--; saveAlarmsToEEPROM(); break;
      }
    }
  }
  server.sendHeader("Location", "/"); server.send(302, "text/plain", "");
}
void handleNotFound(){ server.send(404, "text/plain", "404: Not found"); }

void setup() {
  Serial.begin(115200);
  Serial.println("\n\n--- MEMULAI ESP32 ALARM SEKOLAH ---");

  if (!EEPROM.begin(EEPROM_SIZE)) { Serial.println("KRITIS: Gagal menginisialisasi EEPROM!"); return; }
  
  WiFi.mode(WIFI_OFF); delay(100);

  WifiCredentials creds;
  bool credsValid = loadWifiCredentials(creds);
  bool connected = false;

  if (credsValid) {
    Serial.println("--- Mencoba Koneksi dengan Kredensial Tersimpan ---");
    Serial.print("  -> SSID: ["); Serial.print(creds.ssid); Serial.println("]");
    Serial.print("  -> Password tersimpan dengan panjang: "); Serial.println(strlen(creds.password));

    WiFi.mode(WIFI_STA);
    WiFi.begin(creds.ssid, creds.password);
    
    Serial.print("Menunggu koneksi");
    int connect_timeout = 20;
    while (WiFi.status() != WL_CONNECTED && connect_timeout > 0) {
      Serial.print("."); delay(500); connect_timeout--;
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
      connected = true;
    }
  }

  if (connected) {
    Serial.println("\n>>> KONEKSI BERHASIL! <<<");
    Serial.print("Alamat IP: "); Serial.println(WiFi.localIP());
    timeClient.begin();
    if (MDNS.begin("alarm")) {
      Serial.println("MDNS responder dimulai. Akses di http://alarm.local");
    }
  } else {
    Serial.println("\n>>> KONEKSI GAGAL atau TIDAK ADA KREDENSIAL! <<<");
    Serial.println("Memulai Mode Access Point (AP)...");
    WiFi.mode(WIFI_AP);
    IPAddress apIP(192, 168, 4, 1);
    WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
    WiFi.softAP("AlarmSekolah-Setup");
    Serial.print("Hubungkan ke WiFi 'AlarmSekolah-Setup' dan buka IP atau http://alarm.local\nAlamat IP AP: ");
    Serial.println(WiFi.softAPIP());
    if (MDNS.begin("alarm")) {
      Serial.println("MDNS responder dimulai.");
    }
  }

  loadAlarmsFromEEPROM();
  Serial.println("Data alarm dimuat.");
  
  server.on("/", HTTP_GET, handleRoot);
  server.on("/wifi", HTTP_GET, handleWifiPage);
  server.on("/time", HTTP_GET, handleTime);
  server.on("/savewifi", HTTP_POST, handleSaveWifi);
  server.on("/erase", HTTP_POST, handleEraseWifi);
  server.on("/restart", HTTP_POST, handleRestart);
  server.on("/add", HTTP_POST, handleAdd);
  server.on("/edit", HTTP_POST, handleEdit);
  server.on("/delete", HTTP_GET, handleDelete);
  server.onNotFound(handleNotFound);

  server.begin();
  Serial.println("HTTP server dimulai.");
}

void loop() {
  server.handleClient();
  if (WiFi.getMode() == WIFI_STA && WiFi.status() == WL_CONNECTED) {
    static int lastMinute = -1;
    timeClient.update();
    if (timeClient.getMinutes() != lastMinute) {
      lastMinute = timeClient.getMinutes();
      int currentDay = (timeClient.getDay() + 6) % 7; 
      String currentTime = timeClient.getFormattedTime().substring(0, 5);
      for (int i = 0; i < alarmCount; ++i) {
        if (alarms[i].active && alarms[i].days[currentDay] && currentTime == String(alarms[i].time)) {
          Serial.print("[ALARM SERVER] Waktu: "); Serial.print(alarms[i].time);
          Serial.print(", Hari: "); Serial.print(currentDay);
          Serial.print(", Mainkan nada nomor: "); Serial.println(alarms[i].soundFile);
        }
      }
    }
  }
}