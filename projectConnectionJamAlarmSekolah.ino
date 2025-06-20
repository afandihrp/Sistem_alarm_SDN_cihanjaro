#include <WiFi.h>
#include <WebServer.h>
#include <EEPROM.h>
#include <NTPClient.h>
#include <WiFiUdp.h>

// --- Konfigurasi Jaringan ---
const char* ssid = "BatuKhan";
const char* password = "momoygemoy";

// --- Inisialisasi Web Server ---
WebServer server(80);

// --- Konfigurasi NTP ---
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "pool.ntp.org", 3600 * 7); // GMT+7 (WIB)

// --- Konfigurasi EEPROM ---
#define EEPROM_SIZE 512 // Alokasikan 512 byte untuk EEPROM

// --- Struktur Data Alarm ---
struct Alarm {
  int id;
  char time[6]; // Format "HH:MM"
  bool days[7]; // [Sen, Sel, Rab, Kam, Jum, Sab, Min]
  bool active;
};

const int MAX_ALARMS = 20;
Alarm alarms[MAX_ALARMS];
int alarmCount = 0;

// --- Fungsi untuk mengelola EEPROM (tidak ada perubahan) ---
void saveAlarmsToEEPROM() {
  EEPROM.put(0, alarmCount);
  for (int i = 0; i < alarmCount; ++i) {
    EEPROM.put(sizeof(int) + (i * sizeof(Alarm)), alarms[i]);
  }
  EEPROM.commit();
}

void loadAlarmsFromEEPROM() {
  EEPROM.get(0, alarmCount);
  if (alarmCount < 0 || alarmCount > MAX_ALARMS) {
    alarmCount = 0;
  }
  for (int i = 0; i < alarmCount; ++i) {
    EEPROM.get(sizeof(int) + (i * sizeof(Alarm)), alarms[i]);
  }
}

