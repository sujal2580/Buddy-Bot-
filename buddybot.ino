// Include camera driver and necessary libraries(https://github.com/Freenove/Freenove_ESP32_S3_WROOM_Board/tree/main/C/Sketches/Sketch_07.2_As_VideoWebServer)
#include "esp_camera.h"
#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include "driver/adc.h"

// Define camera model and import corresponding pin configuration
#define CAMERA_MODEL_ESP32S3_EYE
#include "camera_pins.h"
// Wi-Fi credentials for BuddyBot access point
const char* ssid = "BuddyBot";
const char* password = "12345678";
// Define mic input pin and feature toggles
#define MIC_PIN 1
bool micEnabled = false;
bool cameraEnabled = true;
// Create Async web server and websocket objects
AsyncWebServer server(80);
AsyncWebSocket ws("/audio");
// Multipart boundary for MJPEG stream
#define PART_BOUNDARY "123456789000000000000987654321"
// HTML for integrated UI (Used Open AI for the html report)
const char* integratedHTML = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0"/>
  <title>Buddy Bot - Camera & Mic</title>
  <style>
    body { font-family: Arial, sans-serif; text-align: center; background-color: #fce4ec; }
    .wrapper { display: flex; justify-content: space-between; align-items: flex-start; max-width: 1000px; margin: auto; display: none; }
    .container { width: 40%; padding: 20px; border: 2px solid #ff4081; border-radius: 15px; background: #fff; }
    button { display: block; width: 100%; padding: 10px; margin: 10px 0; font-size: 18px; background: #ff80ab; border: none; border-radius: 10px; cursor: pointer; }
    input { width: 100%; padding: 8px; margin: 10px 0; border-radius: 5px; border: 1px solid #ff4081; }
    #cameraSection { width: 55%; text-align: right; }
    #camStream { max-width: 100%; width: 90%; border-radius: 10px; margin-top: 10px; }
    canvas { background: black; border: 2px solid #ff4081; margin-top: 10px; width: 90%; height: 120px; }
    .audioSection { width: 55%; text-align: center; margin-top: 20px; display: none; }
    input[type="checkbox"] { transform: scale(1.5); margin-left: 10px; }
    #loginPage {
      max-width: 400px;
      width: 90%;
      position: absolute;
      top: 50%;
      left: 50%;
      transform: translate(-50%, -50%);
      padding: 20px;
      box-shadow: 0px 4px 10px rgba(0, 0, 0, 0.2);
    }
    #resultsPage { max-width: 600px; margin: 0 auto; display: none; }
    iframe { width: 100%; height: 300px; border: 2px solid #ff4081; border-radius: 10px; margin-top: 15px; }
  </style>
</head>
<body>
  <h1>🐯 Welcome to Buddy Bot! 🧜</h1>

  <div id="loginPage" class="container">
    <h2>Login to Explore!</h2>
    <input type="text" id="username" placeholder="Username">
    <input type="password" id="password" placeholder="Password">
    <button onclick="login()">Enter</button>
  </div>

  <div class="wrapper" id="mainContent">
    <div id="controlPage" class="container">
      <h2>🎮 Control Panel 🎮</h2>
      <button onclick="openCameraPage()">📷 Open Camera</button>
      <button onclick="openMicPage()">🎤 Open Mic</button>
      <button onclick="viewResults()">📊 View Score</button>
      <button onclick="activateAndControl()">🧠 Activate & Control</button>
      <button onclick="logout()">🔙 Logout</button>
      <iframe id="controlFrame" src="" style="display:none;"></iframe>
    </div>
    <div id="cameraSection"></div>
    <div id="audioSection" class="audioSection">
      <h3>🎤 Microphone Input</h3>
      <label>Microphone: </label>
      <input type="checkbox" onchange="toggleMic(this.checked ? 1 : 0)">
      <canvas id="waveform"></canvas>
    </div>
  </div>

  <div id="resultsPage" class="container">
    <h2>🏆 Your Results! 🏆</h2>
    <iframe id="resultsFrame" src=""></iframe>
    <button onclick="goBack()">⬅️ Go Back</button>
  </div>

  <script>
  let cameraOn = false;
  let micOn = false;
  let micWebSocket;
  let audioContext;
  let playbackTime;

  function login() {
    let user = document.getElementById('username').value;
    let pass = document.getElementById('password').value;
    if (user === "admin" && pass === "password") {
      document.getElementById("loginPage").style.display = "none";
      document.getElementById("mainContent").style.display = "flex";
    } else {
      alert("Oops! Wrong Credentials. Try Again! ❌");
    }
  }

  function openCameraPage() {
    let camSection = document.getElementById("cameraSection");
    if (!cameraOn) {
      camSection.innerHTML = `
        <button onclick="closeCamera()" style="position: absolute; top: 10px; right: 10px; background: red; color: white; border: none; padding: 5px 10px; border-radius: 5px; cursor: pointer;">❌</button>
        <img id="camStream" src="/stream" />
      `;
      camSection.style.display = "block";
    } else {
      camSection.innerHTML = "";
      camSection.style.display = "none";
    }
    cameraOn = !cameraOn;
  }

  function closeCamera() {
    document.getElementById("cameraSection").innerHTML = "";
    document.getElementById("cameraSection").style.display = "none";
    cameraOn = false;
  }

  function openMicPage() {
    const audioSection = document.getElementById("audioSection");
    audioSection.style.display = audioSection.style.display === "block" ? "none" : "block";
    if (audioSection.style.display === "block" && !audioContext) {
      audioContext = new (window.AudioContext || window.webkitAudioContext)({ latencyHint: "interactive" });
      playbackTime = audioContext.currentTime + 0.3; // small audio buffer delay
    }
  }

  function toggleMic(state) {
    micOn = (state === 1);
    const canvas = document.getElementById("waveform");
    const ctx = canvas.getContext("2d");

    if (micOn) {
      if (audioContext.state === "suspended") audioContext.resume();
      micWebSocket = new WebSocket("ws://" + location.host + "/audio");
      micWebSocket.binaryType = "arraybuffer";

      micWebSocket.onopen = () => micWebSocket.send("start_mic");

      micWebSocket.onmessage = (event) => {
        let buffer = new DataView(event.data);
        let audioData = new Float32Array(buffer.byteLength / 2);
        for (let i = 0; i < audioData.length; i++) {
          audioData[i] = buffer.getInt16(i * 2, true) / 32768.0;
        }

        // ===== Smooth Audio Playback (No Jitter or Delay) =====
        let audioBuffer = audioContext.createBuffer(1, audioData.length, 16000);
        audioBuffer.copyToChannel(audioData, 0);
        let source = audioContext.createBufferSource();
        source.buffer = audioBuffer;
        source.connect(audioContext.destination);
        source.start(playbackTime);
        playbackTime += audioBuffer.duration;
        if (playbackTime < audioContext.currentTime + 0.1) {
          playbackTime = audioContext.currentTime + 0.2;
        }

        // ===== Optional: Waveform Visualization =====
        ctx.clearRect(0, 0, canvas.width, canvas.height);
        ctx.beginPath();
        ctx.moveTo(0, canvas.height / 2);
        for (let i = 0; i < audioData.length; i++) {
          let x = (i / audioData.length) * canvas.width;
          let y = (canvas.height / 2) + audioData[i] * 100;
          ctx.lineTo(x, y);
        }
        ctx.strokeStyle = "#ff4081";
        ctx.stroke();
      };

      micWebSocket.onclose = () => console.log("WebSocket Closed");
    } else {
      if (micWebSocket && micWebSocket.readyState === WebSocket.OPEN) {
        micWebSocket.send("stop_mic");
        micWebSocket.close();
      }
    }
  }

  function viewResults() {
    document.getElementById("mainContent").style.display = "none";
    document.getElementById("resultsPage").style.display = "block";
    document.getElementById("resultsFrame").src = "http://192.168.149.8";
  }

  function activateAndControl() {
    const iframe = document.getElementById("controlFrame");
    iframe.src = "http://192.168.149.36";
    iframe.style.display = "block";
  }

  function goBack() {
    document.getElementById("resultsPage").style.display = "none";
    document.getElementById("mainContent").style.display = "flex";
  }

  function logout() {
    closeCamera();
    toggleMic(0);
    document.getElementById("mainContent").style.display = "none";
    document.getElementById("loginPage").style.display = "block";
  }
</script>

</body>
</html>
)rawliteral";
// Handles MJPEG streaming by sending camera frames in chunks
void handleJpegStream(AsyncWebServerRequest *request) {
  if (!cameraEnabled) {
    request->send(403, "text/plain", "Camera disabled");
    return;
  }

  // Chunked MJPEG stream handler
  request->sendChunked("multipart/x-mixed-replace; boundary=" PART_BOUNDARY, [](uint8_t *buffer, size_t maxLen, size_t index) -> size_t {
    static camera_fb_t *fb = NULL;
    static size_t jpegIndex = 0;
    static size_t state = 0;

    if (state == 0) {
      if (fb) esp_camera_fb_return(fb);  // Return previous frame buffer
      fb = esp_camera_fb_get();// Capture new frame
      if (!fb) return 0;
      jpegIndex = 0;
      state = 1;
      return snprintf((char*)buffer, maxLen, "--%s\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", PART_BOUNDARY, fb->len);
    }
// Send image data in chunks
    size_t remaining = fb->len - jpegIndex;
    size_t sendLen = remaining > maxLen ? maxLen : remaining;
    memcpy(buffer, fb->buf + jpegIndex, sendLen);
    jpegIndex += sendLen;

    if (jpegIndex >= fb->len) state = 0;
    return sendLen;
  });
}
// Handles WebSocket mic start/stop messages
void onWsEvent(AsyncWebSocket *server, AsyncWebSocketClient *client, AwsEventType type, void *arg, uint8_t *data, size_t len) {
  if (type == WS_EVT_DATA) {
    String msg = (char*)data;
    micEnabled = (msg == "start_mic");
  }
}

// Configure routes and start web server
void startServer() {
   // Serve UI HTML
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send(200, "text/html", integratedHTML);
  });
// Stream camera
  server.on("/stream", HTTP_GET, handleJpegStream);
 // Toggle camera enable state via POST
  server.on("/toggle", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("state", true)) {
      cameraEnabled = request->getParam("state", true)->value() == "1";
    }
    request->send(200, "text/plain", "OK");
  });
  // Attach WebSocket handler
  ws.onEvent(onWsEvent);
  server.addHandler(&ws);
  server.begin();
}

