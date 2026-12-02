//--------------------------------------------------------------------------
// This sketch uses an generic ESP-01 ESP8266 module to replace the radio reciever in an 'Atomic'
// (actually 'Radio Controlled') clock.
// The sketch:
//   1. wakes when the clock controller turns on its radio receiver searching for a signal from WWVB (PON goes LOW)
//   2. connects to WiFi and then retrieves the current time from an NTP server
//   3. sends a digital signal to the clock controller mimicking the radio receiver's WWVB time signal (TCO)
//   4. goes back into deep sleep after the clock has been updated and the radio receiver is turned off (PON goes high)
//--------------------------------------------------------------------------

#include <ESP8266WiFi.h>   
#include <Ticker.h>    
#include <sntp.h>                                           // sntp_servermode_dhcp()

const char* WIFISSID = "********";
const char* PASSWORD = "********";

// ESP-01 pins
const int GPIO0 = 0;                                        // connect to GND for Flash Programming Mode
const int GPIO1 = 1;                                        // TX
const int GPIO2 = 2;                                        // boot fails if pulled low
const int GPIO3 = 3;                                        // RX

const int TCOpin = GPIO0;                                   // output to simulate the signal from WWVB radio receiver - goes high to indicate modulated carrier being received 
const int LEDpin = GPIO2;                                   // output to control the green LED
const int PONpin = GPIO3;                                   // input monitors the POWER ON from the clock controller which powers up the radio receiver

//const char* CLOCKTYPE = "SkyScan-RCC";                      // different clocks use different host names: Atomix, LaCrosse or SkyScan
//const char* CLOCKTYPE = "LaCrosse-RCC";                          
const char* CLOCKTYPE = "Atomix-RCC";                          

// Global time variables
time_t NOW;
int gmtSecond;
int gmtMinute;
int gmtHour;
int gmtDay;
int gmtMonth;
int gmtYear;
int gmtdofy;

Ticker pulseTimer,LEDTimer;                                 // turns off the TCO and LED outputs

void setup() {
   pinMode(PONpin,INPUT);                                   // PON input from clock controller
   pinMode(TCOpin,OUTPUT);                                  // TCO output to clock controller
   digitalWrite(TCOpin,LOW);
   pinMode(LEDpin,OUTPUT);                                  // output to green LED
   digitalWrite(LEDpin,HIGH);

   Serial.begin(74880,SERIAL_8N1,SERIAL_TX_ONLY);  
   unsigned long waitTime = millis()+500;           
   while(millis() < waitTime) yield();                      // 1/2 second
   Serial.printf("\n\n%s Radio Controlled NTP Clock V2.5\n",CLOCKTYPE);
   Serial.printf("Sketch size: %u\n",ESP.getSketchSize());
   Serial.printf("Free size: %u\n",ESP.getFreeSketchSpace());
   Serial.printf("%s Reset\n",ESP.getResetReason().c_str());
  
   connectWiFi();                                           // connect to WiFi
   initNTP();                                               // get the time from the NTP server

   // print local time and GMT
   Serial.printf("%s: %s\n",localTimeZoneStr(NOW).c_str(),localDateTimeStr(NOW).c_str());
   Serial.printf("GMT: %s\n",GMTdateTimeStr(NOW).c_str());

   // now that we've got the time from the NTP server, turn off WiFi to conserve battery power
   WiFi.disconnect();                                       // disconnect from LAN                     
   WiFi.mode(WIFI_OFF);                                     // turn off WiFi mode
   WiFi.forceSleepBegin();                                  // put WiFi radio into sleep for power saving
   Serial.println("\nWiFi off\n");   
   Serial.println("setup() done\n");   
}

