#include "Pompes.h"
#include "soc/soc_caps.h"

namespace {
constexpr uint32_t FREQUENCE_PPM = 50;
// Le LEDC de l'ESP32-S3 est limite a 14 bits (environ 1,22 us a 50 Hz).
constexpr uint8_t RESOLUTION_PPM = 14;
constexpr uint32_t PERIODE_US = 1000000UL / FREQUENCE_PPM;
static_assert(RESOLUTION_PPM <= SOC_LEDC_TIMER_BIT_WIDE_NUM, "Resolution LEDC non supportee");

constexpr uint32_t rapportCyclique(uint32_t microsecondes) {
  return (microsecondes * (1UL << RESOLUTION_PPM) + PERIODE_US / 2) / PERIODE_US;
}
}

bool Pompes::begin() {
  for (int i = 0; i < NB_POMPES; i++) {
    if (ledcSetup(i, FREQUENCE_PPM, RESOLUTION_PPM) <= 0) {
      Serial.printf("Erreur initialisation PWM pompe %d\n", i + 1);
      return false;
    }
  }
  for (int i = 0; i < NB_POMPES; i++) {
    ledcAttachPin(PIN_POMPE[i], i);
    ledcWrite(i, rapportCyclique(PPM_STOP));
  }
  // La lecture du rapport cyclique n'est actualisee qu'au cycle PWM suivant.
  delay(PERIODE_US / 1000 + 5);
  for (int i = 0; i < NB_POMPES; i++) {
    if (ledcReadFreq(i) != FREQUENCE_PPM || ledcRead(i) != rapportCyclique(PPM_STOP)) {
      Serial.printf("Erreur verification PWM pompe %d\n", i + 1);
      for (int j = 0; j < NB_POMPES; j++) {
        ledcDetachPin(PIN_POMPE[j]);
        pinMode(PIN_POMPE[j], OUTPUT);
        digitalWrite(PIN_POMPE[j], LOW);
      }
      return false;
    }
    Serial.printf("PWM pompe %d : GPIO %d, %lu Hz, repos %lu\n",
      i + 1, PIN_POMPE[i], (unsigned long)ledcReadFreq(i), (unsigned long)ledcRead(i));
  }
  _pretes = true;
  return true;
}

void Pompes::marche(int i, uint32_t duree_ms, bool inverse) {
  if (!_pretes || i < 0 || i >= NB_POMPES) {
    Serial.printf("Commande pompe impossible : %d\n", i + 1);
    return;
  }
  if (duree_ms == 0 || duree_ms > MARCHE_MAX_MS) duree_ms = MARCHE_MAX_MS;
  ledcWrite(i, rapportCyclique(inverse ? PPM_ANTIHORAIRE : PPM_HORAIRE));
  _actif[i] = true;
  _fin[i] = millis() + duree_ms;
  Serial.printf("[%lu] Pompe %d ON (%lu ms)\n", millis(), i + 1, (unsigned long)duree_ms);
}

void Pompes::arret(int i) {
  if (i < 0 || i >= NB_POMPES) return;
  if (_pretes) ledcWrite(i, rapportCyclique(PPM_STOP));
  if (_actif[i]) Serial.printf("[%lu] Pompe %d OFF\n", millis(), i + 1);
  _actif[i] = false;
}

void Pompes::arretTous() {
  for (int i = 0; i < NB_POMPES; i++) arret(i);
}

void Pompes::update(uint32_t now) {
  for (int i = 0; i < NB_POMPES; i++)
    if (_actif[i] && (int32_t)(now - _fin[i]) >= 0) arret(i);
}

uint32_t Pompes::restant_ms(int i, uint32_t now) const {
  if (!_actif[i]) return 0;
  int32_t r = (int32_t)(_fin[i] - now);
  return r > 0 ? (uint32_t)r : 0;
}
