#include <Arduino.h>
#include <string.h>
#include <FS.h>
#include <WiFi.h>
#include <SPIFFS.h>
#include <WebServer.h>

const char *ssid = "wifi";
const char *password = "pass"; 

WebServer server(80);
File uploadFile;
String uploadPath;
bool uploadOK = true;
int uploadedFiles = 0;

#define START_BYTE     0xAA
#define ACK            0x79
#define NACK           0x1F
#define BLOCK_SIZE     256
#define REQUEST_APP_A  0xA1
#define REQUEST_APP_B  0xB1
#define FLASH_READY    0xA2

#define MAX_SIZE_A     (43 * 1024)
#define MAX_SIZE_B     (42 * 1024)

uint16_t simpleCRC(uint8_t *data, int len)
{
    uint16_t crc = 0;
    for (int i = 0; i < len; i++)
    {
        crc += data[i];
    }
    return crc;
}

bool waitForByte(uint8_t expected, uint32_t timeout)
{
    uint32_t start = millis();
    while (millis() - start < timeout)
    {
        if (Serial2.available())
        {
            uint8_t resp = Serial2.read();
            return (resp == expected);
        }
        delay(1);
    }
    return false;
}

void handleUpload()
{
    HTTPUpload &upload = server.upload();

    if (upload.status == UPLOAD_FILE_START)
    {
        uploadPath = "";

        Serial.print("Uploading: ");
        Serial.println(upload.filename);

        if (upload.filename == "firmware_A.bin")
            uploadPath = "/firmware_A.bin";
        else if (upload.filename == "firmware_B.bin")
            uploadPath = "/firmware_B.bin";
        else
        {
            Serial.println("Invalid filename!");
            uploadOK = false;
            return;
        }

        uploadFile = SPIFFS.open(uploadPath.c_str(), FILE_WRITE);
        if (!uploadFile)
        {
            Serial.println("Cannot open file!");
            uploadOK = false;
        }
    }
    else if (upload.status == UPLOAD_FILE_WRITE)
    {
        if (uploadFile)
        {
            if (uploadFile.write(upload.buf, upload.currentSize) != upload.currentSize)
            {
                Serial.println("SPIFFS write failed!");
                uploadFile.close();
                SPIFFS.remove(uploadPath.c_str());
                uploadOK = false;
            }
        }
    }
    else if (upload.status == UPLOAD_FILE_END)
    {
        if (uploadFile)
        {
            // Ghi het du lieu trong bo dem, sau do dong file.
            uploadFile.flush();
            uploadFile.close();

            // Mo lai file de kiem tra kich thuoc da luu thuc te.
            File checkFile = SPIFFS.open(uploadPath.c_str(), FILE_READ);
            size_t size = 0;
            if (checkFile)
            {
                size = checkFile.size();
                checkFile.close();
            }

            Serial.printf("File size: %u bytes\n", (unsigned)size);
            Serial.printf("Upload size: %u bytes\n", (unsigned)upload.totalSize);

            if (size == upload.totalSize && size > 0)
            {
                uploadedFiles++;
                Serial.print("Upload done: ");
                Serial.println(uploadPath);
            }
            else
            {
                SPIFFS.remove(uploadPath.c_str());
                uploadOK = false;
                Serial.println("File size mismatch or reopen failed!");
            }
        }
        else
        {
            uploadOK = false;
        }
    }
    else if (upload.status == UPLOAD_FILE_ABORTED)
    {
        if (uploadFile)
        {
            uploadFile.close();
            SPIFFS.remove(uploadPath.c_str());
        }

        Serial.println("Upload aborted!");

        // Reset bien cho HTTP request tiep theo.
        // Neu handler ket thuc van duoc goi, uploadedFiles == 0 se bao fail.
        uploadOK = true;
        uploadedFiles = 0;
    }
}