void loop() {
   static unsigned long lastTime=0; 
  
   if (digitalRead(PONpin)) {                               // if the clock controller has turned the radio off...
      Serial.println("Deep sleep...");                     
      ESP.deepSleep(0);                                     // go to sleep
   }

   NOW = time(nullptr);                                     // retrieve the current Unix Epoch timestamp (the number of seconds elapsed since January 1,1970)                           
   if (NOW > lastTime) {                                    // if one second has elapsed...                   
      lastTime=NOW;

      // update global GMT vars
      struct tm gmtNOW; 
      gmtime_r(&NOW,&gmtNOW); 
      gmtSecond = gmtNOW.tm_sec;
      gmtMinute = gmtNOW.tm_min;
      gmtHour   = gmtNOW.tm_hour;
      gmtDay    = gmtNOW.tm_mday;
      gmtMonth  = gmtNOW.tm_mon+1;                          // 0-11 --> 1-12
      gmtYear   = gmtNOW.tm_year+1900;
      gmtdofy   = gmtNOW.tm_yday+1;                         // day of the year 0-364 --> 1-365
    
      // Each minute, WWVB broadcasts the current time in a binary-coded decimal format based on the IRIG timecode.
      // Markers are sent during seconds 0, 9, 19, 29, 39, 49 and 59 of each minute. Thus, the start of the second of 
      // two consecutive markers indicates the top of the minute, and serves as the on-time marker for the next frame of
      // time code. Markers are important to allow receivers to properly frame the time code. There are 11 unused bits, 
      // transmitted as binary 0. The remaining 42 bits, zeros and ones, carry the binary time code and other information.
      // see https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwvb/wwvb-time-code-format

      switch (gmtSecond) {
         case 0:
            marker();                                       // send 'marker'
            break;
         case 1:
            (((gmtMinute/10)>>2) & 1) ? one():zero();       // minute 40
            break;
         case 2:
            (((gmtMinute/10)>>1) & 1) ? one():zero();       // minute 20
            break;
         case 3:
            (((gmtMinute/10)>>0) & 1) ? one():zero();       // minute 10
            break;
         case 4:
            zero();                                         // always zero
            break;
         case 5:
            (((gmtMinute%10)>>3) & 1) ? one():zero();       // minute 8
            break;
         case 6:
            (((gmtMinute%10)>>2) & 1) ? one():zero();       // minute 4
            break;
         case 7:
            (((gmtMinute%10)>>1) & 1) ? one():zero();       // minute 2
            break;
         case 8:
            (((gmtMinute%10)>>0) & 1) ? one():zero();       // minute 1
            break;
         case 9:
            marker();                                       // send 'marker'
            break;
         case 10:
            zero();                                         // always zero
            break;
         case 11:
            zero();                                         // always zero
            break;
         case 12:
            (((gmtHour/10)>>1) & 1) ? one():zero();         // hour 20
            break;
         case 13:
            (((gmtHour/10)>>0) & 1) ? one():zero();         // hour 10
            break;
         case 14:
            zero();                                         // always zero
            break;
         case 15:
            (((gmtHour%10)>>3) & 1) ? one():zero();         // hour 8
            break;
         case 16:
            (((gmtHour%10)>>2) & 1) ? one():zero();         // hour 4
            break;
         case 17:
            (((gmtHour%10)>>1) & 1) ? one():zero();         // hour 2
            break;
         case 18:
            (((gmtHour%10)>>0) & 1) ? one():zero();         // hour 1
            break;
         case 19:
            marker();                                       // send 'marker'
            break;
         case 20:
            zero();                                         // always zero
            break;
         case 21:
            zero();                                         // always zero
            break;
         case 22:
            (((gmtdofy/100)>>1) & 1) ? one():zero();        // day of year 200
            break;
         case 23:
            (((gmtdofy/100)>>0) & 1) ? one():zero();        // day of year 100
            break;
         case 24:
            zero();                                         // always zero
            break;
         case 25:
            ((((gmtdofy/10)%10)>>3) & 1) ? one():zero();    // day of year 80
            break;
         case 26:
            ((((gmtdofy/10)%10)>>2) & 1) ? one():zero();    // day of year 40
            break;
         case 27:
            ((((gmtdofy/10)%10)>>1) & 1) ? one():zero();    // day of year 20
            break;
         case 28:
            ((((gmtdofy/10)%10)>>0) & 1) ? one():zero();    // day of year 10
            break;
         case 29:
            marker();                                       // send 'marker'
            break;
         case 30:
            (((gmtdofy%10)>>3) & 1) ? one():zero();         // day of year 8
            break;
         case 31:
            (((gmtdofy%10)>>2) & 1) ? one():zero();         // day of year 4
            break;
         case 32:
            (((gmtdofy%10)>>1) & 1) ? one():zero();         // day of year 2
            break;
         case 33:
            (((gmtdofy%10)>>0) & 1) ? one():zero();         // day of year 1
            break;
         case 34:
            zero();                                         // always zero
            break;
         case 35:
            zero();                                         // always zero
            break;
         case 36:
            zero();                                         // DUT1 sign
            break;
         case 37:
            one();                                          // DUT1 sign
            break;
         case 38:
            zero();                                         // DUT1 sign
            break;
         case 39:                  
            marker();                                       // send 'marker'
            break;
         case 40:
            zero();                                         // DUT1 0.8
            break;
         case 41:
            zero();                                         // DUT1 0.4
            break;
         case 42:
            zero();                                         // DUT1 0.2
            break;
         case 43:
            zero();                                         // DUT1 0.1
            break;
         case 44:
            zero();                                         // always zero
            break;
         case 45:
            ((((gmtYear-2000)/10)>>3) & 1) ? one():zero();  // year 80
            break;
         case 46:
            ((((gmtYear-2000)/10)>>2) & 1) ? one():zero();  // year 40
            break;
         case 47:
            ((((gmtYear-2000)/10)>>1) & 1) ? one():zero();  // year 20
            break;
         case 48:
            ((((gmtYear-2000)/10)>>0) & 1) ? one():zero();  // year 10
            break;
         case 49:
            marker();                                       // send 'marker'
            break;
         case 50:          
            ((((gmtYear-2000)%10)>>3) & 1) ? one() : zero();// year 8
            break;
         case 51:
            ((((gmtYear-2000)%10)>>2) & 1) ? one() : zero();// year 4
            break;
         case 52:
            ((((gmtYear-2000)%10)>>1) & 1) ? one() : zero();// year 2
            break;
         case 53:
            ((((gmtYear-2000)%10)>>0) & 1) ? one() : zero();// year 1
            break;
         case 54:
            zero();                                         // always zero
            break;
         case 55:                                        
            (is_leap_year(gmtYear)) ? one():zero();         // leap year
            break;
         case 56:
            zero();                                         // leap second
            break;
         case 57:     
            (DST_tomorrow()) ? one():zero();                // DST status
            break;
         case 58:
            (DST_today()) ? one():zero();                   // DST status
            break;
         case 59:
            marker();                                       // send 'marker'
            break;
      }            
   } 
} // end of loop()