// Setup Wi-Fi, camera, and server
void setup() {
  Serial.begin(115200);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected.");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
 // Camera configuration(https://github.com/Freenove/Freenove_ESP32_S3_WROOM_Board/blob/main/C/Sketches/Sketch_07.2_As_VideoWebServer/Sketch_07.2_As_VideoWebServer.ino)
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM; config.pin_d1 = Y3_GPIO_NUM; config.pin_d2 = Y4_GPIO_NUM; config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM; config.pin_d5 = Y7_GPIO_NUM; config.pin_d6 = Y8_GPIO_NUM; config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM; config.pin_pclk = PCLK_GPIO_NUM; config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM; config.pin_sccb_sda = SIOD_GPIO_NUM; config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM; config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 40000000;
  config.pixel_format = PIXFORMAT_JPEG;
  config.frame_size = FRAMESIZE_VGA;
  config.jpeg_quality = 20;
  config.fb_count = 1;
  config.fb_location = CAMERA_FB_IN_PSRAM;
  config.grab_mode = CAMERA_GRAB_LATEST;
// Initialize camera
  esp_camera_init(&config);
  sensor_t *s = esp_camera_sensor_get();
  if (s) {
    s->set_brightness(s, 1);
    s->set_contrast(s, 1); 
    s->set_saturation(s, 2);
    s->set_sharpness(s, 2);
    s->set_hmirror(s, 0);// Flip horizontally
  }

  startServer();
}

