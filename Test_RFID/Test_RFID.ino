// ======================================================================
//  Test du lecteur RFID RC522 – boîtier RFID K2 (ESP32-S3 SuperMini)
//  Ne touche à rien d'autre : sert juste à savoir si le lecteur et le
//  badge fonctionnent. Résultat dans le moniteur série (115200 bauds).
// ======================================================================
#include <SPI.h>
#include <MFRC522.h>

#define PIN_SS   10
#define PIN_RST  9
#define PIN_SCK  12
#define PIN_MOSI 11
#define PIN_MISO 13
#define PIN_SD_CS  8     // carte SD   : désactivée pendant le test
#define PIN_TFT_CS 5     // écran      : désactivé pendant le test

MFRC522 rfid(PIN_SS, PIN_RST);

void essai(const char* nom, byte cmd, const byte* cle) {
  MFRC522::MIFARE_Key k; memcpy(k.keyByte, cle, 6);
  // remet le badge à zéro avant chaque essai
  rfid.PCD_StopCrypto1();
  rfid.PCD_AntennaOff(); delay(10); rfid.PCD_AntennaOn(); delay(10);
  if (!(rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial())) { Serial.printf("  %-22s : badge plus vu\n", nom); return; }
  MFRC522::StatusCode st = rfid.PCD_Authenticate(cmd, 7, &k, &rfid.uid);
  Serial.printf("  %-22s : %s\n", nom, (const char*)rfid.GetStatusCodeName(st));
  if (st == MFRC522::STATUS_OK) {
    byte b[18]; byte sz = sizeof(b);
    st = rfid.MIFARE_Read(4, b, &sz);
    Serial.printf("      lecture bloc 4      : %s\n", (const char*)rfid.GetStatusCodeName(st));
    if (st == MFRC522::STATUS_OK) {          // réécrit les mêmes données : ne change rien au badge
      st = rfid.MIFARE_Write(4, b, 16);
      Serial.printf("      ecriture bloc 4     : %s\n", (const char*)rfid.GetStatusCodeName(st));
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  pinMode(PIN_SD_CS, OUTPUT);  digitalWrite(PIN_SD_CS, HIGH);
  pinMode(PIN_TFT_CS, OUTPUT); digitalWrite(PIN_TFT_CS, HIGH);
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_SS);
  rfid.PCD_Init();
  byte v = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  Serial.printf("\n=== TEST RC522 ===\nVersion du lecteur : 0x%02X  (%s)\n", v,
    v == 0x92 ? "OK, RC522 v2" : v == 0x91 ? "OK, RC522 v1" : v == 0x88 ? "clone FM17522 (marche en général)" :
    (v == 0x00 || v == 0xFF) ? "PAS DE REPONSE : câblage SPI !" : "inconnu");
  Serial.println("Pose le badge sur le lecteur...");
}

void loop() {
  if (!(rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial())) { delay(100); return; }
  Serial.print("\nBadge vu, numéro : ");
  for (byte i = 0; i < rfid.uid.size; i++) Serial.printf("%02X", rfid.uid.uidByte[i]);
  Serial.printf("   type : %s\n", (const char*)rfid.PICC_GetTypeName(rfid.PICC_GetType(rfid.uid.sak)));
  const byte FF[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
  const byte A = MFRC522::PICC_CMD_MF_AUTH_KEY_A, B = MFRC522::PICC_CMD_MF_AUTH_KEY_B;

  Serial.println("-- Gain 33 dB (normal) --");
  rfid.PCD_SetAntennaGain(MFRC522::RxGain_33dB);
  essai("clé usine A", A, FF);
  essai("clé usine B", B, FF);

  Serial.println("-- Gain 33 dB + puissance d'emission maxi --");
  rfid.PCD_WriteRegister(MFRC522::CWGsPReg, 0x3F);
  essai("clé usine A", A, FF);
  essai("clé usine B", B, FF);
  rfid.PCD_WriteRegister(MFRC522::CWGsPReg, 0x20);   // valeur d'origine

  Serial.println("-- Gain 23 dB --");
  rfid.PCD_SetAntennaGain(MFRC522::RxGain_23dB);
  essai("clé usine A", A, FF);

  rfid.PICC_HaltA(); rfid.PCD_StopCrypto1();
  Serial.println("Retire le badge puis repose-le pour refaire le test.");
  delay(3000);
}