//------------------------------------------------------------------------
// connect to WiFi
// if unable to connect after 30 seconds, restart the ESP8266.
//------------------------------------------------------------------------
void connectWiFi() {
   WiFi.mode(WIFI_STA);   
   WiFi.setHostname(CLOCKTYPE); 
   const int CHANNEL=6;
   const uint8_t BSSID[]={0x1e,0xf4,0x3f,0x24,0xf3,0xfa};   // CR1000A's Basic Service Set Identifier
   unsigned long previousMillis=0;
   unsigned long startMillis=millis();
   Serial.printf("\nConnecting to %s",WIFISSID); 

   WiFi.begin(WIFISSID,PASSWORD,CHANNEL,BSSID);             // specifying channel and BSSID shaves 2 seconds off the time it takes to connect
   while (WiFi.status() != WL_CONNECTED) {                  // while waiting to connect to WiFi...
      yield();    
      unsigned long currentMillis=millis();
      if (currentMillis>previousMillis) {                   // if at least 1 millisecond has elapsed...
         previousMillis=currentMillis; 
         if (currentMillis-startMillis>30000) ESP.restart();// if WiFi has not connected after 30 seconds, restart the ESP8266      
         if ((currentMillis-startMillis)%500==0) {          // every 500 milliseconds...
            Serial.print(".");                              // print '.' every 500 milliseconds
         }
      }
   }  
  unsigned long elapsedtime=millis()-startMillis;
  Serial.printf("\nConnection to %s took %s ms\n",WIFISSID,String(elapsedtime).c_str());
}