void loop() {
  ws.cleanupClients();

  static unsigned long lastSentTime = 0;
  unsigned long now = millis();

  if (micEnabled && now - lastSentTime >= 100) {
    lastSentTime = now;

    int16_t samples[512];                // Audio buffer
    static int16_t prevSample = 0;       // For smoothing
    int32_t totalAmplitude = 0;          // For silence detection

    for (int i = 0; i < 512; i++) {
      int raw = analogRead(MIC_PIN);     // Read mic value (0–4095)
      int16_t adjusted = raw - 2048;     // Center around 0

      // 1. Smooth the signal (simple moving average)
      adjusted = (adjusted + prevSample) / 2;
      prevSample = adjusted;

      // 2. Noise gate: cut very low signals (e.g. background hiss)
      if (abs(adjusted) < 20) adjusted = 0;

      // 3. Store sample
      samples[i] = adjusted;

      // 4. Accumulate volume for silence check
      totalAmplitude += abs(adjusted);
    }

    // 5. Skip sending data if it's mostly silence
    if (totalAmplitude / 512 < 8) return;

    // 6. Send audio to all WebSocket clients
    ws.binaryAll((uint8_t*)samples, sizeof(samples));
    delay(10); // Allow socket flush
  }

  delay(1); // Yield to FreeRTOS
}