// STM32 gui request, ESP32 chon file tuong ung va truyen.
void sendFirmwareToSTM32(uint8_t request)
{
    const char *filename;
    size_t maxSize;

    if (request == REQUEST_APP_A)
    {
        filename = "/firmware_A.bin";
        maxSize = MAX_SIZE_A;
    }
    else if (request == REQUEST_APP_B)
    {
        filename = "/firmware_B.bin";
        maxSize = MAX_SIZE_B;
    }
    else
        return;

    File file = SPIFFS.open(filename, FILE_READ);
    if (!file)
    {
        Serial.println("Cannot open firmware!");
        Serial2.write(uint8_t(NACK));
        return;
    }

    if (file.size() < 8 || file.size() > maxSize || file.size() % 2 != 0)
    {
        Serial.println("Invalid firmware size!");
        Serial2.write(uint8_t(NACK));
        file.close();
        return;
    }

    Serial.print("Selected: ");
    Serial.println(filename);

    // Gui lai dung byte request, KHONG gui ACK (0x79).
    Serial2.write(request);

    // Doi STM32 xoa Flash xong.
    if (!waitForByte(FLASH_READY, 10000))
    {
        Serial.println("FLASH_READY timeout or invalid response!");
        file.close();
        return;
    }

    uint8_t data[BLOCK_SIZE];
    uint8_t packet[BLOCK_SIZE + 5];
    int blockCount = 0;

    while (file.available())
    {
        int len = file.read(data, BLOCK_SIZE);
        if (len <= 0)
        {
            Serial.println("Read error!");
            file.close();
            return;
        }

        uint16_t crc = simpleCRC(data, len);

        packet[0] = START_BYTE;
        packet[1] = (len >> 8) & 0xFF;
        packet[2] = len & 0xFF;
        memcpy(&packet[3], data, len);
        packet[3 + len] = (crc >> 8) & 0xFF;
        packet[4 + len] = crc & 0xFF;

        Serial2.write(packet, len + 5);
        Serial.printf("Sent block %d, waiting for ACK...\n", blockCount);

        // Khong retry khi mat ACK, vi STM32 co the da tang dia chi ghi.
        if (!waitForByte(ACK, 3000))
        {
            Serial.println("NACK or timeout! Reset STM32 and try again.");
            file.close();
            return;
        }

        Serial.printf("Block %d: OK\n", blockCount);
        blockCount++;
        delay(10);
    }

    packet[0] = START_BYTE;
    packet[1] = 0x00;
    packet[2] = 0x00;
    Serial2.write(packet, 3);

    if (waitForByte(ACK, 3000))
        Serial.println("Final ACK received.");
    else
        Serial.println("Final ACK missing!");

    file.close();
}

void setup()
{
    Serial.begin(9600);
    Serial2.begin(115200, SERIAL_8N1, 16, 17); // RX=GPIO16, TX=GPIO17.

    if (!SPIFFS.begin(true))
    {
        Serial.println("SPIFFS mount failed!");
        return;
    }

    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, password);
    Serial.print("WiFi connecting...");
    while (WiFi.status() != WL_CONNECTED)
    {
        delay(500);
        Serial.print(".");
    }

    Serial.println("\nWiFi connected. IP:");
    Serial.println(WiFi.localIP());

    server.on("/", HTTP_GET, []()
    {
        server.send(200, "text/html", R"rawliteral(
        <!DOCTYPE html>
        <html>
        <head>
          <title>Upload Firmware</title>
          <meta name="viewport" content="width=device-width, initial-scale=1">
          <style>
            body {
              background-color: #f0f0f0;
              font-family: Arial, sans-serif;
              text-align: center;
              padding-top: 50px;
            }
            form {
              background: #fff;
              padding: 20px;
              border-radius: 10px;
              display: inline-block;
            }
            input[type="submit"] {
              background-color: #4CAF50;
              color: white;
              padding: 10px 20px;
              border: none;
              border-radius: 5px;
              cursor: pointer;
            }
          </style>
        </head>
        <body>
          <form method="POST" action="/upload" enctype="multipart/form-data">
            <h2>OTA - STM32 - ESP32</h2>
            <p>Upload firmware_A.bin and/or firmware_B.bin</p>
            <input type="file" name="file" accept=".bin" multiple required><br><br>
            <input type="submit" value="Upload BIN">
            <p>Press the STM32 update button to send firmware.</p>
          </form>
        </body>
        </html>
        )rawliteral");
    });

    server.on("/upload", HTTP_POST, []()
    {
        if (uploadOK && uploadedFiles > 0)
        {
            server.send(200, "text/html",
                        "Upload done! <a href='/'>Back</a>");
        }
        else
        {
            server.send(400, "text/html",
                        "Upload failed! Check Serial Monitor. <a href='/'>Back</a>");
        }

        // Reset bien sau khi da xu ly xong tat ca file cua request.
        uploadOK = true;
        uploadedFiles = 0;

    }, handleUpload);

    server.begin();
}

void loop()
{
    server.handleClient();

    if (Serial2.available())
    {
        uint8_t request = Serial2.read();

        if (request == REQUEST_APP_A || request == REQUEST_APP_B)
        {
            sendFirmwareToSTM32(request);
        }
    }
}