//------------------------------------------------------------------------
// connect to the NTP server
// if unable to connect after 30 seconds, restart the ESP8266.
//------------------------------------------------------------------------
const char* NTPSERVER1 = "192.168.1.222";                   // local NTP server
const char* NTPSERVER2 = "time.windows.com";
const char* NTPSERVER3 = "us.pool.ntp.org";
//const char* NTPSERVER1 = "time.cloudflare.com";
//const char* NTPSERVER2 = "time.nist.gov";
//const char* NTPSERVER3 = "time.aws.com";

const char* MYTZ = "EST5EDT,M3.2.0,M11.1.0";                // Eastern Standard Time/Eastern Daylight Saving Time

void initNTP() {
   unsigned long previousMillis=0;
   unsigned long startMillis=millis();  
   Serial.print("\nConnecting to NTP server...");
   configTime(MYTZ,NTPSERVER1,NTPSERVER2,NTPSERVER3);
   while((NOW=time(nullptr)) < 1702684800) {                // while waiting for time to be set to later than 00:00:00 12/16/2023 GMT...
      yield();
      unsigned long currentMillis=millis();
      if (currentMillis>previousMillis) {                   // if at least 1 millisecond has elapsed...
         previousMillis=currentMillis;   
         if (currentMillis-startMillis>30000) ESP.restart();// if not connected to NTP server after 30 seconds, restart the ESP8266      
         if ((currentMillis-startMillis)%500==0) {          // every 500 milliseconds...
            Serial.print(".");                              // print '.' every 500 milliseconds
         }
      }
   }
  unsigned long elapsedtime=millis()-startMillis;
  Serial.printf("\nConnection to %s took %s ms\n",getNTPserverinUse().c_str(),String(elapsedtime).c_str());  
}

//------------------------------------------------------------------------
// return the name of the NTP server in use
//------------------------------------------------------------------------
String getNTPserverinUse() {
   String server = "";  
   for (int i = 0; i < SNTP_MAX_SERVERS; i++) {
      IPAddress sntp = *sntp_getserver(i);
      const char* name = sntp_getservername(i);
      if (sntp.isSet()) {
         if (name)
            server = name;
         else
            server = sntp.toString().c_str();
      }
   }
   return server;
}

//------------------------------------------------------------------------
// return the active timezone abbreviation (e.g., EST or EDT)
//-------------------------------------------------------------------------
String localTimeZoneStr(time_t epochtime) {
   struct tm timeinfo;
   localtime_r(&epochtime,&timeinfo);
   char buff[10];
   strftime(buff,sizeof(buff),"%Z",&timeinfo);           // %Z returns the active timezone abbreviation (e.g., EST or EDT)
   return buff;
}

//------------------------------------------------------------------------
// return local date and time with format hh:mm:ss mm/dd/yyyy
//-------------------------------------------------------------------------
String localDateTimeStr(time_t epochtime) {
   struct tm timeinfo;
   localtime_r(&epochtime,&timeinfo);
   char buff[30];
   strftime(buff,sizeof(buff),"%H:%M:%S %m/%d/%Y",&timeinfo);
   return buff;
}

//------------------------------------------------------------------------
// return GMT date and time with format hh:mm:ss mm/dd/yyyy
//-------------------------------------------------------------------------
String GMTdateTimeStr(time_t epochtime) {
   struct tm timeinfo;
   gmtime_r(&epochtime,&timeinfo);
   char buff[30];
   strftime(buff,sizeof(buff),"%H:%M:%S %m/%d/%Y",&timeinfo);
   return buff;
}

