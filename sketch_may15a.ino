#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>
#include <LiquidCrystal.h>
#include <time.h>

const char* ssid = "off dfinv";
const char* password = "11111112";

String sheetURL = "https://docs.google.com/spreadsheets/d/e/2PACX-1vRkPclDvxJfMIzH823FQDImmINWFUgYurdIoXbK2dQfe9OvfYnWiSxWb7-zKucY8ZTGHreIKa87rf-i/pub?output=csv";

// LCD PINS
LiquidCrystal lcd(D1, D2, D5, D6, D7, D0);

// LED PINS
#define GREEN_LED D3
#define RED_LED   D4

// NTP TIME INDIA
const char* ntpServer = "pool.ntp.org";
const long gmtOffset_sec = 19800;
const int daylightOffset_sec = 0;

// CURRENT + NEXT
String currentSubject = "NONE";
String currentFaculty = "";
String nextSubject = "NONE";
String nextFaculty = "";

String currentLectureTime = "";
String nextLectureTime = "";

bool allowed = false;

unsigned long lastUpdate = 0;
unsigned long updateInterval = 20000;   // sheet update every 1 minute

void setup()
{
  Serial.begin(115200);

  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);

  lcd.begin(20,4);

  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Connecting WiFi");

  WiFi.begin(ssid, password);

  while(WiFi.status() != WL_CONNECTED)
  {
    delay(500);
    Serial.print(".");
  }

  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("WiFi Connected");

  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);

  delay(2000);

  getLecture();
}

void loop()
{
  static unsigned long lastLCDUpdate = 0;

  // get sheet data every 1 minute
  if(millis() - lastUpdate > updateInterval)
  {
    getLecture();
    lastUpdate = millis();
  }

  // LCD refresh every 10 sec
  if(millis() - lastLCDUpdate > 90000)
  {
    lastLCDUpdate = millis();

    struct tm timeinfo;

    if(!getLocalTime(&timeinfo))
    {
      lcd.clear();
      lcd.setCursor(0,0);
      lcd.print("Time Error");
      return;
    }

    char timeString[20];
    char dayString[15];

    strftime(timeString, sizeof(timeString), "%I:%M %p", &timeinfo);
    strftime(dayString, sizeof(dayString), "%A", &timeinfo);

    lcd.clear();

    // LINE 1
    lcd.setCursor(0,0);
    lcd.print(dayString);
    lcd.print(" ");
    lcd.print(timeString);

    // LINE 2
    lcd.setCursor(0,1);
    lcd.print("NOW: ");
    lcd.print(currentLectureTime);
    lcd.print(" ");
    lcd.print(currentSubject);
    lcd.print(" ");
    lcd.print(currentFaculty);

    // LINE 3
    lcd.setCursor(0,2);
    lcd.print("NEXT: ");
    lcd.print(nextLectureTime);
    lcd.print(" ");
    lcd.print(nextSubject);
    lcd.print(" ");
    lcd.print(nextFaculty);

    // LINE 4
    lcd.setCursor(0,3);

    if(allowed)
    {
      lcd.print("ENTRY ALLOWED ");
      digitalWrite(GREEN_LED, HIGH);
      digitalWrite(RED_LED, LOW);
    }
    else
    {
      lcd.print("ENTRY CLOSED  ");
      digitalWrite(GREEN_LED, LOW);
      digitalWrite(RED_LED, HIGH);
    }
  }
}

void getLecture()
{
  currentSubject = "NONE";
  currentFaculty = "";
  nextSubject = "NONE";
  nextFaculty = "";

  currentLectureTime = "";
  nextLectureTime = "";

  allowed = false;

  struct tm timeinfo;

  if(!getLocalTime(&timeinfo))
    return;

  int currentMinutes = timeinfo.tm_hour * 60 + timeinfo.tm_min;

  char today[15];
  strftime(today, sizeof(today), "%A", &timeinfo);

  String todayName = String(today);

  // SUNDAY HOLIDAY
  if(todayName == "Sunday")
  {
    currentSubject = "HOLIDAY";
    currentFaculty = "";
    currentLectureTime = "";
    nextSubject = "NONE";
    nextFaculty = "";
    nextLectureTime = "";
    allowed = false;
    return;
  }

  std::unique_ptr<BearSSL::WiFiClientSecure> client(new BearSSL::WiFiClientSecure);
  client->setInsecure();

  HTTPClient https;
  https.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

    String finalURL = sheetURL + "&t=" + String(millis());

  if(https.begin(*client, finalURL))
  {
  int httpCode = https.GET();

    if(httpCode > 0)
    {
      String payload = https.getString();

      Serial.println(payload);

      int startIndex = payload.indexOf('\n') + 1;

      bool currentFound = false;

      while(startIndex > 0 && startIndex < payload.length())
      {
        int endIndex = payload.indexOf('\n', startIndex);

        if(endIndex == -1)
        {
          endIndex = payload.length();
        }

        String row = payload.substring(startIndex, endIndex);
        row.trim();

        int c1 = row.indexOf(',');
        int c2 = row.indexOf(',', c1 + 1);
        int c3 = row.indexOf(',', c2 + 1);
        int c4 = row.indexOf(',', c3 + 1);

        if(c1 == -1 || c2 == -1 || c3 == -1 || c4 == -1)
        {
          startIndex = endIndex + 1;
          continue;
        }

        String startTime = row.substring(0, c1);
        String endTime = row.substring(c1 + 1, c2);
        String subject = row.substring(c2 + 1, c3);
        String faculty = row.substring(c3 + 1, c4);
        String dayName = row.substring(c4 + 1);

        startTime.trim();
        endTime.trim();
        subject.trim();
        faculty.trim();
        dayName.trim();

        if(dayName != todayName)
        {
          startIndex = endIndex + 1;
          continue;
        }

        int startHour = startTime.substring(0,2).toInt();
        int startMin = startTime.substring(3,5).toInt();

        int endHour = endTime.substring(0,2).toInt();
        int endMin = endTime.substring(3,5).toInt();

        int lectureStart = startHour * 60 + startMin;
        int lectureEnd = endHour * 60 + endMin;

        String slotTime = String(startHour) + "-" + String(endHour);

        if(currentMinutes >= lectureStart && currentMinutes < lectureEnd)
        {
          currentSubject = subject;
          currentFaculty = faculty;
          currentLectureTime = slotTime;

          if(currentMinutes < lectureStart + 5)
            allowed = true;
          else
            allowed = false;

          currentFound = true;
        }
        else if(currentFound && lectureStart > currentMinutes)
        {
          nextSubject = subject;
          nextFaculty = faculty;
          nextLectureTime = slotTime;
          break;
        }
        else if(!currentFound && currentMinutes < lectureStart)
        {
          if(nextSubject == "NONE")
          {
            nextSubject = subject;
            nextFaculty = faculty;
            nextLectureTime = slotTime;
          }
        }

        startIndex = endIndex + 1;
      }
    }

    https.end();
  }
}