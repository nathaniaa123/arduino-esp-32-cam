#include "esp_camera.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include "esp_http_server.h"

// --- PILIH MODEL KAMERA ---
#define CAMERA_MODEL_AI_THINKER 
#include "camera_pins.h"

// --- KONFIGURASI WIFI & API ---
const char *ssid = "Winresidence 5A";
const char *password = "6718september8";

const char* api_1_url = "http://192.168.18.29:8000/person-detect"; 
const char* api_2_url = "http://192.168.18.36:8000/detect-hand"; 

// --- VARIABEL KONTROL ---
bool is_running = true; 
unsigned long last_capture_time = 0;
const int interval = 1000; // Jeda antar upload

httpd_handle_t my_camera_httpd = NULL;

// --- FUNGSI KIRIM GAMBAR (MODIFIKASI LOGGING ERROR) ---
void postToService(const char* url, uint8_t* buf, size_t len, String apiName) {
    if (WiFi.status() != WL_CONNECTED || strlen(url) == 0) return;

    HTTPClient http;
    
    Serial.print("\n[POST] Connecting to " + apiName + "... ");
    
    http.begin(url);
    http.setTimeout(15000); // Timeout 15 detik

    String boundary = "--------------------------" + String(millis(), HEX);
    http.addHeader("Content-Type", "multipart/form-data; boundary=" + boundary);

    String head = "--" + boundary + "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"image.jpg\"\r\nContent-Type: image/jpeg\r\n\r\n";
    String tail = "\r\n--" + boundary + "--\r\n";

    size_t totalLen = head.length() + len + tail.length();
    uint8_t *totalBuf = (uint8_t *)malloc(totalLen);
    
    if (!totalBuf) {
        Serial.println("ERR: Memori (RAM) tidak cukup!");
        return;
    }

    memcpy(totalBuf, head.c_str(), head.length());
    memcpy(totalBuf + head.length(), buf, len);
    memcpy(totalBuf + head.length() + len, tail.c_str(), tail.length());

    // Kirim Request
    int httpResponseCode = http.sendRequest("POST", totalBuf, totalLen);

    // --- BAGIAN INI DIMODIFIKASI UNTUK PRINT ERROR LENGKAP ---
    if (httpResponseCode > 0) {
        // Server merespon (Bisa sukses 200, atau error server 404/500)
        Serial.printf("DONE.\n");
        Serial.printf("   + HTTP Status Code: %d\n", httpResponseCode);
        
        String response = http.getString();
        Serial.println("   + Response Body   : " + response);
    } else {
        // Gagal koneksi (Timeout, DNS fail, Server down)
        Serial.printf("FAILED!\n");
        Serial.printf("   ! Error Code (Int): %d\n", httpResponseCode);
        Serial.printf("   ! Error Msg (Str) : %s\n", http.errorToString(httpResponseCode).c_str());
    }
    // ---------------------------------------------------------

    free(totalBuf);
    http.end();
}

// --- HANDLER HTTP SERVER ---
static esp_err_t stop_handler(httpd_req_t *req) {
    is_running = false;
    Serial.println(">>> SISTEM DIHENTIKAN via Web");
    httpd_resp_send(req, "Sistem DIHENTIKAN.", HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static esp_err_t start_handler(httpd_req_t *req) {
    is_running = true;
    Serial.println(">>> SISTEM DIMULAI via Web");
    httpd_resp_send(req, "Sistem DIMULAI.", HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

void startCameraServer() {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;

    httpd_uri_t stop_uri  = { .uri = "/stop",  .method = HTTP_GET, .handler = stop_handler,  .user_ctx = NULL };
    httpd_uri_t start_uri = { .uri = "/start", .method = HTTP_GET, .handler = start_handler, .user_ctx = NULL };

    if (httpd_start(&my_camera_httpd, &config) == ESP_OK) {
        httpd_register_uri_handler(my_camera_httpd, &stop_uri);
        httpd_register_uri_handler(my_camera_httpd, &start_uri);
        Serial.println("Server Control Aktif (Port 80)");
    }
}

void setup() {
    Serial.begin(115200);
    
    camera_config_t config;
    config.ledc_channel = LEDC_CHANNEL_0;
    config.ledc_timer = LEDC_TIMER_0;
    config.pin_d0 = Y2_GPIO_NUM; config.pin_d1 = Y3_GPIO_NUM;
    config.pin_d2 = Y4_GPIO_NUM; config.pin_d3 = Y5_GPIO_NUM;
    config.pin_d4 = Y6_GPIO_NUM; config.pin_d5 = Y7_GPIO_NUM;
    config.pin_d6 = Y8_GPIO_NUM; config.pin_d7 = Y9_GPIO_NUM;
    config.pin_xclk = XCLK_GPIO_NUM; config.pin_pclk = PCLK_GPIO_NUM;
    config.pin_vsync = VSYNC_GPIO_NUM; config.pin_href = HREF_GPIO_NUM;
    config.pin_sccb_sda = SIOD_GPIO_NUM; config.pin_sccb_scl = SIOC_GPIO_NUM;
    config.pin_pwdn = PWDN_GPIO_NUM; config.pin_reset = RESET_GPIO_NUM;
    config.xclk_freq_hz = 20000000;
    config.pixel_format = PIXFORMAT_JPEG;
    config.grab_mode = CAMERA_GRAB_LATEST; 
    config.fb_location = CAMERA_FB_IN_PSRAM;
    config.jpeg_quality = 12;
    config.fb_count = 1;
    config.frame_size = FRAMESIZE_QVGA;

    esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) { Serial.printf("Gagal Kamera: 0x%x", err); return; }

    WiFi.begin(ssid, password);
    while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
    Serial.println("\nWiFi Terhubung!");
    Serial.print("IP Address: "); Serial.println(WiFi.localIP());

    startCameraServer();
}

void loop() {
    unsigned long current_time = millis();

    if (is_running && (current_time - last_capture_time >= interval)) {
        
        camera_fb_t * fb = esp_camera_fb_get();
        if (fb) {
            // Hit API 1
            postToService(api_1_url, fb->buf, fb->len, "API 1");
            
            // Hit API 2 
            postToService(api_2_url, fb->buf, fb->len, "API 2");
            
            esp_camera_fb_return(fb);
        } else {
            Serial.println("Gagal mengambil gambar dari kamera");
        }
        last_capture_time = current_time;
    }
    delay(10); 
}