//------------------------------------------------------------------------
// return true if DST is in effect today
//-------------------------------------------------------------------------
boolean DST_today() {
   struct tm timeinfo;
   time_t current;
   current=time(NULL);                                   // current UTC epoch timestamp
   localtime_r(&current,&timeinfo);                      // convert UTC to local time
   return timeinfo.tm_isdst;
}

//------------------------------------------------------------------------
// return true if DST will be in effect tomorrow
//-------------------------------------------------------------------------
boolean DST_tomorrow() {
   struct tm timeinfo;
   time_t current,tomorrow;
   current=time(NULL);                                   // current UTC epoch timestamp
   tomorrow=current+86400;                               // add 24 x 60 x 60 seconds
   localtime_r(&tomorrow,&timeinfo);                     // convert UTC to local time
   return timeinfo.tm_isdst;
}

//------------------------------------------------------------------------
// return true during leap year
//-------------------------------------------------------------------------
boolean is_leap_year(int year) {
   return year%4==0 && (year%100 != 0 || year%400==0);
}

// WWVB transmits a digital Serial time code at the data rate of 1 Hz. The 60 kHz carrier power is reduced
// by 10 dB for a fraction of a second at the beginning of each UTC second. The duration of the reduced power
// determines the datum: a "0" bit is transmitted by reducing power for 200 ms and a "1" bit by reducing power
// for 500 ms. To aid in frame synchronization a marker bit is transmitted by reducing power for 800 ms. 
// There is one marker bit every 10 seconds and two back-to-back markers at the end of each minute.
//
// So a snapshot of the WWVB time code signal under perfect reception looks like a series of 200, 500 and 800
// millisecond pulses at a 1 Hz rate. Most WWVB receiver modules output logic high when carrier power is 
// reduced and logic low when the WWVB signal is at its normal full power.
// see https://en.wikipedia.org/wiki/WWVB

//------------------------------------------------------------------------
// generate 800ms 'marker' bit
//-------------------------------------------------------------------------
void marker() {
   digitalWrite(TCOpin,HIGH);                            // turn the TCO output on
   pulseTimer.once_ms(800,pulseOFF);                     // turn the TCO output off after 800mS   
   digitalWrite(LEDpin,LOW);                             // turn the green LED on
   LEDTimer.once_ms(50,LEDoff);                          // turn the green LED off after 50mS      
   char buff[12];
   sprintf(buff,"%2d",gmtSecond);
   Serial.print(buff);   
   Serial.println(" M");
}

//------------------------------------------------------------------------
// generate 500ms 'one' bit
//-------------------------------------------------------------------------
void one() {
   digitalWrite(TCOpin,HIGH);                            // turn the TCO output on
   pulseTimer.once_ms(500,pulseOFF);                     // turn the TCO output off after 500mS 
   digitalWrite(LEDpin,LOW);                             // turn the green LED on
   LEDTimer.once_ms(50,LEDoff);                          // turn the green LED off after 50mS         
   char buff[12];   
   sprintf(buff,"%2d",gmtSecond);
   Serial.print(buff);   
   Serial.println(" 1");   
}

//------------------------------------------------------------------------
// generate 200ms 'zero' bit
//-------------------------------------------------------------------------
void zero() {
   digitalWrite(TCOpin,HIGH);                            // turn the TCO output on
   pulseTimer.once_ms(200,pulseOFF);                     // turn the TCO output off after 200mS 
   digitalWrite(LEDpin,LOW);                             // turn the green LED on
   LEDTimer.once_ms(50,LEDoff);                          // turn the green LED off after 50mS         
   char buff[12];   
   sprintf(buff,"%2d",gmtSecond);
   Serial.print(buff);   
   Serial.println(" 0");   
}

//------------------------------------------------------------------------
// Ticker callback that turns the TCOpin output off
//-------------------------------------------------------------------------
void pulseOFF(){
   digitalWrite(TCOpin,LOW);
}

//------------------------------------------------------------------------
// Ticker callback that turns the green LED output off
//-------------------------------------------------------------------------
void LEDoff(){
   digitalWrite(LEDpin,HIGH);
}