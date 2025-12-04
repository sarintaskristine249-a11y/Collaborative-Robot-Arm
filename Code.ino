#include <Arduino.h>
#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ESP32Servo.h>
#include <vector>
#include <sstream>

// ---------------- Servo setup ----------------
struct ServoPins {
  Servo servo;
  int servoPin;
  const char* servoName;
  int initialPosition;
};

std::vector<ServoPins> servoPins = {
  { Servo(), 27, "Base", 90 },
  { Servo(), 26, "Shoulder", 90 },
  { Servo(), 25, "Elbow", 90 },
  { Servo(), 33, "Arm", 90 },
  { Servo(), 32, "Gripper", 90 }
};

const int SERVO_COUNT = 5;

// ===== BUTTON & LED PINS =====
const int emergencyPin = 14;     // Emergency stop button (hardware)
const int resetPin     = 12;     // Reset / Start button (hardware)
const int emergencyLedPin = 16;  // Emergency LED
const int resetLedPin     = 17;  // Reset LED

bool emergencyActive = false;

// ---------------- Web Server ----------------
const char* ssid = "RobotArm";
const char* password = "12345678";

AsyncWebServer server(80);
AsyncWebSocket wsRobotArmInput("/RobotArmInput");

// ---------------- HTML (page includes JS to disable UI when EMG ON and show bubble on EMG OFF) ----------------
const char* htmlHomePage PROGMEM = R"HTML(
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
body{
  font-family: Arial;
  text-align: center;
  background: #0f1624;
  color: white;
}
.container{
  background: #111a2b;
  width: 420px;
  margin: auto;
  padding: 25px;
  border-radius: 20px;
}
h2{ margin-bottom:20px; }
/* SECTION ROW */
.row{
  display: flex;
  flex-direction: column;
  align-items: center;
  margin: 18px 0;
  width: 100%;
}
/* NAME LABEL */
.nameLabel{
  font-size: 18px;
  font-weight: bold;
  margin-bottom: 5px;
}
/* SLIDER ROW */
.slider-row{
  display: flex;
  align-items: center;
  width: 100%;
  gap: 10px;
  position: relative;
}
/* SLIDER */
.slider{
  -webkit-appearance: none;
  width: 100%;
  height: 16px;
  border-radius: 10px;
  background: #222;
  outline: none;
  box-shadow: 0 0 12px #00eaff, 0 0 20px #00eaff inset;
  position: relative;
}
/* Thumb styling */
.slider::-webkit-slider-thumb{
  -webkit-appearance: none;
  width: 40px;
  height: 40px;
  border-radius: 50%;
  background: #00eaff;
  cursor: pointer;
  box-shadow: 0 0 10px #00eaff;
  position: relative;
}
/* For Firefox */
.slider::-moz-range-thumb{
  width: 40px;
  height: 40px;
  border-radius: 50%;
  background: #00eaff;
  cursor: pointer;
  box-shadow: 0 0 10px #00eaff;
  position: relative;
}
/* Value inside the thumb */
.slider-value{
  position: absolute;
  top: 50%;
  left: 50%;
  transform: translate(-50%,-50%);
  color: black;
  font-weight: bold;
  font-size: 14px;
  pointer-events: none;
}
/* BUTTON BOX */
.btnbox{
  display: flex;
  gap: 14px;
  margin-top: 8px;
}
.ctrlbtn{
  width: 50px;
  height: 50px;
  border-radius: 50%;
  border: none;
  font-size: 20px;
  font-weight: bold;
  cursor: pointer;
  transition: transform .1s;
  color: black;
}
.ctrlbtn:active{ transform: scale(0.9); }
/* Colors */
.yellow{ background: #ffd447; }
.green{ background: #7df47e; }
.blue{ background: #7db7ff; }
.red{ background: #ff7b7b; }
/* ACTION BUTTONS */
.action-row{
  margin-top: 25px;
  display: flex;
  justify-content: space-between;
}
.actionbtn{
  flex: 1;
  padding: 14px;
  margin: 0 6px;
  border-radius: 10px;
  background: #1f2b44;
  color: white;
  font-weight: bold;
  border: 2px solid #32476b;
  cursor: pointer;
  transition: .1s;
}
.actionbtn:active{ transform: scale(0.9); }
.histbtn{
  padding: 8px 10px;
  border-radius: 8px;
  background: #0f2130;
  color: #cfe6ff;
  border: 1px solid #23324a;
  cursor: pointer;
  transition: .1s;
  flex: 0 0 auto;
}
.histbtn:active{ transform: scale(0.98); }
/* TIMERS */
.timer-row{
  margin-top: 16px;
  display: flex;
  justify-content: space-between;
  gap: 10px;
}
.timer-box{
  flex: 1;
  background: #0d1624;
  border: 1px solid #23324a;
  padding: 8px 10px;
  border-radius: 8px;
  font-weight: bold;
  font-size: 14px;
}
.timer-label{ color: #9fb2d6; font-size: 12px; }
/* INFO BOX */
.info-box{
  margin-top: 12px;
  background: #09111a;
  border: 1px solid #23324a;
  padding: 12px;
  border-radius: 8px;
  color: #cfe6ff;
  text-align: left;
  font-size: 14px;
}

/* START BUBBLE / TOAST */
.start-bubble{
  position: fixed;
  left: 50%;
  transform: translateX(-50%);
  bottom: 28px;
  background: rgba(40, 167, 69, 0.95);
  color: white;
  padding: 10px 16px;
  border-radius: 20px;
  font-weight: bold;
  box-shadow: 0 6px 18px rgba(0,0,0,0.4);
  opacity: 0;
  pointer-events: none;
  transition: opacity 220ms ease, transform 220ms ease;
}
.start-bubble.show{ opacity: 1; transform: translateX(-50%) translateY(-6px); pointer-events: auto; }
</style>
</head>

<body>

<div class="container">

<h2>Cobot Arm Controller</h2>

<div id="slidersContainer"></div>

<!-- RECORD / PLAY / RESET -->
<div class="action-row">
  <button id="Record" class="actionbtn" onclick="toggleRecord()">Record</button>
  <button id="Play" class="actionbtn" onclick="play()">Play</button>
  <button id="Reset" class="actionbtn" onclick="resetPosition()">Reset</button>
  <button id="Info" class="actionbtn" onclick="toggleInfo()">Info</button>
</div>

<!-- TIMERS -->
<div class="timer-row">
  <div class="timer-box">
    <div class="timer-label">Recording</div>
    <div id="RecordTimer">00:00.00</div>
  </div>
  <div class="timer-box">
    <div class="timer-label">Playback</div>
    <div id="PlayTimer">00:00.00 (0/0)</div>
  </div>
</div>

<!-- EMERGENCY WARNING BOX (shown when EMG ON) -->
<div id="EmergencyWarning" 
     style="display:none; background:#8b0000; color:white; padding:15px; 
            border-radius:10px; margin-top:20px; font-weight:bold;">
  EMERGENCY IS ON!<br>
  All controls are disabled.<br>
  Please press the START button (hardware) to continue.
</div>

<!-- INFO BOX (hidden by default) -->
<div id="InfoBox" class="info-box" style="display:none;">
  <p><strong>ROBOT NAME: HUMA MISA</strong></p>
  <p>HUMA: HUMAN<br>MISA: Machine Intelligence Support Arm</p>
  <p><em>Full Meaning:</em><br>HUMA MISA represents a collaborative robot arm designed to work alongside humans, combining human intention with machine intelligence to provide precise support, motion, and automation.</p>
</div>

<!-- START BUBBLE (transient) -->
<div id="StartBubble" class="start-bubble" style="display:none;">Controls are now active</div>

<!-- HISTORY: select last recordings (max 10) -->
<div style="margin-top:12px; display:flex; gap:8px; align-items:center;">
  <select id="HistorySelect" style="flex:1; padding:8px; border-radius:8px; background:#08101a; color:#cfe6ff; border:1px solid #23324a;" disabled>
    <option>No record</option>
  </select>
  <button id="PlayHist" class="actionbtn" style="flex:0 0 auto; padding:8px 12px;" onclick="playHistory()">Play History</button>
</div>

<!-- History management buttons -->
<div style="margin-top:8px; display:flex; gap:8px; justify-content:center;">
  <button id="SaveNew" class="histbtn" onclick="saveNewHistory()">Save</button>
  <button id="RenameHist" class="histbtn" onclick="renameHistory()">Rename</button>
  <button id="DeleteHist" class="histbtn" onclick="deleteHistory()">Delete</button>
</div>

<div class="footer">This Controller made by BET - EST 3B 2023</div> 
</div>

<script>
var ws;
var recording = false;
var recordData = [];
var playIndex = 0;
var playTimer = null;
// Timer variables
var recordStart = null;
var recordInterval = null;
var playStart = null;
// History (keep last N recordings)
var recordHistory = [];
var maxHistory = 10;
// history playback variables
var histPlayTimer = null;
var histPlayIndex = 0;
var histPlayStart = null;

// Create slider rows with name label and value inside thumb
function createSliderRow(id, name, colorPlus, colorMinus){
  return `
  <div class="row">
    <div class="nameLabel">${name}</div>
    <div class="slider-row">
      <input id="${id}" class="slider" type="range" min="0" max="180" value="90" oninput="sliderSend('${id}',this.value)">
      <div class="slider-value" id="${id}Val">90</div>
      <div class="btnbox">
        <button class="ctrlbtn ${colorPlus}" onclick="step('${id}',10)">+</button>
        <button class="ctrlbtn ${colorMinus}" onclick="step('${id}',-10)">-</button>
      </div>
    </div>
  </div>`;
}

// Add sliders dynamically
document.getElementById("slidersContainer").innerHTML =
  createSliderRow("Base","Base","yellow","red") +
  createSliderRow("Shoulder","Shoulder","green","blue") +
  createSliderRow("Elbow","Elbow","yellow","red") +
  createSliderRow("Arm","Arm","green","blue") +
  createSliderRow("Gripper","Gripper","yellow","red");

function init(){
  ws = new WebSocket("ws://" + location.hostname + "/RobotArmInput");
  ws.onopen = function(){};
  ws.onclose = function(){ setTimeout(init,1500); };

  // handle messages from ESP (EMG ON/OFF etc)
  ws.onmessage = function(event){
    let msg = event.data;
    // If the ESP sends EMG,ON or EMG,OFF, toggle UI appropriately
    if(msg === "EMG,ON"){
      emergencyMode(true);
    } 
    else if(msg === "EMG,OFF"){
      emergencyMode(false);
    }
    // If the hardware START button was pressed, show a transient bubble
    else if(msg === "START" || msg === "START,OK" || msg === "STARTED"){
      showStartBubble();
    }
  };

  ["Base","Shoulder","Elbow","Arm","Gripper"].forEach(id=>{
    const s = document.getElementById(id);
    s.lastVal = Number(s.value);
    updateLabel(id);
  });
  // populate history UI if any
  updateHistoryUI();
}

window.onload = init;

/* Update slider value inside thumb */
function updateLabel(id){
  const slider = document.getElementById(id);
  const valDiv = document.getElementById(id+"Val");
  valDiv.innerText = slider.value;

  const percent = (slider.value - slider.min)/(slider.max - slider.min);
  const sliderWidth = slider.offsetWidth;
  valDiv.style.left = (slider.offsetLeft + percent * sliderWidth) + "px";
}

/* Format milliseconds to MM:SS.CS */
function formatTime(ms){
  ms = Math.max(0, ms);
  var total = Math.floor(ms);
  var cs = Math.floor((total % 1000) / 10); // centiseconds
  var s = Math.floor(total / 1000) % 60;
  var m = Math.floor(total / 60000);
  var mm = (m < 10 ? '0' + m : m);
  var ss = (s < 10 ? '0' + s : s);
  var cc = (cs < 10 ? '0' + cs : cs);
  return mm + ':' + ss + '.' + cc;
}

/* SEND SLIDER DATA */
function sliderSend(key,val){
  send(key,val);

  if(recording){
    saveFrame();
  }

  document.getElementById(key).lastVal = Number(val);
  updateLabel(key);
}

/* + and - adjustment */
function step(id,dir){
  let s = document.getElementById(id);
  let newVal = parseInt(s.value) + dir;
  newVal = Math.min(180, Math.max(0, newVal));
  s.value = newVal;

  send(id,newVal);

  if(recording){
    saveFrame();
  }

  s.lastVal = newVal;
  updateLabel(id);
}

function send(key,val){
  if(!ws || ws.readyState !== 1) return;
  ws.send(key + "," + val);
}

/* RECORDING */
function toggleRecord(){
  recording = !recording;

  let btn = document.getElementById("Record");
  btn.style.background = recording ? "#28a745" : "#1f2b44";

  if(recording){
    recordData = [];
    saveFrame();
    recordStart = Date.now();
    if(recordInterval) clearInterval(recordInterval);
    recordInterval = setInterval(function(){
      document.getElementById('RecordTimer').innerText = formatTime(Date.now() - recordStart);
      // also update the playback count display so user sees frames while recording
      document.getElementById('PlayTimer').innerText = formatTime(0) + ' (' + recordData.length + '/' + recordData.length + ')';
    }, 100);
  } else {
    if(recordInterval){ clearInterval(recordInterval); recordInterval = null; }
    // Save a copy of this recording into history (if it contains frames)
    if(recordData && recordData.length > 0){
      const entry = {
        name: 'Recording ' + new Date().toLocaleString(),
        length: recordData.length,
        data: JSON.parse(JSON.stringify(recordData))
      };
      // newest first
      recordHistory.unshift(entry);
      // cap history
      if(recordHistory.length > maxHistory) recordHistory.pop();
      updateHistoryUI();
    }

    document.getElementById('RecordTimer').innerText = formatTime(0);
  }
}

/* RESET POSITION */
function resetPosition(){
  const sliders = ["Base","Shoulder","Elbow","Arm","Gripper"];
  sliders.forEach(id=>{
    const slider = document.getElementById(id);
    slider.value = 90;
    slider.lastVal = 90;
    send(id, 90);
    updateLabel(id);
  });
  // Reset timers display and stop any running intervals
  if(recordInterval){ clearInterval(recordInterval); recordInterval = null; }
  recordStart = null;
  document.getElementById('RecordTimer').innerText = formatTime(0);
  document.getElementById('PlayTimer').innerText = formatTime(0) + ' (0/0)';
}

/* Save one frame (all servos) */
function saveFrame(){
  recordData.push({
    Base: document.getElementById("Base").value,
    Shoulder: document.getElementById("Shoulder").value,
    Elbow: document.getElementById("Elbow").value,
    Arm: document.getElementById("Arm").value,
    Gripper: document.getElementById("Gripper").value
  });
}

/* Update history dropdown UI */
function updateHistoryUI(){
  const sel = document.getElementById('HistorySelect');
  sel.innerHTML = '';
  if(!recordHistory || recordHistory.length === 0){
    const opt = document.createElement('option');
    opt.text = 'No recordings';
    sel.add(opt);
    sel.disabled = true;
    // disable buttons that act on selections
    const playBtn = document.getElementById('PlayHist'); if(playBtn) playBtn.disabled = false;
    const saveBtn = document.getElementById('SaveNew'); if(saveBtn) saveBtn.disabled = false;
    const renBtn = document.getElementById('RenameHist'); if(renBtn) renBtn.disabled = true;
    const delBtn = document.getElementById('DeleteHist'); if(delBtn) delBtn.disabled = true;
    return;
  }
  recordHistory.forEach((h, idx) => {
    const opt = document.createElement('option');
    opt.value = idx; // index in recordHistory
    opt.text = h.name + ' (' + h.length + ' frames)';
    sel.add(opt);
  });
  sel.disabled = false;
  // enable/disable buttons
  const playBtn = document.getElementById('PlayHist'); if(playBtn) playBtn.disabled = false;
  const saveBtn = document.getElementById('SaveNew'); if(saveBtn) saveBtn.disabled = false;
  const renBtn = document.getElementById('RenameHist'); if(renBtn) renBtn.disabled = false;
  const delBtn = document.getElementById('DeleteHist'); if(delBtn) delBtn.disabled = false;
}

/* Save current recordData as a new history entry (newest-first) */
function saveNewHistory(){
  if(!recordData || recordData.length === 0){
    alert('No recorded frames to save. Record something first.');
    return;
  }
  const entry = {
    name: 'Recording ' + new Date().toLocaleString(),
    length: recordData.length,
    data: JSON.parse(JSON.stringify(recordData))
  };
  recordHistory.unshift(entry);
  if(recordHistory.length > maxHistory) recordHistory.pop();
  updateHistoryUI();
  // select the newly saved item
  const sel = document.getElementById('HistorySelect');
  if(sel) sel.selectedIndex = 0;
}

/* Rename selected history entry */
function renameHistory(){
  if(!recordHistory || recordHistory.length === 0) return;
  const sel = document.getElementById('HistorySelect');
  const idx = parseInt(sel.value || '0', 10);
  if(isNaN(idx) || !recordHistory[idx]) return;
  const current = recordHistory[idx];
  const newName = prompt('Rename recording', current.name);
  if(newName === null) return; // cancelled
  const trimmed = (''+newName).trim();
  if(trimmed.length === 0) return;
  recordHistory[idx].name = trimmed;
  updateHistoryUI();
  sel.selectedIndex = idx;
}

/* Delete selected history entry */
function deleteHistory(){
  if(!recordHistory || recordHistory.length === 0) return;
  const sel = document.getElementById('HistorySelect');
  const idx = parseInt(sel.value || '0', 10);
  if(isNaN(idx) || !recordHistory[idx]) return;
  if(!confirm('Delete "' + recordHistory[idx].name + '"?')) return;
  recordHistory.splice(idx,1);
  updateHistoryUI();
}

/* Play a historical recording (toggle) */
function playHistory(){
  const playBtn = document.getElementById('PlayHistory');
  const sel = document.getElementById('HistorySelect');
  if(histPlayTimer){
    // stop history playback
    clearInterval(histPlayTimer);
    histPlayTimer = null;
    playBtn.style.background = '#1f2b44';
    playBtn.innerText = 'Play History';
    return;
  }

  if(!recordHistory || recordHistory.length === 0){
    return;
  }

  const idx = parseInt(sel.value || '0', 10);
  const seq = recordHistory[idx] ? recordHistory[idx].data : null;
  if(!seq || seq.length === 0) return;

  // start history playback
  playBtn.style.background = '#28a745';
  playBtn.innerText = 'Stop';
  histPlayIndex = 0;
  histPlayStart = Date.now();

  histPlayTimer = setInterval(function(){
    if(histPlayIndex >= seq.length){
      clearInterval(histPlayTimer);
      histPlayTimer = null;
      playBtn.style.background = '#1f2b44';
      playBtn.innerText = 'Play Hist';
      document.getElementById('PlayTimer').innerText = formatTime(Date.now() - histPlayStart) + ' (' + seq.length + '/' + seq.length + ')';
      return;
    }

    const frame = seq[histPlayIndex];
    for(let key in frame){
      document.getElementById(key).value = frame[key];
      send(key, frame[key]);
      document.getElementById(key).lastVal = Number(frame[key]);
      updateLabel(key);
    }

    document.getElementById('PlayTimer').innerText = formatTime(Date.now() - histPlayStart) + ' (' + (histPlayIndex + 1) + '/' + seq.length + ')';
    histPlayIndex++;
  }, 50);
}

/* PLAYBACK (50 ms per frame) */
function play(){
  // If already playing, stop playback on click (toggle behavior)
  const playBtn = document.getElementById('Play');
  if(playTimer){
    clearInterval(playTimer);
    playTimer = null;
    playBtn.style.background = '#1f2b44';
    playBtn.innerText = 'Play';
    return;
  }

  if(recordData.length === 0){
    document.getElementById('PlayTimer').innerText = formatTime(0) + ' (0/0)';
    return;
  }

  // start playback
  playBtn.style.background = '#28a745';
  playBtn.innerText = 'Stop';

  playIndex = 0;
  playStart = Date.now();

  clearInterval(playTimer);
  playTimer = setInterval(function(){

    if(playIndex >= recordData.length){
      clearInterval(playTimer);
      playTimer = null;
      playBtn.style.background = '#1f2b44';
      playBtn.innerText = 'Play';
      // show total runtime and final frame count
      document.getElementById('PlayTimer').innerText = formatTime(Date.now() - playStart) + ' (' + recordData.length + '/' + recordData.length + ')';
      return;
    }

    let frame = recordData[playIndex];

    for(let key in frame){
      document.getElementById(key).value = frame[key];
      send(key, frame[key]);
      document.getElementById(key).lastVal = Number(frame[key]);
      updateLabel(key);
    }

    // update playback timer and frame counter
    document.getElementById('PlayTimer').innerText = formatTime(Date.now() - playStart) + ' (' + (playIndex + 1) + '/' + recordData.length + ')';

    playIndex++;

  }, 50);
}

/* Toggle the Info box visibility */
function toggleInfo(){
  const box = document.getElementById('InfoBox');
  if(!box) return;
  if(box.style.display === 'none' || box.style.display === ''){
    box.style.display = 'block';
  } else {
    box.style.display = 'none';
  }
}

/* Show a transient bubble saying controls are active */
function showStartBubble(duration){
  duration = typeof duration === 'number' ? duration : 3000; // default 3s
  const b = document.getElementById('StartBubble');
  if(!b) return;
  b.style.display = 'block';
  // ensure reflow so transition applies
  void b.offsetWidth;
  b.classList.add('show');
  // hide after duration
  setTimeout(function(){
    b.classList.remove('show');
    // wait for transition then hide element
    setTimeout(function(){ b.style.display = 'none'; }, 240);
  }, duration);
}

/* EMERGENCY MODE: disable/enable UI elements and show/hide warning */
function emergencyMode(active){
  const disable = active;

  document.getElementById("EmergencyWarning").style.display =
      disable ? "block" : "none";

  // Disable sliders
  document.querySelectorAll(".slider").forEach(s => s.disabled = disable);

  // Disable + and - buttons
  document.querySelectorAll(".ctrlbtn").forEach(b => b.disabled = disable);

  // Disable action buttons (Record, Play, Reset, Info)
  document.querySelectorAll(".actionbtn").forEach(b => b.disabled = disable);
}
</script>

</body>
</html>
)HTML";

// ---------------- Setup functions ----------------
void setUpPinModes() {
  for (int i = 0; i < SERVO_COUNT; i++) {
    servoPins[i].servo.attach(servoPins[i].servoPin);
    servoPins[i].servo.write(servoPins[i].initialPosition);
  }
  pinMode(emergencyPin, INPUT_PULLUP);
  pinMode(resetPin, INPUT_PULLUP);
  pinMode(emergencyLedPin, OUTPUT);
  pinMode(resetLedPin, OUTPUT);
  digitalWrite(emergencyLedPin, LOW);
  digitalWrite(resetLedPin, LOW);
}

void freezeAllServos() {
  for (int i = 0; i < SERVO_COUNT; i++) {
    servoPins[i].servo.detach(); // Freeze servo
  }
}

void restoreServosToHome() {
  for (int i = 0; i < SERVO_COUNT; i++) {
    servoPins[i].servo.attach(servoPins[i].servoPin);
    servoPins[i].servo.write(servoPins[i].initialPosition);
  }
}

// ---------------- WebSocket helpers ----------------
void wsSendAll(const String &msg) {
  wsRobotArmInput.textAll(msg);
}

void sendCurrentRobotArmState() {
  for (int i = 0; i < SERVO_COUNT; i++) {
    wsSendAll(String(servoPins[i].servoName) + "," + String(servoPins[i].servo.read()));
  }
}

void onRobotArmInputWebSocketEvent(AsyncWebSocket *server, AsyncWebSocketClient *client, AwsEventType type,
                                   void *arg, uint8_t *data, size_t len) {
  if (type != WS_EVT_DATA) return;

  if (emergencyActive) return; // Ignore inputs while emergency active

  AwsFrameInfo * info = (AwsFrameInfo*)arg;
  if (!info->final || info->opcode != WS_TEXT) return;

  std::string msg((char*)data, len);
  std::istringstream ss(msg);
  std::string key, value;
  std::getline(ss, key, ',');
  std::getline(ss, value, ',');
  int val = atoi(value.c_str());

  for (int i = 0; i < SERVO_COUNT; ++i) {
    if (key == servoPins[i].servoName) {
      val = constrain(val, 0, 180);
      servoPins[i].servo.write(val);
      wsSendAll(String(servoPins[i].servoName) + "," + String(val));
      return;
    }
  }
}

// ---------------- Setup ----------------
void setup() {
  Serial.begin(115200);
  setUpPinModes();

  WiFi.softAP(ssid, password);
  Serial.print("AP IP: ");
  Serial.println(WiFi.softAPIP());

  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send_P(200, "text/html", htmlHomePage);
  });

  wsRobotArmInput.onEvent(onRobotArmInputWebSocketEvent);
  server.addHandler(&wsRobotArmInput);
  server.begin();

  // Send default EMG state so clients that connect right away can sync UI
  wsSendAll("EMG,OFF");
  sendCurrentRobotArmState();
}

// ---------------- Main Loop ----------------
void loop() {
  // Emergency button pressed (hardware)
  if (digitalRead(emergencyPin) == LOW && !emergencyActive) {
    emergencyActive = true;
    freezeAllServos();
    wsSendAll("EMG,ON");             // notify web clients to lock UI
    Serial.println("EMERGENCY STOP ACTIVATED");
    digitalWrite(emergencyLedPin, HIGH);
    digitalWrite(resetLedPin, LOW);
  }

  // Reset button pressed (hardware) - only acts if emergencyActive
  if (digitalRead(resetPin) == LOW && emergencyActive) {
    restoreServosToHome();           // Move servos to initial position (90)
    emergencyActive = false;         // Resume normal control
    wsSendAll("EMG,OFF");            // notify web clients to unlock UI
    Serial.println("SYSTEM RESET — NORMAL MODE");
    digitalWrite(emergencyLedPin, LOW);
    digitalWrite(resetLedPin, HIGH);
    sendCurrentRobotArmState();      // Update web sliders with current values
  }

  wsRobotArmInput.cleanupClients();
  delay(1);
}