// --- Fungsi untuk membangun Halaman HTML dengan CSS Baru ---
String buildHtmlPage() {
    String html = R"rawliteral(
<!DOCTYPE HTML><html>
<head>
  <title>Alarm Sekolah ESP32-C3</title>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <link rel="preconnect" href="https://fonts.googleapis.com">
  <link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
  <link href="https://fonts.googleapis.com/css2?family=Roboto:wght@400;500;700&display=swap" rel="stylesheet">
  <style>
    :root {
      --primary-color: #007bff;
      --primary-hover: #0056b3;
      --background-color: #f4f7f6;
      --card-background: #ffffff;
      --text-color: #333;
      --border-color: #e0e0e0;
      --danger-color: #dc3545;
      --danger-hover: #c82333;
    }
    * { box-sizing: border-box; }
    body {
      font-family: 'Roboto', -apple-system, BlinkMacSystemFont, 'Segoe UI', sans-serif;
      margin: 0;
      background-color: var(--background-color);
      color: var(--text-color);
      line-height: 1.6;
    }
    .container {
      padding: 15px;
      max-width: 800px;
      margin: 0 auto;
    }
    .card {
      background-color: var(--card-background);
      border-radius: 8px;
      box-shadow: 0 4px 6px rgba(0,0,0,0.1);
      padding: 20px;
      margin-bottom: 20px;
    }
    h1, h2 {
      margin-top: 0;
      color: var(--text-color);
    }
    h1 { text-align: center; }
    h2 { border-bottom: 2px solid var(--primary-color); padding-bottom: 10px; }
    .clock {
      font-size: 2.5em;
      font-weight: 700;
      text-align: center;
      margin-bottom: 20px;
      color: var(--primary-color);
      letter-spacing: 2px;
    }
    label { font-weight: 500; margin-bottom: 5px; display: block; }
    input[type="time"], input[type="submit"], button {
      width: 100%;
      padding: 12px;
      border-radius: 5px;
      border: 1px solid var(--border-color);
      font-size: 1em;
      transition: all 0.2s ease-in-out;
    }
    input[type="time"]:focus {
      border-color: var(--primary-color);
      box-shadow: 0 0 0 2px rgba(0,123,255,0.25);
      outline: none;
    }
    .day-selector {
      display: flex;
      flex-wrap: wrap;
      gap: 10px;
      margin: 15px 0;
    }
    .day-selector label {
      display: flex;
      align-items: center;
      gap: 5px;
      background-color: #f0f0f0;
      padding: 8px 12px;
      border-radius: 20px;
      cursor: pointer;
      font-weight: 400;
    }
    .day-selector input[type="checkbox"] { display: none; }
    .day-selector input[type="checkbox"]:checked + span { color: var(--primary-color); font-weight: 700; }
    .form-actions {
      display: grid;
      grid-template-columns: 1fr 1fr;
      gap: 10px;
      margin-top: 20px;
    }
    input[type="submit"], .button-primary {
      background-color: var(--primary-color);
      color: white;
      border: none;
      font-weight: 500;
      cursor: pointer;
    }
    input[type="submit"]:hover, .button-primary:hover {
      background-color: var(--primary-hover);
    }
    .button-secondary {
      background-color: #6c757d;
      color: white;
      border: none;
      text-align: center;
      padding: 12px;
      border-radius: 5px;
      text-decoration: none;
      font-size: 1em;
      cursor: pointer;
    }
    .button-secondary:hover { background-color: #5a6268; }
    
    /* Responsive Table */
    table { width: 100%; border-collapse: collapse; }
    table thead { display: none; } /* Hide headers on mobile */
    table tr {
      display: block;
      background-color: var(--card-background);
      border: 1px solid var(--border-color);
      border-radius: 8px;
      padding: 15px;
      margin-bottom: 15px;
    }
    table td {
      display: block;
      text-align: right;
      padding-left: 50%;
      position: relative;
      border-bottom: 1px dotted var(--border-color);
      margin-bottom: 10px;
    }
    table td:last-child { border-bottom: none; margin-bottom: 0; }
    table td::before {
      content: attr(data-label);
      position: absolute;
      left: 0;
      width: 45%;
      padding-right: 10px;
      font-weight: bold;
      text-align: left;
    }
    .actions a {
      text-decoration: none;
      padding: 6px 10px;
      border-radius: 5px;
      color: white;
      margin: 0 5px;
      font-size: 0.9em;
    }
    .action-edit { background-color: #28a745; }
    .action-edit:hover { background-color: #218838; }
    .action-delete { background-color: var(--danger-color); }
    .action-delete:hover { background-color: var(--danger-hover); }
    
    /* Desktop Styles */
    @media (min-width: 768px) {
      .container { padding: 30px; }
      table thead { display: table-header-group; }
      table tr { display: table-row; border: 0; border-bottom: 1px solid var(--border-color); border-radius: 0; padding: 0; }
      table td { display: table-cell; text-align: left; padding: 12px; position: static; padding-left: 12px; border: none; }
      table td::before { display: none; }
      .actions { text-align: right !important; }
    }
  </style>
</head>
<body>
  <div class="container">
    <h1>Alarm Sekolah</h1>
    <div class="card clock-card">
      <div id="clock" class="clock">Memuat...</div>
    </div>

    <div class="card alarm-form-card">
      <h2 id="form-title">Tambah Alarm Baru</h2>
      <form id="alarmForm" action="/add" method="post">
        <input type="hidden" id="alarmId" name="id" value="-1">
        <div>
          <label for="time">Waktu Alarm:</label>
          <input type="time" id="time" name="time" required>
        </div>
        <div class="day-selector">
          <label><input type="checkbox" name="day" value="0"><span>Sen</span></label>
          <label><input type="checkbox" name="day" value="1"><span>Sel</span></label>
          <label><input type="checkbox" name="day" value="2"><span>Rab</span></label>
          <label><input type="checkbox" name="day" value="3"><span>Kam</span></label>
          <label><input type="checkbox" name="day" value="4"><span>Jum</span></label>
          <label><input type="checkbox" name="day" value="5"><span>Sab</span></label>
          <label><input type="checkbox" name="day" value="6"><span>Min</span></label>
        </div>
        <div class="form-actions">
          <input type="submit" value="Simpan Alarm">
          <button type="button" class="button-secondary" onclick="resetForm()">Batal</button>
        </div>
      </form>
    </div>

    <div class="alarm-list-card">
      <h2>Daftar Alarm</h2>
      <table>
        <thead><tr><th>Waktu</th><th>Hari</th><th>Aksi</th></tr></thead>
        <tbody>
    )rawliteral";

    // Bangun baris tabel secara dinamis
    String tableRows = "";
    const char* dayNames[] = {"Sen", "Sel", "Rab", "Kam", "Jum", "Sab", "Min"};
    for (int i = 0; i < alarmCount; ++i) {
      // Perubahan: Tambahkan atribut data-label di sini
      tableRows += "<tr><td data-label='Waktu'>" + String(alarms[i].time) + "</td><td data-label='Hari'>";
      String daysStr = "", daysIndices = "";
      for (int j = 0; j < 7; ++j) {
        if (alarms[i].days[j]) {
          if (!daysStr.isEmpty()) { daysStr += ", "; daysIndices += ","; }
          daysStr += dayNames[j];
          daysIndices += String(j);
        }
      }
      if(daysStr.isEmpty()) daysStr = "Tidak ada";
      tableRows += daysStr + "</td><td data-label='Aksi' class='actions'>";
      tableRows += "<a href='#' class='action-edit' onclick='editAlarm(" + String(alarms[i].id) + ", \"" + String(alarms[i].time) + "\", \"" + daysIndices + "\")'>Edit</a>";
      tableRows += "<a href='/delete?id=" + String(alarms[i].id) + "' class='action-delete' onclick='return confirm(\"Yakin ingin menghapus alarm ini?\")'>Hapus</a>";
      tableRows += "</td></tr>";
    }
    
    html += tableRows;
    html += R"rawliteral(
        </tbody>
      </table>
    </div>
  </div>
<script>
  function updateClock() {
    fetch('/time').then(response => response.text()).then(data => { document.getElementById('clock').innerText = data; });
  }
  setInterval(updateClock, 1000);
  function editAlarm(id, time, days) {
    document.getElementById('form-title').innerText = 'Edit Alarm';
    document.getElementById('alarmForm').action = '/edit';
    document.getElementById('alarmId').value = id;
    document.getElementById('time').value = time;
    const dayCheckboxes = document.querySelectorAll('.day-selector input[type="checkbox"]');
    const daysArray = days.split(',');
    dayCheckboxes.forEach((cb, index) => { cb.checked = daysArray.includes(String(index)); });
    window.scrollTo({ top: 0, behavior: 'smooth' });
  }
  function resetForm() {
    document.getElementById('form-title').innerText = 'Tambah Alarm Baru';
    document.getElementById('alarmForm').action = '/add';
    document.getElementById('alarmForm').reset();
    document.getElementById('alarmId').value = -1;
  }
</script>
</body></html>
    )rawliteral";
    
    return html;
}

// --- Handler untuk Rute Web Server (tidak ada perubahan) ---
void handleRoot() {
  server.send(200, "text/html", buildHtmlPage());
}

void handleTime() {
  timeClient.update();
  server.send(200, "text/plain", timeClient.getFormattedTime());
}

void handleAdd() {
  if (alarmCount < MAX_ALARMS && server.hasArg("time")) {
    int nextId = (alarmCount == 0) ? 1 : alarms[alarmCount - 1].id + 1;
    alarms[alarmCount].id = nextId;
    strncpy(alarms[alarmCount].time, server.arg("time").c_str(), 5);
    alarms[alarmCount].time[5] = '\0';
    for(int i=0; i<7; ++i) alarms[alarmCount].days[i] = false;
    for(int i=0; i<server.args(); i++){
        if(server.argName(i) == "day") {
            alarms[alarmCount].days[server.arg(i).toInt()] = true;
        }
    }
    alarms[alarmCount].active = true;
    alarmCount++;
    saveAlarmsToEEPROM();
  }
  server.sendHeader("Location", "/");
  server.send(302, "text/plain", "");
}

void handleEdit() {
  if (server.hasArg("id") && server.hasArg("time")) {
    int id = server.arg("id").toInt();
    for (int i = 0; i < alarmCount; ++i) {
      if (alarms[i].id == id) {
        strncpy(alarms[i].time, server.arg("time").c_str(), 5);
        alarms[i].time[5] = '\0';
        for(int j=0; j<7; ++j) alarms[i].days[j] = false;
        for(int j=0; j<server.args(); j++){
          if(server.argName(j) == "day") {
            alarms[i].days[server.arg(j).toInt()] = true;
          }
        }
        saveAlarmsToEEPROM();
        break;
      }
    }
  }
  server.sendHeader("Location", "/");
  server.send(302, "text/plain", "");
}

void handleDelete() {
  if (server.hasArg("id")) {
    int id = server.arg("id").toInt();
    for (int i = 0; i < alarmCount; ++i) {
      if (alarms[i].id == id) {
        for (int j = i; j < alarmCount - 1; ++j) {
          alarms[j] = alarms[j + 1];
        }
        alarmCount--;
        saveAlarmsToEEPROM();
        break;
      }
    }
  }
  server.sendHeader("Location", "/");
  server.send(302, "text/plain", "");
}

void handleNotFound(){
  server.send(404, "text/plain", "404: Not found");
}

// --- Fungsi setup() dan loop() (tidak ada perubahan) ---
void setup() {
  Serial.begin(115200);
  if (!EEPROM.begin(EEPROM_SIZE)) {
    Serial.println("Gagal menginisialisasi EEPROM");
    return;
  }
  WiFi.begin(ssid, password);
  Serial.print("Menghubungkan ke WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nTerhubung ke WiFi");
  Serial.print("Alamat IP: ");
  Serial.println(WiFi.localIP());
  timeClient.begin();
  loadAlarmsFromEEPROM();
  server.on("/", HTTP_GET, handleRoot);
  server.on("/time", HTTP_GET, handleTime);
  server.on("/add", HTTP_POST, handleAdd);
  server.on("/edit", HTTP_POST, handleEdit);
  server.on("/delete", HTTP_GET, handleDelete);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println("HTTP server dimulai");
}

void loop() {
  server.handleClient();
  static int lastMinute = -1;
  timeClient.update();
  if (timeClient.getMinutes() != lastMinute) {
    lastMinute = timeClient.getMinutes();
    int currentDay = (timeClient.getDay() + 6) % 7; 
    String currentTime = timeClient.getFormattedTime().substring(0, 5);
    for (int i = 0; i < alarmCount; ++i) {
      if (alarms[i].active && alarms[i].days[currentDay] && currentTime == String(alarms[i].time)) {
        Serial.print("ALARM! Waktu: ");
        Serial.println(alarms[i].time);
        // Tambahkan kode untuk membunyikan buzzer di sini
      }
    }
  }
}